#include "fake_engine.h"

#include <cstdlib>
#include <string>
#include <utility>

namespace diis::asr {

bool FakeAsrEngine::init(const EngineConfig& config) {
  if (config.partial_interval_samples <= 0) return false;
  config_ = config;
  reset();
  return true;
}

void FakeAsrEngine::accept(const std::int16_t* pcm, std::size_t samples, bool endpoint_hint) {
  (void)pcm;
  if (samples == 0 && config_.crash_on_finalize) {
    std::abort();
  }
  if (samples > 0) {
    ++accepted_calls_;
    if (config_.crash_after_accepts >= 0 &&
        accepted_calls_ > static_cast<std::uint64_t>(config_.crash_after_accepts)) {
      std::abort();
    }
    ++stats_.accepts;
    accepted_total_ += samples;
    accepted_since_partial_ += samples;
    const auto interval = static_cast<std::size_t>(config_.partial_interval_samples);
    while (accepted_since_partial_ >= interval) {
      accepted_since_partial_ -= interval;
      pending_.push_back({Hypothesis::Kind::Partial, "部分结果 " + std::to_string(accepted_total_)});
      ++stats_.partials;
    }
  }
  if (endpoint_hint && config_.produce_final) {
    pending_.push_back({Hypothesis::Kind::Final, "你好，DIIS。"});
    ++stats_.finals;
  }
}

std::vector<Hypothesis> FakeAsrEngine::take() { return std::move(pending_); }

void FakeAsrEngine::reset() {
  pending_.clear();
  accepted_since_partial_ = 0;
  accepted_total_ = 0;
  accepted_calls_ = 0;
}

}  // namespace diis::asr
