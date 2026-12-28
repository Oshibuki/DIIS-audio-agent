import type { AudioFormat, OpenOptions, TTSProvider, TTSSession, TtsEvent, TtsSegment, TtsVoice } from "../../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, PCM16K, PCM24K, caps } from "./support.ts";
import { FaultRuntime, NO_FAULTS, type FaultInjectionConfig } from "./faults.ts";

/** The negotiated output set, kept byte-for-byte in step with the real client
 * (docs/20 §能力声明口径) so the shared conformance suite can assert it verbatim
 * against both paths (review P2-12 / P1-4). */
const PCM48K: AudioFormat = { sample_rate: 48000, channels: 1, format: "s16le" };
const OUTPUT_FORMATS: readonly AudioFormat[] = [PCM16K, PCM24K, PCM48K];

/** Upstream voice tags stay out of segment text (docs/20 §声线标签拦截, DEC-P5-001). */
const VOICE_TAG = /\[(?:01|02|03)\]/;

/** 960 s16le samples per chunk, the same granularity the service publishes. */
const CHUNK_SAMPLES = 960;

/**
 * Yields one event-loop turn. Every speak issued in the same tick therefore
 * lands in the queue before the worker starts the next snapshot, which is what
 * makes the pre-commit revision window observable in tests.
 */
function nextTurn(): Promise<void> {
  return new Promise<void>((resolve) => { setTimeout(resolve, 0); });
}

interface SegmentRecord {
  revision: number;
  audioEmitted: boolean;
  done: boolean;
}

/**
 * P2 TTS mock, aligned with the frozen segment contract (ADR-020 决策 3/4,
 * DEC-P5-003): `speak()` resolves on acceptance, one serial worker drains the
 * queue in arrival order, and a newer revision may replace a snapshot only while
 * that segment has emitted no `audio`. `end()` closes the submit window, finishes
 * the accepted queue, then ends the event stream. Fault injection, the interface
 * and the type signatures are untouched.
 */
