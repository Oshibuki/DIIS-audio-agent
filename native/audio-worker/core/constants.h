#pragma once

#include <cstddef>

namespace diis::audio {

// Capture/playback geometry. 10 ms frames at 48 kHz keep the ring and clock
// arithmetic simple and match the physical HDA source/sink defaults.
constexpr std::size_t kSampleRate = 48000;
constexpr std::size_t kFrameSamples = 480;
constexpr std::size_t kChannels = 2;
constexpr std::size_t kBytesPerSample = 2;  // s16le
constexpr std::size_t kFramePayloadBytes = kFrameSamples * kChannels * kBytesPerSample;

constexpr std::size_t kMaxPayloadBytes = 8192;

// Frozen P3 baselines (docs/09): capture ring 5 s, playback staging 2 s.
constexpr std::size_t kCaptureRingSeconds = 5;
constexpr std::size_t kPlaybackStagingSeconds = 2;

constexpr std::size_t next_power_of_two(std::size_t n) {
  std::size_t p = 1;
  while (p < n) p <<= 1;
  return p;
}

constexpr std::size_t frames_for_seconds(std::size_t seconds) {
  return (seconds * kSampleRate + kFrameSamples - 1) / kFrameSamples;
}

constexpr std::size_t kCaptureRingFrames =
    next_power_of_two(frames_for_seconds(kCaptureRingSeconds));
constexpr std::size_t kPlaybackRingFrames =
    next_power_of_two(frames_for_seconds(kPlaybackStagingSeconds));

}  // namespace diis::audio
