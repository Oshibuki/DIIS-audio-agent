#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diis::asr {

struct EngineConfig {
  // Output-rate samples between partial hypotheses.
  int partial_interval_samples = 160;
  bool produce_final = true;
  // CI fault injection: abort the service process after this many audio
  // accepts; -1 disables it. 0 crashes on the first accept.
  int crash_after_accepts = -1;
  // CI fault injection: abort when the session asks the engine for a final.
  bool crash_on_finalize = false;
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
};

}  // namespace diis::asr
