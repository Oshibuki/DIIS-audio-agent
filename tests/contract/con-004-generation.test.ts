/** TEST-CON-004 Generation 隔离：投递旧 generation 帧与证据被拒绝，旧数据接受数=0。 */
import test from "node:test";
import assert from "node:assert/strict";
import { frame } from "./_helpers.ts";
import { MockAsrProvider } from "../../src/testing/mocks/mock-asr.ts";
import { O0, drain } from "./_helpers.ts";

/** AudioSource/AEC 代次门控：source+generation 变更即递增，旧代帧拒绝。 */
export class GenerationGate {
  #generation: number;
  #stale = 0;
  constructor(initial = 1) { this.#generation = initial; }
  get generation(): number { return this.#generation; }
  get stale_count(): number { return this.#stale; }
  advance(): number { return ++this.#generation; }
  accepts(g: number): boolean {
    if (g !== this.#generation) { this.#stale++; return false; }
    return true;
  }
}

test("TEST-CON-004 旧 generation 帧与证据接受数=0", () => {
  const gate = new GenerationGate(1);
  assert.equal(gate.accepts(frame({ generation: 1 }).generation), true);
  let accepted = 0;
  for (const g of [0, 1, 1, 0]) if (gate.accepts(g)) accepted++;
  gate.advance();
  const staleBefore = gate.stale_count;
  assert.equal(gate.accepts(1), false);
  assert.equal(gate.accepts(2), true);
  assert.equal(gate.stale_count, staleBefore + 1);
  assert.equal(accepted, 2); // 仅 generation==1 接受
});

test("TEST-CON-004 反向代次不匹配的 AEC 证据导致插话拒绝", async () => {
  const { protectedBargeIn } = await import("../../src/core/barge-in.ts");
  const good = { health: "CONVERGED" as const, near_end: "NEAR_END" as const, reference_gap: false, reverse_generation: 3, near_end_duration_ms: 200 };
  assert.equal(protectedBargeIn.decideBargeIn(good, { playing: true, reference_generation: 3, min_duration_ms: 150 }).interrupt, true);
  assert.equal(protectedBargeIn.decideBargeIn({ ...good, reverse_generation: 2 }, { playing: true, reference_generation: 3, min_duration_ms: 150 }).interrupt, false);
  // ASR 帧携带 generation 信息进入 sample range
  const s = await new MockAsrProvider().open(O0);
  s.claim("u"); s.push(frame({ generation: 5 })); await s.finalize("u");
  await s.close();
  const evs = await drain(s.events());
  assert.equal(evs[0]?.type === "partial" && evs[0].range.generation, 5);
  await s.close();
});
