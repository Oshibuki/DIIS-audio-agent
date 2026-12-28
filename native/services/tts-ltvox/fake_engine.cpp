#include "fake_engine.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <thread>

namespace diis::tts {

bool FakeTtsEngine::init(const TtsEngineConfig& config) {
  if (config.style < 0 || config.style > 3) {
    last_error_ = "style must be 0..3";
    return false;
  }
  config_ = config;
  // The CLI `--fault-*` flags arrive through the engine config; a test may still
  // re-arm them afterwards through the setters.
  sink_error_after_chunks_ = config.fault_sink_error_after_chunks;
  sink_hold_at_callback_ = config.fault_sink_hold_at_callback;
  sink_fault_hold_ms_ = config.fault_sink_hold_ms;
  first_chunk_delay_ms_ = config.fault_first_chunk_delay_ms;
  inter_chunk_delay_ms_ = config.fault_inter_chunk_delay_ms;
  crash_after_chunks_ = config.crash_after_chunks;
  model_invalid_ = config.fault_model_invalid;
  return true;
}

void FakeTtsEngine::parkAtSinkFault() {
  if (sink_fault_hold_ms_ == 0) return;
  std::unique_lock<std::mutex> lock(fault_mutex_);
  // `fault_released_` is a sticky latch: a release/teardown signal that arrives
  // before the worker reaches this point must not be reset here (DEC-P6-001).
  fault_parked_ = true;
  fault_cv_.notify_all();
  if (sink_fault_hold_ms_ < 0) {
    fault_cv_.wait(lock, [this] { return fault_released_; });
  } else {
    fault_cv_.wait_for(lock, std::chrono::milliseconds(sink_fault_hold_ms_),
                       [this] { return fault_released_; });
  }
  fault_parked_ = false;
  fault_cv_.notify_all();
}

bool FakeTtsEngine::waitSinkFaultParked(int timeout_ms) {
  std::unique_lock<std::mutex> lock(fault_mutex_);
  return fault_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                            [this] { return fault_parked_ || sink_fault_count_ > 0; });
}

void FakeTtsEngine::releaseSinkFault() {
  {
    std::lock_guard<std::mutex> lock(fault_mutex_);
    fault_released_ = true;
  }
  fault_cv_.notify_all();
}

void FakeTtsEngine::on_session_terminating() noexcept {
  // Identical to releaseSinkFault(): a parked worker must not wedge the session
  // join during teardown (CODING_STANDARDS §4 — an assertion failure before the
  // test's own releaseSinkFault() used to hang ~TtsSession). The latch is
  // sticky across park points (DEC-P6-001), so an early teardown signal is not
  // lost when the worker reaches the park afterwards.
  releaseSinkFault();
}

int FakeTtsEngine::sinkFaultCount() const {
  std::lock_guard<std::mutex> lock(fault_mutex_);
  return sink_fault_count_;
}

int FakeTtsEngine::synthesize(const std::string& utf8_text, int style, int default_voice,
                              TtsPcmSink sink, void* user, TtsSynthStats* stats_out) {
  (void)style;
  (void)default_voice;
  if (utf8_text.empty()) {
    last_error_ = "empty text";
    return -5;  // upstream: unsupported or empty text
  }
  // Runtime `-14` (`--fault-model-invalid`): the upstream invalid-model code
  // surfaced mid-session, distinct from the startup refusal path (issue #59).
  if (model_invalid_) {
    last_error_ = "model blob rejected at runtime (injected -14)";
    return -14;
  }
  const std::size_t total = utf8_text.size() * kSamplesPerByte;
  TtsSynthStats local;
  std::int16_t block[kEngineCallbackSamples];
  // `--fault-first-chunk-delay-ms N`: stall before the first callback so the
  // 3 s first-chunk watchdog window is what decides (issue #59).
  if (first_chunk_delay_ms_ > 0) {
    std::this_thread::sleep_for(std::chrono::milliseconds(first_chunk_delay_ms_));
    first_chunk_delay_ms_ = 0;  // one-shot: only the first synthesize call of this process stalls
  }
  for (std::size_t done = 0; done < total;) {
    // Injected non-cancel Sink fault (docs/20 §FakeTtsEngine 故障注入参数): the
    // session's own gate is never consulted, so the resulting `-15` can only be a
    // real Sink/engine failure. One-shot: the queue must keep running afterwards.
    // 5 x 200 = 1000 samples == the first committed 960-sample chunk, so the CLI
    // default lands the fault right after one delivered block.
    const int fault_at = sink_error_after_chunks_ == 0
        ? kFirstChunkFaultCallbacks  // 5 x 200 = 1000 samples => the first 960-sample chunk
        : sink_error_after_chunks_;
    // Park first: at an explicit `--fault-sink-hold-at-callback` index (a pure race
    // window — the engine keeps synthesizing afterwards) or at the fault point, which
    // is what pins a `cancel()` strictly before or strictly after the `-15`.
    bool parked_here = false;
    if (sink_hold_at_callback_ >= 0 &&
        local.sink_calls == static_cast<std::size_t>(sink_hold_at_callback_)) {
      const int parked_at = sink_hold_at_callback_;
      sink_hold_at_callback_ = -1;
      parkAtSinkFault();
      parked_here = true;
      if (fault_at < 0 || parked_at != fault_at) continue;  // window only, no fault here
    }
    if (fault_at >= 0 && local.sink_calls >= static_cast<std::size_t>(fault_at)) {
      if (!parked_here) parkAtSinkFault();  // park exactly once at the fault point
      sink_error_after_chunks_ = -1;
      {
        std::lock_guard<std::mutex> lock(fault_mutex_);
        sink_fault_count_ += 1;
      }
      last_error_ = "injected sink failure after " + std::to_string(local.sink_calls) +
                    " callbacks (session not cancelled)";
      return -15;
    }
    const std::size_t n = std::min<std::size_t>(kEngineCallbackSamples, total - done);
    for (std::size_t i = 0; i < n; ++i) {
      const std::size_t s = done + i;
      block[i] = static_cast<std::int16_t>((s % 4000) - 2000);
    }
    local.sink_calls += 1;
    local.samples += n;
    if (sink(user, block, n) != 0) return -15;  // upstream sink-abort code
    done += n;
    // `--crash-after-chunks N`: die right after delivering that many blocks. Like
    // the sink-error convention, 0 means "after the first published chunk".
    const int crash_at = crash_after_chunks_ == 0
        ? kFirstChunkFaultCallbacks
        : crash_after_chunks_;
    if (crash_at >= 0 && local.sink_calls >= static_cast<std::size_t>(crash_at)) {
      std::fflush(nullptr);
      std::abort();  // abnormal process exit: the client crash path (issue #59)
    }
    // `--fault-inter-chunk-delay-ms N`: the gap the 2 s inter-chunk watchdog
    // measures; applied after every callback, so the wait between the last
    // block and the call returning stays inside the same window (no second branch).
    if (inter_chunk_delay_ms_ > 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(inter_chunk_delay_ms_));
    }
  }
  if (stats_out != nullptr) *stats_out = local;
  stats_.synths += 1;
  stats_.samples += local.samples;
  return 0;
}

int voice_number(const std::string& voice_id) {
  if (voice_id == "ltvox-02") return 2;
  if (voice_id == "ltvox-03") return 3;
  return 1;  // ltvox-01 default; unknown ids keep the session default (fake)
}

}  // namespace diis::tts
