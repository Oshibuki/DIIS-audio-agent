/**
 * TTS conformance suite (P5-V1, issue #56). Every exported assertion runs
 * unchanged against the P2 MockTtsProvider and against the real
 * TtsServiceProvider ↔ diis-tts-ltvox-service child process (Fake engine).
 * Only publicly observable behaviour is asserted: method results, event
 * ordering/counts/identity fields, and epoch fencing (docs/03, docs/20).
 */
import assert from "node:assert/strict";

import type {
  AudioFormat,
  OpenOptions,
  TTSProvider,
  TtsEvent,
  TtsSegment,
  TtsVoice,
} from "../../schemas/diis-v0.3.schema.ts";
import { PCM16K } from "../../src/testing/mocks/support.ts";
import { drain } from "./_helpers.ts";

export type TtsOpenOptions = OpenOptions & { voice: TtsVoice; format: AudioFormat };

/** Fresh options per call: every session needs its own AbortController. */
export function ttsOpen(over: Partial<TtsOpenOptions> = {}): TtsOpenOptions {
  return {
    session_id: "tts-con",
    epoch: 1,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: PCM16K,
    ...over,
  };
}

function delay(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

async function waitFor(cond: () => boolean, ms: number, label: string): Promise<void> {
  const deadline = Date.now() + ms;
  while (!cond()) {
    if (Date.now() > deadline) throw new Error(`timeout waiting for ${label}`);
    await delay(10);
  }
}

/**
 * Every audio event must carry the segment identity verbatim and a dense
 * chunk_index; returns the audio count.
 */
function assertAudioChain(
  events: readonly TtsEvent[],
  expect: { segment_id: string; revision: number; format: AudioFormat; epoch: number },
): number {
  let chunk = 0;
  for (const event of events) {
    if (event.type !== "audio") continue;
    assert.equal(event.epoch, expect.epoch, "audio epoch equals open epoch");
    assert.equal(event.segment_id, expect.segment_id, "audio segment_id matches request");
    assert.equal(event.revision, expect.revision, "audio revision matches request");
    assert.equal(event.chunk_index, chunk, "chunk_index is dense from 0");
    assert.deepEqual(event.format, expect.format, "audio format equals negotiated open format");
    assert.ok(event.data instanceof Uint8Array, "audio data is Uint8Array");
    assert.ok(event.data.byteLength > 0, "audio chunk is non-empty");
    assert.equal(event.data.byteLength % 2, 0, "s16le sample frames are even-byte");
    chunk += 1;
  }
  assert.ok(chunk >= 1, "at least one audio chunk was produced");
  return chunk;
}

/** TEST-CON-001: capability fields that Mock and the real client must share. */
export async function ttsCapabilitiesContract(provider: TTSProvider): Promise<void> {
  const caps = provider.capabilities();
  assert.equal(provider.kind, "tts");
  assert.equal(caps.kind, "tts");
  assert.equal(caps.protocol_version, "0.3");
  assert.ok(caps.provider_id.length > 0, "provider_id is set");
  assert.equal(caps.location, "local");
  assert.equal(caps.streaming, "yes");
  assert.equal(caps.cancellation, "yes");
  assert.equal(caps.revision, "yes");
  assert.equal(caps.session_resume, "no");
  assert.equal(caps.partial_results, "no");
  assert.deepEqual(caps.input_formats, [], "TTS consumes no audio input");
  assert.equal((await provider.health(new AbortController().signal)).ok, true);
}

/**
 * Final segment happy path: chunked audio then exactly one segment_done, in
 * order, with no error events; end() closes the stream without extra events.
 */
export async function ttsSingleFinalSegment(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<number> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await session.speak({ segment_id: "seg-final", revision: 1, text: "你好，DIIS。", final: true });
    await waitFor(() => seen.some((event) => event.type === "segment_done"), 10_000, "segment_done");
    const doneAt = seen.findIndex((event) => event.type === "segment_done");
    const done = seen[doneAt];
    assert.ok(
      done !== undefined && done.type === "segment_done" && done.segment_id === "seg-final" &&
        done.revision === 1 && done.epoch === open.epoch,
      "segment_done carries segment_id/revision/epoch",
    );
    assert.ok(doneAt >= 1, "audio chunks precede segment_done");
    for (let i = 0; i < doneAt; i += 1) assert.equal(seen[i]!.type, "audio", "pre-done events are audio");
    const audioCount = assertAudioChain(seen.slice(0, doneAt), {
      segment_id: "seg-final",
      revision: 1,
      format: open.format,
      epoch: open.epoch,
    });
    assert.equal(seen.filter((event) => event.type === "error").length, 0, "no error events");
    await session.end();
    await consumed;
    assert.equal(seen.filter((event) => event.type === "segment_done").length, 1,
      "exactly one segment_done overall");
    return audioCount;
  } finally {
    await session.close();
  }
}

