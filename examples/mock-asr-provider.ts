import type { ASRProvider, ASRSession, AsrEvent, AudioFrame, OpenOptions } from "../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, PCM16K, caps } from "./_support.ts";

export class MockAsrProvider implements ASRProvider {
  readonly kind = "asr";
  readonly id: string;
  constructor(id = "mock-asr") { this.id = id; }
  capabilities() { return caps(this.id, "asr", { partial_results: "yes", revision: "yes", timestamps: "yes", input_formats: [PCM16K] }); }
  async health() { return { ok: true }; }
  async open(o: OpenOptions): Promise<ASRSession> {
    const q = new BoundedQueue<AsrEvent>();
    let frames: AudioFrame[] = []; let utt = ""; let rev = 0; let dead = false;
    const emit = (type: "partial" | "final", text: string) => {
      const a = frames[0]; const z = frames.at(-1);
      if (!a || !z || dead) return;
      q.push({ type, utterance_id: utt, revision: rev++, text, epoch: o.epoch,
        range: { source_id: a.source_id, generation: a.generation, start_sample: a.start_sample, end_sample: z.end_sample } });
    };
    const stop = async () => { dead = true; frames = []; q.abort(); };
    return {
      session_id: o.session_id, epoch: o.epoch,
      prime: (f) => { frames = f.slice(-50); },
      claim: (id) => { utt = id; rev = 0; },
      push: (f) => {
        if (dead || frames.length >= 500) return "backpressure";
        frames.push(f); if (utt) emit("partial", `部分结果${frames.length}`); return "accepted";
      },
      finalize: async (id) => { if (id === utt) emit("final", "你好，DIIS。"); },
      release: (id) => { if (id === utt) { utt = ""; frames = []; } },
      reset: async () => { utt = ""; frames = []; rev = 0; },
      events: () => q[Symbol.asyncIterator](),
      cancel: stop, close: async () => { dead = true; q.close(); },
    };
  }
}
