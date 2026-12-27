#include "aec_reference_gap.h"

namespace diis::audio {

ReferenceGapDetector::ReferenceGapDetector(ReferenceGapConfig config)
    : config_(config) {}

void ReferenceGapDetector::raise_gap() {
  if (!gap_) {
    gap_ = true;
    ++gap_episodes_;
  }
}

void ReferenceGapDetector::on_reference_written(const ReferenceFrame& frame) {
  have_reference_ = true;
  last_reference_written_ns_ = frame.written_ns;
  missing_capture_frames_ = 0;
  // A reference write while idle must not leave the idle window on its own:
  // the sink can write a few frames before start() while the harness is still
  // collecting the pre-playback baseline. Only set_playback_idle(false) ends
  // the startup/EOS window (and then restarts timing from a fresh reference).
  if (gap_) have_lag_anchor_ = false;
  gap_ = false;
}

void ReferenceGapDetector::on_capture(const FrameHeader& header,
                                      std::uint64_t capture_generation) {
  if (idle_) {
    // Expected padding window: track the capture generation baseline but do
    // not count missing reference frames. Re-entering active playback restarts
    // cleanly from set_playback_idle(false).
    capture_generation_ = capture_generation;
    have_capture_generation_ = true;
    missing_capture_frames_ = 0;
    return;
  }

  if (config_.gap_on_capture_discontinuity) {
    if (header.discontinuity) raise_gap();
    if (have_capture_generation_ && capture_generation != capture_generation_) {
      raise_gap();
    }
  }
  capture_generation_ = capture_generation;
  have_capture_generation_ = true;

  ++missing_capture_frames_;
  if (missing_capture_frames_ > config_.max_missing_frames) raise_gap();

  if (have_reference_ && last_reference_written_ns_ > 0 &&
      header.monotonic_timestamp_ns > 0 && config_.max_drift_ns > 0) {
    const std::int64_t lag =
        static_cast<std::int64_t>(header.monotonic_timestamp_ns) -
        static_cast<std::int64_t>(last_reference_written_ns_);
    if (!have_lag_anchor_) {
      lag_anchor_ns_ = lag;
      have_lag_anchor_ = true;
    } else {
      const std::int64_t delta = lag - lag_anchor_ns_;
      const std::uint64_t abs_delta =
          delta < 0 ? static_cast<std::uint64_t>(-delta)
                    : static_cast<std::uint64_t>(delta);
      if (abs_delta > config_.max_drift_ns) raise_gap();
    }
  }
}

void ReferenceGapDetector::on_aec_reset() {
  have_lag_anchor_ = false;
  if (config_.gap_after_reset) raise_gap();
}

void ReferenceGapDetector::set_playback_idle(bool idle) {
  if (idle_ == idle) return;
  idle_ = idle;
  missing_capture_frames_ = 0;
  have_lag_anchor_ = false;
  // Drop any pre-idle reference timestamp so post-idle drift is anchored to the
  // first reference write of the active playback window.
  have_reference_ = false;
}

}  // namespace diis::audio
