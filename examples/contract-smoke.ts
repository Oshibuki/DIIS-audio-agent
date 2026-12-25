// 运行：node --experimental-strip-types examples/contract-smoke.ts
// 仅验证示例代码自身行为（E3，Mock 范围），不等于任何验收测试 PASS。
import assert from "node:assert/strict";
import { MockAsrProvider } from "./mock-asr-provider.ts";
import { MockTtsProvider } from "./mock-tts-provider.ts";
import { MockLlmProvider } from "./mock-llm-provider.ts";
import { MockRealtimeProvider } from "./mock-realtime-provider.ts";
import { MockAgentProvider } from "./mock-agent-provider.ts";
import { protectedBargeIn } from "./barge-in-gate-example.ts";
import { MemoryDeliveryLedger } from "./delivery-ledger-example.ts";
import { createFallbackPolicy } from "./fallback-policy-example.ts";
import { Switcher } from "./provider-switching-example.ts";
import { PCM16K, PCM24K, caps } from "./_support.ts";
import type { AudioFrame, AecObservation } from "../schemas/diis-v0.3.schema.ts";

const o = { session_id: "s1", epoch: 0, signal: new AbortController().signal };
const frame: AudioFrame = { ...PCM16K, source_id: "mic", generation: 1, sequence: 0, start_sample: 0, end_sample: 160, discontinuity: false, monotonic_timestamp_ns: "1", data: new Uint8Array(320) };
async function drain<T>(it: AsyncIterable<T>) { const a: T[] = []; for await (const x of it) a.push(x); return a; }
const cases: [string, () => Promise<void>][] = [
  ["ASR partial→final 保留 sample range", async () => {
    const s = await new MockAsrProvider().open(o); s.claim("u1"); s.push(frame); await s.finalize("u1"); await s.close();
    const e = await drain(s.events()); assert.deepEqual(e.map((x) => x.type), ["partial", "final"]);
  }],
  ["ASR cancel 后无事件且幂等", async () => {
    const s = await new MockAsrProvider().open(o); s.claim("u"); s.push(frame); await s.cancel("x"); await s.cancel("x");
    assert.equal((await drain(s.events())).length, 0);
  }],
  ["TTS 分段输出", async () => {
    const s = await new MockTtsProvider().open({ ...o, format: PCM24K, voice: { voice_id: "v", language: "zh-CN", rate: 1 } });
    await s.speak({ segment_id: "g1", revision: 0, text: "你好", final: true }); await s.end();
    assert.deepEqual((await drain(s.events())).map((x) => x.type), ["audio", "segment_done"]);
  }],
  ["LLM 取消", async () => {
    const c = new AbortController(); c.abort();
    const e = await drain(new MockLlmProvider().generate({ messages: [], timeout_ms: 100 }, { ...o, signal: c.signal }));
    assert.equal(e[0]?.type, "error");
  }],
  ["Realtime 事件序列", async () => {
    const s = await new MockRealtimeProvider().connect(o); await s.sendText("好"); await s.close();
    assert.deepEqual((await drain(s.events())).map((x) => x.type), ["output_transcript", "audio", "turn_idle"]);
  }],
  ["Agent 幂等与审批拒绝", async () => {
    const a = new MockAgentProvider();
    const spec = { idempotency_key: "k", instruction: "i", timeout_ms: 1000, epoch: 0, policy: { workspace_root: "/nonexistent", allow_shell: true, allow_network: false, allow_write: false, require_approval: ["shell" as const] } };
    const x = await a.create(spec); const y = await a.create(spec);
    assert.equal(y.created, false); assert.equal(x.task_id, y.task_id);
    await a.activate(x.task_id); assert.equal(a.state(x.task_id), "AWAITING_APPROVAL");
    await a.approve(x.task_id, "a1", "decline"); assert.equal(a.state(x.task_id), "CANCELLED");
  }],
  ["Barge-in fail-closed 全部拒绝分支", async () => {
    const good: AecObservation = { health: "CONVERGED", near_end: "NEAR_END", reference_gap: false, reverse_generation: 3, near_end_duration_ms: 200 };
    const c = { playing: true, reference_generation: 3, min_duration_ms: 150 };
    assert.equal(protectedBargeIn.decideBargeIn(good, c).interrupt, true);
    const bad: Partial<AecObservation>[] = [{ health: "UNAVAILABLE" }, { health: "DEGRADED" }, { reference_gap: true }, { near_end: "UNKNOWN" }, { near_end: "ECHO_ONLY" }, { reverse_generation: 2 }, { near_end_duration_ms: 10 }];
    for (const b of bad) assert.equal(protectedBargeIn.decideBargeIn({ ...good, ...b }, c).interrupt, false);
  }],
  ["Delivery 三态与 exactly-once", async () => {
    const l = new MemoryDeliveryLedger();
    [0, 100, 200].forEach((s, i) => l.record("tx", { segment_id: `g${i}`, text: "字", start_sample: s, end_sample: s + 100 }));
    const r = l.settle("tx", 150, 200, 10);
    assert.deepEqual(r.map((x) => x.state), ["HEARD", "UNCERTAIN", "UNHEARD"]);
    assert.equal(l.settle("tx", 999, 999, 0), r);
    l.record("full", { segment_id: "f", text: "字", start_sample: 0, end_sample: 100 });
    assert.equal(l.settle("full", 100, 100, 0)[0]?.state, "HEARD");
  }],
  ["Fallback 不得静默上云", async () => {
    const m = new Map([["local", caps("local", "asr")], ["cloud", caps("cloud", "asr", { location: "cloud" })]]);
    const rule = { kind: "asr" as const, on: ["UNAVAILABLE" as const], chain: ["cloud"], max_attempts: 2, allow_cloud_upload: false };
    const err = { code: "UNAVAILABLE" as const, message: "", retryable: true };
    assert.equal(createFallbackPolicy([rule], m).next("asr", "local", err, []), null);
    assert.equal(createFallbackPolicy([{ ...rule, allow_cloud_upload: true }], m).next("asr", "local", err, []), "cloud");
  }],
  ["Switching 回滚与迟到事件", async () => {
    const sw = new Switcher("realtime", new MockRealtimeProvider("a"));
    const bad = await sw.switchTo(new MockRealtimeProvider("b", true), async () => {});
    assert.equal(bad.state, "ROLLED_BACK"); assert.equal(bad.active, "a"); assert.ok(sw.accepts(0));
    const ok = await sw.switchTo(new MockRealtimeProvider("c"), async () => {});
    assert.equal(ok.state, "COMMITTED"); assert.equal(sw.accepts(0), false);
  }],
];
let failed = 0;
for (const [i, [name, fn]] of cases.entries()) {
  const id = `SMOKE-${String(i + 1).padStart(3, "0")}`;
  try { await fn(); console.log(`PASS ${id} ${name}`); } catch (e) { failed++; console.log(`FAIL ${id} ${name}: ${e}`); }
}
console.log(`total=${cases.length} failed=${failed}`);
process.exitCode = failed ? 1 : 0;
