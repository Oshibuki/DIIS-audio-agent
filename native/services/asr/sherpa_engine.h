#pragma once

#include <sherpa-onnx/c-api/c-api.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "engine.h"

namespace diis::asr {

// Streaming Zipformer engine backed by sherpa-onnx 1.13.8 C API (target device
// only, DIIS_BUILD_SHERPA_ASR=ON). Emits Final on sherpa endpoint detection (and
// resets its internal stream segment) and on explicit endpoint_hint (finalize),
// at most one Final per segment. Does not know epoch or utterance_id (ADR-019).
class SherpaOnlineEngine final : public IAsrEngine {
 public:
  SherpaOnlineEngine() = default;
  ~SherpaOnlineEngine() override;
  SherpaOnlineEngine(const SherpaOnlineEngine&) = delete;
  SherpaOnlineEngine& operator=(const SherpaOnlineEngine&) = delete;

  bool init(const EngineConfig& config) override;
  void accept(const std::int16_t* pcm, std::size_t samples, bool endpoint_hint) override;
  std::vector<Hypothesis> take() override;
  void reset() override;
  EngineStats stats() const override { return stats_; }
  std::string last_error() const override { return error_; }

 private:
  bool recreate_stream();
  void decode_ready(bool emit_partials);
  std::string result_text() const;

  EngineConfig config_{};
  EngineStats stats_{};
  std::string error_;
  std::string encoder_path_;
  std::string decoder_path_;
  std::string joiner_path_;
  std::string tokens_path_;
  std::vector<Hypothesis> pending_;

  const SherpaOnnxOnlineRecognizer* recognizer_ = nullptr;
  const SherpaOnnxOnlineStream* stream_ = nullptr;
  std::string last_text_;
  bool input_finished_ = false;
  bool segment_final_emitted_ = false;
};

}  // namespace diis::asr
