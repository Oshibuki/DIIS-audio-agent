#include "playback_control.h"

#include <cstddef>
#include <utility>

namespace diis::audio {
namespace {

bool valid_health(const std::string& value) {
  return value == "UNAVAILABLE" || value == "ADAPTING" || value == "CONVERGED" ||
         value == "DEGRADED";
}

bool valid_near_end(const std::string& value) {
  return value == "NEAR_END" || value == "ECHO_ONLY" || value == "SILENCE" ||
         value == "UNKNOWN";
}

bool valid_silence_method(const std::string& value) {
  return value == "device_reported" || value == "external_loopback";
}

bool valid_barge_in_state(const std::string& value) {
  return value == "DISARMED" || value == "ARMED" || value == "CANDIDATE" ||
         value == "STOPPING" || value == "SILENT";
}

}  // namespace

const std::array<const char*, 9>& barge_in_reason_names() {
  static const std::array<const char*, 9> kNames = {
      "OK",
      "NOT_PLAYING",
      "AEC_UNAVAILABLE",
      "AEC_NOT_CONVERGED",
      "REFERENCE_GAP",
      "NEAR_END_UNKNOWN",
      "NO_NEAR_END",
      "REVERSE_GENERATION_MISMATCH",
      "TOO_SHORT",
  };
  return kNames;
}

PlaybackControl::PlaybackControl(std::string playback_tx_id, std::string session_id,
                                 std::uint64_t epoch)
    : playback_tx_id_(std::move(playback_tx_id)),
      session_id_(std::move(session_id)),
      epoch_(epoch) {}

PlaybackStopReceipt PlaybackControl::accept_stop(PlaybackController& controller,
                                                 const PlaybackSinkCore& core,
                                                 std::uint64_t now_ns,
                                                 const std::string& source) {
  std::lock_guard<std::mutex> lock(mu_);
  if (stop_receipt_.has_value()) return *stop_receipt_;

  // The frozen P3 stop transition is the source of the accepted instant; it is
  // idempotent at the controller level and irreversible for this session.
  controller.explicit_stop();
  PlaybackStopReceipt receipt{
      .playback_tx_id = playback_tx_id_,
      .accepted_ns = now_ns,
      // Device-written frontier at acceptance (ledger last end_sample).
      .submitted_frontier = core.output_samples(),
  };
  stop_receipt_ = receipt;
  last_stop_source_ = source;
  playing_ = false;
  events_.push_back(PlaybackControlEvent{
      .kind = PlaybackControlEventKind::StopAccepted,
      .playback_tx_id = receipt.playback_tx_id,
      .accepted_ns = receipt.accepted_ns,
      .submitted_frontier = receipt.submitted_frontier,
      .observed_ns = 0,
      .method = "",
  });
  return receipt;
}

bool PlaybackControl::record_physical_silence(std::uint64_t observed_ns,
                                              const std::string& method,
                                              const PlaybackDrainGate& gate,
                                              const PlaybackSinkCore& core,
                                              std::uint64_t submitted_frames) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!stop_receipt_.has_value()) return false;
  if (physical_silence_.has_value()) return false;  // first recorded fact wins
  if (!valid_silence_method(method)) return false;
  if (observed_ns < stop_receipt_->accepted_ns) return false;

  PlaybackPhysicalSilence fact{
      .playback_tx_id = playback_tx_id_,
      .method = method,
      .observed_ns = observed_ns,
      .drain_complete_ns = gate.drain_complete_ns(),
      .discarded_unwritten = core.discarded_unwritten(),
      .drain_zero_frames = core.drain_zero_frames(),
      .submitted_frames = submitted_frames,
      .written_frames = core.output_frames(),
      .discarded_stale_frames = core.discarded_stale_frames(),
  };
  fact.ledger_identity_ok =
      submitted_frames ==
      fact.written_frames + fact.discarded_stale_frames + fact.discarded_unwritten;
  physical_silence_ = fact;
  events_.push_back(PlaybackControlEvent{
      .kind = PlaybackControlEventKind::PhysicalSilence,
      .playback_tx_id = playback_tx_id_,
      .accepted_ns = 0,
      .submitted_frontier = 0,
      .observed_ns = observed_ns,
      .method = method,
  });
  return true;
}

bool PlaybackControl::set_aec_observation(const std::string& health,
                                          const std::string& near_end,
                                          bool reference_gap,
                                          std::uint32_t reverse_generation) {
  if (!valid_health(health) || !valid_near_end(near_end)) return false;
  std::lock_guard<std::mutex> lock(mu_);
  aec_health_ = health;
  near_end_ = near_end;
  reference_gap_ = reference_gap;
  reverse_generation_ = reverse_generation;
  return true;
}

bool PlaybackControl::set_barge_in_state(const std::string& state) {
  if (!valid_barge_in_state(state)) return false;
  std::lock_guard<std::mutex> lock(mu_);
  barge_in_state_ = state;
  return true;
}

void PlaybackControl::record_gate_decision(bool interrupt, const std::string& reason) {
  std::lock_guard<std::mutex> lock(mu_);
  last_interrupt_ = interrupt;
  gate_reason_ = reason;
  const auto& names = barge_in_reason_names();
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (reason == names[i]) {
      ++reason_counts_[i];
      break;
    }
  }
}

void PlaybackControl::set_playing(bool playing) {
  std::lock_guard<std::mutex> lock(mu_);
  playing_ = playing;
}

std::string PlaybackControl::derive_gate_reason_locked() const {
  if (!playing_) return "NOT_PLAYING";
  if (aec_health_ == "UNAVAILABLE") return "AEC_UNAVAILABLE";
  if (aec_health_ != "CONVERGED") return "AEC_NOT_CONVERGED";
  if (reference_gap_) return "REFERENCE_GAP";
  if (near_end_ == "UNKNOWN") return "NEAR_END_UNKNOWN";
  if (near_end_ != "NEAR_END") return "NO_NEAR_END";
  return "OK";
}

PlaybackControlSnapshot PlaybackControl::snapshot() const {
  std::lock_guard<std::mutex> lock(mu_);
  PlaybackControlSnapshot snap;
  snap.has_session = true;
  snap.playing = playing_;
  snap.playback_tx_id = playback_tx_id_;
  snap.session_id = session_id_;
  snap.epoch = epoch_;
  snap.aec_health = aec_health_;
  snap.near_end = near_end_;
  snap.reference_gap = reference_gap_;
  snap.reverse_generation = reverse_generation_;
  snap.gate_reason = gate_reason_.empty() ? derive_gate_reason_locked() : gate_reason_;
  snap.last_interrupt = last_interrupt_;
  snap.barge_in_state = barge_in_state_;
  snap.reason_counts = reason_counts_;
  snap.stop_receipt = stop_receipt_;
  snap.physical_silence = physical_silence_;
  snap.last_stop_source = last_stop_source_;
  return snap;
}

std::vector<PlaybackControlEvent> PlaybackControl::drain_events() {
  std::lock_guard<std::mutex> lock(mu_);
  std::vector<PlaybackControlEvent> out;
  out.swap(events_);
  return out;
}

}  // namespace diis::audio
