/** P2.2 故障注入：延迟、超时、丢帧、崩溃、部分结果、慢消费者、连接失败、重复幂等键。 */
import test from "node:test";
import assert from "node:assert/strict";
import { MockAsrProvider } from "../../src/testing/mocks/mock-asr.ts";
import { MockTtsProvider } from "../../src/testing/mocks/mock-tts.ts";
import { MockLlmProvider } from "../../src/testing/mocks/mock-llm.ts";
import { MockRealtimeProvider } from "../../src/testing/mocks/mock-realtime.ts";
import { MockAgentProvider } from "../../src/testing/mocks/mock-agent.ts";
import { O0, TTS_OPEN, AGENT_SPEC, frame, drain } from "./_helpers.ts";

test("故障注入：fail_connect 五类 Provider 均报 UNAVAILABLE", async () => {
  const f = { fail_connect: true };
  await assert.rejects(() => new MockAsrProvider("a", f).open(O0), /UNAVAILABLE/);
  await assert.rejects(() => new MockTtsProvider("t", f).open(TTS_OPEN), /UNAVAILABLE/);
  await assert.rejects(() => new MockRealtimeProvider("r", f).connect(O0), /UNAVAILABLE/);
  const llmErr = await drain(new MockLlmProvider("l", f).generate({ messages: [], timeout_ms: 100 }, O0));
  assert.equal(llmErr[0]?.type, "error");
  await assert.rejects(() => new MockAgentProvider(f).create(AGENT_SPEC), /UNAVAILABLE/);
});

test("故障注入：超时与延迟", async () => {
  const f = { latency_ms: 20, timeout_ms: 5 };
  const err = await drain(new MockLlmProvider("l", f).generate({ messages: [], timeout_ms: 100 }, O0));
  assert.equal(err[0]?.type, "error");
  assert.equal(err[0]?.type === "error" && err[0].error.code, "TIMEOUT");
});

test("故障注入：崩溃（crash_on）", async () => {
  await assert.rejects(() => new MockAsrProvider("a", { crash_on: "open" }).open(O0), /CRASH/);
  const s = await new MockAsrProvider("a", { crash_on: "push" }).open(O0);
  s.claim("u");
  assert.throws(() => s.push(frame()), /CRASH/);
});

test("故障注入：丢帧、部分结果、慢消费者背压、重复幂等键", async () => {
  // drop_rate=1：所有帧被丢弃，返回 backpressure，finalize 无事件
  const drop = await new MockAsrProvider("a", { drop_rate: 1, slow_consumer: true }).open(O0);
  drop.claim("u");
  assert.equal(drop.push(frame()), "backpressure");
  await drop.finalize("u");
  await drop.close();
  assert.deepEqual((await drain(drop.events())).map((e) => e.type), []);

  // partial_results=false：仅产出 final，不产出 partial
  const noPartial = await new MockAsrProvider("a", { partial_results: false }).open(O0);
  noPartial.claim("u"); noPartial.push(frame()); await noPartial.finalize("u");
  await noPartial.close();
  assert.deepEqual((await drain(noPartial.events())).map((e) => e.type), ["final"]);

  const dup = await new MockLlmProvider("l", { duplicate_events: 3 }).generate({ messages: [{ role: "user", content: "x" }], timeout_ms: 100 }, O0);
  assert.equal((await drain(dup)).filter((e) => e.type === "text_delta").length, 6); // 2 段 * 3 重复
});
