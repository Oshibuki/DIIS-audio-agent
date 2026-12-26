/**
 * P6 playable control-plane types (issue #75). `StopReceipt` is imported
 * unchanged from the frozen schema (schemas/diis-v0.3.schema.ts:195-200) —
 * this module validates the wire shape without redefining or mutating it.
 */
import type {
  AecHealth, BargeInReason, MonotonicNs, NearEnd, StopReceipt,
} from "../../schemas/diis-v0.3.schema.ts";

export const AEC_HEALTH_VALUES = ["UNAVAILABLE", "ADAPTING", "CONVERGED", "DEGRADED"] as const;
export const NEAR_END_VALUES = ["NEAR_END", "ECHO_ONLY", "SILENCE", "UNKNOWN"] as const;
export const BARGE_IN_REASON_VALUES = [
  "OK", "NOT_PLAYING", "AEC_UNAVAILABLE", "AEC_NOT_CONVERGED", "REFERENCE_GAP",
  "NEAR_END_UNKNOWN", "NO_NEAR_END", "REVERSE_GENERATION_MISMATCH", "TOO_SHORT",
] as const;
export const BARGE_IN_STATE_VALUES = ["DISARMED", "ARMED", "CANDIDATE", "STOPPING", "SILENT"] as const;
export const PHYSICAL_SILENCE_METHODS = ["device_reported", "external_loopback"] as const;

export type PlaybackPhysicalSilenceMethod = (typeof PHYSICAL_SILENCE_METHODS)[number];
export type BargeInStateValue = (typeof BARGE_IN_STATE_VALUES)[number];
export type BargeInReasonCounts = Record<BargeInReason, number>;

export class PlaybackControlError extends Error {
  readonly code: string;
  constructor(code: string, message: string) {
    super(`${code}: ${message}`);
    this.code = code;
  }
}

/** Physical silence as an independent fact referencing V5 cutoff/ledger counters. */
export interface PlaybackPhysicalSilence {
  playback_tx_id: string;
  method: PlaybackPhysicalSilenceMethod;
  observed_ns: MonotonicNs;
  drain_complete_ns: MonotonicNs;
  discarded_unwritten: number;
  drain_zero_frames: number;
  submitted_frames: number;
  written_frames: number;
  discarded_stale_frames: number;
  ledger_identity_ok: boolean;
}

/** Read-only control-plane status snapshot shown by the Web console. */
export interface PlaybackControlStatus {
  has_session: boolean;
  playing: boolean;
  playback_tx_id: string;
  session_id: string;
  epoch: number;
  aec_health: AecHealth;
  near_end: NearEnd;
  reference_gap: boolean;
  reverse_generation: number;
  gate_reason: BargeInReason;
  last_interrupt: boolean;
  barge_in_state: BargeInStateValue;
  reason_counts: BargeInReasonCounts;
  stop_receipt: StopReceipt | null;
  physical_silence: PlaybackPhysicalSilence | null;
  last_stop_source: string | null;
}

interface PlaybackEventBase {
  protocol_version: "0.3";
  event_id: string;
  correlation_id: string;
  session_id: string;
  epoch: number;
  monotonic_timestamp_ns: MonotonicNs;
}

export interface PlaybackStopAcceptedEvent extends PlaybackEventBase {
  type: "playback.stop_accepted";
  payload: { playback_tx_id: string; submitted_frontier: number };
}

export interface PlaybackPhysicalSilenceEvent extends PlaybackEventBase {
  type: "playback.physical_silence";
  payload: { playback_tx_id: string; method: PlaybackPhysicalSilenceMethod };
}

export type PlaybackControlEvent = PlaybackStopAcceptedEvent | PlaybackPhysicalSilenceEvent;

/** The minimal surface both the UDS client and the console's mock share. */
export interface PlaybackControlBackend {
  status(): Promise<PlaybackControlStatus>;
  explicitStop(reason?: string): Promise<StopReceipt>;
}

const NS_PATTERN = /^[0-9]{1,20}$/;

const isRecord = (value: unknown): value is Record<string, unknown> =>
  typeof value === "object" && value !== null && !Array.isArray(value);

const isNonEmpty = (value: unknown): value is string =>
  typeof value === "string" && value.length > 0;

const isNonNegInt = (value: unknown): value is number =>
  typeof value === "number" && Number.isSafeInteger(value) && value >= 0;

const isNs = (value: unknown): value is MonotonicNs =>
  typeof value === "string" && NS_PATTERN.test(value);

function oneOf<T extends string>(values: readonly T[], value: unknown): value is T {
  return typeof value === "string" && (values as readonly string[]).includes(value);
}

