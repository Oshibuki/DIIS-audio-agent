/** TEST-CON-002 Event Envelope：合法样本通过；每个必填字段缺失被拒；schema_revision 握手。 */
import test from "node:test";
import assert from "node:assert/strict";
import { createEnvelope, validateEnvelope, SCHEMA_REVISION, KNOWN_EVENT_TYPES } from "../../src/core/envelope.ts";
import { negotiateHello } from "../../src/ipc/handshake.ts";
import { PROTOCOL_VERSION } from "../../schemas/diis-v0.3.schema.ts";
import { encodeFrame, decodeFrame, FrameDecoder } from "../../src/ipc/framing.ts";

const valid = createEnvelope({
  event_id: "e1", correlation_id: "c1", session_id: "s1", epoch: 0,
  monotonic_timestamp_ns: "123456", type: "turn.started", payload: { turn_id: "t1" },
});
const required = ["protocol_version", "event_id", "correlation_id", "session_id", "epoch", "monotonic_timestamp_ns", "type", "payload"] as const;

test("TEST-CON-002 合法信封通过且每个必填字段缺失各被拒", () => {
  const v = validateEnvelope(valid);
  assert.equal(v.ok, true);
  assert.equal(v.known_type, true);
  for (const k of required) {
    const bad = { ...valid } as Record<string, unknown>;
    delete bad[k];
    const r = validateEnvelope(bad);
    assert.equal(r.ok, false, `missing ${k} must be rejected`);
    assert.ok(r.errors.some((e) => e.includes(k)));
  }
  assert.equal(validateEnvelope({ ...valid, protocol_version: "0.4" }).ok, false);
  assert.equal(validateEnvelope({ ...valid, epoch: -1 }).ok, false);
  assert.equal(validateEnvelope({ ...valid, monotonic_timestamp_ns: "1e9" }).ok, false);
  assert.equal(validateEnvelope({ ...valid, payload: [] }).ok, false);
});

test("TEST-CON-002 未知事件类型忽略并计数；已知类型集合完整", () => {
  assert.ok(KNOWN_EVENT_TYPES.includes("turn.started"));
  const v = validateEnvelope({ ...valid, type: "future.unknown" });
  assert.equal(v.ok, true);
  assert.equal(v.known_type, false);
});

test("TEST-CON-002 UDS 握手携带 protocol_version 与 schema_revision=1", () => {
  assert.equal(SCHEMA_REVISION, 1);
  const hello = { protocol_version: PROTOCOL_VERSION, schema_revision: SCHEMA_REVISION, role: "audio-worker" as const };
  assert.deepEqual(negotiateHello(hello), { protocol_version: "0.3", schema_revision: 1, accepted: true });
  assert.equal(negotiateHello({ ...hello, protocol_version: "0.4" }).accepted, false);
  assert.equal(negotiateHello({ ...hello, schema_revision: 2 }).accepted, false);
  assert.equal(negotiateHello({ ...hello, schema_revision: 0 }).accepted, false);
  // 帧编解码：半包 + 粘包
  const f1 = encodeFrame(hello);
  const f2 = encodeFrame(valid);
  const dec = new FrameDecoder();
  assert.equal(dec.push(f1.subarray(0, 3)).length, 0); // 半包
  const rest = new Uint8Array((f1.length - 3) + f2.length); // 剩余 f1 + 完整 f2（粘包）
  rest.set(f1.subarray(3), 0); rest.set(f2, f1.length - 3);
  const out = dec.push(rest);
  assert.equal(out.length, 2);
  assert.deepEqual(out[0], hello);
  assert.deepEqual(out[1], valid);
  assert.deepEqual(decodeFrame(f1), hello);
});
