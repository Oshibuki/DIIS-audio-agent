#include "playback_driver.h"

#include <chrono>
#include <cstring>

namespace diis::audio {
namespace {

std::uint64_t steady_clock_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

}  // namespace

BackpressureSubmitter::BackpressureSubmitter(
    PlaybackController& controller, FrameRing& staging,
    const std::atomic<std::uint64_t>& playback_generation)
    : controller_(controller), staging_(staging), playback_generation_(playback_generation) {}

SubmitResult BackpressureSubmitter::submit_frame(const void* pcm, std::size_t bytes,
                                                 std::chrono::milliseconds wait_budget) {
  if (!pcm || bytes == 0 || bytes > kMaxPayloadBytes ||
      bytes % (kChannels * kBytesPerSample) != 0) {
    invalid_submits_.fetch_add(1, std::memory_order_relaxed);
    return SubmitResult::Invalid;
  }
  if (stop_requested_.load(std::memory_order_acquire) || !controller_.can_submit()) {
    return SubmitResult::Stopped;
  }

  const auto deadline = std::chrono::steady_clock::now() + wait_budget;
  bool waited = false;
  // Waterline gate: never enter the ring while staging holds >= 200 frames.
  // The physical ring is 256, so a gated push can never hit the drop-oldest
  // branch (P3 push still returns true when it silently drops the oldest).
  while (staging_.size() >= kPlaybackWaterlineFrames) {
    waited = true;
    std::unique_lock<std::mutex> lock(mu_);
    if (stop_requested_) {
      lock.unlock();
      return SubmitResult::Stopped;
    }
    if (!controller_.can_submit()) {
      lock.unlock();
      return SubmitResult::Stopped;
    }
    // The ring exposes no readiness notification, so wait in short slices and
    // re-check the atomic occupancy (2 ms poll, timeout-guarded).
    cv_.wait_for(lock, std::chrono::milliseconds(2));
    lock.unlock();
    if (staging_.size() < kPlaybackWaterlineFrames) break;
    if (std::chrono::steady_clock::now() >= deadline) {
      if (waited) backpressure_events_.fetch_add(1, std::memory_order_relaxed);
      wait_timeouts_.fetch_add(1, std::memory_order_relaxed);
      return SubmitResult::TimedOut;
    }
  }
  if (waited) backpressure_events_.fetch_add(1, std::memory_order_relaxed);

  const std::uint64_t samples = bytes / (kChannels * kBytesPerSample);
  FrameHeader header{};
  header.generation = playback_generation_.load(std::memory_order_acquire);
  header.sequence = sequence_++;
  header.start_sample = sample_cursor_;
  header.end_sample = sample_cursor_ + samples;
  header.monotonic_timestamp_ns = steady_clock_ns();
  header.sample_rate = static_cast<std::uint32_t>(kSampleRate);
  header.channels = static_cast<std::uint16_t>(kChannels);
  header.format = AudioFormat::S16LE;
  // First frame of the stream and the first frame after a generation bump are
  // discontinuities in the output timeline (segment boundary).
  header.discontinuity =
      !have_last_generation_ || header.generation != last_generation_;
  last_generation_ = header.generation;
  have_last_generation_ = true;
  sample_cursor_ += samples;

  if (!controller_.submit(header, pcm, bytes)) {
    // Controller transitioned to StopAccepted between check and submit.
    return SubmitResult::Stopped;
  }
  submitted_frames_.fetch_add(1, std::memory_order_relaxed);
  submitted_samples_.fetch_add(samples, std::memory_order_relaxed);
  const std::uint64_t staged = staging_.size();
  auto peak = peak_staged_frames_.load(std::memory_order_relaxed);
  while (staged > peak &&
         !peak_staged_frames_.compare_exchange_weak(peak, staged,
                                                    std::memory_order_relaxed)) {
  }
  return SubmitResult::Submitted;
}

void BackpressureSubmitter::signal_stop() {
  {
    std::lock_guard<std::mutex> lock(mu_);
    stop_requested_ = true;
  }
  cv_.notify_all();
}

bool BackpressureSubmitter::stop_requested() const {
  return stop_requested_.load(std::memory_order_acquire);
}

std::uint64_t BackpressureSubmitter::submitted_frames() const {
  return submitted_frames_.load(std::memory_order_relaxed);
}
std::uint64_t BackpressureSubmitter::submitted_samples() const {
  return submitted_samples_.load(std::memory_order_relaxed);
}
std::uint64_t BackpressureSubmitter::backpressure_events() const {
  return backpressure_events_.load(std::memory_order_relaxed);
}
std::uint64_t BackpressureSubmitter::wait_timeouts() const {
  return wait_timeouts_.load(std::memory_order_relaxed);
}
std::uint64_t BackpressureSubmitter::invalid_submits() const {
  return invalid_submits_.load(std::memory_order_relaxed);
}
std::uint64_t BackpressureSubmitter::peak_staged_frames() const {
  return peak_staged_frames_.load(std::memory_order_relaxed);
}
std::uint64_t BackpressureSubmitter::staged_frames() const { return staging_.size(); }
std::uint64_t BackpressureSubmitter::ring_dropped() const { return staging_.dropped(); }

PlaybackSinkCore::PlaybackSinkCore(
    FrameRing& staging, const std::atomic<std::uint64_t>& playback_generation)
    : staging_(staging), playback_generation_(playback_generation) {
  ledger_.reserve(kPlaybackWaterlineFrames * 2);
}

PlaybackSinkCore::Outcome PlaybackSinkCore::next_output_frame(ConsumedFrame& out) {
  // Fast-drain cutoff: stop taking frames from the staging ring as soon as
  // the trigger is armed. Resident frames are classified by activate_cutoff().
  if (cutoff_requested_.load(std::memory_order_acquire) ||
      cutoff_active_.load(std::memory_order_acquire)) {
    have_popped_pcm_ = false;
    return Outcome::Starved;
  }
  FrameHeader header{};
  std::size_t len = 0;
  const std::uint64_t active = playback_generation_.load(std::memory_order_acquire);
  while (staging_.pop(header, out.bytes.data(), out.bytes.size(), len)) {
    if (header.generation != active) {
      // Stale generation (segment switch / cancellation raced an in-flight
      // frame): drop it here so it never reaches the device or the ledger.
      std::lock_guard<std::mutex> lock(mu_);
      ++discarded_stale_frames_;
      continue;
    }
    if (cutoff_requested_.load(std::memory_order_acquire) ||
        cutoff_active_.load(std::memory_order_acquire)) {
      // Cutoff armed while this frame was being popped: it leaves the ring
      // unwritten, so it joins discarded_unwritten (never the ledger).
      std::lock_guard<std::mutex> lock(mu_);
      ++discarded_unwritten_;
      have_popped_pcm_ = false;
      return Outcome::Starved;
    }
    header.payload_bytes = static_cast<std::uint32_t>(len);
    out.len = len;
    out.header = header;
    if (write_observer_.load(std::memory_order_acquire) != nullptr &&
        len <= popped_pcm_.size()) {
      std::memcpy(popped_pcm_.data(), out.bytes.data(), len);
      have_popped_pcm_ = true;
    } else {
      have_popped_pcm_ = false;
    }
    return Outcome::Emitted;
  }
  have_popped_pcm_ = false;
  return Outcome::Starved;
}

void PlaybackSinkCore::mark_written(const ConsumedFrame& frame,
                                    std::uint64_t written_ns) {
  // The frame may reach the device across several process cycles (a 1920-byte
  // frame is not aligned to the sink quantum); the caller's pending.len
  // shrinks during the split, so the full frame length is taken from the
  // pop-time header stamp.
  const std::size_t len = frame.header.payload_bytes;
  PlaybackLedgerEntry entry;
  {
    std::lock_guard<std::mutex> lock(mu_);
    ++output_frames_;
    const std::uint64_t samples = len / (kChannels * kBytesPerSample);
    output_samples_ += samples;
    if (ledger_.size() >= kPlaybackWaterlineFrames * 2) {
      ledger_.erase(ledger_.begin());
      ++ledger_overflow_;
    }
    entry = PlaybackLedgerEntry{
        .generation = frame.header.generation,
        .sequence = frame.header.sequence,
        .start_sample = written_cursor_samples_,
        .end_sample = written_cursor_samples_ + samples,
        .written_ns = written_ns,
        .timestamp_ns = frame.header.monotonic_timestamp_ns,
        .bytes = len,
    };
    ledger_.push_back(entry);
    written_cursor_samples_ += samples;
  }
  // Outside the lock: the optional tees (AEC reference) copy PCM on their own
  // lock at the write-out instant. Unset observer => no callback, no copy.
  const auto observer = write_observer_.load(std::memory_order_acquire);
  if (observer != nullptr) {
    const std::uint8_t* pcm =
        (have_popped_pcm_ && len <= popped_pcm_.size()) ? popped_pcm_.data()
                                                        : frame.bytes.data();
    observer(write_observer_context_.load(std::memory_order_relaxed),
             frame.header, pcm, len, entry);
  }
  have_popped_pcm_ = false;
}

void PlaybackSinkCore::set_write_observer(void* context, WriteObserver observer) {
  // Context is published before the callback pointer so a concurrent
  // mark_written that observes the pointer also observes the context.
  write_observer_context_.store(context, std::memory_order_relaxed);
  write_observer_.store(observer, std::memory_order_release);
}

void PlaybackSinkCore::clear_write_observer() {
  write_observer_.store(nullptr, std::memory_order_release);
  write_observer_context_.store(nullptr, std::memory_order_relaxed);
}

bool PlaybackSinkCore::has_write_observer() const {
  return write_observer_.load(std::memory_order_acquire) != nullptr;
}

void PlaybackSinkCore::set_end_of_stream() {
  end_of_stream_.store(true, std::memory_order_release);
}

bool PlaybackSinkCore::end_of_stream() const {
  return end_of_stream_.load(std::memory_order_acquire);
}

void PlaybackSinkCore::record_startup_zero(std::size_t zeroed_bytes) {
  if (zeroed_bytes == 0) return;
  const std::size_t frames =
      (zeroed_bytes + kFramePayloadBytes - 1) / kFramePayloadBytes;
  std::lock_guard<std::mutex> lock(mu_);
  startup_zero_frames_ += frames;  // first-cycle queue fill, not a dropout
}

void PlaybackSinkCore::record_underrun(std::size_t zeroed_bytes) {
  if (zeroed_bytes == 0) return;
  const std::size_t frames =
      (zeroed_bytes + kFramePayloadBytes - 1) / kFramePayloadBytes;
  std::lock_guard<std::mutex> lock(mu_);
  if (end_of_stream_.load(std::memory_order_acquire)) {
    tail_zero_frames_ += frames;     // expected stream-end padding
  } else {
    underrun_frames_ += frames;      // supply failed during playback
  }
}

std::uint64_t PlaybackSinkCore::output_frames() const {
  std::lock_guard<std::mutex> lock(mu_);
  return output_frames_;
}
std::uint64_t PlaybackSinkCore::output_samples() const {
  std::lock_guard<std::mutex> lock(mu_);
  return output_samples_;
}
std::uint64_t PlaybackSinkCore::underrun_frames() const {
  std::lock_guard<std::mutex> lock(mu_);
  return underrun_frames_;
}
std::uint64_t PlaybackSinkCore::startup_zero_frames() const {
  std::lock_guard<std::mutex> lock(mu_);
  return startup_zero_frames_;
}
std::uint64_t PlaybackSinkCore::tail_zero_frames() const {
  std::lock_guard<std::mutex> lock(mu_);
  return tail_zero_frames_;
}
std::uint64_t PlaybackSinkCore::discarded_stale_frames() const {
  std::lock_guard<std::mutex> lock(mu_);
  return discarded_stale_frames_;
}
std::uint64_t PlaybackSinkCore::ledger_entries() const {
  std::lock_guard<std::mutex> lock(mu_);
  return ledger_.size();
}
std::uint64_t PlaybackSinkCore::ledger_overflow() const {
  std::lock_guard<std::mutex> lock(mu_);
  return ledger_overflow_;
}

std::vector<PlaybackLedgerEntry> PlaybackSinkCore::drain_ledger() {
  std::lock_guard<std::mutex> lock(mu_);
  std::vector<PlaybackLedgerEntry> out;
  out.swap(ledger_);
  return out;
}

void PlaybackSinkCore::request_cutoff() noexcept {
  cutoff_requested_.store(true, std::memory_order_release);
}

bool PlaybackSinkCore::cutoff_requested() const {
  return cutoff_requested_.load(std::memory_order_acquire);
}

void PlaybackSinkCore::activate_cutoff() {
  std::lock_guard<std::mutex> lock(mu_);
  if (cutoff_active_.load(std::memory_order_acquire)) return;
  cutoff_requested_.store(true, std::memory_order_release);
  const std::uint64_t active = playback_generation_.load(std::memory_order_acquire);
  FrameHeader header{};
  std::array<std::uint8_t, kMaxPayloadBytes> scratch{};
  std::size_t len = 0;
  std::uint64_t stale = 0;
  std::uint64_t unwritten = 0;
  while (staging_.pop(header, scratch.data(), scratch.size(), len)) {
    // Same generation filter as normal output, applied at the cutoff instant:
    // old-generation frames never reach the device and stay counted in the
    // stale bucket; active-generation frames are abandoned unwritten.
    if (header.generation != active) {
      ++stale;
    } else {
      ++unwritten;
    }
  }
  discarded_stale_frames_ += stale;
  discarded_unwritten_ += unwritten;
  cutoff_active_.store(true, std::memory_order_release);
}

bool PlaybackSinkCore::cutoff_active() const {
  return cutoff_active_.load(std::memory_order_acquire);
}

void PlaybackSinkCore::record_drain_zero(std::size_t zeroed_bytes) {
  if (zeroed_bytes == 0) return;
  const std::size_t frames =
      (zeroed_bytes + kFramePayloadBytes - 1) / kFramePayloadBytes;
  std::lock_guard<std::mutex> lock(mu_);
  drain_zero_frames_ += frames;  // cutoff drain silence, own bucket
}

void PlaybackSinkCore::record_discarded_unwritten(std::size_t frames) {
  if (frames == 0) return;
  std::lock_guard<std::mutex> lock(mu_);
  discarded_unwritten_ += frames;
}

void PlaybackSinkCore::mark_drain_complete(std::uint64_t complete_ns) {
  std::lock_guard<std::mutex> lock(mu_);
  if (drain_complete_) return;
  drain_complete_ = true;
  drain_complete_ns_ = complete_ns;
}

std::uint64_t PlaybackSinkCore::discarded_unwritten() const {
  std::lock_guard<std::mutex> lock(mu_);
  return discarded_unwritten_;
}

std::uint64_t PlaybackSinkCore::drain_zero_frames() const {
  std::lock_guard<std::mutex> lock(mu_);
  return drain_zero_frames_;
}

std::uint64_t PlaybackSinkCore::drain_complete_ns() const {
  std::lock_guard<std::mutex> lock(mu_);
  return drain_complete_ns_;
}

bool PlaybackSinkCore::drain_complete() const {
  std::lock_guard<std::mutex> lock(mu_);
  return drain_complete_;
}

void FrontierMonitor::sample(std::uint64_t submitted_samples,
                             std::uint64_t consumed_samples) {
  ++samples_;
  if (consumed_samples > submitted_samples) ++violations_;
  if (have_prev_ &&
      (submitted_samples < prev_submitted_ || consumed_samples < prev_consumed_)) {
    ++violations_;
  }
  prev_submitted_ = submitted_samples;
  prev_consumed_ = consumed_samples;
  have_prev_ = true;
}

}  // namespace diis::audio
