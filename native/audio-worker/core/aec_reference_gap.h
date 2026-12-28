#pragma once

#include <cstdint>

#include "aec_reference_tap.h"
#include "audio_frame.h"

namespace diis::audio {

// Reference Gap thresholds (P6-V2, issue #71; docs/22 §参考信号链路).
// Defaults are documented/frozen here and match docs/22:
//  - max_missing_frames = 20: at the 10 ms frame geometry (kFrameSamples=480 @
//    48 kHz) a continuous capture stream with no reference write-out for more
//    than 20 frames (>200 ms) raises `reference_gap`.
//  - max_drift_ns = 100 ms: change in the reference-written_ns / capture
//    monotonic_timestamp_ns alignment offset beyond 100 ms from its baseline
//    raises `reference_gap`.
// Both are parameterised per instance; 0 disables drift tolerance or makes any
// missing capture frame a gap (for max_missing_frames=0).
struct ReferenceGapConfig {
  std::uint64_t max_missing_frames = 20;
  std::uint64_t max_drift_ns = 100'000'000ULL;
  bool gap_on_capture_discontinuity = true;
  bool gap_after_reset = true;
};

// Reference Gap detector for the AEC reference channel (P6-V2).
//
// Fed with two event streams by the AEC adapter loop:
//  - `on_reference_written(frame)` for each ReferenceFrame popped from the
//    reference tee (a device write-out happened);
//  - `on_capture(header, capture_generation)` for each capture frame processed
//    by the AEC (the sampling clock for "reference is missing").
// `on_aec_reset()` supports the reset-until-first-reference rule.
//
// `reference_gap()` follows docs/22 rules 1-4 and is fail-closed: once set it
// stays true on further capture frames until a reference write-out resumes,
// then clears immediately. `set_playback_idle(true)` suspends dropout/drift
// accounting during expected EOS / startup-zero windows without clearing an
// already-raised gap; reference writes do not leave idle (only
// `set_playback_idle(false)` does, restarting missing-frame/drift anchors).
//
// Threading: plain single-threaded control from the AEC process loop (the
// adapter drains the tap and processes capture frames in the same loop).
class ReferenceGapDetector {
 public:
  explicit ReferenceGapDetector(ReferenceGapConfig config = {});

  const ReferenceGapConfig& config() const { return config_; }

  // One capture frame processed by the AEC (10 ms geometry). Capture
  // discontinuity (`header.discontinuity`) or a capture-generation change
  // raises the gap; missing write-outs past `max_missing_frames` raise it;
  // alignment drift past `max_drift_ns` raises it.
  void on_capture(const FrameHeader& header, std::uint64_t capture_generation);

  // One reference write-out (from the tee). Resumes the reference stream:
  // clears `reference_gap`, restarts the missing-frame count and establishes a
  // fresh alignment/activity state.
  void on_reference_written(const ReferenceFrame& frame);

  // AEC reset (docs/22 rule 4): gap holds until the first reference frame.
  void on_aec_reset();

  // Expected idle windows (set_end_of_stream / startup zero fill): suppress
  // dropout and drift accounting. An already-raised gap is not cleared here.
  void set_playback_idle(bool idle);
  bool playback_idle() const { return idle_; }

  bool reference_gap() const { return gap_; }
  std::uint64_t missing_capture_frames() const { return missing_capture_frames_; }
  std::uint64_t gap_episodes() const { return gap_episodes_; }

 private:
  void raise_gap();

  ReferenceGapConfig config_;
  bool gap_ = false;
  std::uint64_t gap_episodes_ = 0;
  bool have_reference_ = false;
  std::uint64_t missing_capture_frames_ = 0;
  std::uint64_t last_reference_written_ns_ = 0;
  bool have_capture_generation_ = false;
  std::uint64_t capture_generation_ = 0;
  bool idle_ = false;
  bool have_lag_anchor_ = false;
  std::int64_t lag_anchor_ns_ = 0;
};

}  // namespace diis::audio
