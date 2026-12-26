/**
 * P5-V8/V9 (issues #63/#64) E4 driver: real LtVox engine -> real TS client
 * (src/tts) -> real PipeWire playback through diis_tts_playback_harness.
 *
 * Modes:
 *   --test 001  TEST-TTS-001: per-segment Chinese speak over ONE live session
 *               (P8 standard usage: distinct segment_id, revision 1, final
 *               true), every audio event forwarded to the harness stdin
 *               (length-prefixed little-endian {u32 pcm_bytes,u32 generation}),
 *               real speaker output on the runtime-queried default Sink.
 *               Measures first_audio_ms = speak() call -> first non-empty
 *               TtsEvent.audio per segment. The forward queue decouples event
 *               consumption from the harness 2.0 s waterline gate, so the
 *               metric reflects service/engine production latency while
 *               playback proceeds at 1x (docs/21 §指标定义口径).
 *   --test 006  TEST-TTS-006: same text negotiated at 16k (twice, engine
 *               determinism probe), 24k and 48k; every phase streams through
 *               its own harness instance (--rate matched) to the default Sink;
 *               PCM dumps + per-event format assertion (negotiated rate).
 *   --test 002  TEST-TTS-002 (issue #64): staging-buffer E4. Phases:
 *               fast-single (natural >=1x feed, one segment), fast-burst
 *               (multi-segment queued back-to-back: supply outruns playback),
 *               slow-paced (controlled feed pacing --pace < 1x realtime,
 *               DEC-P5-004: underruns recorded honestly, no zero gate).
 *               Waterline peak <=200 and ring_dropped==0 gate every phase;
 *               underrun==0 gates only the fast phases.
 *   --test 004  TEST-TTS-004 (issue #64): frontier E4. Real segments play
 *               through the harness while its native 5 ms sampler records
 *               (submitted_samples, consumed_samples) continuously into a
 *               --frontier-log JSONL; verdict re-verifies monotonicity,
 *               consumed <= submitted and the staged-boundary linkage against
 *               the per-frame output ledger.
 *
 * E4 discipline: fake engine / E3 numbers never enter this path (engine is
 * fixed to "ltvox", blob model dir required). All artifacts are written under
 * --out-dir with relative/basename-only paths so the summary JSON is
 * home-dir-free (ADR-016 masking). The wrapper script owns the Profile V
 * route snapshot/restore; this driver only reads the node.name it is given.
 */