/** final=false streams audio but must never emit segment_done (docs/20 §final). */
export async function ttsFinalFalseNeverDone(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await session.speak({ segment_id: "seg-prefix", revision: 1, text: "还没说完的前缀。", final: false });
    await waitFor(() => seen.some((event) => event.type === "audio"), 10_000, "first audio chunk");
    await delay(200);
    assertAudioChain(seen, {
      segment_id: "seg-prefix",
      revision: 1,
      format: open.format,
      epoch: open.epoch,
    });
    assert.equal(seen.filter((event) => event.type === "segment_done").length, 0,
      "final=false never yields segment_done");
    assert.equal(seen.filter((event) => event.type === "error").length, 0, "no error events");
  } finally {
    await session.cancel("conformance-done");
    await consumed;
  }
}

/** TEST-CON-007: cancel is idempotent and leaves zero unconsumed events. */
export async function ttsCancellation(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const session = await provider.open(ttsOpen(over));
  await session.speak({ segment_id: "g", revision: 1, text: "你好", final: true });
  await session.cancel("x");
  await session.cancel("x");
  assert.deepEqual(await drain(session.events()), [], "cancel drops every pending event");
  await session.close();
}

/** close() is idempotent, resolves, and yields no events or errors. */
export async function ttsCloseIdempotent(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const session = await provider.open(ttsOpen(over));
  await session.close();
  await session.close();
  assert.deepEqual(await drain(session.events()), []);
}

/**
 * Read the frozen error code off either rejection shape: the real client throws
 * `TtsControlError` (carries `code`), the P2 Mock throws `Error("CODE: …")`.
 */
export function rejectCode(error: unknown): string {
  const code = (error as { code?: unknown }).code;
  if (typeof code === "string") return code;
  const message = error instanceof Error ? error.message : String(error);
  return message.split(":")[0] ?? "";
}

function audioOf(events: readonly TtsEvent[], segmentId: string, revision: number): number {
  return events.filter((event) => event.type === "audio" && event.segment_id === segmentId &&
    event.revision === revision).length;
}

function doneOf(events: readonly TtsEvent[], segmentId: string, revision: number): number {
  return events.filter((event) => event.type === "segment_done" && event.segment_id === segmentId &&
    event.revision === revision).length;
}

function firstIndexOf(events: readonly TtsEvent[], segmentId: string): number {
  return events.findIndex((event) => "segment_id" in event && event.segment_id === segmentId);
}

function errorsOf(events: readonly TtsEvent[]): number {
  return events.filter((event) => event.type === "error").length;
}

/**
 * Filler that keeps the single worker busy: the queueing burst is issued in one
 * synchronous block, so a few dozen chunks already guarantee the holder is still
 * synthesizing while the replaced snapshot is submitted.
 */
const HOLDER_TEXT = "长".repeat(400);

/**
 * TEST-TTS-003 (E3) · 段队列：多段按到达序串行合成，各段 segment_done 只对应
 * 其最新有效 revision 且 final=true；每段事件序列 `audio* → segment_done?`
 * 无重复、无交错（按 segment_id 隔离）。
 */
export async function ttsSegmentQueueFifo(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await Promise.all([
      session.speak({ segment_id: "queue-a", revision: 1, text: "第一段。", final: true }),
      session.speak({ segment_id: "queue-b", revision: 1, text: "第二段。", final: true }),
      session.speak({ segment_id: "queue-c", revision: 1, text: "第三段。", final: true }),
    ]);
    await waitFor(
      () => seen.filter((event) => event.type === "segment_done").length === 3,
      20_000,
      "three segment_done",
    );
    // Arrival order, one contiguous block per segment, nothing interleaved.
    const order = ["queue-a", "queue-b", "queue-c"] as const;
    let cursor = 0;
    for (const segmentId of order) {
      const start = cursor;
      while (cursor < seen.length && "segment_id" in seen[cursor]! &&
        (seen[cursor] as { segment_id: string }).segment_id === segmentId) {
        cursor += 1;
      }
      assert.ok(cursor > start, `${segmentId} owns at least one event`);
      const block = seen.slice(start, cursor);
      assertAudioChain(block, { segment_id: segmentId, revision: 1, format: open.format, epoch: open.epoch });
      assert.equal(block.at(-1)?.type, "segment_done", `${segmentId} ends with its terminal`);
      assert.equal(
        block.filter((event) => event.type === "segment_done").length,
        1,
        `${segmentId} has exactly one segment_done`,
      );
    }
    assert.equal(cursor, seen.length, "every event belongs to exactly one segment block");
    assert.equal(errorsOf(seen), 0, "queueing never invents an error event");
  } finally {
    await session.close();
    await consumed;
  }
}

