import type { ASRProvider, ASRSession, AsrEvent, AudioFrame, OpenOptions } from "../../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, PCM16K, caps } from "./support.ts";
import { FaultRuntime, NO_FAULTS, type FaultInjectionConfig } from "./faults.ts";

const PREROLL_FRAMES = 200;
const PREROLL_SAMPLES = 32000;

function trimPreRoll(input: AudioFrame[]): AudioFrame[] {
  const window = input.slice(-PREROLL_FRAMES);
  let samples = 0;
  let start = window.length;
  while (start > 0) {
    const next = window[start - 1].data.byteLength / 2;
    if (samples + next > PREROLL_SAMPLES && samples > 0) break;
    start--;
    samples += next;
  }
  return window.slice(start);
}

export class MockAsrProvider implements ASRProvider {
  readonly kind = "asr";
  readonly id: string;
  readonly faults: FaultRuntime;
  constructor(id = "mock-asr", faults: FaultInjectionConfig = NO_FAULTS) {
    this.id = id; this.faults = new FaultRuntime(faults);
  }
  capabilities() {
    return caps(this.id, "asr", {
      partial_results: this.faults.partialResults ? "yes" : "no",
      revision: "yes", timestamps: "yes", input_formats: [PCM16K],
      streaming: "yes", cancellation: "yes",
    });
  }
  async health() {
    const err = this.faults.before("health");
    return err ? { ok: false, detail: err.message } : { ok: true };
  }
  async open(o: OpenOptions): Promise<ASRSession> {
    const err = this.faults.before("open");
    if (err) throw new Error(`${err.code}: ${err.message}`);
    const q = new BoundedQueue<AsrEvent>(this.faults.queueCapacity);
    let frames: AudioFrame[] = []; let utt = ""; let rev = 0; let dead = false;
    let primed = false;
    let lateInjected = false;
    const emit = (type: "partial" | "final", text: string, epoch = o.epoch) => {
      const a = frames[0]; const z = frames.at(-1);
      if (!a || !z || dead) return;
      const event: AsrEvent = {
        type, utterance_id: utt, revision: rev++, text, epoch,
        range: { source_id: a.source_id, generation: a.generation, start_sample: a.start_sample, end_sample: z.end_sample },
      };
      for (let i = 0; i < this.faults.duplicateEvents; i++) q.push(event);
    };
    const stop = async () => { dead = true; frames = []; q.abort(); };
    return {
      session_id: o.session_id, epoch: o.epoch,
      prime: (f) => { if (dead || utt) return; frames = trimPreRoll(f); primed = true; },
      claim: (id) => { if (dead || utt) return; if (!primed) frames = []; utt = id; rev = 0; primed = false; },
      push: (f) => {
        const e = this.faults.before("push");
        if (e) throw new Error(`${e.code}: ${e.message}`);
        if (dead || frames.length >= 500) return "backpressure";
        if (this.faults.shouldDrop()) return "backpressure";
        frames.push(f);
        if (primed && !utt) frames = trimPreRoll(frames);
        if (utt && this.faults.partialResults) emit("partial", `部分结果${frames.length}`);
        // 迟到/旧 epoch 事件注入：消费端须凭 epoch fencing 丢弃（TEST-CON-005）。
        const late = this.faults.lateEvents();
        if (!lateInjected && late.count > 0 && frames.length >= 2) {
          lateInjected = true;
          for (let i = 0; i < late.count; i++) emit("final", "迟到旧代", late.epoch ?? Math.max(0, o.epoch - 1));
        }
        return "accepted";
      },
      finalize: async (id) => {
        if (id !== utt) return;
        emit("final", "你好，DIIS。");
        utt = ""; frames = []; primed = false;
      },
      release: (id) => { if (id === utt) { utt = ""; frames = []; primed = false; } },
      reset: async () => { if (dead) return; utt = ""; frames = []; rev = 0; primed = false; q.clear(); },
      events: () => q[Symbol.asyncIterator](),
      cancel: stop, close: async () => { dead = true; q.close(); },
    };
  }
}
