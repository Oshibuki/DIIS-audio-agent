import type { TTSProvider, TTSSession, TtsEvent, OpenOptions, TtsVoice, AudioFormat } from "../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, PCM24K, caps } from "./_support.ts";

export class MockTtsProvider implements TTSProvider {
  readonly kind = "tts";
  readonly id: string;
  constructor(id = "mock-tts") { this.id = id; }
  capabilities() { return caps(this.id, "tts", { revision: "yes", output_formats: [PCM24K] }); }
  async health() { return { ok: true }; }
  async open(o: OpenOptions & { voice: TtsVoice; format: AudioFormat }): Promise<TTSSession> {
    const q = new BoundedQueue<TtsEvent>(); let dead = false;
    return {
      session_id: o.session_id, epoch: o.epoch,
      speak: async (s) => {
        if (dead) return;
        // 静音占位：每字符 10 ms。
        const data = new Uint8Array(Math.max(1, s.text.length) * (o.format.sample_rate / 100) * 2);
        q.push({ type: "audio", segment_id: s.segment_id, revision: s.revision, chunk_index: 0, format: o.format, data, epoch: o.epoch });
        q.push({ type: "segment_done", segment_id: s.segment_id, revision: s.revision, epoch: o.epoch });
      },
      end: async () => q.close(),
      events: () => q[Symbol.asyncIterator](),
      cancel: async () => { dead = true; q.abort(); },
      close: async () => { dead = true; q.close(); },
    };
  }
}
