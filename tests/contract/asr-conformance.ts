/**
 * Shared ASR provider assertions. TEST-CON-001/004/007 run the exact same
 * assertions against the P2 Mock and the real diis-asr-service client.
 */
import assert from "node:assert/strict";

import type { ASRProvider, AudioFrame } from "../../schemas/diis-v0.3.schema.ts";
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