/**
 * TEST-TTS-003 (E3) · 段未提交前发新 revision：旧 revision 的音频提交数 = 0，
 * 新 revision 正常产出并以其收尾（docs/20 §提交语义统一性说明）。
 */
export async function ttsRevisionReplaceBeforeAudio(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    // Burst: the holder keeps the single worker busy, so "draft" is still queued
    // (no audio committed) when revision 2 replaces revision 1.
    await Promise.all([
      session.speak({ segment_id: "holder", revision: 1, text: HOLDER_TEXT, final: true }),
      session.speak({ segment_id: "draft", revision: 1, text: "被替换的旧草稿。", final: true }),
      session.speak({ segment_id: "draft", revision: 2, text: "最终的新草稿。", final: true }),
    ]);
    await waitFor(() => doneOf(seen, "draft", 2) === 1, 30_000, "draft segment_done(rev=2)");
    assert.equal(audioOf(seen, "draft", 1), 0, "old revision commits zero audio");
    assert.equal(doneOf(seen, "draft", 1), 0, "old revision never finalizes");
    assertAudioChain(
      seen.filter((event) => "segment_id" in event && event.segment_id === "draft"),
      { segment_id: "draft", revision: 2, format: open.format, epoch: open.epoch },
    );
    assert.equal(errorsOf(seen), 0, "replacement never pollutes the stream with error");
    await waitFor(() => doneOf(seen, "holder", 1) === 1, 30_000, "holder segment_done");
    assertAudioChain(
      seen.filter((event) => "segment_id" in event && event.segment_id === "holder"),
      { segment_id: "holder", revision: 1, format: open.format, epoch: open.epoch },
    );
    assert.ok(
      firstIndexOf(seen, "holder") < firstIndexOf(seen, "draft"),
      "single worker keeps arrival order",
    );
  } finally {
    await session.close();
    await consumed;
  }
}

/**
 * TEST-TTS-003 (E3) · 已发出 audio 后 revision+1：speak reject
 * `INVALID_ARGUMENT`，session 不崩、不发 error 事件、此前已发音频不回滚，
 * 旧 revision 照常收尾。
 */
export async function ttsRevisionRejectedAfterAudio(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await session.speak({ segment_id: "live", revision: 1, text: "已经开始播放的文本。", final: true });
    await waitFor(() => audioOf(seen, "live", 1) >= 1, 10_000, "first audio chunk");
    const delivered = seen.length;
    await assert.rejects(
      () => session.speak({ segment_id: "live", revision: 2, text: "迟到的改写。", final: true }),
      (error: unknown) => rejectCode(error) === "INVALID_ARGUMENT",
      "revision+1 after audio rejects INVALID_ARGUMENT",
    );
    assert.equal(errorsOf(seen), 0, "no error event follows a parameter reject");
    await waitFor(() => doneOf(seen, "live", 1) === 1, 10_000, "live segment_done(rev=1)");
    assert.ok(seen.length >= delivered, "already emitted audio is never rolled back");
    assert.ok(audioOf(seen, "live", 1) >= 1, "revision 1 audio survives");
    assert.equal(doneOf(seen, "live", 2), 0, "rejected revision never finalizes");
    // Session still healthy: a brand-new segment synthesizes.
    await session.speak({ segment_id: "next", revision: 1, text: "下一段。", final: true });
    await waitFor(() => doneOf(seen, "next", 1) === 1, 10_000, "next segment_done");
    assert.equal(errorsOf(seen), 0, "session never entered FAILED");
  } finally {
    await session.close();
    await consumed;
  }
}

/** 同号 / 倒退 revision 一律 reject，且不影响已接受的队列。 */
export async function ttsRevisionMonotonicReject(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await Promise.all([
      session.speak({ segment_id: "holder", revision: 1, text: HOLDER_TEXT, final: true }),
      session.speak({ segment_id: "plan", revision: 3, text: "第三版。", final: true }),
    ]);
    for (const revision of [3, 2]) {
      await assert.rejects(
        () => session.speak({ segment_id: "plan", revision, text: `第${revision}版重试。`, final: true }),
        (error: unknown) => rejectCode(error) === "INVALID_ARGUMENT",
        `revision ${revision} must not reuse or regress`,
      );
    }
    assert.equal(errorsOf(seen), 0, "rejects stay on the Promise, not the stream");
    await waitFor(() => doneOf(seen, "plan", 3) === 1, 30_000, "plan segment_done(rev=3)");
    assert.equal(audioOf(seen, "plan", 2), 0, "rejected snapshots produced nothing");
  } finally {
    await session.close();
    await consumed;
  }
}

