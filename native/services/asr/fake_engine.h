#pragma once

#include <vector>

#include "engine.h"

namespace diis::asr {

// Deterministic CI engine: emits a partial every `partial_interval_samples`
// and a fixed final when the session asks for an endpoint. `produce_final=false`
// injects the "engine never finalises" case used by the finalize-timeout path.
class FakeAsrEngine final : public IAsrEngine {
 public:
  bool init(const EngineConfig& config) override;
  void accept(const std::int16_t* pcm, std::size_t samples, bool endpoint_hint) override;
  std::vector<Hypothesis> take() override;
  void reset() override;
  EngineStats stats() const override { return stats_; }

 private:
  EngineConfig config_{};
  EngineStats stats_{};
  std::vector<Hypothesis> pending_;
  std::size_t accepted_since_partial_ = 0;
  std::uint64_t accepted_total_ = 0;
  std::uint64_t accepted_calls_ = 0;
};

}  // namespace diis::asr
