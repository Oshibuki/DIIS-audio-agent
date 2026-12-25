import type { ProviderCapabilities, ProviderKind, AudioFormat } from "../../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue } from "../../core/queue.ts";

export { BoundedQueue };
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
