/**
 * P6 playback control mock (issue #75, Mock path): in-memory StopReceipt
 * producer used by the Web console unit tests and `console:web --demo`.
 * It follows the same semantics as the native PlaybackControl: idempotent
 * first-wins stop, monotonic accepted_ns guard, and physical silence stored as
 * an independent fact.
 */
import type {
  AecHealth, BargeInReason, NearEnd, StopReceipt,
} from "../../../schemas/diis-v0.3.schema.ts";
import type {
  BargeInReasonCounts, BargeInStateValue, PlaybackControlBackend,
  PlaybackControlStatus, PlaybackPhysicalSilence, PlaybackPhysicalSilenceMethod,
} from "../../playback/types.ts";
import { BARGE_IN_REASON_VALUES, PlaybackControlError } from "../../playback/types.ts";

export interface MockPlaybackControlOptions {
  playback_tx_id?: string;
  session_id?: string;
  epoch?: number;
  has_session?: boolean;
  playing?: boolean;
  aec_health?: AecHealth;
  near_end?: NearEnd;
  reference_gap?: boolean;
  reverse_generation?: number;
  gate_reason?: BargeInReason;
  last_interrupt?: boolean;
  barge_in_state?: BargeInStateValue;
  reason_counts?: Partial<BargeInReasonCounts>;
  submitted_frontier?: number;
  clock?: () => bigint;
  stop_receipt?: StopReceipt | null;
  physical_silence?: PlaybackPhysicalSilence | null;
  last_stop_source?: string | null;
}

export class MockPlaybackControl implements PlaybackControlBackend {
  #status: PlaybackControlStatus;
  #frontier: number;
  #clock: () => bigint;
  #lastAcceptedNs = 0n;
  readonly stopSources: string[] = [];

  constructor(options: MockPlaybackControlOptions = {}) {
    const playing = options.playing ?? true;
    const aecHealth = options.aec_health ?? "UNAVAILABLE";
    const nearEnd = options.near_end ?? "UNKNOWN";
    const gateReason = options.gate_reason ?? (!playing
      ? "NOT_PLAYING"
      : aecHealth === "UNAVAILABLE" ? "AEC_UNAVAILABLE" : "AEC_NOT_CONVERGED");
    this.#frontier = options.submitted_frontier ?? 0;
    this.#clock = options.clock ?? (() => process.hrtime.bigint());
    const reasonCounts = Object.fromEntries(
      BARGE_IN_REASON_VALUES.map((reason) => [reason, options.reason_counts?.[reason] ?? 0]),
    ) as BargeInReasonCounts;
    this.#status = {
      has_session: options.has_session ?? true,
      playing,
      playback_tx_id: options.playback_tx_id ?? "tx-mock-1",
      session_id: options.session_id ?? "s1",
      epoch: options.epoch ?? 0,
      aec_health: aecHealth,
      near_end: nearEnd,
      reference_gap: options.reference_gap ?? false,
      reverse_generation: options.reverse_generation ?? 0,
      gate_reason: gateReason,
      last_interrupt: options.last_interrupt ?? false,
      barge_in_state: options.barge_in_state ?? "DISARMED",
      reason_counts: reasonCounts,
      stop_receipt: options.stop_receipt ?? null,
      physical_silence: options.physical_silence ?? null,
      last_stop_source: options.last_stop_source ?? null,
    };
  }

  async status(): Promise<PlaybackControlStatus> {
    return structuredClone(this.#status);
  }

  async explicitStop(reason = "non_voice_confirmation"): Promise<StopReceipt> {
    if (!this.#status.has_session) {
      throw new PlaybackControlError("UNAVAILABLE", "no playback session");
    }
    if (this.#status.stop_receipt) return { ...this.#status.stop_receipt };
    let now = this.#clock();
    if (now < this.#lastAcceptedNs) now = this.#lastAcceptedNs;
    this.#lastAcceptedNs = now;
    const receipt: StopReceipt = {
      playback_tx_id: this.#status.playback_tx_id,
      accepted_ns: now.toString(),
      submitted_frontier: this.#frontier,
    };
    this.stopSources.push(reason);
    this.#status = {
      ...this.#status,
      playing: false,
      gate_reason: "NOT_PLAYING",
      stop_receipt: receipt,
      last_stop_source: reason,
    };
    return { ...receipt };
  }

  recordPhysicalSilence(
    method: PlaybackPhysicalSilenceMethod,
    observedNs: string,
    overrides: Partial<PlaybackPhysicalSilence> = {},
  ): PlaybackPhysicalSilence {
    if (!this.#status.stop_receipt) {
      throw new PlaybackControlError("INVALID_ARGUMENT", "physical silence requires an accepted stop");
    }
    if (this.#status.physical_silence) return { ...this.#status.physical_silence };
    const fact: PlaybackPhysicalSilence = {
      playback_tx_id: this.#status.playback_tx_id,
      method,
      observed_ns: observedNs,
      drain_complete_ns: "21333333",
      discarded_unwritten: 0,
      drain_zero_frames: 0,
      submitted_frames: 0,
      written_frames: 0,
      discarded_stale_frames: 0,
      ledger_identity_ok: true,
      ...overrides,
    };
    this.#status = { ...this.#status, physical_silence: fact };
    return { ...fact };
  }
}
