/**
 * Shared ASR provider assertions. TEST-CON-001/004/007 run the exact same
 * assertions against the P2 Mock and the real diis-asr-service client.
 */
import assert from "node:assert/strict";

import type { ASRProvider, AsrEvent, AudioFrame } from "../../schemas/diis-v0.3.schema.ts";
import { O0, drain } from "./_helpers.ts";

export type FrameFactory = (index: number) => AudioFrame;

export async function asrInterfaceContract(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  session.claim("u1");
  for (let i = 0; i < 4; i++) session.push(makeFrame(i));
  await session.finalize("u1");
  await session.close();
  assert.equal(session.push(makeFrame(0)), "backpressure", "push after close is refused");

  const events = await drain(session.events());
  const types = events.map((event) => event.type);
  assert.ok(types.includes("partial"), "at least one partial");
  assert.equal(types.at(-1), "final", "final is last");
  assert.equal(types.filter((type) => type === "final").length, 1, "exactly one final");
  const finals = events.filter((event) => event.type === "final");
  assert.ok(finals.length === 1 && finals[0].type === "final" && finals[0].text.length > 0);
  const partials = events.filter((event) => event.type === "partial");
  for (let i = 1; i < partials.length; i++) {
    const previous = partials[i - 1];
    const current = partials[i];
    if (previous.type === "partial" && current.type === "partial") {
      assert.ok(current.revision > previous.revision, "partial revision is monotonic");
    }
  }
}

export async function asrGenerationRange(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  session.claim("u");
  for (let i = 0; i < 3; i++) session.push(makeFrame(i));
  await session.finalize("u");
  await session.close();

  const events = await drain(session.events());
  const ranged = events.filter((event) => event.type === "partial" || event.type === "final");
  assert.ok(ranged.length > 0, "at least one ranged event");
  for (const event of ranged) {
    if (event.type === "partial" || event.type === "final") {
      assert.equal(event.range.generation, makeFrame(0).generation);
      assert.equal(event.range.source_id, makeFrame(0).source_id);
      assert.equal(event.range.start_sample, 0);
      assert.ok(event.range.end_sample > 0);
    }
  }
}

export async function asrCancellation(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  session.claim("u");
  session.push(makeFrame(0));
  await session.cancel("x");
  await session.cancel("x");
  assert.equal(session.push(makeFrame(1)), "backpressure");
  assert.equal((await drain(session.events())).length, 0);
}

/** TEST-ASR-005: sequential claims keep every event on its own utterance. */
export async function asrClaimOwnership(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  for (const [utterance, offset] of [["u1", 0], ["u2", 2]] as const) {
    session.claim(utterance);
    for (let i = 0; i < 2; i++) session.push(makeFrame(offset + i));
    await session.finalize(utterance);
  }
  await session.close();

  const events = await drain(session.events());
  const ids = events.flatMap((event) =>
    event.type === "partial" || event.type === "final" ? [event.utterance_id] : [],
  );
  assert.ok(ids.length > 0, "events were produced");
  const firstU2 = ids.indexOf("u2");
  assert.ok(firstU2 > 0, "u2 events follow u1 events");
  assert.ok(ids.slice(0, firstU2).every((id) => id === "u1"), "no u2 event before the u2 claim");
  assert.ok(ids.slice(firstU2).every((id) => id === "u2"), "no u1 event after the u2 claim");
  for (const utterance of ["u1", "u2"]) {
    const finals = events.filter((event) => event.type === "final" && event.utterance_id === utterance);
    assert.equal(finals.length, 1, `${utterance} has exactly one final`);
  }
  assert.equal(events.filter((event) => event.type === "error").length, 0, "no error alongside final");
}

/** TEST-ASR-007: release stops the utterance and is idempotent. */
export async function asrRelease(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  session.claim("u1");
  session.push(makeFrame(0));
  session.push(makeFrame(1));
  session.release("u1");
  session.release("u1");
  session.push(makeFrame(2));
  session.push(makeFrame(3));
  await session.close();

  const events = await drain(session.events());
  assert.ok(events.length > 0, "pre-release partials are preserved");
  assert.ok(events.every((event) => event.type === "partial" && event.utterance_id === "u1"),
    "no event after release");
  assert.equal(events.filter((event) => event.type === "final").length, 0);
}

