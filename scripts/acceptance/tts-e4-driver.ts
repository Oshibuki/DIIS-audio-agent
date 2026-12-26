/**
 * P5-V8 (issue #63) E4 driver: real LtVox engine -> real TS client (src/tts)
 * -> real PipeWire playback through diis_tts_playback_harness.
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
  test: "001" | "006";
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
    smoke: false,
  };
  for (let i = 0; i < argv.length; i += 2) {
    const key = argv[i];
    const value = argv[i + 1];
    if (value === undefined) throw new Error(`missing value for ${key}`);
    switch (key) {
      case "--test":
        if (value !== "001" && value !== "006") throw new Error(`bad --test ${value}`);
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

function spawnHarness(a: Args, rate: number, label: string, maxSeconds: number): HarnessHandle {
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
 * gate; the harness keeps its own gate for honest device backpressure. */
class FeedPump {
  #queue: Buffer[] = [];
  #pumping = false;
  #stdin: NodeJS.WritableStream;

  constructor(stdin: NodeJS.WritableStream) {
    this.#stdin = stdin;
  }

  push(chunk: Buffer): void {
    this.#queue.push(chunk);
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
      const buf = this.#queue.shift() as Buffer;
      if (!this.#stdin.write(buf)) {
        await once(this.#stdin, "drain");
      }
    }
    this.#pumping = false;
  }
}

interface SegmentRecord {
  segment_id: string;
  text_id: string;
  text_chars: number;
  speak_t_ms: number;
  first_audio_ms: number | null;
  audio_chunks: number;
  audio_bytes: number;
  segment_done_t_ms: number | null;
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
  ) {
    this.harness = spawnHarness(a, rate, label, maxSeconds);
    this.pump = new FeedPump(this.harness.child.stdin);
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
  ): Promise<Leg> {
    const provider = new TtsServiceProvider({
      bin: a.serviceBin,
      engine: "ltvox",
      args: ["--model-dir", a.modelDir],
      style: a.style,
      spawnTimeoutMs: 30_000,
    });
    const leg = new Leg(a, provider, sessionId, rate, label, maxSeconds);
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
      first_audio_ms: null,
      audio_chunks: 0,
      audio_bytes: 0,
      segment_done_t_ms: null,
    };
    this.records.set(segmentId, rec);
    rec.speak_t_ms = performance.now() - this.run0;
    await this.session.speak({ segment_id: segmentId, revision: 1, text, final: true });
    await this.waitFor(
      () => rec.segment_done_t_ms !== null || this.errorEvents.length > 0,
      fuseMs,
      `segment_done ${segmentId}`,
    );
    return rec;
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
  const records = [...leg.records.values()];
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

async function main(): Promise<number> {
  const a = parseArgs(process.argv.slice(2));
  mkdirSync(a.outDir, { recursive: true });
  console.log(`E4 driver start test=${a.test} node=${a.node} out=${a.outDir}`);
  if (a.test === "001") return await runTest001(a);
  return await runTest006(a);
}

process.exitCode = await main();
