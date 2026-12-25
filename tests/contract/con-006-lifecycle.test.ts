/** TEST-CON-006 Session Lifecycle：12 类状态机表覆盖 100%，合法与非法转换均验证。 */
import test from "node:test";
import assert from "node:assert/strict";
import { STATE_MACHINE_SPECS, createStateMachines } from "../../src/core/state-machines.ts";
import { protectedBargeIn } from "../../src/core/barge-in.ts";

test("TEST-CON-006 11 张状态机表 + Barge-in 强制规则 = 12 类内核", () => {
  assert.equal(STATE_MACHINE_SPECS.length, 11);
  const machines = createStateMachines();
  assert.equal(machines.size, 11);
  let totalEdges = 0, verifiedEdges = 0;
  for (const spec of STATE_MACHINE_SPECS) {
    const sm = machines.get(spec.name)!;
    const legal = sm.verifyAllLegalTransitions();
    const illegal = sm.verifyExplicitIllegal();
    assert.deepEqual(legal.failures, [], `${spec.name} legal transitions`);
    assert.deepEqual(illegal.failures, [], `${spec.name} explicit illegal transitions`);
    assert.equal(legal.verified, legal.total, `${spec.name} legal 100%`);
    assert.equal(illegal.rejected, illegal.total, `${spec.name} illegal 100%`);
    totalEdges += legal.total; verifiedEdges += legal.verified;
    // 未列出的 (状态, 事件) 组合一律非法：不在表中的事件被拒绝并计数
    const unknownFrom = spec.states[0];
    const target = sm.targetOf(unknownFrom, "__not_in_table__");
    assert.equal(target, undefined);
    const before = sm.illegal_count;
    sm.reset();
    const r = sm.fire("__not_in_table__");
    assert.equal(r.ok, false);
    assert.equal(sm.illegal_count, before + 1);
    assert.equal(sm.state, spec.initial);
  }
  assert.ok(totalEdges > 0 && verifiedEdges === totalEdges);
  // 第 12 类：Barge-in fail-closed 强制规则全拒绝分支
  const good = { health: "CONVERGED" as const, near_end: "NEAR_END" as const, reference_gap: false, reverse_generation: 3, near_end_duration_ms: 200 };
  const ctx = { playing: true, reference_generation: 3, min_duration_ms: 150 };
  assert.equal(protectedBargeIn.decideBargeIn(good, ctx).interrupt, true);
  const bad = [
    { health: "UNAVAILABLE" as const }, { health: "DEGRADED" as const }, { health: "ADAPTING" as const },
    { reference_gap: true }, { near_end: "UNKNOWN" as const }, { near_end: "ECHO_ONLY" as const },
    { near_end: "SILENCE" as const }, { reverse_generation: 2 }, { near_end_duration_ms: 10 },
  ];
  for (const b of bad) {
    assert.equal(protectedBargeIn.decideBargeIn({ ...good, ...b }, ctx).interrupt, false, `must reject ${JSON.stringify(b)}`);
  }
  assert.equal(protectedBargeIn.decideBargeIn(good, { ...ctx, playing: false }).interrupt, false);
});
