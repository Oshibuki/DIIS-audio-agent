/** TEST-CON-007 Cancellation：cancel 后继续注入，零后续事件且幂等。 */
import test from "node:test";
import assert from "node:assert/strict";
import { MockAsrProvider } from "../../src/testing/mocks/mock-asr.ts";
import { MockTtsProvider } from "../../src/testing/mocks/mock-tts.ts";
import { MockRealtimeProvider } from "../../src/testing/mocks/mock-realtime.ts";
import { O0, TTS_OPEN, frame, drain } from "./_helpers.ts";

test("TEST-CON-007 ASR cancel 后零后续事件且 cancel 幂等", async () => {
  const s = await new MockAsrProvider().open(O0);
  s.claim("u"); s.push(frame());
  await s.cancel("x"); await s.cancel("x");
  assert.equal(s.push(frame()), "backpressure");
  assert.equal((await drain(s.events())).length, 0);
});

test("TEST-CON-007 TTS cancel 后零后续块", async () => {
  const s = await new MockTtsProvider().open(TTS_OPEN);
  await s.speak({ segment_id: "g", revision: 0, text: "你好", final: true });
  await s.cancel("x"); await s.cancel("x");
  assert.equal((await drain(s.events())).length, 0);
});

test("TEST-CON-007 Realtime cancel 后零后续事件", async () => {
  const s = await new MockRealtimeProvider().connect(O0);
  await s.cancel("x"); await s.cancel("x");
  await s.sendText("你好");
  assert.equal((await drain(s.events())).length, 0);
});
