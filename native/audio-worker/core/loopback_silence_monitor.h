#pragma once

#include <cstddef>
#include <cstdint>

namespace diis::audio {

// P6 issue #77: external-loopback physical-silence measurement seam (docs/23
// TEST-BRG-008). PipeWire-free so CI can unit-test the detector; the harness
// drives it from real HDA capture frames (the measurement point stays the
// physical microphone boundary).
//
// The target machine's physical Sink sits at a low user volume (read-only
// observation, never changed) and the HDA capture stream carries a broadband
// ambient floor. Tonal playback at a known probe frequency (4 kHz, integer
// cycles per 10 ms frame) is cleanly separable from that floor, so the
// external-loopback "RMS" metric is the Hann-windowed Goertzel amplitude at
// the registered playback probe frequency expressed in dBFS. Threshold, hold
// and tone-present level are frozen by DEC-P6-005 revision 2 in
// evidence/p6/brg-e4-freeze.json (4 kHz probe, threshold -54.0 dBFS, 5-frame /
// 50 ms hold, tone-present -52.0 dBFS); the earlier 2 kHz / -55 dBFS
// calibration is superseded and not scored.

// Tone-band level of one interleaved s16le frame in dBFS (full scale 32768)
// at `probe_hz`. Returns -120.0 for empty/invalid input or zero amplitude.
double tone_band_dbfs(const std::uint8_t* pcm, std::size_t bytes,
                      std::uint32_t sample_rate, std::uint16_t channels,
                      double probe_hz);

struct LoopbackSilenceConfig {
  // DEC-P6-005 revision 2 (evidence/p6/brg-e4-freeze.json):
  // external_loopback_threshold_dbfs = -54.0, silence_hold_ms = 50.
  double threshold_dbfs = -54.0;
  // Consecutive below-threshold 10 ms frames required (default 5 = 50 ms hold).
  std::uint32_t hold_frames = 5;
};

// Watches external-loopback frames after a stop has been accepted and reports
// the deterministic silence point (docs/23: RMS below the frozen threshold and
// sustained >= 50 ms). A frame above the threshold or flagged discontinuity
// resets the quiet run. `onset_ns` is the first quiet frame's capture
// timestamp; `confirmed_ns` is the timestamp of the frame that completed the
// hold (conservative: the criterion is met only on this frame).
class LoopbackSilenceMonitor {
 public:
  explicit LoopbackSilenceMonitor(LoopbackSilenceConfig config = {});

  // Start watching after stop acceptance. First call wins; a repeated arm for
  // an already-armed monitor is a no-op.
  void arm(std::uint64_t accepted_ns);
  bool armed() const { return armed_; }

  // Feed one capture frame. Returns true when silence is confirmed on this
  // frame; once confirmed, further calls leave the first result untouched.
  bool feed(std::uint64_t frame_ts_ns, double tone_dbfs,
            bool discontinuity = false);

  bool confirmed() const { return confirmed_; }
  std::uint64_t accepted_ns() const { return accepted_ns_; }
  std::uint64_t onset_ns() const { return onset_ns_; }
  std::uint64_t confirmed_ns() const { return confirmed_ns_; }
  std::uint32_t quiet_frames() const { return quiet_frames_; }
  std::uint32_t breaks() const { return breaks_; }
  const LoopbackSilenceConfig& config() const { return config_; }

 private:
  LoopbackSilenceConfig config_;
  bool armed_ = false;
  bool confirmed_ = false;
  std::uint64_t accepted_ns_ = 0;
  std::uint64_t onset_ns_ = 0;
  std::uint64_t confirmed_ns_ = 0;
  std::uint32_t quiet_frames_ = 0;
  std::uint32_t breaks_ = 0;
};

}  // namespace diis::audio
