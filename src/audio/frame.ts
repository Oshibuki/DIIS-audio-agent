/**
 * AudioFrame descriptor (PCM excluded) — mirrors
 * schemas/audio-frame.schema.json. PCM travels through the memfd ring;
 * `buffer_ref` only indexes it (ADR-008).
 */
export interface AudioFrameBufferRef {
  ring_id: string;
  offset: number;
  length: number;
}

export interface AudioFrameDescriptor {
  protocol_version: "0.3";
  event_id: string;
  correlation_id: string;
  session_id: string;
  epoch: number;
  monotonic_timestamp_ns: string;
  source_id: string;
  generation: number;
  sequence: number;
  start_sample: number;
  end_sample: number;
  sample_rate: number;
  channels: number;
  format: "s16le" | "f32le";
  discontinuity: boolean;
  buffer_ref: AudioFrameBufferRef;
}

export interface DescriptorValidation {
  ok: boolean;
  errors: string[];
}

const REQUIRED = [
  "protocol_version",
  "event_id",
  "correlation_id",
  "session_id",
  "epoch",
  "monotonic_timestamp_ns",
  "source_id",
  "generation",
  "sequence",
  "start_sample",
  "end_sample",
  "sample_rate",
  "channels",
  "format",
  "discontinuity",
  "buffer_ref",
] as const;

const isObject = (v: unknown): v is Record<string, unknown> =>
  typeof v === "object" && v !== null && !Array.isArray(v);
const isInt = (v: unknown): v is number => typeof v === "number" && Number.isInteger(v);
const isNonEmpty = (v: unknown): v is string => typeof v === "string" && v.length > 0;

export function validateAudioFrameDescriptor(value: unknown): DescriptorValidation {
  const errors: string[] = [];
  if (!isObject(value)) return { ok: false, errors: ["descriptor must be an object"] };

  for (const key of Object.keys(value)) {
    if (!(REQUIRED as readonly string[]).includes(key)) errors.push(`unexpected field: ${key}`);
  }
  for (const key of REQUIRED) {
    if (!(key in value)) errors.push(`missing field: ${key}`);
  }

  if (value.protocol_version !== "0.3") errors.push("protocol_version must be \"0.3\"");
  for (const key of ["event_id", "correlation_id", "session_id", "source_id"] as const) {
    if (!isNonEmpty(value[key])) errors.push(`${key} must be a non-empty string`);
  }
  for (const key of ["epoch", "generation", "sequence", "start_sample", "end_sample"] as const) {
    if (!isInt(value[key]) || (value[key] as number) < 0) errors.push(`${key} must be an integer >= 0`);
  }
  if (typeof value.monotonic_timestamp_ns !== "string" || !/^[0-9]{1,20}$/.test(value.monotonic_timestamp_ns)) {
    errors.push("monotonic_timestamp_ns must be 1-20 digits");
  }
  if (!isInt(value.sample_rate) || (value.sample_rate as number) < 8000 || (value.sample_rate as number) > 384000) {
    errors.push("sample_rate must be an integer in [8000, 384000]");
  }
  if (!isInt(value.channels) || (value.channels as number) < 1 || (value.channels as number) > 32) {
    errors.push("channels must be an integer in [1, 32]");
  }
  if (value.format !== "s16le" && value.format !== "f32le") errors.push("format must be s16le or f32le");
  if (typeof value.discontinuity !== "boolean") errors.push("discontinuity must be a boolean");

  if (!isObject(value.buffer_ref)) {
    errors.push("buffer_ref must be an object");
  } else {
    const ref = value.buffer_ref;
    for (const key of Object.keys(ref)) {
      if (key !== "ring_id" && key !== "offset" && key !== "length") {
        errors.push(`unexpected buffer_ref field: ${key}`);
      }
    }
    if (!isNonEmpty(ref.ring_id)) errors.push("buffer_ref.ring_id must be a non-empty string");
    if (!isInt(ref.offset) || (ref.offset as number) < 0) errors.push("buffer_ref.offset must be an integer >= 0");
    if (!isInt(ref.length) || (ref.length as number) < 1) errors.push("buffer_ref.length must be an integer >= 1");
  }

  return { ok: errors.length === 0, errors };
}
