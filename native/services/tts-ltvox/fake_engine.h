#pragma once

#include <condition_variable>
#include <mutex>
#include <string>

#include "engine.h"

namespace diis::tts {

// Deterministic CI engine (docs/20 §FakeTtsEngine): every input byte maps to
// 10 ms of 16 kHz mono PCM16, emitted through 200-sample sink callbacks with a
// repeating ramp pattern. Never used for audio-quality or latency (E4) claims.
class FakeTtsEngine final : public ITtsEngine {
 public:
  bool init(const TtsEngineConfig& config) override;
  int synthesize(const std::string& utf8_text, int style, int default_voice, TtsPcmSink sink,
                 void* user, TtsSynthStats* stats_out) override;
  EngineStats stats() const override { return stats_; }
  std::string last_error() const override { return last_error_; }
  std::string name() const override { return "fake"; }
  // A close()/destructor must never hang on an unreleased park: tear-down releases
  // the fault hold so the session can join the worker (CODING_STANDARDS §4).
  void on_session_terminating() noexcept override;

  // Fixed per-byte output budget: 10 ms @16 kHz = 160 samples.
  static constexpr std::size_t kSamplesPerByte = 160;
  // `--fault-sink-error-after-chunks 0` (the flag's default spelling) means "right
  // after the first published chunk": 960 output samples need 5 x 200-sample Sink
  // callbacks. Anything > 0 is an exact callback count.
  static constexpr int kFirstChunkFaultCallbacks = 5;

  // ---- fault injection (docs/20 §FakeTtsEngine 故障注入参数, issue #58) --------
  // Non-cancel `-15`: after that many Sink callbacks of the current `synthesize` call
  // the engine surfaces upstream `-15` even though the session cancel flag was never
  // set and the attempt fence is still live (`--fault-sink-error-after-chunks N`;
  // 0 = right after the first published chunk). `-1` disables.
  void armSinkErrorAfterChunks(int chunks) { sink_error_after_chunks_ = chunks; }
  // Park at Sink callback n for `armSinkFaultHold` ms (`--fault-sink-hold-at-callback N`):
  // with no error armed this is a pure race window (the attempt is provably inside
  // `synthesize`, and at callback 0 it has committed nothing), with one armed at the
  // same index it decides which side of the `-15` a `cancel()` lands on.
  void armSinkHoldAtCallback(int callback) { sink_hold_at_callback_ = callback; }
  // 0 = no park; <0 = park until `releaseSinkFault()` (in-process tests only).
  // The release latch is sticky, so a release/teardown landing before the worker
  // reaches the park point still lets it pass (DEC-P6-001).
  void armSinkFaultHold(int hold_ms) { sink_fault_hold_ms_ = hold_ms; }

  // Timeout/crash injection (issue #59): armed from `TtsEngineConfig` in `init()`.
  // `--fault-first-chunk-delay-ms N` sleeps N ms before the first Sink callback;
  // `--fault-inter-chunk-delay-ms N` sleeps N ms after every Sink callback return
  // (including after the last one, which is how the tail wait stays covered by the
  // same inter-chunk watchdog window); `--crash-after-chunks N` aborts the process
  // right after N successful callbacks (0 = right after the first published chunk);
  // `--fault-model-invalid` surfaces the runtime `-14` without emitting PCM.
  void armFirstChunkDelay(int ms) { first_chunk_delay_ms_ = ms; }
  void armInterChunkDelay(int ms) { inter_chunk_delay_ms_ = ms; }
  void armCrashAfterChunks(int chunks) { crash_after_chunks_ = chunks; }
  void armModelInvalid(bool on = true) { model_invalid_ = on; }

  // True once the engine is parked at the armed fault point.
  bool waitSinkFaultParked(int timeout_ms);
  void releaseSinkFault();
  // How many times the injected non-cancel `-15` was surfaced (cross-check for
  // `tts.stats.sink_fault_count`).
  int sinkFaultCount() const;

 private:
  // Holds the worker at the fault point; returns once released or the timeout ends.
  void parkAtSinkFault();

  TtsEngineConfig config_{};
  EngineStats stats_{};
  std::string last_error_;
  int sink_error_after_chunks_ = -1;
  int sink_hold_at_callback_ = -1;
  int sink_fault_hold_ms_ = 0;
  int first_chunk_delay_ms_ = 0;
  int inter_chunk_delay_ms_ = 0;
  int crash_after_chunks_ = -1;
  bool model_invalid_ = false;
  mutable std::mutex fault_mutex_;
  std::condition_variable fault_cv_;
  bool fault_parked_ = false;
  bool fault_released_ = false;
  int sink_fault_count_ = 0;
};

}  // namespace diis::tts
