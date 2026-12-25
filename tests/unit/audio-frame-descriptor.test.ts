import assert from "node:assert/strict";
import { test } from "node:test";

import { validateAudioFrameDescriptor, type AudioFrameDescriptor } from "../../src/audio/frame.ts";

const valid: AudioFrameDescriptor = {
  protocol_version: "0.3",
  event_id: "e1",
  correlation_id: "c1",
  session_id: "s1",
  epoch: 0,
  monotonic_timestamp_ns: "123456789",
  source_id: "mic",
  generation: 2,
  sequence: 7,
  start_sample: 3360,
  end_sample: 3840,
  sample_rate: 16000,
  channels: 1,
  format: "s16le",
  discontinuity: false,
  buffer_ref: { ring_id: "capture-1", offset: 0, length: 960 },
};

test("accepts a schema-conformant descriptor", () => {
  const result = validateAudioFrameDescriptor(valid);
  assert.equal(result.ok, true, result.errors.join("; "));
});

test("rejects a missing required field", () => {
  const bad = { ...valid } as Record<string, unknown>;
  delete bad.buffer_ref;
  const result = validateAudioFrameDescriptor(bad);
  assert.equal(result.ok, false);
  assert.ok(result.errors.some((e) => e.includes("buffer_ref")));
});

test("rejects PCM smuggled into the descriptor", () => {
  const result = validateAudioFrameDescriptor({ ...valid, data: new Uint8Array(4) });
  assert.equal(result.ok, false);
  assert.ok(result.errors.some((e) => e.includes("data")));
});

test("rejects bad format, sample_rate and buffer_ref", () => {
  assert.equal(validateAudioFrameDescriptor({ ...valid, format: "u8" }).ok, false);
  assert.equal(validateAudioFrameDescriptor({ ...valid, sample_rate: 7999 }).ok, false);
  assert.equal(
    validateAudioFrameDescriptor({ ...valid, buffer_ref: { ring_id: "", offset: -1, length: 0 } }).ok,
    false,
  );
});
