// Real PipeWire playback sink (issue #62). Mirrors the P3
// PipeWireDeviceBackend loop/context/stream lifecycle, but the stream is
// PW_DIRECTION_OUTPUT with media.category=Playback: on_process drains the
// staging ring through PlaybackSinkCore (generation filter + underrun
// zero-fill) and writes 10 ms S16LE/2ch/48k frames into the PipeWire buffer.
#include "pipewire_playback_sink.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/raw.h>
#include <spa/param/audio/raw-utils.h>
#include <spa/param/format-utils.h>
#include <spa/utils/dict.h>
#include <spa/utils/string.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#include "constants.h"

namespace diis::audio {
namespace {

void init_pipewire_once() {
  static std::once_flag flag;
  std::call_once(flag, [] { pw_init(nullptr, nullptr); });
}

}  // namespace

struct PipeWirePlaybackSink::Impl {
  explicit Impl(PipeWirePlaybackSinkConfig cfg, PlaybackSinkCore& core)
      : config(std::move(cfg)), core(core) {}

  // --- PipeWire objects (owned, loop thread) ---
  pw_thread_loop* loop = nullptr;
  pw_context* context = nullptr;
  pw_core* core_proxy = nullptr;
  pw_registry* registry = nullptr;
  pw_stream* stream = nullptr;
  spa_hook registry_listener{};
  spa_hook stream_listener{};

  // --- Shared state ---
  PipeWirePlaybackSinkConfig config;
  PlaybackSinkCore& core;
  std::mutex mu;
  bool streaming = false;
  bool activate_requested = false;
  bool target_present = false;
  // Global id of the target Sink node, resolved from the registry by
  // node.name and passed to pw_stream_connect as remote_node. Target-machine
  // fact (PipeWire 1.6.4 + WirePlumber 0.5.14): the default policy re-routes
  // every Playback stream to the default Sink and ignores all three standard
  // explicit-target mechanisms (target.object property, node.target legacy
  // property, connect remote_node) — reproducible with `pw-play --target`.
  // These are still set here because they are the documented contract and
  // honored by policy-complete graphs; where the policy overrides them (as
  // here) an acceptance script may relink the *own* stream ports afterwards
  // (see scripts/acceptance/tts-playback-selftest.sh).
  std::atomic<std::uint32_t> target_node_id{0};
  std::uint64_t process_cycles = 0;

