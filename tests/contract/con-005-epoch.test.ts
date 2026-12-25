/** TEST-CON-005 Epoch fencing：切换 epoch 后投递旧 epoch 事件，丢弃并计数，状态变化=0。 */
import test from "node:test";
import assert from "node:assert/strict";
import { EpochFence } from "../../src/core/envelope.ts";
import { MockAsrProvider } from "../../src/testing/mocks/mock-asr.ts";
import { O0, O1, frame, drain } from "./_helpers.ts";

test("TEST-CON-005 旧 epoch 事件丢弃并计数，状态变化=0", () => {
  const fence = new EpochFence(0);
  fence.advance(); // 切换至 epoch=1
  const events = [{ epoch: 0 }, { epoch: 0 }, { epoch: 1 }, { epoch: 0 }];
  let applied = 0;
  for (const e of events) if (fence.accepts(e.epoch)) applied++;
  assert.equal(applied, 1);
  assert.equal(fence.stale_epoch_count, 3);
});

test("TEST-CON-005 Mock 迟到旧 epoch 事件被 fencing 隔离", async () => {
  const s = await new MockAsrProvider("mock-asr", { late_events: 2, late_event_epoch: 0 }).open(O1);
  s.claim("u");
  s.push(frame({ sequence: 0 })); s.push(frame({ sequence: 1 }));
  await s.close();
  const evs = await drain(s.events());
  const fence = new EpochFence(1);
  const accepted = evs.filter((e) => fence.accepts(e.epoch));
  assert.equal(fence.stale_epoch_count, 2);
  assert.ok(accepted.every((e) => e.epoch === 1));
  await s.close();
});
