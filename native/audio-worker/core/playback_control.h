#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "playback_controller.h"
#include "playback_drain_gate.h"
#include "playback_driver.h"

namespace diis::audio {

// Minimal StopReceipt mirroring the frozen schema signature
// (schemas/diis-v0.3.schema.ts:195-200): three fields only. `accepted_ns` is a
// monotonic steady-clock instant and stays as an integer in the core; the
// control-plane boundary serializes it as a decimal MonotonicNs string.
struct PlaybackStopReceipt {
  std::string playback_tx_id;
  std::uint64_t accepted_ns = 0;
  // Device-written ledger frontier at the accepted instant (last ledger row's
  // end_sample == PlaybackSinkCore::output_samples()).
  std::uint64_t submitted_frontier = 0;
};

// Physical silence is a separate fact from Stop Accepted (docs/05 rule 6):
// `observed_ns` is the silence point measured by the external-loopback or
// device-reported source, and the V5 cutoff/ledger counters are referenced
// alongside it rather than folded into `accepted_ns`.
struct PlaybackPhysicalSilence {
  std::string playback_tx_id;
  std::string method;  // "device_reported" | "external_loopback"
  std::uint64_t observed_ns = 0;
  std::uint64_t drain_complete_ns = 0;
  std::uint64_t discarded_unwritten = 0;
  std::uint64_t drain_zero_frames = 0;
  std::uint64_t submitted_frames = 0;
  std::uint64_t written_frames = 0;
  std::uint64_t discarded_stale_frames = 0;
  bool ledger_identity_ok = false;
};

enum class PlaybackControlEventKind { StopAccepted, PhysicalSilence };

struct PlaybackControlEvent {
  PlaybackControlEventKind kind = PlaybackControlEventKind::StopAccepted;
  std::string playback_tx_id;
  std::uint64_t accepted_ns = 0;       // StopAccepted
  std::uint64_t submitted_frontier = 0;  // StopAccepted
  std::uint64_t observed_ns = 0;       // PhysicalSilence
  std::string method;                  // PhysicalSilence
};

// Frozen nine BargeInReason spellings, in the same order as the TS enum
// (src/playback/types.ts BARGE_IN_REASON_VALUES).
const std::array<const char*, 9>& barge_in_reason_names();

struct PlaybackControlSnapshot {
  bool has_session = false;
  bool playing = true;
  std::string playback_tx_id;
  std::string session_id;
  std::uint64_t epoch = 0;
  std::string aec_health = "UNAVAILABLE";
  std::string near_end = "UNKNOWN";
  bool reference_gap = false;
  std::uint32_t reverse_generation = 0;
  std::string gate_reason;  // derived fail-closed default until a decision is recorded
  bool last_interrupt = false;
  std::string barge_in_state = "DISARMED";
  // Cumulative histogram over recorded gate decisions, indexed like
  // barge_in_reason_names().
  std::array<std::uint64_t, 9> reason_counts{};
  std::optional<PlaybackStopReceipt> stop_receipt;
  std::optional<PlaybackPhysicalSilence> physical_silence;
  std::optional<std::string> last_stop_source;
};

// Single-source P6 playback control model (issue #75). PipeWire-free: the real
// audio-worker composition and harness supply the PlaybackController,
// PlaybackSinkCore and PlaybackDrainGate; CI drives them directly.
// - accept_stop() calls the frozen PlaybackController::explicit_stop() once and
//   captures the receipt in the same transition (idempotent repeats return the
//   first receipt without emitting a second event).
// - record_physical_silence() stores the independent silence fact reference
//   V5 cutoff/ledger counters; it never mutates accepted_ns/frontier.
// - snapshot() is the query surface for the control plane / Web console,
//   degrading honestly when AEC/playback evidence is absent.
// - drain_events() is the event delivery surface (playback.stop_accepted /
//   playback.physical_silence envelopes are serialized by the control server).
class PlaybackControl {
 public:
  explicit PlaybackControl(std::string playback_tx_id, std::string session_id = "s1",
                           std::uint64_t epoch = 0);

  const std::string& playback_tx_id() const { return playback_tx_id_; }
  const std::string& session_id() const { return session_id_; }
  std::uint64_t epoch() const { return epoch_; }

  PlaybackStopReceipt accept_stop(PlaybackController& controller,
                                  const PlaybackSinkCore& core, std::uint64_t now_ns,
                                  const std::string& source = "non_voice_confirmation");

  bool record_physical_silence(std::uint64_t observed_ns, const std::string& method,
                               const PlaybackDrainGate& gate, const PlaybackSinkCore& core,
                               std::uint64_t submitted_frames);

  // Observability hooks; invalid enum values are rejected without mutation.
  bool set_aec_observation(const std::string& health, const std::string& near_end,
                           bool reference_gap, std::uint32_t reverse_generation);
  // Barge-in state machine state (DISARMED/ARMED/CANDIDATE/STOPPING/SILENT);
  // invalid values are rejected without mutation.
  bool set_barge_in_state(const std::string& state);
  void record_gate_decision(bool interrupt, const std::string& reason);
  void set_playing(bool playing);

  PlaybackControlSnapshot snapshot() const;
  std::vector<PlaybackControlEvent> drain_events();

 private:
  std::string derive_gate_reason_locked() const;

  mutable std::mutex mu_;
  std::string playback_tx_id_;
  std::string session_id_;
  std::uint64_t epoch_ = 0;

  bool playing_ = true;
  std::string aec_health_ = "UNAVAILABLE";
  std::string near_end_ = "UNKNOWN";
  bool reference_gap_ = false;
  std::uint32_t reverse_generation_ = 0;
  std::string gate_reason_;
  bool last_interrupt_ = false;
  std::string barge_in_state_ = "DISARMED";
  std::array<std::uint64_t, 9> reason_counts_{};

  std::optional<PlaybackStopReceipt> stop_receipt_;
  std::optional<PlaybackPhysicalSilence> physical_silence_;
  std::optional<std::string> last_stop_source_;
  std::vector<PlaybackControlEvent> events_;
};

}  // namespace diis::audio