  // --- Loop-thread-only state ---
  std::uint64_t loop_cycles = 0;  // process() invocations since activation
  PlaybackSinkCore::ConsumedFrame pending;
  bool pending_valid = false;
};

namespace {

void on_registry_global(void* data, std::uint32_t id, std::uint32_t /*permissions*/,
                        const char* type, std::uint32_t /*version*/,
                        const struct spa_dict* props) {
  auto* impl = static_cast<PipeWirePlaybackSink::Impl*>(data);
  if (!spa_streq(type, PW_TYPE_INTERFACE_Node)) return;
  const char* name = props ? spa_dict_lookup(props, PW_KEY_NODE_NAME) : nullptr;
  if (name && impl->config.target_node_name == name) {
    impl->target_node_id.store(id, std::memory_order_release);
    std::lock_guard<std::mutex> guard(impl->mu);
    impl->target_present = true;
  }
}

void on_registry_global_remove(void* data, std::uint32_t id) {
  auto* impl = static_cast<PipeWirePlaybackSink::Impl*>(data);
  std::uint32_t cur = impl->target_node_id.load(std::memory_order_acquire);
  if (cur == id) impl->target_node_id.store(0, std::memory_order_release);
  std::lock_guard<std::mutex> guard(impl->mu);
  if (cur == id) impl->target_present = false;
}

const pw_registry_events kRegistryEvents = {
    .version = PW_VERSION_REGISTRY_EVENTS,
    .global = on_registry_global,
    .global_remove = on_registry_global_remove,
};

void on_stream_state_changed(void* data, pw_stream_state /*old*/, pw_stream_state state,
                             const char* /*error*/) {
  auto* impl = static_cast<PipeWirePlaybackSink::Impl*>(data);
  if (state == PW_STREAM_STATE_STREAMING) {
    std::lock_guard<std::mutex> guard(impl->mu);
    impl->streaming = true;
  } else if (state == PW_STREAM_STATE_PAUSED) {
    // First pause after negotiation: bring the stream live if the producer
    // asked for it (PW_DIRECTION_OUTPUT streams are not driven by the graph
    // until activated; missing this leaves on_process silent = no sound).
    std::lock_guard<std::mutex> guard(impl->mu);
    impl->streaming = false;
    if (impl->activate_requested) pw_stream_set_active(impl->stream, true);
  } else if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) {
    std::lock_guard<std::mutex> guard(impl->mu);
    impl->streaming = false;
  }
}

// Steady-clock stamp for one write-out (issue #65 P0-1: the ledger records
// when bytes actually entered the pw_stream buffer, same clock domain as the
// submitter-side header timestamps and the harness process's own sampling).
inline std::uint64_t steady_now_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

// Pull exactly one pop outcome worth of bytes, applying the generation filter
// through PlaybackSinkCore. Returns false when the ring is empty (caller
// zero-fills and books the underrun).
bool fill_from_core(PipeWirePlaybackSink::Impl* impl, std::uint8_t* dst,
                    std::size_t target, std::size_t& filled) {
  while (filled < target) {
    if (!impl->pending_valid) {
      const auto outcome = impl->core.next_output_frame(impl->pending);
      if (outcome == PlaybackSinkCore::Outcome::Starved) return false;
      impl->pending_valid = true;
    }
    const std::size_t avail = impl->pending.len;
    const std::size_t take = avail < (target - filled) ? avail : (target - filled);
    std::memcpy(dst + filled, impl->pending.bytes.data(), take);
    filled += take;
    if (take == avail) {
      // The frame's last byte is now in the device buffer: book the output
      // ledger row at the write instant (docs/20 §007 重叠样本度量).
      impl->core.mark_written(impl->pending, steady_now_ns());
      impl->pending_valid = false;
    } else {
      // Sub-frame tail: shift the remainder so the next buffer continues the
      // sample stream seamlessly (quantum 1024 is not a multiple of 480).
      std::memmove(impl->pending.bytes.data(),
                   impl->pending.bytes.data() + take, avail - take);
      impl->pending.len = avail - take;
    }
  }
  return true;
}

void on_stream_process(void* data) {
  auto* impl = static_cast<PipeWirePlaybackSink::Impl*>(data);
  pw_stream* stream = impl->stream;
  const bool first_cycle = impl->loop_cycles == 0;
  const bool cutoff = impl->core.cutoff_requested() || impl->core.cutoff_active();
  if (cutoff) {
    // Consumer-thread activation (single ring consumer): stops ring
    // consumption and discards resident frames once. A popped-but-unwritten
    // partial frame is abandoned as discarded_unwritten so no ledger row is
    // created after stop and the identity stays exact.
    impl->core.activate_cutoff();
    if (impl->pending_valid) {
      impl->pending_valid = false;
      impl->core.record_discarded_unwritten(1);
    }
  }
  bool any_zeroed = false;

  pw_buffer* buf = nullptr;
  while ((buf = pw_stream_dequeue_buffer(stream)) != nullptr) {
    spa_buffer* spa = buf->buffer;
    if (!spa || spa->n_datas == 0 || !spa->datas[0].data || !spa->datas[0].chunk) {
      pw_stream_queue_buffer(stream, buf);
      continue;
    }
    spa_chunk* chunk = spa->datas[0].chunk;
    const std::size_t max_bytes = spa->datas[0].maxsize;
    std::size_t target = buf->requested > 0 ? buf->requested : max_bytes;
    if (target > max_bytes) target = max_bytes;
    if (impl->config.max_buffer_bytes > 0) {
      // Bounded fast-drain fill: every queued buffer carries a full bounded
      // quantum (ignoring the small resampler hint) so playback stays
      // gap-free while the pre-queue stays <= one bounded buffer per queue.
      target = std::min<std::size_t>(max_bytes, impl->config.max_buffer_bytes);
    }
    auto* dst = static_cast<std::uint8_t*>(spa->datas[0].data);

    std::size_t filled = 0;
    if (target > 0) {
      if (cutoff) {
        // Fast-drain: stop pulling frames and supply silence until the device
        // buffer is drained. Booked in the separate drain_zero bucket, never
        // as startup_zero/underrun/tail_zero.
        std::memset(dst, 0, target);
        impl->core.record_drain_zero(target);
        filled = target;
        any_zeroed = true;
      } else {
        const bool ok = fill_from_core(impl, dst, target, filled);
        if (!ok) {
          // Ring empty mid-buffer: honest zero-fill for the remainder (no
          // drop-oldest anywhere on the playback path). The first active cycle
          // asks for the stream's whole buffer queue — far more than the prime
          // — so its padding is stream-start fill, not a playback dropout.
          std::memset(dst + filled, 0, target - filled);
          if (first_cycle)
            impl->core.record_startup_zero(target - filled);
          else
            impl->core.record_underrun(target - filled);
          filled = target;
        }
      }
    }
    chunk->offset = 0;
    chunk->size = filled;
    chunk->stride = static_cast<std::uint32_t>(kChannels * kBytesPerSample);
    pw_stream_queue_buffer(stream, buf);
  }

  if (cutoff && any_zeroed && !impl->core.drain_complete()) {
    // Device buffers now hold only silence: stamp the drain instant and
    // deactivate the stream (same effect as stop(), without re-locking the
    // loop from inside its own process callback).
    impl->core.mark_drain_complete(steady_now_ns());
    {
      std::lock_guard<std::mutex> guard(impl->mu);
      impl->activate_requested = false;
    }
    if (stream) pw_stream_set_active(stream, false);
  }

  ++impl->loop_cycles;
  std::lock_guard<std::mutex> guard(impl->mu);
  ++impl->process_cycles;
}

const pw_stream_events kStreamEvents = {
    .version = PW_VERSION_STREAM_EVENTS,
    .destroy = nullptr,
    .state_changed = on_stream_state_changed,
    .control_info = nullptr,
    .io_changed = nullptr,
    .param_changed = nullptr,
    .add_buffer = nullptr,
    .remove_buffer = nullptr,
    .process = on_stream_process,
    .drained = nullptr,
    .command = nullptr,
    .trigger_done = nullptr,
};

}  // namespace

