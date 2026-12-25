/** TEST-CON-001 Provider Interface 一致性：五类正式 Mock 的方法与事件符合类型契约。 */
import test from "node:test";
import assert from "node:assert/strict";
import { MockAsrProvider } from "../../src/testing/mocks/mock-asr.ts";
import { MockTtsProvider } from "../../src/testing/mocks/mock-tts.ts";
import { MockLlmProvider } from "../../src/testing/mocks/mock-llm.ts";
import { MockRealtimeProvider } from "../../src/testing/mocks/mock-realtime.ts";
import { MockAgentProvider } from "../../src/testing/mocks/mock-agent.ts";
import { PROTOCOL_VERSION } from "../../schemas/diis-v0.3.schema.ts";
import { O0, O1, TTS_OPEN, AGENT_SPEC, frame, drain } from "./_helpers.ts";

test("TEST-CON-001 五类 Provider 接口方法与 capabilities 一致", async () => {
  const asr = new MockAsrProvider();
  const tts = new MockTtsProvider();
  const llm = new MockLlmProvider();
  const rt = new MockRealtimeProvider();
  const agent = new MockAgentProvider();
  for (const p of [asr, tts, llm, rt, agent]) {
    const c = p.capabilities();
    assert.equal(c.protocol_version, PROTOCOL_VERSION);
    assert.deepEqual((await p.health()).ok, true);
  }
  assert.equal(asr.kind, "asr"); assert.equal(tts.kind, "tts");
  assert.equal(llm.kind, "llm"); assert.equal(rt.kind, "realtime"); assert.equal(agent.kind, "agent");

  const s = await asr.open(O0); s.claim("u1"); s.push(frame()); await s.finalize("u1");
  await s.close();
  assert.deepEqual((await drain(s.events())).map((e) => e.type), ["partial", "final"]);

  const ts = await tts.open(TTS_OPEN);
  await ts.speak({ segment_id: "g1", revision: 0, text: "你好", final: true }); await ts.end();
  assert.deepEqual((await drain(ts.events())).map((e) => e.type), ["audio", "segment_done"]);

  const le = await drain(llm.generate({ messages: [{ role: "user", content: "hi" }], timeout_ms: 100 }, O0));
  assert.equal(le.at(-1)?.type, "done");

  const rs = await rt.connect(O1); await rs.sendText("好");
  await rs.close();
  assert.deepEqual((await drain(rs.events())).map((e) => e.type), ["output_transcript", "audio", "turn_idle"]);

  const a = await agent.create(AGENT_SPEC);
  assert.equal(a.created, true);
  await agent.activate(a.task_id);
  assert.equal(agent.state(a.task_id), "AWAITING_APPROVAL");
  await agent.approve(a.task_id, "a1", "accept");
  assert.equal(agent.state(a.task_id), "SUCCEEDED");
});
