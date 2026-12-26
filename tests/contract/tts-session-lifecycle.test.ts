/**
 * Path A of the TTS conformance suite (issue #56): the P2 MockTtsProvider must
 * satisfy the same public contract as the real service client. E3 sandbox
 * evidence; no target-device quality claims.
 */
import test from "node:test";

import { MockTtsProvider } from "../../src/testing/mocks/mock-tts.ts";
import {
  ttsCapabilitiesContract,
  ttsCancellation,
  ttsCloseIdempotent,
  ttsFinalFalseNeverDone,
  ttsSingleFinalSegment,
} from "./tts-conformance.ts";

test("TEST-CON-001 Mock：capabilities/health 契约字段一致", async () => {
  await ttsCapabilitiesContract(new MockTtsProvider());
});

test("TEST-CON-001 Mock：final=true 单段 audio→恰一次 segment_done", async () => {
  await ttsSingleFinalSegment(new MockTtsProvider());
});

test("TEST-CON-007 Mock：final=false 从不发 segment_done", async () => {
  await ttsFinalFalseNeverDone(new MockTtsProvider());
});

test("TEST-CON-007 Mock：cancel 幂等且零后续事件", async () => {
  await ttsCancellation(new MockTtsProvider());
});

test("close 幂等且无事件（行为断言补充，非 TEST）", async () => {
  await ttsCloseIdempotent(new MockTtsProvider());
});
