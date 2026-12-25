/**
 * diis-asr-service control-plane messages (docs/18, ADR-019). The wire format is
 * the P3 length-prefixed JSON frame; PCM never appears here — `asr.push` only
 * carries integer metadata and the memfd ring reference.
 */
export type AsrControlMessage = Record<string, unknown> & { type: string; request_id?: number };

export interface RingLayoutMessage {
  ctrl_size: number;
  slot_bytes: number;
  seq_offset: number;
  h_generation: number;
  h_sequence: number;
  h_start_sample: number;
  h_end_sample: number;
  h_monotonic_timestamp_ns: number;
  h_sample_rate: number;
  h_channels: number;
  h_format: number;
  h_discontinuity: number;
  h_payload_bytes: number;
  p_payload: number;
  ctrl_write_pos: number;
  ctrl_read_pos: number;
  ctrl_dropped: number;
}

export interface RingOkMessage extends AsrControlMessage, RingLayoutMessage {
  type: "asr.ring_ok";
  ring_bytes: number;
  capacity: number;
  ring_pid: number;
  ring_fd: number;
  source_id: string;
  generation: number;
  sample_rate: number;
  channels: number;
}

export class AsrControlError extends Error {
  readonly code: string;
  readonly message: string;
  constructor(code: string, message: string) {
    super(`${code}: ${message}`);
    this.code = code;
    this.message = message;
  }
}

export const ASR_EVENT_TYPES = ["asr.partial", "asr.final", "asr.error"] as const;

export function isAsrEvent(message: AsrControlMessage): boolean {
  return (ASR_EVENT_TYPES as readonly string[]).includes(message.type);
}
