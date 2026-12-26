#pragma once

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

 private:
  TtsEngineConfig config_{};
  EngineStats stats_{};
  std::string last_error_;
};

}  // namespace diis::tts
