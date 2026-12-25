import type { AudioFrame, OpenOptions } from "../../schemas/diis-v0.3.schema.ts";
import { PCM16K } from "../../src/testing/mocks/support.ts";

export const O0: OpenOptions = { session_id: "s1", epoch: 0, signal: new AbortController().signal };
export const O1: OpenOptions = { session_id: "s1", epoch: 1, signal: new AbortController().signal };

export function frame(over: Partial<AudioFrame> = {}): AudioFrame {
  return {
    ...PCM16K, source_id: "mic", generation: 1, sequence: 0,
    start_sample: 0, end_sample: 160, discontinuity: false,
    monotonic_timestamp_ns: "1", data: new Uint8Array(320), ...over,
  };
}

export async function drain<T>(it: AsyncIterable<T>): Promise<T[]> {
  const a: T[] = [];
  for await (const x of it) a.push(x);
  return a;
}

export const TTS_OPEN = { ...O0, voice: { voice_id: "v", language: "zh-CN", rate: 1 }, format: PCM16K };

export const AGENT_SPEC = {
  idempotency_key: "k", instruction: "i", timeout_ms: 1000, epoch: 0,
  policy: { workspace_root: "/nonexistent", allow_shell: true, allow_network: false, allow_write: false, require_approval: ["shell" as const] },
};
