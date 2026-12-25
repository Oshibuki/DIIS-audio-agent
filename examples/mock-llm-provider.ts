import type { LLMProvider, LlmEvent, Message, OpenOptions } from "../schemas/diis-v0.3.schema.ts";
import { caps } from "./_support.ts";

export class MockLlmProvider implements LLMProvider {
  readonly kind = "llm";
  readonly id: string;
  constructor(id = "mock-llm") { this.id = id; }
  capabilities() { return caps(this.id, "llm", { tool_calling: "no", context_limit_tokens: 8000 }); }
  async health() { return { ok: true }; }
  async *generate(req: { messages: Message[]; timeout_ms: number }, o: OpenOptions): AsyncIterable<LlmEvent> {
    const last = req.messages.at(-1)?.content ?? "";
    for (const text of ["收到：", last]) {
      if (o.signal.aborted) { yield { type: "error", epoch: o.epoch, error: { code: "CANCELLED", message: "aborted", retryable: false } }; return; }
      yield { type: "text_delta", text, epoch: o.epoch };
    }
    yield { type: "done", epoch: o.epoch };
  }
}