/** `end()` 关闭提交窗口：新段 reject INVALID_ARGUMENT；`end()` 幂等。 */
export async function ttsEndClosesSubmitWindow(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await session.speak({ segment_id: "spoken", revision: 1, text: "窗口内的一段。", final: true });
    await waitFor(() => doneOf(seen, "spoken", 1) === 1, 10_000, "spoken segment_done");
    await session.end();
    await session.end(); // idempotent
    assert.equal(errorsOf(seen), 0, "end() itself emits no error");
    await assert.rejects(
      () => session.speak({ segment_id: "late", revision: 1, text: "窗口外的一段。", final: true }),
      (error: unknown) => rejectCode(error) === "INVALID_ARGUMENT",
      "speak after end rejects INVALID_ARGUMENT",
    );
    assert.equal(audioOf(seen, "late", 1), 0, "rejected late segment produced nothing");
  } finally {
    await session.close();
    await consumed;
  }
}

/**
 * speak 边界的参数校验：空文本 / 空 segment_id / revision<1 / 声线标签
 * （DEC-P5-001 唯一拒绝正则）全部 reject INVALID_ARGUMENT，事件流零污染，
 * session 之后仍可正常合成。
 */
export async function ttsSpeakParameterValidation(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const open = ttsOpen(over);
  const session = await provider.open(open);
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  const invalid: TtsSegment[] = [
    { segment_id: "p", revision: 1, text: "", final: true },
    { segment_id: "", revision: 1, text: "无 id", final: true },
    { segment_id: "p", revision: 1.5, text: "非整数 revision", final: true },
    { segment_id: "p", revision: 1, text: "[01]抢声线", final: true },
    { segment_id: "p", revision: 1, text: "夹在中间[02]的标签", final: true },
    { segment_id: "p", revision: 1, text: "[03]", final: true },
  ];
  try {
    for (const segment of invalid) {
      await assert.rejects(
        () => session.speak(segment),
        (error: unknown) => rejectCode(error) === "INVALID_ARGUMENT",
        `rejects INVALID_ARGUMENT: ${JSON.stringify(segment)}`,
      );
    }
    // Ordinary brackets are plain text (docs/20 §声线标签拦截).
    assert.equal(errorsOf(seen), 0, "parameter rejects never touch the event stream");
    await session.speak({ segment_id: "p", revision: 1, text: "[提示]普通方括号文本。", final: true });
    await waitFor(() => doneOf(seen, "p", 1) === 1, 10_000, "valid snapshot still synthesizes");
    assert.equal(errorsOf(seen), 0, "session survived every invalid snapshot");
  } finally {
    await session.close();
    await consumed;
  }
}

/** `close()` 在 IDLE / COMPLETE / CANCELLED 等非 GENERATING 态幂等且零事件。 */
export async function ttsCloseIdempotentEveryState(
  provider: TTSProvider,
  over: Partial<TtsOpenOptions> = {},
): Promise<void> {
  const idle = await provider.open(ttsOpen(over));
  try {
    await idle.close();
    await idle.close();
    assert.deepEqual(await drain(idle.events()), [], "close on IDLE yields no events");
  } finally {
    await idle.close();
  }

  const complete = await provider.open(ttsOpen(over));
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of complete.events()) seen.push(event);
  })();
  try {
    await complete.speak({ segment_id: "c", revision: 1, text: "完成一段。", final: true });
    await waitFor(() => doneOf(seen, "c", 1) === 1, 10_000, "c segment_done");
    await complete.close();
    await complete.close();
    await consumed;
    assert.equal(errorsOf(seen), 0, "close after COMPLETE adds no error");
    assert.equal(doneOf(seen, "c", 1), 1, "the committed terminal stays unique");
  } finally {
    await complete.close();
  }

  const cancelled = await provider.open(ttsOpen(over));
  try {
    await cancelled.speak({ segment_id: "x", revision: 1, text: "取消前的一段。", final: true });
    await cancelled.cancel("stop");
    await cancelled.close();
    await cancelled.close();
    assert.deepEqual(await drain(cancelled.events()), [], "cancel then close stays silent");
  } finally {
    await cancelled.close();
  }
}
