#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace diis::tts {

// The engine seam is fixed at the upstream native shape: ch8_say_utf8 emits
// 16 kHz mono s16le, one sink callback per 200 samples (docs/03 §P1 review,
// docs/20 §引擎接缝). Resampling to other formats happens in the session layer.
constexpr int kEngineNativeSampleRate = 16000;
constexpr std::size_t kEngineCallbackSamples = 200;

// The sink returns 0 to keep synthesizing; a non-zero return aborts the call
// and the engine surfaces the upstream -15 (docs/20 §取消与 -15 区分).
using TtsPcmSink = int (*)(void* user, const std::int16_t* pcm, std::size_t samples);

struct TtsEngineConfig {
  // Provider-level style selection (0 bright / 1 natural / 2 clear / 3 joyful).
  int style = 1;
  // ltvox-01/02/03 map to 1/2/3; the fake engine ignores the value.
  int default_voice = 1;
  // LtVoxEngine blob paths (consumed once the real engine lands, P5-V5+).
  std::string model_dir;
  std::string acoustic;
  std::string vocoder;
  std::string lexicon;
  std::string spk_dir;
  std::string spk01;
  std::string spk02;
  std::string spk03;
};

struct TtsSynthStats {
  std::uint64_t samples = 0;
  std::uint64_t sink_calls = 0;
};

struct EngineStats {
  std::uint64_t synths = 0;
  std::uint64_t samples = 0;
};

// Injection seam between the TTS session layer and a concrete synthesiser
// (ADR-020, mirrors IAsrEngine). Engines never know epoch, segment identity or
// chunk_index; the session layer stamps those on the control plane.
class ITtsEngine {
 public:
  virtual ~ITtsEngine() = default;
  // Loads and validates every blob; returns false (refusing startup) on a
  // missing file, wrong magic, /tmp path or bad arena (docs/20 §资源与配置).
  virtual bool init(const TtsEngineConfig& config) = 0;
  // Runs one full text snapshot; calls the sink with 16 kHz mono PCM16 blocks
  // of kEngineCallbackSamples. Returns 0 on success or an upstream negative
  // code (-15 on sink abort, -14 invalid model, -1/-2/-4/-5/-8 text errors).
  virtual int synthesize(const std::string& utf8_text, int style, int default_voice,
                         TtsPcmSink sink, void* user, TtsSynthStats* stats_out) = 0;
  virtual EngineStats stats() const = 0;
  virtual std::string last_error() const { return std::string{}; }
  virtual std::string name() const = 0;  // "fake" | "ltvox"
};

// Maps a ltvox voice id to the upstream ch8_voice_select id (1..3). Unknown
// ids keep the session default so the fake engine never dies on labels.
int voice_number(const std::string& voice_id);

// Real LtVox engine factory (P5-V5). Defined in ltvox_engine.cpp, which is
// compiled into diis_tts_core only when DIIS_BUILD_LTVOX_TTS=ON (the same
// gate that defines DIIS_TTS_HAS_LTVOX); callers guard with that macro.
// init() loads and validates every blob and refuses startup on any failure
// (no default weight paths, no fallback to the fake engine).
std::unique_ptr<ITtsEngine> make_ltvox_engine();

}  // namespace diis::tts
