/**
 * diis-tts-ltvox-service control-plane messages (docs/20 §控制面协议). The wire
 * format is the P3 length-prefixed JSON frame; PCM never appears here —
 * tts.audio_ready carries byte_length plus the memfd ring reference only.
 */
export type TtsControlMessage = Record<string, unknown> & { type: string; request_id?: number };

/** Byte offsets advertised on tts.ring_ok; identical layout to the ASR plane. */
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

export interface RingOkMessage extends TtsControlMessage, RingLayoutMessage {
  type: "tts.ring_ok";
  ring_bytes: number;
  capacity: number;
  ring_pid: number;
  ring_fd: number;
  generation: number;
  sample_rate: number;
  channels: number;
}

export class TtsControlError extends Error {
  readonly code: string;
  readonly message: string;
  /** Control-plane rejections (UNSUPPORTED/INVALID_ARGUMENT/STALE_EPOCH) are
   * deterministic negotiation failures: retrying the same request cannot work
   * (docs/03 §错误语义, issue-61 open-reject口径). */
  readonly retryable = false;
  constructor(code: string, message: string) {
    super(`${code}: ${message}`);
    this.code = code;
    this.message = message;
  }
}

export const TTS_EVENT_TYPES = [
  "tts.audio_ready",
  "tts.segment_done",
  "tts.error",
  "tts.ended",
] as const;

export function isTtsEvent(message: TtsControlMessage): boolean {
  return (TTS_EVENT_TYPES as readonly string[]).includes(message.type);
}
