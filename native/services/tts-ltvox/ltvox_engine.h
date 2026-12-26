#pragma once

// LtVoxEngine: real ITtsEngine backend over the pinned upstream
// (ltvox-esp32c3 Apache-2.0 @ 811d669b07eebcf96c9ad2b72fa022823eeef1c5).
// Built only under DIIS_BUILD_LTVOX_TTS=ON; docs/20 §引擎接缝, issue #60.

#include <cstdint>
#include <memory>
#include <string>

#include "engine.h"
#include "ltvox_bridge.h"

namespace diis::tts {

// Sink context handed to the upstream ch8_say_utf8 callback (the engine never
// knows epoch/segment identity; the session layer owns those).
struct LtVoxSinkContext {
  TtsPcmSink sink = nullptr;
  void* user = nullptr;
  std::uint64_t sink_calls = 0;
};

class LtVoxEngine final : public ITtsEngine {
 public:
  LtVoxEngine() = default;
  ~LtVoxEngine() override;
  LtVoxEngine(const LtVoxEngine&) = delete;
  LtVoxEngine& operator=(const LtVoxEngine&) = delete;

  // Loads and validates every blob (acoustic/vocoder/lexicon magics, three
  // .spk tables, engine loader pass), allocates the 16-byte-aligned
  // ch8_voice_bytes() workspace once and prints its size. Any failure leaves
  // the engine unusable and returns false — the service must refuse to start.
  bool init(const TtsEngineConfig& config) override;

  // Selects the voice (ch8_voice_select, ltvox-01/02/03 -> 1/2/3) before every
  // synthesis, then runs one full UTF-8 text snapshot through
  // ch8_say_utf8; each upstream callback delivers exactly
  // kEngineCallbackSamples 16 kHz mono s16le samples to the sink. Returns 0
  // or the upstream negative code.
  int synthesize(const std::string& utf8_text, int style, int default_voice,
                 TtsPcmSink sink, void* user, TtsSynthStats* stats_out) override;

  EngineStats stats() const override { return stats_; }
  std::string last_error() const override { return last_error_; }
  std::string name() const override { return "ltvox"; }

  // Bytes of workspace upstream ch8_voice_bytes() demanded (for evidence).
  std::size_t workspace_bytes() const { return workspace_bytes_; }

 private:
  bool ready_ = false;
  TtsEngineConfig config_;
  ltvox::AlignedBlob acoustic_;
  ltvox::AlignedBlob vocoder_;
  ltvox::AlignedBlob lexicon_;
  void* scratch_ = nullptr;
  std::size_t workspace_bytes_ = 0;
  void* voice_ = nullptr;  // ch8::Ch8Voice storage (opaque here)
  EngineStats stats_;
  std::string last_error_;
};

}  // namespace diis::tts