export class MockTtsProvider implements TTSProvider {
  readonly kind = "tts";
  readonly id: string;
  readonly faults: FaultRuntime;
  constructor(id = "mock-tts", faults: FaultInjectionConfig = NO_FAULTS) {
    this.id = id; this.faults = new FaultRuntime(faults);
  }
  capabilities() {
    // Aligned to the real LtVox capability table (16/24/48k mono s16le, zh-CN/en) so
    // the shared conformance suite gives no false sense of security (review P2-12).
    return caps(this.id, "tts", {
      revision: "yes",
      cancellation: "yes",
      languages: ["zh-CN", "en"],
      output_formats: [...OUTPUT_FORMATS],
    });
  }
  async health() {
    const err = this.faults.before("health");
    return err ? { ok: false, detail: err.message } : { ok: true };
  }
  async open(o: OpenOptions & { voice: TtsVoice; format: AudioFormat }): Promise<TTSSession> {
    const err = this.faults.before("open");
    if (err) throw new Error(`${err.code}: ${err.message}`);
    if (typeof o.voice?.voice_id !== "string" || o.voice.voice_id.length === 0) {
      throw new Error("INVALID_ARGUMENT: voice.voice_id is required");
    }
    // No speed control exists upstream, so rate != 1.0 is refused, never faked.
    if (o.voice.rate !== 1) throw new Error(`UNSUPPORTED: voice.rate ${o.voice.rate} unsupported (1.0 only)`);
    // `language` is required and whitelisted to zh-CN|en on the real client; the Mock
    // must reject identically or it gives a false sense of security (review P1-4).
    if (o.voice.language !== "zh-CN" && o.voice.language !== "en") {
      throw new Error(`UNSUPPORTED: voice.language '${o.voice.language}' unsupported (zh-CN, en)`);
    }
    // Non-negotiated output format is refused before anything is queued, matching the
    // real client's pre-spawn rejection (docs/20 §格式协商, review P1-4).
    if (!OUTPUT_FORMATS.some((f) => f.sample_rate === o.format.sample_rate &&
      f.channels === o.format.channels && f.format === o.format.format)) {
      throw new Error(`UNSUPPORTED: format ${o.format.sample_rate}/${o.format.channels}/${o.format.format} unsupported (16000/24000/48000 mono s16le)`);
    }
    const q = new BoundedQueue<TtsEvent>(this.faults.queueCapacity);
    const queue: TtsSegment[] = [];
    const seen = new Map<string, SegmentRecord>();
    let dead = false;
    let submitClosed = false;
    let working: Promise<void> = Promise.resolve();

    // One snapshot per worker turn: audio chunks stream out with the same
    // 960-sample granularity the service publishes, and the bounded queue drains
    // between them (a synchronous burst would silently drop blocks).
    const emitSnapshot = async (s: TtsSegment): Promise<void> => {
      const record: SegmentRecord =
        seen.get(s.segment_id) ?? { revision: s.revision, audioEmitted: false, done: false };
      seen.set(s.segment_id, record);
      if (this.faults.shouldDrop()) return; // 丢块注入
      const total = Math.max(1, s.text.length) * (o.format.sample_rate / 100) * 2;
      const chunkBytes = CHUNK_SAMPLES * 2;
      let chunk = 0;
      for (let offset = 0; offset < total; offset += chunkBytes, chunk += 1) {
        await nextTurn();
        if (dead) return;
        // 静音占位：每字符 10 ms。
        const data = new Uint8Array(Math.min(chunkBytes, total - offset));
        const ev: TtsEvent = {
          type: "audio", segment_id: s.segment_id, revision: s.revision,
          chunk_index: chunk, format: o.format, data, epoch: o.epoch,
        };
        for (let i = 0; i < this.faults.duplicateEvents; i++) q.push(ev);
        record.audioEmitted = true; // commit point: the revision window closes here
      }
      // docs/20 §final：仅 final=true 的段收尾发 segment_done（P5-V1 契约对齐）。
      if (s.final) {
        q.push({ type: "segment_done", segment_id: s.segment_id, revision: s.revision, epoch: o.epoch });
        record.done = true;
      }
      const late = this.faults.lateEvents();
      for (let i = 0; i < late.count; i++) {
        q.push({
          type: "segment_done", segment_id: s.segment_id, revision: s.revision,
          epoch: late.epoch ?? Math.max(0, o.epoch - 1),
        });
      }
    };

    // Single serial worker: segments synthesize in arrival order and never
    // interleave, exactly like the service-side queue (issue #57).
    const pump = async (): Promise<void> => {
      while (!dead && queue.length > 0) {
        await nextTurn();
        if (dead) return;
        const next = queue.shift();
        if (next) await emitSnapshot(next);
      }
      if (submitClosed && !dead) q.close();
    };

    const validate = (s: TtsSegment): void => {
      if (dead) throw new Error("INVALID_ARGUMENT: session is closed or cancelled");
      if (submitClosed) throw new Error("INVALID_ARGUMENT: end() already called; the submit window is closed");
      if (typeof s.segment_id !== "string" || s.segment_id.length === 0) throw new Error("INVALID_ARGUMENT: segment_id is required");
      // revision starts at 1 (docs/20 §text 与 revision); the real client rejects <1,
      // so the Mock must not accept revision 0 (review P1-5).
      if (!Number.isInteger(s.revision) || s.revision < 1) throw new Error("INVALID_ARGUMENT: revision must be an integer >= 1");
      if (typeof s.text !== "string" || s.text.length === 0) throw new Error("INVALID_ARGUMENT: text must be a non-empty snapshot");
      if (typeof s.final !== "boolean") throw new Error("INVALID_ARGUMENT: final must be a boolean");
      if (VOICE_TAG.test(s.text)) throw new Error("INVALID_ARGUMENT: voice tags [01]/[02]/[03] are reserved and cannot appear in segment text");
      const record = seen.get(s.segment_id);
      if (record) {
        if (record.done) throw new Error(`INVALID_ARGUMENT: segment '${s.segment_id}' already finalized with final=true`);
        if (s.revision <= record.revision) {
          throw new Error(`INVALID_ARGUMENT: revision ${s.revision} must exceed the last accepted revision ${record.revision} for segment '${s.segment_id}'`);
        }
        if (record.audioEmitted) throw new Error(`INVALID_ARGUMENT: revision window closed: segment '${s.segment_id}' already emitted audio`);
      }
    };
    const replaceQueued = (s: TtsSegment): void => {
      const at = queue.findIndex((entry) => entry.segment_id === s.segment_id);
      if (at >= 0) queue[at] = { ...s };
      else queue.push({ ...s });
    };

    return {
      session_id: o.session_id, epoch: o.epoch,
      speak: async (s) => {
        const e = this.faults.before("speak");
        if (e) { q.push({ type: "error", epoch: o.epoch, error: e }); return; }
        validate(s);
        const record = seen.get(s.segment_id);
        if (record) {
          record.revision = s.revision;
          replaceQueued(s);
        } else {
          seen.set(s.segment_id, { revision: s.revision, audioEmitted: false, done: false });
          queue.push({ ...s });
        }
        working = working.then(pump);
      },
      // end(): close the submit window, let the accepted queue finish, then end
      // the stream (docs/20 §end() 用法约定).
      end: async () => {
        if (submitClosed) { await working; return; }
        submitClosed = true;
        working = working.then(pump);
        await working;
        if (!dead) q.close();
      },
      events: () => q[Symbol.asyncIterator](),
      cancel: async () => { dead = true; queue.length = 0; q.abort(); },
      close: async () => { dead = true; queue.length = 0; q.close(); },
    };
  }
}
