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