import { spawn, type ChildProcessWithoutNullStreams } from "node:child_process";
import { createHash } from "node:crypto";
import { createWriteStream, existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { basename } from "node:path";
import { once } from "node:events";
import process from "node:process";

import type { TtsEvent } from "../../schemas/diis-v0.3.schema.ts";
import { TtsServiceProvider, type TtsServiceSession } from "../../src/tts/provider.ts";

interface Args {
  test: "001" | "002" | "004" | "006";
  outDir: string;
  serviceBin: string;
  harnessBin: string;
  modelDir: string;
  node: string;
  voice: string;
  style: number;
  corpus: string;
  subset: string;
  n: number;
  text006: string;
  pace: number;
  smoke: boolean;
}

function parseArgs(argv: string[]): Args {
  const args: Args = {
    test: "001",
    outDir: "build/tts-e4/out",
    serviceBin: "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service",
    harnessBin: "build/native-ltvox/audio-worker/diis_tts_playback_harness",
    modelDir: "",
    node: "",
    voice: "ltvox-01",
    style: 1,
    corpus: "evidence/tts/corpus/tts-eval-corpus.json",
    subset: "base",
    n: 30,
    text006: "",
    pace: 0,
    smoke: false,
  };
  for (let i = 0; i < argv.length; i += 2) {
    const key = argv[i];
    const value = argv[i + 1];
    if (value === undefined) throw new Error(`missing value for ${key}`);
    switch (key) {
      case "--test":
        if (value !== "001" && value !== "002" && value !== "004" && value !== "006") {
          throw new Error(`bad --test ${value}`);
        }
        args.test = value;
        break;
      case "--out-dir": args.outDir = value; break;
      case "--service-bin": args.serviceBin = value; break;
      case "--harness-bin": args.harnessBin = value; break;
      case "--model-dir": args.modelDir = value; break;
      case "--node": args.node = value; break;
      case "--voice": args.voice = value; break;
      case "--style": args.style = Number(value); break;
      case "--corpus": args.corpus = value; break;
      case "--subset": args.subset = value; break;
      case "--n": args.n = Number(value); break;
      case "--text006": args.text006 = value; break;
      case "--pace": args.pace = Number(value); break;
      case "--smoke": args.smoke = value === "1" || value === "true"; break;
      default: throw new Error(`unknown arg ${key}`);
    }
  }
  if (!args.node) throw new Error("--node <sink.node.name> required (runtime-queried)");
  if (!existsSync(args.modelDir)) throw new Error(`model dir missing: ${basename(args.modelDir)}`);
  return args;
}

function sha256File(path: string): string {
  return createHash("sha256").update(readFileSync(path)).digest("hex");
}

function frame(gen: number, payload: Uint8Array): Buffer {
  const head = Buffer.allocUnsafe(8);
  head.writeUInt32LE(payload.byteLength, 0);
  head.writeUInt32LE(gen, 4);
  return Buffer.concat([head, Buffer.from(payload)]);
}

interface HarnessHandle {
  child: ChildProcessWithoutNullStreams;
  statsPath: string;
  label: string;
}

function spawnHarness(
  a: Args,
  rate: number,
  label: string,
  maxSeconds: number,
  frontierLog = false,
): HarnessHandle {
  const statsPath = `${a.outDir}/stats-${label}.json`;
  const ledgerPath = `${a.outDir}/ledger-${label}.jsonl`;
  const child = spawn(
    a.harnessBin,
    [
      "--node", a.node,
      "--rate", String(rate),
      "--channels", "1",
      "--scenario", `e4-${label}`,
      "--stats", statsPath,
      "--ledger", ledgerPath,
      ...(frontierLog ? ["--frontier-log", `${a.outDir}/frontier-${label}.jsonl`] : []),
      "--max-seconds", String(maxSeconds),
      "--drain-timeout", "60",
    ],
    { stdio: ["pipe", "pipe", "pipe"] },
  );
  child.stdout.pipe(createWriteStream(`${a.outDir}/harness-${label}.stdout.log`));
  child.stderr.pipe(createWriteStream(`${a.outDir}/harness-${label}.stderr.log`));
  return { child, statsPath, label };
}

function readHarnessStats(statsPath: string): Record<string, unknown> {
  try {
    const text = readFileSync(statsPath, "utf8").trim();
    const last = text.split("\n").filter(Boolean).pop() ?? "";
    return JSON.parse(last) as Record<string, unknown>;
  } catch {
    return { stats_missing: true };
  }
}

/** stdin forwarder with an unbounded in-memory queue: event consumption (the
 * first-packet measurement point) is never paced by the harness waterline
 * gate; the harness keeps its own gate for honest device backpressure.
 * `pace` (0 = unpaced): when > 0 the pump delivers audio no faster than
 * `pace` x realtime, the controlled slow-supply injection for the
 * TEST-TTS-002 slow-synthesis phase (DEC-P5-004). */
class FeedPump {
  #queue: Array<{ buf: Buffer; dueMs: number }> = [];
  #pumping = false;
  #stdin: NodeJS.WritableStream;
  #rate: number;
  #pace: number;
  #t0 = 0;
  #cumAudioS = 0;

  supplied_audio_s = 0;
  supply_span_s = 0;

  constructor(stdin: NodeJS.WritableStream, rate: number, pace: number) {
    this.#stdin = stdin;
    this.#rate = rate;
    this.#pace = pace;
  }

  push(chunk: Buffer): void {
    let dueMs = 0;
    if (this.#pace > 0) {
      if (this.#t0 === 0) this.#t0 = Date.now();
      this.#cumAudioS += chunk.byteLength / 2 / this.#rate;
      dueMs = this.#t0 + (this.#cumAudioS / this.#pace) * 1000;
    }
    this.#queue.push({ buf: chunk, dueMs });
    void this.#drain();
  }

  async finish(timeoutMs: number): Promise<void> {
    const deadline = Date.now() + timeoutMs;
    while ((this.#queue.length > 0 || this.#pumping) && Date.now() < deadline) {
      await new Promise<void>((resolve) => setTimeout(resolve, 20));
    }
    this.#stdin.end();
  }

  async #drain(): Promise<void> {
    if (this.#pumping) return;
    this.#pumping = true;
    while (this.#queue.length > 0) {
      const item = this.#queue.shift() as { buf: Buffer; dueMs: number };
      if (item.dueMs > 0) {
        const wait = item.dueMs - Date.now();
        if (wait > 0) {
          const { promise: nap, resolve: wake } = Promise.withResolvers<void>();
          setTimeout(wake, wait);
          await nap;
        }
      }
      if (!this.#stdin.write(item.buf)) {
        await once(this.#stdin, "drain");
      }
      if (this.#t0 !== 0) this.supply_span_s = (Date.now() - this.#t0) / 1000;
    }
    this.supplied_audio_s = this.#cumAudioS;
    this.#pumping = false;
  }
}

interface SegmentRecord {
  segment_id: string;
  text_id: string;
  text_chars: number;
  speak_t_ms: number;
  /** RTT speak() -> tts.speak_accepted (service accept round trip, docs/21
   * service_first_chunk_ms decomposition helper, P1-8). */
  ack_rtt_ms: number | null;
  first_audio_ms: number | null;
  audio_chunks: number;
  audio_bytes: number;
  segment_done_t_ms: number | null;
}

// ---------- memory sampling (docs/21 首包与性能表: PSS peak + RSS HWM) ----------

function readProcKb(path: string, re: RegExp): number | null {
  try {
    const m = readFileSync(path, "utf8").match(re);
    return m ? Number(m[1]) : null;
  } catch {
    return null;  // process gone or kernel without smaps_rollup
  }
}

/** Periodic read-only /proc sampler: Pss from smaps_rollup (peak) and VmHWM
 * from status (kernel RSS high-water mark) per target pid. Replaces the old
 * single-snapshot RSS gap (EV-TTS-003 lacked PSS/RSS HWM per docs/21 §报告口径
 * table 2, P1-8). */
class MemSampler {
  #timer: NodeJS.Timeout | null = null;
  #targets: Array<{ label: string; pid: number }> = [];
  #t0 = 0;
  #t1 = 0;
  intervalMs = 100;
  samples = 0;
  pssPeakKb: Record<string, number | null> = {};
  rssHwmKb: Record<string, number | null> = {};

  start(targets: Array<{ label: string; pid: number }>): void {
    this.#targets = targets.filter((t) => t.pid > 0);
    for (const t of this.#targets) {
      this.pssPeakKb[t.label] = null;
      this.rssHwmKb[t.label] = null;
    }
    this.#t0 = performance.now();
    this.tick();
    this.#timer = setInterval(() => this.tick(), this.intervalMs);
    this.#timer.unref?.();
  }

  private tick(): void {
    let saw = false;
    for (const t of this.#targets) {
      const pss = readProcKb(`/proc/${t.pid}/smaps_rollup`, /^Pss:\s+(\d+) kB$/m);
      const hwm = readProcKb(`/proc/${t.pid}/status`, /^VmHWM:\s+(\d+) kB$/m);
      if (pss !== null) {
        this.pssPeakKb[t.label] = Math.max(this.pssPeakKb[t.label] ?? 0, pss);
        saw = true;
      }
      if (hwm !== null) this.rssHwmKb[t.label] = Math.max(this.rssHwmKb[t.label] ?? 0, hwm);
    }
    if (saw) {
      this.samples += 1;
      this.#t1 = performance.now();
    }
  }

  stop(): void {
    if (this.#timer) {
      clearInterval(this.#timer);
      this.#timer = null;
    }
    this.tick();  // last read before teardown claims the numbers
  }

  summary(): Record<string, unknown> {
    return {
      method: "/proc/<pid>/smaps_rollup Pss peak + /proc/<pid>/status VmHWM (RSS high-water), read-only, no sudo",
      interval_ms: this.intervalMs,
      sample_count: this.samples,
      sample_span_s: Number(((this.#t1 - this.#t0) / 1000).toFixed(2)),
      pids: Object.fromEntries(this.#targets.map((t) => [t.label, t.pid])),
      pss_peak_kb: this.pssPeakKb,
      rss_hwm_kb: this.rssHwmKb,
    };
  }
}

/** Derived docs/21 columns for one 001 sample row. */
function derive001Sample(r: SegmentRecord): Record<string, unknown> {
  const audioDurationMs = Number(((r.audio_bytes / 2 / 16000) * 1000).toFixed(1));
  const serviceFirstChunkMs = r.first_audio_ms !== null && r.ack_rtt_ms !== null
    ? Number((r.first_audio_ms - r.ack_rtt_ms).toFixed(2))
    : null;
  // online synthesis span: speak accepted -> segment_done minus the accepted
  // control RTT (no artificial playback wait: segment_done lands with the
  // last ring write, ahead of the 1x drain).
  const synthSpanMs = r.segment_done_t_ms !== null
    ? Number((r.segment_done_t_ms - r.speak_t_ms - (r.ack_rtt_ms ?? 0)).toFixed(2))
    : null;
  return {
    ...r,
    audio_duration_ms: audioDurationMs,
    service_first_chunk_ms: serviceFirstChunkMs,
    synth_span_ms: synthSpanMs,
    rtf_online: synthSpanMs !== null && audioDurationMs > 0
      ? Number((synthSpanMs / audioDurationMs).toFixed(4))
      : null,
  };
}

/** One E4 leg: real provider (spawns the ltvox service) + one harness process. */
class Leg {
  run0 = performance.now();
  records = new Map<string, SegmentRecord>();
  errorEvents: TtsEvent[] = [];
  #wakeups: Array<() => boolean> = [];
  harness: HarnessHandle;
  pump: FeedPump;
  eventsPath: string;
  speakFailures = 0;
  session!: TtsServiceSession;
  consumerDone: Promise<void> = Promise.resolve();
  #pending: Promise<TtsServiceSession>;

  private constructor(
    a: Args,
    provider: TtsServiceProvider,
    sessionId: string,
    rate: number,
    label: string,
    maxSeconds: number,
    pace: number,
    frontierLog: boolean,
  ) {
    this.harness = spawnHarness(a, rate, label, maxSeconds, frontierLog);
    this.pump = new FeedPump(this.harness.child.stdin, rate, pace);
    this.eventsPath = `${a.outDir}/events-${label}.jsonl`;
    // open() is awaited by the caller before speaking; the abort controller
    // is never fired here (wrapper-level SIGTERM/EXIT traps own teardown).
    this.#pending = provider.open({
      signal: new AbortController().signal,
      session_id: sessionId,
      epoch: 2,
      voice: { voice_id: a.voice, language: "zh-CN", rate: 1 },
      format: { sample_rate: rate, channels: 1, format: "s16le" },
    }) as Promise<TtsServiceSession>;
  }

  static async create(
    a: Args,
    sessionId: string,
    rate: number,
    label: string,
    maxSeconds: number,
    opts?: { pace?: number; frontierLog?: boolean },
  ): Promise<Leg> {
    const provider = new TtsServiceProvider({
      bin: a.serviceBin,
      engine: "ltvox",
      args: ["--model-dir", a.modelDir],
      style: a.style,
      spawnTimeoutMs: 30_000,
    });
    const leg = new Leg(
      a,
      provider,
      sessionId,
      rate,
      label,
      maxSeconds,
      opts?.pace ?? 0,
      opts?.frontierLog ?? false,
    );
    leg.session = await leg.#pending;
    leg.run0 = performance.now();
    return leg;
  }
  wake(): void {
    // Keep waiters whose predicate is still false; only resolved ones drop out.
    this.#wakeups = this.#wakeups.filter((check) => !check());
  }

  notify(): void {
    this.wake();
  }

  /** Resolves when pred() holds; polls wakeups; fuse throws after timeoutMs. */
  waitFor(pred: () => boolean, timeoutMs: number, label: string): Promise<void> {
    const { promise, resolve, reject } = Promise.withResolvers<void>();
    const timer = setTimeout(() => reject(new Error(`timeout waiting for ${label}`)), timeoutMs);
    const check = () => {
      if (pred()) {
        clearTimeout(timer);
        resolve();
        return true;
      }
      return false;
    };
    this.#wakeups.push(check);
    if (check()) this.#wakeups = this.#wakeups.filter((w) => w !== check);
    return promise;
  }

  /** Drains session.events(): timestamps (metric), forward-to-harness, dump. */
  startConsumer(rateExpect: number | null, dumpPath?: string): void {
    const dump = dumpPath ? createWriteStream(dumpPath) : undefined;
    const log = createWriteStream(this.eventsPath);
    let formatViolations = 0;
    this.consumerDone = (async () => {
      for await (const ev of this.session.events()) {
        const t = performance.now() - this.run0;
        const rec = "segment_id" in ev ? this.records.get(ev.segment_id) : undefined;
        log.write(
          JSON.stringify({
            t_ms: Number(t.toFixed(2)),
            type: ev.type,
            segment_id: "segment_id" in ev ? ev.segment_id : null,
            chunk_index: ev.type === "audio" ? ev.chunk_index : null,
            bytes: ev.type === "audio" ? ev.data.byteLength : null,
            sample_rate: ev.type === "audio" ? ev.format.sample_rate : null,
            epoch: ev.epoch,
          }) + "\n",
        );
        if (ev.type === "audio" && ev.data.byteLength > 0) {
          if (
            rateExpect !== null &&
            (ev.format.sample_rate !== rateExpect ||
              ev.format.channels !== 1 ||
              ev.format.format !== "s16le")
          ) {
            formatViolations += 1;
          }
          if (rec && rec.first_audio_ms === null) {
            rec.first_audio_ms = Number((t - rec.speak_t_ms).toFixed(2));
          }
          if (rec) {
            rec.audio_chunks += 1;
            rec.audio_bytes += ev.data.byteLength;
          }
          this.pump.push(frame(1, ev.data));
          dump?.write(Buffer.from(ev.data));
        } else if (ev.type === "segment_done") {
          if (rec && rec.segment_done_t_ms === null) {
            rec.segment_done_t_ms = Number(t.toFixed(2));
          }
        } else if (ev.type === "error") {
          this.errorEvents.push(ev);
        }
        this.wake();
      }
      this.notify();
    })();
    this.formatViolationsRef = () => formatViolations;
  }

  formatViolationsRef: () => number = () => 0;

  /** speak one final=true segment and wait for its segment_done. */
  async speakSegment(index: number, textId: string, text: string, chars: number, fuseMs: number): Promise<SegmentRecord> {
    const segmentId = `e4seg-${String(index + 1).padStart(3, "0")}`;
    const rec: SegmentRecord = {
      segment_id: segmentId,
      text_id: textId,
      text_chars: chars,
      speak_t_ms: 0,
      ack_rtt_ms: null,
      first_audio_ms: null,
      audio_chunks: 0,
      audio_bytes: 0,
      segment_done_t_ms: null,
    };
    this.records.set(segmentId, rec);
    rec.speak_t_ms = performance.now() - this.run0;
    await this.session.speak({ segment_id: segmentId, revision: 1, text, final: true });
    // Resolves on tts.speak_accepted (service accept point, docs/21
    // service_first_chunk_ms decomposition).
    rec.ack_rtt_ms = Number((performance.now() - this.run0 - rec.speak_t_ms).toFixed(2));
    await this.waitFor(
      () => rec.segment_done_t_ms !== null || this.errorEvents.length > 0,
      fuseMs,
      `segment_done ${segmentId}`,
    );
    return rec;
  }

  /** speak without waiting for segment_done (multi-segment burst supply). */
  beginSegment(index: number, textId: string, text: string, chars: number): SegmentRecord {
    const segmentId = `e4seg-${String(index + 1).padStart(3, "0")}`;
    const rec: SegmentRecord = {
      segment_id: segmentId,
      text_id: textId,
      text_chars: chars,
      speak_t_ms: 0,
      ack_rtt_ms: null,
      first_audio_ms: null,
      audio_chunks: 0,
      audio_bytes: 0,
      segment_done_t_ms: null,
    };
    this.records.set(segmentId, rec);
    rec.speak_t_ms = performance.now() - this.run0;
    void this.session.speak({ segment_id: segmentId, revision: 1, text, final: true }).catch((e) => {
      this.speakFailures += 1;
      console.error(`speak ${segmentId} failed: ${(e as Error).message}`);
    });
    return rec;
  }

  /** export pump-side supply metrics (paced-injection evidence). */
  supplyStats(): { supplied_audio_s: number; supply_span_s: number } {
    return {
      supplied_audio_s: Number(this.pump.supplied_audio_s.toFixed(3)),
      supply_span_s: Number(this.pump.supply_span_s.toFixed(3)),
    };
  }

  async finish(drainMs: number, exitGraceMin: number): Promise<{ harness_stats: Record<string, unknown>; harness_exit: string }> {
    await this.session.end();
    await this.consumerDone;
    await this.pump.finish(drainMs);
    await this.session.close().catch(() => {});
    const harness_exit = await waitForHarness(this.harness, exitGraceMin);
    return { harness_stats: readHarnessStats(this.harness.statsPath), harness_exit };
  }
}

async function waitForHarness(h: HarnessHandle, graceMin: number): Promise<string> {
  const { promise, resolve } = Promise.withResolvers<number>();
  const timer = setTimeout(() => resolve(-1), graceMin * 60_000);
  void once(h.child, "exit").then(() => {
    clearTimeout(timer);
    resolve(0);
  });
  const code = await promise;
  if (code === -1) {
    h.child.kill("SIGTERM");
    await once(h.child, "exit").catch(() => {});
    return "timeout_killed";
  }
  return `exited:${h.child.exitCode}`;
}

function writeSummaryJson(path: string, obj: unknown): void {
  writeFileSync(path, JSON.stringify(obj, null, 2) + "\n", "utf8");
}

interface Corpus {
  sha256: string;
  items: Array<{ id: string; subset: string; text: string; chars_cjk: number }>;
}

function loadCorpusBase(a: Args): Corpus {
  const corpus = JSON.parse(readFileSync(a.corpus, "utf8")) as {
    corpus_sha256: string;
    items: Array<{ id: string; subset: string; text: string; chars_cjk: number }>;
  };
  return { sha256: corpus.corpus_sha256, items: corpus.items.filter((it) => it.subset === a.subset) };
}

async function runTest001(a: Args): Promise<number> {
  const corpus = JSON.parse(readFileSync(a.corpus, "utf8")) as {
    corpus_sha256: string;
    items: Array<{ id: string; subset: string; text: string; chars_cjk: number }>;
  };
  const items = corpus.items.filter((it) => it.subset === a.subset).slice(0, a.n);
  if (items.length < 20 && !a.smoke) {
    throw new Error(`need >=20 samples (smoke runs need --smoke 1), corpus subset yields ${items.length}`);
  }
  const startedAt = new Date().toISOString();
  const leg = await Leg.create(a, "e4-tts001", 16000, "tts001", 2400);
  leg.startConsumer(16000);
  const mem = new MemSampler();
  mem.start([
    { label: "service", pid: leg.session.servicePid ?? 0 },
    { label: "harness", pid: leg.harness.child.pid ?? 0 },
  ]);
  let failures = 0;
  for (let i = 0; i < items.length; i += 1) {
    const it = items[i];
    try {
      await leg.speakSegment(i, it.id, it.text, it.chars_cjk, 180_000);
      if (leg.errorEvents.length > 0) {
        failures += 1;
        console.error(`sample ${i + 1}: error event ${JSON.stringify(leg.errorEvents)}`);
        break;
      }
    } catch (e) {
      failures += 1;
      console.error(`sample ${i + 1} failed: ${(e as Error).message}`);
      break;
    }
  }
  const tail = await leg.finish(120_000, 30);
  mem.stop();
  const records = [...leg.records.values()].map(derive001Sample);
  const incomplete = records.filter((r) => r.first_audio_ms === null).length;
  writeSummaryJson(`${a.outDir}/EV-TTS-003-driver.json`, {
    test: "TEST-TTS-001",
    env_level: "E4",
    smoke: a.smoke,
    run_started_at: startedAt,
    engine: "ltvox (real, pinned upstream; fake/E3 excluded)",
    voice_id: a.voice,
    style: a.style,
    negotiated_format: { sample_rate: 16000, channels: 1, format: "s16le" },
    playback: {
      harness: basename(a.harnessBin),
      target_node: a.node,
      ...tail,
      events_file: basename(leg.eventsPath),
    },
    corpus: {
      file: basename(a.corpus),
      sha256: corpus.corpus_sha256,
      subset: a.subset,
      selected: items.length,
    },
    samples: records,
    sample_count: records.length,
    incomplete,
    error_events: leg.errorEvents.length,
    speak_failures: failures,
    client_stats: leg.session.clientStats,
    ring_dropped: leg.session.ringDropped,
    service_pid: leg.session.servicePid,
    memory_sampling: mem.summary(),
  });
  return failures === 0 && incomplete === 0 && leg.errorEvents.length === 0 ? 0 : 1;
}

async function runTest006(a: Args): Promise<number> {
  const text = a.text006;
  if (!text) throw new Error("--text006 required");
  const plan = [
    { rate: 16000, label: "16k-run1", dump: "e4-006-16k-run1.pcm" },
    { rate: 24000, label: "24k", dump: "e4-006-24k.pcm" },
    { rate: 48000, label: "48k", dump: "e4-006-48k.pcm" },
    { rate: 16000, label: "16k-repeat", dump: "e4-006-16k-run2.pcm" },
  ];
  const startedAt = new Date().toISOString();
  const phases: Array<Record<string, unknown>> = [];
  let rc = 0;
  for (let i = 0; i < plan.length; i += 1) {
    const p = plan[i];
    const leg = await Leg.create(a, `e4-006-${p.label}`, p.rate, p.label, 600);
    const dumpPath = `${a.outDir}/${p.dump}`;
    leg.startConsumer(p.rate, dumpPath);
    const rec = await leg.speakSegment(0, "e4-006-text", text, text.length, 180_000);
    const tail = await leg.finish(120_000, 15);
    const violations = leg.formatViolationsRef();
    phases.push({
      rate: p.rate,
      label: p.label,
      determinism_probe: p.label === "16k-repeat",
      pcm_file: basename(dumpPath),
      pcm_sha256: sha256File(dumpPath),
      audio_bytes: rec.audio_bytes,
      pcm_samples: rec.audio_bytes / 2,
      duration_s: Number((rec.audio_bytes / 2 / p.rate).toFixed(4)),
      audio_chunks: rec.audio_chunks,
      first_audio_ms: rec.first_audio_ms,
      segment_done: rec.segment_done_t_ms !== null,
      negotiated_format_violations: violations,
      error_events: leg.errorEvents.length,
      ...tail,
      events_file: basename(leg.eventsPath),
      client_stats: leg.session.clientStats,
      ring_dropped: leg.session.ringDropped,
    });
    if (leg.errorEvents.length > 0 || violations > 0 || rec.segment_done_t_ms === null) rc = 1;
  }
  writeSummaryJson(`${a.outDir}/EV-TTS-004-driver.json`, {
    test: "TEST-TTS-006",
    env_level: "E4",
    run_started_at: startedAt,
    engine: "ltvox (real, pinned upstream; fake/E3 excluded)",
    voice_id: a.voice,
    style: a.style,
    text,
    text_chars: text.length,
    playback_target_node: a.node,
    phases,
  });
  return rc;
}

/** TEST-TTS-002 (issue #64): staging-buffer E4, fast (natural + burst) and
 * slow (controlled <1x paced) supply phases against the 200-frame waterline. */
async function runTest002(a: Args): Promise<number> {
  const corpus = loadCorpusBase(a);
  const items = corpus.items;
  if (items.length < 6) throw new Error("corpus base subset too small for 002 phases");
  const pace = a.pace > 0 && a.pace < 1 ? a.pace : 0.5;
  const plan = [
    { label: "fast-single", texts: [items[11]], pace: 0, maxSeconds: 120 },
    { label: "fast-burst", texts: items.slice(0, 4), pace: 0, maxSeconds: 240 },
    { label: "slow-paced", texts: items.slice(4, 6), pace, maxSeconds: 420 },
  ];
  const startedAt = new Date().toISOString();
  const phases: Array<Record<string, unknown>> = [];
  let rc = 0;
  for (const p of plan) {
    const leg = await Leg.create(a, `e4-002-${p.label}`, 16000, p.label, p.maxSeconds, {
      pace: p.pace,
      frontierLog: true,
    });
    leg.startConsumer(16000);
    if (p.label === "fast-burst") {
      // multi-segment back-to-back queueing: service FIFO worker outruns 1x playback
      for (let i = 0; i < p.texts.length; i += 1) {
        const it = p.texts[i];
        leg.beginSegment(i, it.id, it.text, it.chars_cjk);
      }
      await leg.waitFor(
        () =>
          [...leg.records.values()].every((r) => r.segment_done_t_ms !== null) ||
          leg.errorEvents.length > 0,
        300_000,
        "all burst segment_done",
      );
    } else {
      for (let i = 0; i < p.texts.length; i += 1) {
        const it = p.texts[i];
        await leg.speakSegment(i, it.id, it.text, it.chars_cjk, 180_000);
      }
    }
    // read supply metrics only after the pump finished delivering (paced
    // queues are still in flight while segments are being spoken)
    const tail = await leg.finish(p.pace > 0 ? 360_000 : 120_000, 15);
    const supply = leg.supplyStats();
    const records = [...leg.records.values()];
    const missingDone = records.filter((r) => r.segment_done_t_ms === null).length;
    phases.push({
      phase: p.label,
      supply_pace_x_realtime: p.pace === 0 ? "natural (engine >>1x)" : p.pace,
      texts: p.texts.map((it) => ({ text_id: it.id, chars: it.chars_cjk })),
      segments: records,
      segments_missing_done: missingDone,
      supply,
      error_events: leg.errorEvents.length,
      speak_failures: leg.speakFailures,
      ...tail,
      events_file: basename(leg.eventsPath),
      frontier_log: `frontier-${p.label}.jsonl`,
      ledger_file: `ledger-${p.label}.jsonl`,
      client_stats: leg.session.clientStats,
      ring_dropped: leg.session.ringDropped,
    });
    if (leg.errorEvents.length > 0 || leg.speakFailures > 0 || missingDone > 0) rc = 1;
    const hs = tail.harness_stats;
    console.log(
      `phase ${p.label}: peak=${hs.peak_staged_frames} dropped=${hs.ring_dropped} ` +
        `underrun=${hs.underrun_frames}`,
    );
  }
  writeSummaryJson(`${a.outDir}/EV-TTS-005-driver.json`, {
    test: "TEST-TTS-002",
    env_level: "E4",
    run_started_at: startedAt,
    engine: "ltvox (real, pinned upstream; fake/E3 excluded)",
    voice_id: a.voice,
    style: a.style,
    negotiated_format: { sample_rate: 16000, channels: 1, format: "s16le" },
    playback_target_node: a.node,
    waterline_frames: 200,
    slow_phase_pace: pace,
    corpus: { file: basename(a.corpus), sha256: corpus.sha256, subset: a.subset },
    phases,
  });
  return rc;
}

/** TEST-TTS-004 (issue #64): continuous native frontier sampling E4. */
async function runTest004(a: Args): Promise<number> {
  const items = loadCorpusBase(a).items;
  if (items.length < 8) throw new Error("corpus base subset too small for 004 segments");
  const startedAt = new Date().toISOString();
  const leg = await Leg.create(a, "e4-004-frontier", 16000, "frontier", 240, {
    frontierLog: true,
  });
  leg.startConsumer(16000);
  for (let i = 0; i < 3; i += 1) {
    const it = items[6 + i];
    await leg.speakSegment(i, it.id, it.text, it.chars_cjk, 180_000);
  }
  const tail = await leg.finish(120_000, 15);
  const supply = leg.supplyStats();
  const records = [...leg.records.values()];
  const rc = leg.errorEvents.length > 0 || records.some((r) => r.segment_done_t_ms === null) ? 1 : 0;
  writeSummaryJson(`${a.outDir}/EV-TTS-006-driver.json`, {
    test: "TEST-TTS-004",
    env_level: "E4",
    run_started_at: startedAt,
    engine: "ltvox (real, pinned upstream; fake/E3 excluded)",
    voice_id: a.voice,
    style: a.style,
    negotiated_format: { sample_rate: 16000, channels: 1, format: "s16le" },
    playback_target_node: a.node,
    sampler: "harness native FrontierMonitor, ~5 ms cadence, exported via --frontier-log",
    frontier_log: "frontier-frontier.jsonl",
    ledger_file: "ledger-frontier.jsonl",
    segments: records,
    supply,
    error_events: leg.errorEvents.length,
    ...tail,
    events_file: basename(leg.eventsPath),
    client_stats: leg.session.clientStats,
    ring_dropped: leg.session.ringDropped,
  });
  return rc;
}

async function main(): Promise<number> {
  const a = parseArgs(process.argv.slice(2));
  mkdirSync(a.outDir, { recursive: true });
  console.log(`E4 driver start test=${a.test} node=${a.node} out=${a.outDir}`);
  if (a.test === "001") return await runTest001(a);
  if (a.test === "002") return await runTest002(a);
  if (a.test === "004") return await runTest004(a);
  return await runTest006(a);
}

process.exitCode = await main();
