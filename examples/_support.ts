import type { ProviderCapabilities, ProviderKind, AudioFormat } from "../schemas/diis-v0.3.schema.ts";
export const PCM16K: AudioFormat = { sample_rate: 16000, channels: 1, format: "s16le" };
export const PCM24K: AudioFormat = { sample_rate: 24000, channels: 1, format: "s16le" };
export function caps(id: string, kind: ProviderKind, over: Partial<ProviderCapabilities> = {}): ProviderCapabilities {
  return {
    provider_id: id, kind, protocol_version: "0.3", location: "local",
    streaming: "yes", cancellation: "yes", session_resume: "no", partial_results: "no", revision: "no",
    tool_calling: "no", barge_in_signal: "no", timestamps: "no", text_audio_alignment: "no",
    languages: ["zh-CN", "en-US"], input_formats: [], output_formats: [],
    max_session_seconds: null, context_limit_tokens: null,
    resource_profile: { expected_rss_mb: null, needs_gpu: false, needs_network: false }, ...over,
  };
}
/** 有界队列：满时拒绝，由调用方处理背压。 */
export class BoundedQueue<T> {
  #items: T[] = []; #wake: (() => void) | null = null; #closed = false;
  readonly capacity: number;
  constructor(capacity = 64) { this.capacity = capacity; }
  push(v: T): boolean {
    if (this.#closed || this.#items.length >= this.capacity) return false;
    this.#items.push(v); this.#wake?.(); return true;
  }
  /** cancel 语义：丢弃未消费事件。 */
  abort() { this.#items = []; this.close(); }
  close() { this.#closed = true; this.#wake?.(); }
  async *[Symbol.asyncIterator](): AsyncGenerator<T> {
    for (;;) {
      const v = this.#items.shift();
      if (v !== undefined) { yield v; continue; }
      if (this.#closed) return;
      await new Promise<void>((r) => { this.#wake = r; });
      this.#wake = null;
    }
  }
}