/** TEST-ASR-008: reset drops residual text before the next utterance. */
export async function asrReset(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  session.claim("u1");
  session.push(makeFrame(0));
  session.push(makeFrame(1));
  await session.finalize("u1");
  await session.reset();
  session.claim("u2");
  session.push(makeFrame(2));
  await session.finalize("u2");
  await session.close();

  const events = await drain(session.events());
  assert.ok(events.length > 0, "post-reset events were produced");
  assert.ok(events.every((event) => event.type === "error" || event.utterance_id === "u2"),
    "no residual u1 event after reset");
  const finals = events.filter((event) => event.type === "final");
  assert.equal(finals.length, 1, "exactly one post-reset final");
  assert.ok(finals[0].type === "final" && finals[0].utterance_id === "u2");
}

/** Prime pre-roll: the first event after claim starts at the first primed frame. */
export async function asrPrimePreRoll(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  const pre = [makeFrame(0), makeFrame(1), makeFrame(2)];
  session.prime(pre);
  session.claim("u");
  session.push(makeFrame(3));
  await session.finalize("u");
  await session.close();

  const events = await drain(session.events());
  const ranged = events.filter((event) => event.type === "partial" || event.type === "final");
  assert.ok(ranged.length > 0, "ranged events were produced");
  for (const event of ranged) {
    if (event.type === "partial" || event.type === "final") {
      assert.equal(event.range.start_sample, pre[0].start_sample, "range starts at the first pre-roll frame");
    }
  }
}

/** The pre-roll window is capped by samples (2 s @16 kHz), not only by frame count. */
export async function asrPrimeSampleCap(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  const pre = Array.from({ length: 200 }, (_, i) => makeFrame(i));
  session.prime(pre);
  session.claim("u");
  session.push(makeFrame(200));
  await session.finalize("u");
  await session.close();

  const samplesPerFrame = pre[0].data.byteLength / 2;
  const expectedStart = Math.max(0, 200 * samplesPerFrame - 32000);
  const events = await drain(session.events());
  const first = events.find((event) => event.type === "partial" || event.type === "final");
  assert.ok(first && (first.type === "partial" || first.type === "final"), "ranged event was produced");
  assert.equal(first.range.start_sample, expectedStart, "pre-roll keeps only the most recent 32000 samples");
}

/** TEST-ASR-006: finalize returns a TIMEOUT error within 3 s ±0.5 s and never a late final. */
export async function asrFinalizeTimeout(provider: ASRProvider, makeFrame: FrameFactory): Promise<void> {
  const session = await provider.open(O0);
  session.claim("timeout");
  session.push(makeFrame(0));
  const started = Date.now();
  await session.finalize("timeout");

  const iterator = session.events()[Symbol.asyncIterator]();
  const received: AsrEvent[] = [];
  let terminal: AsrEvent | undefined;
  while (!terminal) {
    const next = await iterator.next();
    if (next.done) break;
    received.push(next.value);
    if (next.value.type === "final" || next.value.type === "error") terminal = next.value;
  }
  const elapsed = Date.now() - started;
  if (!terminal || terminal.type !== "error") throw new Error("finalize timeout did not produce an error");
  assert.equal(terminal.error.code, "TIMEOUT");
  assert.ok(elapsed >= 2500 && elapsed <= 3500, `finalize timeout 3 s ±0.5 s (got ${elapsed} ms)`);
  assert.equal(
    received.filter((event) => event.type === "final" || event.type === "error").length,
    1,
    "exactly one final or error for the claimed utterance",
  );
  assert.equal(received.filter((event) => event.type === "final").length, 0, "no final on timeout");

  const late = await Promise.race([
    iterator.next(),
    new Promise<null>((resolve) => setTimeout(() => resolve(null), 250)),
  ]);
  assert.equal(late, null, "no late final after the timeout");
  await session.close();
}

/** close/cancel are idempotent and silent. */
export async function asrCloseIdempotent(provider: ASRProvider): Promise<void> {
  const session = await provider.open(O0);
  await session.close();
  await session.close();
  await session.cancel("after-close");
  assert.equal((await drain(session.events())).length, 0);
}
