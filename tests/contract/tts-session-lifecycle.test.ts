/**
 * Path A of the TTS conformance suite (issue #56): the P2 MockTtsProvider must
 * satisfy the same public contract as the real service client. E3 sandbox
 * evidence; no target-device quality claims.
 */
import test from "node:test";

import { MockTtsProvider } from "../../src/testing/mocks/mock-tts.ts";
import {
  ttsCapabilitiesContract,
  ttsOpenNegotiationReject,
  ttsCancellation,
  ttsCancelDuringSynthesisZeroFollowUps,
  ttsCloseIdempotent,
  ttsRevisionAbortNeverCancelsTheSession,
  ttsCloseIdempotentEveryState,
  ttsEndClosesSubmitWindow,
  ttsEndDrainsAcceptedQueue,
  ttsFinalFalseNeverDone,
  ttsRevisionMonotonicReject,
  ttsRevisionRejectedAfterAudio,
  ttsRevisionReplaceBeforeAudio,
  ttsSegmentQueueFifo,
  ttsSingleFinalSegment,
  ttsSpeakParameterValidation,
} from "./tts-conformance.ts";

test("TEST-CON-001 Mock：capabilities/health 契约字段一致", async () => {
  await ttsCapabilitiesContract(new MockTtsProvider());
});

test("TEST-CON-001 Mock：final=true 单段 audio→恰一次 segment_done", async () => {
  await ttsSingleFinalSegment(new MockTtsProvider());
});

test("TEST-CON-001 Mock：language/format 协商非声明值 open 即拒 UNSUPPORTED（review P1-4）", async () => {
  await ttsOpenNegotiationReject(new MockTtsProvider());
});

test("TEST-CON-007 Mock：final=false 从不发 segment_done", async () => {
  await ttsFinalFalseNeverDone(new MockTtsProvider());
});

test("TEST-CON-007 Mock：cancel 幂等且零后续事件", async () => {
  await ttsCancellation(new MockTtsProvider());
});

test("TEST-TTS-005 Mock：合成中 cancel resolve 后零块零事件且无 UNAVAILABLE", async () => {
  await ttsCancelDuringSynthesisZeroFollowUps(new MockTtsProvider());
});

test("TEST-TTS-005 Mock：段内 revision 中止不误触发 session CANCELLED", async () => {
  await ttsRevisionAbortNeverCancelsTheSession(new MockTtsProvider());
});

test("close 幂等且无事件（行为断言补充，非 TEST）", async () => {
  await ttsCloseIdempotent(new MockTtsProvider());
});

test("TEST-TTS-003 Mock：多段排队按到达序串行、各段终态唯一", async () => {
  await ttsSegmentQueueFifo(new MockTtsProvider());
});

test("TEST-TTS-003 Mock：段未提交前替换 revision，旧修订提交数=0", async () => {
  await ttsRevisionReplaceBeforeAudio(new MockTtsProvider());
});

test("TEST-TTS-003 Mock：已发 audio 后 revision+1 拒绝且 session 不崩", async () => {
  await ttsRevisionRejectedAfterAudio(new MockTtsProvider());
});

test("TEST-TTS-003 Mock：同号/倒退 revision 拒绝", async () => {
  await ttsRevisionMonotonicReject(new MockTtsProvider());
});

test("TEST-TTS-003 Mock：end() 关闭提交窗口且幂等", async () => {
  await ttsEndClosesSubmitWindow(new MockTtsProvider());
});

test("DEC-P5-001 Mock：speak 参数校验只 reject Promise（行为断言补充，非 TEST）", async () => {
  await ttsSpeakParameterValidation(new MockTtsProvider());
});

test("TEST-TTS-005 Mock：end() 排空已接受队列后才关闭事件流", async () => {
  await ttsEndDrainsAcceptedQueue(new MockTtsProvider());
});

test("close 在 IDLE/COMPLETE/CANCELLED 态幂等（行为断言补充，非 TEST）", async () => {
  await ttsCloseIdempotentEveryState(new MockTtsProvider());
});
