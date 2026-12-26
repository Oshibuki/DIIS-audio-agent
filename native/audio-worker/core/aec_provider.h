#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "aec_observation.h"
#include "audio_frame.h"

namespace diis::audio {

// PCM frame at the AEC seam: C++ mirror of the frozen TS AudioFrame descriptor
// plus data bytes (PCM never travels in JSON). s16le 48 kHz / 2ch / 480 samples
// per 10 ms frame at the playback/capture geometry (core/constants.h).
struct AecAudioFrame {
  FrameHeader header{};
  std::vector<std::uint8_t> payload;
};

struct AecProcessResult {
  AecAudioFrame cleaned;
  AecObservation observation;
};

// C++ mirror of the frozen AECProvider contract (schemas/diis-v0.3.schema.ts:67-72):
// `id`, `pushReference`, `process`, `reset`. Engines (in-process WebRTC APM,
// PipeWire module-echo-cancel, Fake) differ only inside adapters; the gate and
// the session state machines stay engine-agnostic (ADR-004, docs/22).
class AECProvider {
 public:
  virtual ~AECProvider() = default;
  virtual const std::string& id() const = 0;
  virtual void pushReference(const AecAudioFrame& frame) = 0;
  virtual AecProcessResult process(const AecAudioFrame& capture) = 0;
  virtual void reset(const std::string& reason) = 0;
};

}  // namespace diis::audio