function requireNonEmptyString(value: unknown, field: string): string {
  if (!isNonEmpty(value)) throw new PlaybackControlError("INVALID_ARGUMENT", `${field} required`);
  return value;
}

function requireNs(value: unknown, field: string): MonotonicNs {
  if (!isNs(value)) throw new PlaybackControlError("INVALID_ARGUMENT", `${field} must be a decimal string`);
  return value;
}

function requireNonNegInt(value: unknown, field: string): number {
  if (!isNonNegInt(value)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", `${field} must be a non-negative safe integer`);
  }
  return value;
}

/** Strict three-field parser for the frozen StopReceipt shape. */
export function parseStopReceipt(value: unknown): StopReceipt {
  if (!isRecord(value)) throw new PlaybackControlError("INVALID_ARGUMENT", "StopReceipt must be an object");
  const keys = Object.keys(value).sort();
  const expected = ["accepted_ns", "playback_tx_id", "submitted_frontier"];
  if (keys.length !== expected.length || keys.some((key, index) => key !== expected[index])) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "StopReceipt must contain exactly playback_tx_id, accepted_ns, submitted_frontier");
  }
  if (!isNonEmpty(value.playback_tx_id)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "StopReceipt.playback_tx_id must be a non-empty string");
  }
  if (!isNs(value.accepted_ns)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "StopReceipt.accepted_ns must be a 1-20 digit decimal string");
  }
  if (!isNonNegInt(value.submitted_frontier)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "StopReceipt.submitted_frontier must be a non-negative safe integer");
  }
  return {
    playback_tx_id: value.playback_tx_id,
    accepted_ns: value.accepted_ns,
    submitted_frontier: value.submitted_frontier,
  };
}

export function parsePlaybackPhysicalSilence(value: unknown): PlaybackPhysicalSilence {
  if (!isRecord(value)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "physical_silence must be an object");
  }
  const playback_tx_id = requireNonEmptyString(value.playback_tx_id, "physical_silence.playback_tx_id");
  if (!oneOf(PHYSICAL_SILENCE_METHODS, value.method)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "physical_silence.method invalid");
  }
  const method = value.method;
  const observed_ns = requireNs(value.observed_ns, "physical_silence.observed_ns");
  const drain_complete_ns = requireNs(value.drain_complete_ns, "physical_silence.drain_complete_ns");
  const discarded_unwritten = requireNonNegInt(value.discarded_unwritten, "physical_silence.discarded_unwritten");
  const drain_zero_frames = requireNonNegInt(value.drain_zero_frames, "physical_silence.drain_zero_frames");
  const submitted_frames = requireNonNegInt(value.submitted_frames, "physical_silence.submitted_frames");
  const written_frames = requireNonNegInt(value.written_frames, "physical_silence.written_frames");
  const discarded_stale_frames = requireNonNegInt(value.discarded_stale_frames, "physical_silence.discarded_stale_frames");
  if (typeof value.ledger_identity_ok !== "boolean") {
    throw new PlaybackControlError("INVALID_ARGUMENT", "physical_silence.ledger_identity_ok must be boolean");
  }
  return {
    playback_tx_id,
    method,
    observed_ns,
    drain_complete_ns,
    discarded_unwritten,
    drain_zero_frames,
    submitted_frames,
    written_frames,
    discarded_stale_frames,
    ledger_identity_ok: value.ledger_identity_ok,
  };
}

