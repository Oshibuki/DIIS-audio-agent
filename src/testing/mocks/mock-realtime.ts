// 注意：本类不继承、不导入任何 ASR/TTS 接口（不变量 2）。
import type { RealtimeSpeechProvider, RealtimeSession, RealtimeEvent, OpenOptions } from "../../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, PCM16K, PCM24K, caps } from "./support.ts";
import { FaultRuntime, NO_FAULTS, type FaultInjectionConfig } from "./faults.ts";

export class MockRealtimeProvider implements RealtimeSpeechProvider {
  readonly kind = "realtime";
  readonly id: string;
  readonly faults: FaultRuntime;
  /** 第二参数兼容布尔 failConnect（合约冒烟示例遗留）与统一故障配置。 */
  constructor(id = "mock-realtime", faults: FaultInjectionConfig | boolean = NO_FAULTS) {
    this.id = id;
    this.faults = new FaultRuntime(typeof faults === "boolean" ? { fail_connect: faults } : faults);
  }
  capabilities() {
    return caps(this.id, "realtime", {
      session_resume: "yes", barge_in_signal: "yes", location: "local",
      input_formats: [PCM16K], output_formats: [PCM24K],
      streaming: "yes", cancellation: "yes",
    });
  }
  async health() {
    const err = this.faults.before("health");
    return err ? { ok: false, detail: err.message } : { ok: true };
  }
  async connect(o: OpenOptions): Promise<RealtimeSession> {
    const err = this.faults.before("connect");
    if (err) throw new Error(`${err.code}: ${err.message}`);
    const q = new BoundedQueue<RealtimeEvent>(this.faults.queueCapacity);
    let dead = false; let n = 0;
    return {
      session_id: o.session_id, epoch: o.epoch,
      pushAudio: () => {
        const e = this.faults.before("pushAudio");
        if (e) throw new Error(`${e.code}: ${e.message}`);
        if (dead) return "backpressure";
        return this.faults.shouldDrop() ? "backpressure" : "accepted";
      },
      sendText: async (text) => {
        const e = this.faults.before("sendText");
        if (e) { q.push({ type: "error", epoch: o.epoch, error: e }); return; }
        if (dead) return;
        const response_id = `r${++n}`;
        const ev: RealtimeEvent = { type: "output_transcript", text, final: true, epoch: o.epoch, response_id };
        for (let i = 0; i < this.faults.duplicateEvents; i++) q.push(ev);
        q.push({ type: "audio", response_id, chunk_index: 0, format: PCM24K, data: new Uint8Array(480), epoch: o.epoch });
        q.push({ type: "turn_idle", response_id, epoch: o.epoch });
        const late = this.faults.lateEvents();
        for (let i = 0; i < late.count; i++) {
          q.push({ type: "turn_idle", response_id, epoch: late.epoch ?? Math.max(0, o.epoch - 1) });
        }
      },
      sendToolResult: async () => {},
      events: () => q[Symbol.asyncIterator](),
      cancel: async () => { dead = true; q.abort(); },
      close: async () => { dead = true; q.close(); },
    };
  }
}
