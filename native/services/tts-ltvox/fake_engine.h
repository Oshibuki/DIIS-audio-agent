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
  void armSinkFaultHold(int hold_ms) { sink_fault_hold_ms_ = hold_ms; }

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
  std::mutex fault_mutex_;
  std::condition_variable fault_cv_;
  bool fault_parked_ = false;
  bool fault_released_ = false;
  int sink_fault_count_ = 0;
};

}  // namespace diis::tts