export function parsePlaybackControlStatus(value: unknown): PlaybackControlStatus {
  if (!isRecord(value)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status must be an object");
  }
  if (typeof value.has_session !== "boolean" || typeof value.playing !== "boolean") {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status booleans missing");
  }
  if (!isNonEmpty(value.playback_tx_id) && value.has_session) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status playback_tx_id required");
  }
  if (typeof value.playback_tx_id !== "string") {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status playback_tx_id must be string");
  }
  if (typeof value.session_id !== "string") {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status session_id must be string");
  }
  if (!isNonNegInt(value.epoch)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status epoch invalid");
  }
  if (!oneOf(AEC_HEALTH_VALUES, value.aec_health)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status aec_health invalid");
  }
  if (!oneOf(NEAR_END_VALUES, value.near_end)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status near_end invalid");
  }
  if (typeof value.reference_gap !== "boolean" || !isNonNegInt(value.reverse_generation)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status reference fields invalid");
  }
  if (!oneOf(BARGE_IN_REASON_VALUES, value.gate_reason)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status gate_reason invalid");
  }
  if (typeof value.last_interrupt !== "boolean") {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status last_interrupt invalid");
  }
  if (!oneOf(BARGE_IN_STATE_VALUES, value.barge_in_state)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status barge_in_state invalid");
  }
  if (!isRecord(value.reason_counts)) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status reason_counts must be an object");
  }
  const reasonCounts = {} as BargeInReasonCounts;
  const reasonKeys = Object.keys(value.reason_counts).sort();
  const expectedReasonKeys = [...BARGE_IN_REASON_VALUES].sort();
  if (reasonKeys.length !== expectedReasonKeys.length ||
      reasonKeys.some((key, index) => key !== expectedReasonKeys[index])) {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status reason_counts keys must be the nine BargeInReason values");
  }
  for (const reason of BARGE_IN_REASON_VALUES) {
    reasonCounts[reason] = requireNonNegInt(
      value.reason_counts[reason], `playback status reason_counts.${reason}`);
  }
  if (value.last_stop_source !== null && typeof value.last_stop_source !== "string") {
    throw new PlaybackControlError("INVALID_ARGUMENT", "playback status last_stop_source invalid");
  }
  return {
    has_session: value.has_session,
    playing: value.playing,
    playback_tx_id: value.playback_tx_id,
    session_id: value.session_id,
    epoch: value.epoch,
    aec_health: value.aec_health,
    near_end: value.near_end,
    reference_gap: value.reference_gap,
    reverse_generation: value.reverse_generation,
    gate_reason: value.gate_reason,
    last_interrupt: value.last_interrupt,
    barge_in_state: value.barge_in_state,
    reason_counts: reasonCounts,
    stop_receipt: value.stop_receipt === null ? null : parseStopReceipt(value.stop_receipt),
    physical_silence: value.physical_silence === null
      ? null : parsePlaybackPhysicalSilence(value.physical_silence),
    last_stop_source: value.last_stop_source,
  };
}

/** Validates a control-plane event against the frozen envelope + payload shape. */
export function parsePlaybackEvent(value: unknown): PlaybackControlEvent {
  if (!isRecord(value)) throw new PlaybackControlError("INVALID_ARGUMENT", "event must be an object");
  if (value.protocol_version !== "0.3") throw new PlaybackControlError("INVALID_ARGUMENT", "event protocol_version must be 0.3");
  const event_id = requireNonEmptyString(value.event_id, "event.event_id");
  const correlation_id = requireNonEmptyString(value.correlation_id, "event.correlation_id");
  const session_id = requireNonEmptyString(value.session_id, "event.session_id");
  const epoch = requireNonNegInt(value.epoch, "event.epoch");
  const monotonic_timestamp_ns = requireNs(value.monotonic_timestamp_ns, "event.monotonic_timestamp_ns");
  if (!isRecord(value.payload)) throw new PlaybackControlError("INVALID_ARGUMENT", "event payload must be an object");
  const payload = value.payload;
  if (value.type === "playback.stop_accepted") {
    const keys = Object.keys(payload).sort();
    if (keys.length !== 2 || keys[0] !== "playback_tx_id" || keys[1] !== "submitted_frontier") {
      throw new PlaybackControlError("INVALID_ARGUMENT", "playback.stop_accepted payload must be playback_tx_id + submitted_frontier");
    }
    const payload_tx = requireNonEmptyString(payload.playback_tx_id, "playback.stop_accepted.playback_tx_id");
    const payload_frontier = requireNonNegInt(payload.submitted_frontier, "playback.stop_accepted.submitted_frontier");
    return {
      protocol_version: "0.3",
      event_id,
      correlation_id,
      session_id,
      epoch,
      monotonic_timestamp_ns,
      type: "playback.stop_accepted",
      payload: { playback_tx_id: payload_tx, submitted_frontier: payload_frontier },
    };
  }
  if (value.type === "playback.physical_silence") {
    const keys = Object.keys(payload).sort();
    if (keys.length !== 2 || keys[0] !== "method" || keys[1] !== "playback_tx_id") {
      throw new PlaybackControlError("INVALID_ARGUMENT", "playback.physical_silence payload must be playback_tx_id + method");
    }
    const payload_tx = requireNonEmptyString(payload.playback_tx_id, "playback.physical_silence.playback_tx_id");
    if (!oneOf(PHYSICAL_SILENCE_METHODS, payload.method)) {
      throw new PlaybackControlError("INVALID_ARGUMENT", "playback.physical_silence payload fields invalid");
    }
    return {
      protocol_version: "0.3",
      event_id,
      correlation_id,
      session_id,
      epoch,
      monotonic_timestamp_ns,
      type: "playback.physical_silence",
      payload: { playback_tx_id: payload_tx, method: payload.method },
    };
  }
  throw new PlaybackControlError("INVALID_ARGUMENT", `unsupported playback event type: ${String(value.type)}`);
}
