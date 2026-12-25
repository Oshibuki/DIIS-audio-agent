/**
 * TEST-ASR-005/007/008 against the P2 Mock. The same assertions run against the
 * real diis-asr-service in asr-real-service.test.ts, so the two implementations
 * share one lifecycle contract.
 */
import test from "node:test";

import { MockAsrProvider } from "../../src/testing/mocks/mock-asr.ts";
import { asrClaimOwnership, asrCloseIdempotent, asrPrimePreRoll, asrPrimeSampleCap, asrRelease, asrReset } from "./asr-conformance.ts";
import { frame } from "./_helpers.ts";

const makeFrame = (index: number) =>
  frame({ sequence: index, start_sample: index * 160, end_sample: (index + 1) * 160 });

const make20msFrame = (index: number) =>
  frame({
    sequence: index,
    start_sample: index * 320,
    end_sample: (index + 1) * 320,
    data: new Uint8Array(640),
  });

test("TEST-ASR-005 Mock：两 utterance 依次 claim，串扰=0", async () => {
  await asrClaimOwnership(new MockAsrProvider(), makeFrame);
});

test("TEST-ASR-007 Mock：release 后该 utterance 不再产出事件", async () => {
  await asrRelease(new MockAsrProvider(), makeFrame);
});

test("TEST-ASR-008 Mock：reset 后新 utterance 无残留文本", async () => {
  await asrReset(new MockAsrProvider(), makeFrame);
});

test("prime 预滚：claim 后首个事件 range 从预滚首帧开始", async () => {
  await asrPrimePreRoll(new MockAsrProvider(), makeFrame);
});

test("prime 预滚按 2 s 采样上限截断（20 ms 帧）", async () => {
  await asrPrimeSampleCap(new MockAsrProvider(), make20msFrame);
});

test("close/cancel 幂等且零后续事件", async () => {
  await asrCloseIdempotent(new MockAsrProvider());
});
