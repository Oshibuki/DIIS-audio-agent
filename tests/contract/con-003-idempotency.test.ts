/** TEST-CON-003 Idempotency：重复 100 次副作用计数=1（event_id / create / settle）。 */
import test from "node:test";
import assert from "node:assert/strict";
import { IdempotencyGuard } from "../../src/core/envelope.ts";
import { MemoryDeliveryLedger } from "../../src/core/delivery-ledger.ts";
import { MockAgentProvider } from "../../src/testing/mocks/mock-agent.ts";
import { AGENT_SPEC } from "./_helpers.ts";

test("TEST-CON-003 重复投递同 event_id 100 次副作用计数=1", () => {
  const guard = new IdempotencyGuard<string, number>();
  let sideEffects = 0;
  for (let i = 0; i < 100; i++) {
    guard.run("e1", () => ++sideEffects);
  }
  assert.equal(sideEffects, 1);
  assert.equal(guard.duplicate_count, 99);
});

test("TEST-CON-003 重复 create / settle 副作用仅一次", async () => {
  const agent = new MockAgentProvider();
  let first = "";
  for (let i = 0; i < 100; i++) {
    const r = await agent.create(AGENT_SPEC);
    if (i === 0) first = r.task_id;
    else assert.equal(r.created, false);
    assert.equal(r.task_id, first);
  }
  const ledger = new MemoryDeliveryLedger();
  ledger.record("tx", { segment_id: "g", text: "字", start_sample: 0, end_sample: 100 });
  const r1 = ledger.settle("tx", 100, 100, 0);
  for (let i = 0; i < 100; i++) assert.deepEqual(ledger.settle("tx", 999, 999, 0), r1);
  assert.equal(r1[0]?.state, "HEARD");
});
