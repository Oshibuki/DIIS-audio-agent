// LtVoxEngine implementation — see ltvox_engine.h. Upstream symbols come from
// the read-only pinned checkout compiled into diis_ltvox_engine (CMake gate).
#include "ltvox_engine.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "live8.h"
#include "stream8.h"
#include "tri_voice.h"

namespace diis::tts {
namespace {

#ifndef DIIS_LTVOX_UPSTREAM_PIN
#define DIIS_LTVOX_UPSTREAM_PIN "unknown"
#endif

// Bridges the upstream Ch8PcmSink (C linkage, int sample count) to the DIIS
// TtsPcmSink; counts callbacks for TtsSynthStats.
extern "C" int ltvox_sink_thunk(void* user, const std::int16_t* pcm, int samples) {
  auto* ctx = static_cast<LtVoxSinkContext*>(user);
  ctx->sink_calls += 1;
  return ctx->sink(ctx->user, pcm, static_cast<std::size_t>(samples));
}

std::string join(const std::string& dir, const std::string& file) {
  if (dir.empty()) return {};
  if (dir.back() == '/') return dir + file;
  return dir + "/" + file;
}

struct ResolvedPaths {
  std::string acoustic;
  std::string vocoder;
  std::string lexicon;
  std::string spk[3];
};

// No hard-coded weight locations: every path must come from the config
// (model_dir base paths or explicit files), otherwise init refuses (docs/20
// §资源与配置 / issue #60).
bool resolve_paths(const TtsEngineConfig& config, ResolvedPaths& out, std::string& error) {
  const std::string& base = config.model_dir;
  out.acoustic = !config.acoustic.empty() ? config.acoustic : join(base, "u16/acoustic.shared");
  out.vocoder = !config.vocoder.empty() ? config.vocoder : join(base, "u16/vocoder16.bin");
  out.lexicon = !config.lexicon.empty() ? config.lexicon : join(base, "speech16.lex");
  const std::string spk_dir =
      !config.spk_dir.empty() ? config.spk_dir : join(base, "u16");
  const char* names[3] = {"01.spk", "02.spk", "03.spk"};
  const std::string explicit_spk[3] = {config.spk01, config.spk02, config.spk03};
  for (int i = 0; i < 3; ++i) {
    out.spk[i] = !explicit_spk[i].empty() ? explicit_spk[i] : join(spk_dir, names[i]);
  }
  const char* labels[6] = {"--acoustic", "--vocoder", "--lexicon", "--spk-01", "--spk-02",
                           "--spk-03"};
  const std::string* values[6] = {&out.acoustic, &out.vocoder, &out.lexicon, &out.spk[0],
                                  &out.spk[1], &out.spk[2]};
  for (int i = 0; i < 6; ++i) {
    if (values[i]->empty()) {
      error = std::string("no path for ") + labels[i] +
              " and no --model-dir base; refusing to start without explicit weight paths";
      return false;
    }
  }
  return true;
}

}  // namespace

LtVoxEngine::~LtVoxEngine() {
  if (scratch_ != nullptr) std::free(scratch_);
  delete static_cast<Ch8Voice*>(voice_);
}

bool LtVoxEngine::init(const TtsEngineConfig& config) {
  ready_ = false;
  last_error_.clear();
  config_ = config;
  if (config_.style < 0 || config_.style > 3) {
    last_error_ = "style must be 0..3, got " + std::to_string(config_.style);
    return false;
  }
  if (config_.default_voice < 1 || config_.default_voice > 3) {
    last_error_ = "default voice must be 1..3, got " + std::to_string(config_.default_voice);
    return false;
  }
  ResolvedPaths paths;
  if (!resolve_paths(config, paths, last_error_)) return false;

  // ch8_speaker01..03 live in the bridge TU (upstream stream8 binds them).
  if (!ltvox::load_speaker_tables(paths.spk[0], paths.spk[1], paths.spk[2], last_error_)) {
    return false;
  }
  if (!acoustic_.load(paths.acoustic, ltvox::kAcousticMagic, ltvox::kAcousticBytes,
                      last_error_)) {
    return false;
  }
  if (!vocoder_.load(paths.vocoder, ltvox::kVocoderMagic, 0, last_error_)) return false;
  if (!lexicon_.load(paths.lexicon, ltvox::kLexiconMagic, 0, last_error_)) return false;
  if (!ltvox::validate_model_blobs(acoustic_, vocoder_, lexicon_, last_error_)) return false;

  const std::size_t need = ch8_voice_bytes();
  void* raw = nullptr;
  if (::posix_memalign(&raw, 16, (need + 15) & ~std::size_t(15)) != 0 || raw == nullptr) {
    last_error_ = "cannot allocate ch8 workspace of " + std::to_string(need) + " bytes";
    return false;
  }
  std::free(scratch_);
  scratch_ = raw;
  workspace_bytes_ = need;

  auto* voice = new Ch8Voice{};
  voice->acoustic = acoustic_.data();
  voice->acoustic_size = acoustic_.size();
  voice->vocoder = vocoder_.data();
  voice->vocoder_size = vocoder_.size();
  voice->lexicon = lexicon_.data();
  voice->lexicon_size = lexicon_.size();
  delete static_cast<Ch8Voice*>(voice_);
  voice_ = voice;

  std::fprintf(stderr,
               "ltvox: upstream LtVox ESP32-C3 engine Apache-2.0 (lotsbiss and contributors), "
               "pinned commit " DIIS_LTVOX_UPSTREAM_PIN "\n");
  std::fprintf(stderr,
               "ltvox: workspace %zu bytes from ch8_voice_bytes() (16-byte aligned, "
               "single synthesis worker); resident model blobs %zu + %zu + %zu bytes\n",
               workspace_bytes_, acoustic_.size(), vocoder_.size(), lexicon_.size());
  std::fflush(stderr);
  ready_ = true;
  return true;
}

int LtVoxEngine::synthesize(const std::string& utf8_text, int style, int default_voice,
                            TtsPcmSink sink, void* user, TtsSynthStats* stats_out) {
  if (!ready_) {
    last_error_ = "ltvox engine used before a successful init (refusing to degrade)";
    return -14;
  }
  const int voice = default_voice >= 1 && default_voice <= 3 ? default_voice
                                                             : config_.default_voice;
  if (ch8_voice_select(static_cast<unsigned>(voice)) != 0) {
    last_error_ = "ch8_voice_select(" + std::to_string(voice) + ") rejected the voice id";
    return -14;
  }
  LtVoxSinkContext ctx{sink, user, 0};
  Ch8Utterance utterance{};
  // Upstream emits exactly 200 samples per callback at 16 kHz mono s16le and
  // maps internal plan/stream failures to -11..-15 (live8.cpp); pass through.
  const int rc = ch8_say_utf8(static_cast<const Ch8Voice*>(voice_), utf8_text.data(),
                              utf8_text.size(), style, scratch_, workspace_bytes_,
                              &ltvox_sink_thunk, &ctx, &utterance);
  stats_.synths += 1;
  stats_.samples += utterance.samples;
  if (stats_out != nullptr) {
    stats_out->samples = utterance.samples;
    stats_out->sink_calls = ctx.sink_calls;
  }
  if (rc != 0) {
    last_error_ = "ch8_say_utf8 returned " + std::to_string(rc) + " (voice " +
                  std::to_string(voice) + ", style " + std::to_string(style) + ", " +
                  std::to_string(utterance.consumed) + " bytes consumed)";
  }
  return rc;
}

std::unique_ptr<ITtsEngine> make_ltvox_engine() { return std::make_unique<LtVoxEngine>(); }

}  // namespace diis::tts
