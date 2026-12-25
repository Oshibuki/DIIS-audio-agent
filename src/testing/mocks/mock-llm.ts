import type { LLMProvider, LlmEvent, Message, OpenOptions } from "../../../schemas/diis-v0.3.schema.ts";
import { caps } from "./support.ts";
import { FaultRuntime, NO_FAULTS, type FaultInjectionConfig } from "./faults.ts";

export class MockLlmProvider implements LLMProvider {
  readonly kind = "llm";
  readonly id: string;
  readonly faults: FaultRuntime;
  constructor(id = "mock-llm", faults: FaultInjectionConfig = NO_FAULTS) {
    this.id = id; this.faults = new FaultRuntime(faults);
  }
  capabilities() {
    return caps(this.id, "llm", { tool_calling: "no", context_limit_tokens: 8000, location: "cloud", cancellation: "yes" });
  }
  async health() {
    const err = this.faults.before("health");
    return err ? { ok: false, detail: err.message } : { ok: true };
  }
  async *generate(req: { messages: Message[]; timeout_ms: number }, o: OpenOptions): AsyncIterable<LlmEvent> {
    const err = this.faults.before("generate");
    if (err) { yield { type: "error", epoch: o.epoch, error: err }; return; }
    const last = req.messages.at(-1)?.content ?? "";
    const parts = this.faults.partialResults ? ["收到：", last] : [last];
    for (const text of parts) {
      if (o.signal.aborted) { yield { type: "error", epoch: o.epoch, error: { code: "CANCELLED", message: "aborted", retryable: false } }; return; }
      if (this.faults.shouldDrop()) continue; // 丢帧/丢 delta 注入
      for (let i = 0; i < this.faults.duplicateEvents; i++) yield { type: "text_delta", text, epoch: o.epoch };
    }
    const late = this.faults.lateEvents();
    if (late.count > 0) {
      for (let i = 0; i < late.count; i++) yield { type: "text_delta", text: "迟到旧代", epoch: late.epoch ?? Math.max(0, o.epoch - 1) };
    }
    yield { type: "done", epoch: o.epoch };
  }
}
