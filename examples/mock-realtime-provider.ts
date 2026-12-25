// 注意：本类不继承、不导入任何 ASR/TTS 接口。
import type { RealtimeSpeechProvider, RealtimeSession, RealtimeEvent, OpenOptions } from "../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, PCM16K, PCM24K, caps } from "./_support.ts";

export class MockRealtimeProvider implements RealtimeSpeechProvider {
  readonly kind = "realtime";
  readonly id: string;
  failConnect: boolean;
  constructor(id = "mock-realtime", failConnect = false) { this.id = id; this.failConnect = failConnect; }
  capabilities() {
    return caps(this.id, "realtime", { session_resume: "yes", barge_in_signal: "yes", location: "local", input_formats: [PCM16K], output_formats: [PCM24K] });
  }
  async health() { return { ok: !this.failConnect }; }
  async connect(o: OpenOptions): Promise<RealtimeSession> {
    if (this.failConnect) throw new Error("UNAVAILABLE");
    const q = new BoundedQueue<RealtimeEvent>(); let dead = false; let n = 0;
    return {
      session_id: o.session_id, epoch: o.epoch,
      pushAudio: () => (dead ? "backpressure" : "accepted"),
      sendText: async (text) => {
        const response_id = `r${++n}`;
        q.push({ type: "output_transcript", text, final: true, epoch: o.epoch, response_id });
        q.push({ type: "audio", response_id, chunk_index: 0, format: PCM24K, data: new Uint8Array(480), epoch: o.epoch });
        q.push({ type: "turn_idle", response_id, epoch: o.epoch });
      },
      sendToolResult: async () => {},
      events: () => q[Symbol.asyncIterator](),
      cancel: async () => { dead = true; q.abort(); },
      close: async () => { dead = true; q.close(); },
    };
  }
}
