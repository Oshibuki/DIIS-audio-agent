import type { TTSProvider, TTSSession, TtsEvent, OpenOptions, TtsVoice, AudioFormat } from "../../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, PCM24K, caps } from "./support.ts";
import { FaultRuntime, NO_FAULTS, type FaultInjectionConfig } from "./faults.ts";

export class MockTtsProvider implements TTSProvider {
  readonly kind = "tts";
  readonly id: string;
  readonly faults: FaultRuntime;
  constructor(id = "mock-tts", faults: FaultInjectionConfig = NO_FAULTS) {
    this.id = id; this.faults = new FaultRuntime(faults);
  }
  capabilities() {
    return caps(this.id, "tts", { revision: "yes", output_formats: [PCM24K], cancellation: "yes" });
  }
  async health() {
    const err = this.faults.before("health");
    return err ? { ok: false, detail: err.message } : { ok: true };
  }
  async open(o: OpenOptions & { voice: TtsVoice; format: AudioFormat }): Promise<TTSSession> {
    const err = this.faults.before("open");
    if (err) throw new Error(`${err.code}: ${err.message}`);
    const q = new BoundedQueue<TtsEvent>(this.faults.queueCapacity);
    let dead = false;
    return {
      session_id: o.session_id, epoch: o.epoch,
      speak: async (s) => {
        const e = this.faults.before("speak");
        if (e) { q.push({ type: "error", epoch: o.epoch, error: e }); return; }
        if (dead) return;
        // 静音占位：每字符 10 ms。
        const data = new Uint8Array(Math.max(1, s.text.length) * (o.format.sample_rate / 100) * 2);
        if (this.faults.shouldDrop()) return; // 丢块注入
        const ev: TtsEvent = { type: "audio", segment_id: s.segment_id, revision: s.revision, chunk_index: 0, format: o.format, data, epoch: o.epoch };
        for (let i = 0; i < this.faults.duplicateEvents; i++) q.push(ev);
        // docs/20 §final：仅 final=true 的段收尾发 segment_done（P5-V1 契约对齐）。
        if (s.final) q.push({ type: "segment_done", segment_id: s.segment_id, revision: s.revision, epoch: o.epoch });
        const late = this.faults.lateEvents();
        for (let i = 0; i < late.count; i++) {
          q.push({ type: "segment_done", segment_id: s.segment_id, revision: s.revision, epoch: late.epoch ?? Math.max(0, o.epoch - 1) });
        }
      },
      end: async () => q.close(),
      events: () => q[Symbol.asyncIterator](),
      cancel: async () => { dead = true; q.abort(); },
      close: async () => { dead = true; q.close(); },
    };
  }
}
