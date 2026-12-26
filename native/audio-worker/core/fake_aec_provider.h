#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "aec_provider.h"

namespace diis::audio {

// Deterministic CI AEC adapter (TEST-BRG-004/005/006): implements the frozen
// AECProvider contract with no DSP. `process` returns the capture frame
// unchanged plus either the injected observation (verbatim, so stale
// reverse_generation evidence can be constructed) or a fail-closed observation
// stamped with the provider's current reverse_generation. `reset` bumps
// reverse_generation and runs an optional programmable handler.
//
// Test double only — never use for audio-quality or latency (E4) claims.
class FakeAecProvider final : public AECProvider {
 public:
  FakeAecProvider();
  ~FakeAecProvider() override = default;

  // AECProvider (schemas/diis-v0.3.schema.ts:67-72).
  const std::string& id() const override;
  void pushReference(const AecAudioFrame& frame) override;
  AecProcessResult process(const AecAudioFrame& capture) override;
  void reset(const std::string& reason) override;

  // Sticky observation returned verbatim by process().
  void injectObservation(AecObservation obs);
  void clearInjectedObservation();

  // Programmable reset behaviour, invoked by reset(reason) after the built-in
  // bookkeeping (reset_count += 1, reverse_generation += 1, last_reset_reason).
  void setResetHandler(std::function<void(const std::string& reason)> handler);

  std::uint64_t reference_frames() const { return reference_frames_; }
  std::uint64_t processed_frames() const { return processed_frames_; }
  std::uint64_t reset_count() const { return reset_count_; }
  std::int64_t reverse_generation() const { return reverse_generation_; }
  std::uint64_t last_reference_generation() const { return last_reference_generation_; }
  const std::string& last_reset_reason() const { return last_reset_reason_; }

 private:
  std::string id_{"fake-aec"};
  std::optional<AecObservation> injected_;
  std::function<void(const std::string& reason)> reset_handler_;
  std::uint64_t reference_frames_ = 0;
  std::uint64_t processed_frames_ = 0;
  std::uint64_t reset_count_ = 0;
  std::int64_t reverse_generation_ = 0;
  std::uint64_t last_reference_generation_ = 0;
  std::string last_reset_reason_;
};

}  // namespace diis::audio