PipeWirePlaybackSink::PipeWirePlaybackSink(PipeWirePlaybackSinkConfig config,
                                           PlaybackSinkCore& core)
    : impl_(std::make_unique<Impl>(std::move(config), core)) {}

PipeWirePlaybackSink::~PipeWirePlaybackSink() { close(); }

bool PipeWirePlaybackSink::open() {
  if (impl_->loop) return false;
  init_pipewire_once();

  impl_->loop = pw_thread_loop_new("diis-tts-playback", nullptr);
  if (!impl_->loop) return false;
  if (pw_thread_loop_start(impl_->loop) < 0) return false;

  pw_thread_loop_lock(impl_->loop);
  impl_->context = pw_context_new(pw_thread_loop_get_loop(impl_->loop), nullptr, 0);
  if (impl_->context) {
    impl_->core_proxy = pw_context_connect(impl_->context, nullptr, 0);
  }
  if (impl_->core_proxy) {
    impl_->registry = pw_core_get_registry(impl_->core_proxy, PW_VERSION_REGISTRY, 0);
    if (impl_->registry) {
      pw_registry_add_listener(impl_->registry, &impl_->registry_listener,
                               &kRegistryEvents, impl_.get());
    }
  }
  pw_thread_loop_unlock(impl_->loop);

  // Let the registry enumerate the graph, then bind to the target node id
  // (bounded wait; the harness resolved node.name at runtime from wpctl/pactl).
  const auto id_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (impl_->target_node_id.load(std::memory_order_acquire) == 0 &&
         std::chrono::steady_clock::now() < id_deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }

  pw_thread_loop_lock(impl_->loop);
  if (impl_->core_proxy) {
    // Playback direction + Playback category so WirePlumber lands the stream
    // on the target Sink (capture used "Capture"/PW_DIRECTION_INPUT).
    pw_properties* props = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
        PW_KEY_MEDIA_ROLE, "Communication", PW_KEY_TARGET_OBJECT,
        impl_->config.target_node_name.c_str(), nullptr);
    impl_->stream = pw_stream_new(impl_->core_proxy, "diis-tts-playback-harness", props);
    if (impl_->stream) {
      pw_stream_add_listener(impl_->stream, &impl_->stream_listener, &kStreamEvents,
                             impl_.get());
      std::uint8_t buffer[512];
      spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
      struct spa_audio_info_raw info = SPA_AUDIO_INFO_RAW_INIT(
          .format = SPA_AUDIO_FORMAT_S16_LE,
          .flags = SPA_AUDIO_FLAG_NONE,
          .rate = impl_->config.sample_rate,
          .channels = impl_->config.channels);
      const spa_pod* params[1] = {
          spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
      const std::uint32_t remote = impl_->target_node_id.load(std::memory_order_acquire);
      // Start inactive: without PW_STREAM_FLAG_INACTIVE the Audio/Sink output
      // stream processes immediately after connect and writes the primed
      // frames before start(), contaminating the pre-playback RMS baseline
      // and leaking ~120 ms of audio ahead of playback_started_ns. start()
      // explicitly activates the stream.
      pw_stream_connect(impl_->stream, PW_DIRECTION_OUTPUT,
                        remote != 0 ? remote : PW_ID_ANY,
                        static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT |
                                                     PW_STREAM_FLAG_MAP_BUFFERS |
                                                     PW_STREAM_FLAG_INACTIVE),
                        params, 1);
    }
  }
  pw_thread_loop_unlock(impl_->loop);

  bool ok = impl_->stream != nullptr;
  if (!ok) close();
  return ok;
}

