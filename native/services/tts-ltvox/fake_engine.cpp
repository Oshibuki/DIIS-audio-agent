#include "fake_engine.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace diis::tts {

bool FakeTtsEngine::init(const TtsEngineConfig& config) {
  if (config.style < 0 || config.style > 3) {
    last_error_ = "style must be 0..3";
    return false;
  }
  config_ = config;
  return true;
}

int FakeTtsEngine::synthesize(const std::string& utf8_text, int style, int default_voice,
                              TtsPcmSink sink, void* user, TtsSynthStats* stats_out) {
  (void)style;
  (void)default_voice;
  if (utf8_text.empty()) {
    last_error_ = "empty text";
    return -5;  // upstream: unsupported or empty text
  }
  const std::size_t total = utf8_text.size() * kSamplesPerByte;
  TtsSynthStats local;
  std::int16_t block[kEngineCallbackSamples];
  for (std::size_t done = 0; done < total;) {
    const std::size_t n = std::min<std::size_t>(kEngineCallbackSamples, total - done);
    for (std::size_t i = 0; i < n; ++i) {
      const std::size_t s = done + i;
      block[i] = static_cast<std::int16_t>((s % 4000) - 2000);
    }
    local.sink_calls += 1;
    local.samples += n;
    if (sink(user, block, n) != 0) return -15;  // upstream sink-abort code
    done += n;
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
