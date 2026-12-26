#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "playback_driver.h"

namespace diis::audio {

// Configuration for the real PipeWire playback sink (issue #62, ADR-020
// decision 7). Target is a stable PipeWire node.name of a real Sink, queried
// at runtime (docs/17, ADR-017) — never a numeric object id.
struct PipeWirePlaybackSinkConfig {
  std::string target_node_name;
  std::uint32_t sample_rate = 48000;
  std::uint16_t channels = 2;
  // P6-V8 fast-drain seam: optional per-buffer byte cap (0 = maxsize, P5
  // default). The barge-in harness bounds each pw_buffer fill so the cutoff
  // drain is not delayed by a large pre-queued buffer (physical silence bound).
  std::size_t max_buffer_bytes = 0;
};

// PW_DIRECTION_OUTPUT stream ("produces data" into a Sink, per stream.h
// direction semantics) feeding from the staging FrameRing through a
// PlaybackSinkCore: on_process pops 10 ms frames, applies the monotonic
// generation filter, writes current-generation payloads into the stream
// buffer, zero-fills on an empty ring (underrun) and books the per-frame
// output ledger at the write-out instant. Built under
// DIIS_BUILD_PIPEWIRE_BACKEND=ON; it composes
// the frozen P3 classes without modifying them.
//
// Profile V discipline (ADR-017): the sink connects to the caller-resolved
// target sink node; it never changes default routes, never touches other
// nodes, and teardown removes exactly its own stream.
class PipeWirePlaybackSink {
 public:
  PipeWirePlaybackSink(PipeWirePlaybackSinkConfig config, PlaybackSinkCore& core);
  ~PipeWirePlaybackSink();

  PipeWirePlaybackSink(const PipeWirePlaybackSink&) = delete;
  PipeWirePlaybackSink& operator=(const PipeWirePlaybackSink&) = delete;

  // Connects the stream (state PAUSED after negotiation). Call start() once
  // the producer has primed the staging ring so the first process cycle does
  // not book spurious underruns.
  bool open();
  void start();
  // Deactivate the stream (pw_stream_set_active false): the device stops
  // requesting buffers, so a finished stream ends cleanly instead of pulling
  // zero-fill underruns until close().
  void stop();
  void close();

  bool is_streaming() const;
  bool target_present() const;
  std::uint64_t process_cycles() const;

  // P6 issue #74 fast-drain cutoff trigger seam: call once
  // PlaybackController::explicit_stop() has been accepted. The process
  // callback then stops pulling from the staging ring, discards resident
  // frames (stale vs discarded_unwritten), zero-fills the device buffer as
  // drain_zero, books drain_complete_ns and deactivates the stream. Leaving
  // this uncalled preserves the P5 default drain behavior.
  void trigger_cutoff();
  bool cutoff_active() const;

  struct Impl;  // accessed by the PipeWire callbacks (same idiom as capture backend)

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace diis::audio
