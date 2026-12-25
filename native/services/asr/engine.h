#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diis::asr {

struct EngineConfig {
  // FakeAsrEngine: output-rate samples between partial hypotheses.
  int partial_interval_samples = 160;
  bool produce_final = true;
  // CI fault injection: abort the service process after this many audio
  // accepts; -1 disables it. 0 crashes on the first accept. FakeAsrEngine only.
  int crash_after_accepts = -1;
  // CI fault injection: abort when the session asks the engine for a final.
  bool crash_on_finalize = false;

  // SherpaOnlineEngine (compiled only with DIIS_BUILD_SHERPA_ASR=ON).
  // Model files default to <model_dir>/<file> when explicit overrides are empty.
  std::string model_dir;
  std::string encoder;
  std::string decoder;
  std::string joiner;
  std::string tokens;
  // Conservative ORT CPU thread count (docs/18, RK-12); configurable via CLI.
  int num_threads = 2;
  bool enable_endpoint = true;
  float rule1_trailing_silence_s = 2.4f;
  float rule2_trailing_silence_s = 1.2f;
  float rule3_utterance_length_s = 20.0f;
};

struct Hypothesis {
  enum class Kind { Partial, Final, Endpoint };
  Kind kind = Kind::Partial;
  std::string text;
};

struct EngineStats {
  std::uint64_t accepts = 0;
  std::uint64_t partials = 0;
  std::uint64_t finals = 0;
};

// Injection seam between the ASR session layer and the concrete recogniser
// (ADR-019). Engines never know epoch or utterance identity.
class IAsrEngine {
 public:
  virtual ~IAsrEngine() = default;
  virtual bool init(const EngineConfig& config) = 0;
  virtual void accept(const std::int16_t* pcm, std::size_t samples, bool endpoint_hint) = 0;
  virtual std::vector<Hypothesis> take() = 0;
  virtual void reset() = 0;
  virtual EngineStats stats() const = 0;
  // Human-readable reason for init() failure (empty by default for stubs).
  virtual std::string last_error() const { return std::string{}; }
};

}  // namespace diis::asr