void PipeWirePlaybackSink::start() {
  if (!impl_->loop) return;
  pw_thread_loop_lock(impl_->loop);
  {
    std::lock_guard<std::mutex> guard(impl_->mu);
    impl_->activate_requested = true;
  }
  if (pw_stream_get_state(impl_->stream, nullptr) == PW_STREAM_STATE_PAUSED) {
    pw_stream_set_active(impl_->stream, true);
  }
  pw_thread_loop_unlock(impl_->loop);
}

void PipeWirePlaybackSink::stop() {
  if (!impl_->loop) return;
  pw_thread_loop_lock(impl_->loop);
  {
    std::lock_guard<std::mutex> guard(impl_->mu);
    impl_->activate_requested = false;
  }
  if (impl_->stream) pw_stream_set_active(impl_->stream, false);
  pw_thread_loop_unlock(impl_->loop);
}

void PipeWirePlaybackSink::close() {
  if (impl_->loop) {
    pw_thread_loop_lock(impl_->loop);
    if (impl_->stream) {
      spa_hook_remove(&impl_->stream_listener);
      pw_stream_disconnect(impl_->stream);
      pw_stream_destroy(impl_->stream);
      impl_->stream = nullptr;
    }
    if (impl_->registry) {
      spa_hook_remove(&impl_->registry_listener);
      pw_proxy_destroy(reinterpret_cast<pw_proxy*>(impl_->registry));
      impl_->registry = nullptr;
    }
    if (impl_->core_proxy) {
      pw_core_disconnect(impl_->core_proxy);
      impl_->core_proxy = nullptr;
    }
    if (impl_->context) {
      pw_context_destroy(impl_->context);
      impl_->context = nullptr;
    }
    pw_thread_loop_unlock(impl_->loop);
    pw_thread_loop_stop(impl_->loop);
    pw_thread_loop_destroy(impl_->loop);
    impl_->loop = nullptr;
  }
  std::lock_guard<std::mutex> guard(impl_->mu);
  impl_->streaming = false;
  impl_->activate_requested = false;
}

bool PipeWirePlaybackSink::is_streaming() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->streaming;
}

bool PipeWirePlaybackSink::target_present() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->target_present;
}

std::uint64_t PipeWirePlaybackSink::process_cycles() const {
  std::lock_guard<std::mutex> guard(impl_->mu);
  return impl_->process_cycles;
}

void PipeWirePlaybackSink::trigger_cutoff() { impl_->core.request_cutoff(); }

bool PipeWirePlaybackSink::cutoff_active() const {
  return impl_->core.cutoff_active();
}

}  // namespace diis::audio
