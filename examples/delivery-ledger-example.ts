import type { DeliveryLedger, DeliverySegment, DeliveryState } from "../schemas/diis-v0.3.schema.ts";

export class MemoryDeliveryLedger implements DeliveryLedger {
  #segments = new Map<string, DeliverySegment[]>();
  #settled = new Map<string, ReadonlyArray<DeliverySegment & { state: DeliveryState }>>();
  record(tx: string, s: DeliverySegment) {
    if (this.#settled.has(tx)) return;
    const list = this.#segments.get(tx) ?? [];
    list.push(s); this.#segments.set(tx, list);
  }
  settle(tx: string, played: number, submitted: number, margin: number) {
    const prior = this.#settled.get(tx);
    if (prior) return prior;
    const heardTo = Math.max(0, Math.min(played, submitted) - margin);
    const out = (this.#segments.get(tx) ?? []).map((s) => {
      const state: DeliveryState = s.end_sample <= heardTo ? "HEARD" : s.start_sample >= submitted ? "UNHEARD" : "UNCERTAIN";
      return { ...s, state };
    });
    this.#settled.set(tx, out); this.#segments.delete(tx);
    return out;
  }
}
