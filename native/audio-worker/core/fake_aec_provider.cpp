#include "fake_aec_provider.h"

#include <utility>

namespace diis::audio {

FakeAecProvider::FakeAecProvider() = default;

const std::string& FakeAecProvider::id() const { return id_; }

void FakeAecProvider::pushReference(const AecAudioFrame& frame) {
  reference_frames_ += 1;
  last_reference_generation_ = frame.header.generation;
}

AecProcessResult FakeAecProvider::process(const AecAudioFrame& capture) {
  processed_frames_ += 1;
  AecProcessResult result;
  result.cleaned = capture;  // fake: no echo cancellation, pass the frame through
  if (injected_.has_value()) {
    result.observation = *injected_;
  } else {
    // Fail-closed default stamped with the provider's current generation.
    result.observation = AecObservation{};
    result.observation.reverse_generation = reverse_generation_;
  }
  return result;
}

void FakeAecProvider::reset(const std::string& reason) {
  reset_count_ += 1;
  reverse_generation_ += 1;
  last_reset_reason_ = reason;
  if (reset_handler_) reset_handler_(reason);
}

void FakeAecProvider::injectObservation(AecObservation obs) { injected_ = obs; }

void FakeAecProvider::clearInjectedObservation() { injected_.reset(); }

void FakeAecProvider::setResetHandler(
    std::function<void(const std::string& reason)> handler) {
  reset_handler_ = std::move(handler);
}

}  // namespace diis::audio
