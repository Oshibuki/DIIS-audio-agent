/**
 * P5-V10 (issue #65) TEST-TTS-007 E4 driver: dual independent-OS-process LtVox
 * sessions switching at a segment boundary through ONE PipeWire output.
 *
 * Topology (Q18 per docs/20 §进程与拓扑 / issue-55 §E4 播放链路):
 *   session A (voice ltvox-01, service pid Pa) and session B (voice ltvox-02,
 *   service pid Pb) are two dedicated diis-tts-ltvox-service OS processes
 *   (TtsServiceProvider: one process per session, RK-13 structural isolation).
 *   Both event streams feed ONE diis_tts_playback_harness stdin; every A chunk
 *   is tagged generation=1, every B chunk generation=2. The first gen-2 chunk
 *   bumps the harness playback_generation at the segment boundary; late gen-1
 *   PCM is rejected wholesale (stale_chunks) and gen-1 frames already staged
 *   are dropped at the sink (discarded_stale_frames) — explicit_stop is never
 *   used for the switch (docs/20 §切换与在途取消的隔离).
 *
 * Phases (each gets a fresh provider pair + harness instance):
 *   natural-switch  baseline A->B segment-boundary switch, A keeps running
 *   cancel-switch   sessionA.cancel() injected mid-switch (V3 terminal semantics
 *                   measured client-side, no new service behaviour)
 *   kill9-switch    kill -9 of service process A mid-switch (isolation: B
 *                   unaffected, single UNAVAILABLE error, no orphan/tmp leak)
 *
 * Process-isolation evidence (captured live at the switch instant of phase 1):
 *   distinct PIDs both alive, distinct 0700 temp socket dirs (basename only,
 *   ADR-016 masking), distinct service-owned ring memfd inodes from
 *   /proc/<pid>/maps, per-PID VmRSS, and a pgrep count proving open() spawned
 *   exactly two service processes (never a shared process).
 *
 * The wrapper (tts-e4-007.sh) owns the Profile V route snapshot/restore; this
 * driver only reads the runtime-queried --node. All artifacts land under
 * --out-dir with relative/basename-only paths (home-dir-free).
 */
import { execFileSync, spawn, type ChildProcessWithoutNullStreams } from "node:child_process";
import { createWriteStream, existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { basename } from "node:path";
import { once } from "node:events";
import process from "node:process";

import type { TtsEvent } from "../../schemas/diis-v0.3.schema.ts";
import { TtsServiceProvider, type TtsServiceSession } from "../../src/tts/provider.ts";

interface Args {
  outDir: string;
  serviceBin: string;
  harnessBin: string;
  modelDir: string;
  node: string;
  voiceA: string;
  voiceB: string;
  style: number;
  corpus: string;
  subset: string;
}

function parseArgs(argv: string[]): Args {
  const args: Args = {
    outDir: "build/tts-e4-007/out",
    serviceBin: "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service",
    harnessBin: "build/native-ltvox/audio-worker/diis_tts_playback_harness",
    modelDir: "",
    node: "",
    voiceA: "ltvox-01",
    voiceB: "ltvox-02",
    style: 1,
    corpus: "evidence/tts/corpus/tts-eval-corpus.json",
    subset: "base",
  };
  for (let i = 0; i < argv.length; i += 2) {
    const key = argv[i];
    const value = argv[i + 1];
    if (value === undefined) throw new Error(`missing value for ${key}`);
    switch (key) {
      case "--out-dir": args.outDir = value; break;
      case "--service-bin": args.serviceBin = value; break;
      case "--harness-bin": args.harnessBin = value; break;
      case "--model-dir": args.modelDir = value; break;
      case "--node": args.node = value; break;
      case "--voice-a": args.voiceA = value; break;
      case "--voice-b": args.voiceB = value; break;
      case "--style": args.style = Number(value); break;
      case "--corpus": args.corpus = value; break;
      case "--subset": args.subset = value; break;
      default: throw new Error(`unknown arg ${key}`);
    }
  }
  if (!args.node) throw new Error("--node <sink.node.name> required (runtime-queried)");
  if (!existsSync(args.modelDir)) throw new Error(`model dir missing: ${basename(args.modelDir)}`);
  return args;
}

function frame(gen: number, payload: Uint8Array): Buffer {
  const head = Buffer.allocUnsafe(8);
  head.writeUInt32LE(payload.byteLength, 0);
  head.writeUInt32LE(gen, 4);
  return Buffer.concat([head, Buffer.from(payload)]);
}

// ---------- /proc observation helpers (read-only, no sudo) ----------

function procAlive(pid: number): boolean {
  return pid > 0 && existsSync(`/proc/${pid}`);
}

function procSocketDir(pid: number): { socket: string; dir: string } | null {
  try {
    const parts = readFileSync(`/proc/${pid}/cmdline`, "latin1").split("\0").filter(Boolean);
    const i = parts.indexOf("--socket");
    if (i >= 0 && parts[i + 1]) {
      return { socket: parts[i + 1], dir: parts[i + 1].slice(0, parts[i + 1].lastIndexOf("/")) };
    }
  } catch { /* process already gone */ }
  return null;
}

function procVmRssKb(pid: number): number | null {
  try {
    const m = readFileSync(`/proc/${pid}/status`, "utf8").match(/^VmRSS:\s+(\d+) kB$/m);
    return m ? Number(m[1]) : null;
  } catch {
    return null;
  }
}

/** Service-owned ring memfd ("/memfd:...") mappings from /proc/<pid>/maps
 * (`range perms offset dev inode pathname`): distinct inodes prove the two
 * service processes share no ring region. */
function procMemfdInodes(pid: number): Array<{ dev: string; inode: string; name: string }> {
  try {
    const out: Array<{ dev: string; inode: string; name: string }> = [];
    for (const line of readFileSync(`/proc/${pid}/maps`, "utf8").split("\n")) {
      if (!line.includes("/memfd:")) continue;
      const cols = line.trim().split(/\s+/);
      if (cols.length >= 6) out.push({ dev: cols[3], inode: cols[4], name: cols.slice(5).join(" ") });
    }
    return out;
  } catch {
    return [];
  }
}

function servicePids(): number[] {
  try {
    // -f also matches this driver (its --service-bin argv contains the binary
    // name), so drop our own pid explicitly.
    const out = execFileSync("pgrep", ["-f", "diis-tts-ltvox-service"], { encoding: "utf8" });
    return out.split("\n").map((s) => Number(s.trim())).filter((n) => n > 0 && n !== process.pid);
  } catch {
    return [];
  }
}

// ---------- harness + feed pump ----------

interface HarnessHandle {
  child: ChildProcessWithoutNullStreams;
  statsPath: string;
  label: string;
}

function spawnHarness(a: Args, label: string, maxSeconds: number): HarnessHandle {
  const statsPath = `${a.outDir}/stats-${label}.json`;
  const child = spawn(
    a.harnessBin,
    [
      "--node", a.node,
      "--rate", "16000",
      "--channels", "1",
      "--scenario", `e4-007-${label}`,
      "--stats", statsPath,
      "--ledger", `${a.outDir}/ledger-${label}.jsonl`,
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

/** Shared stdin feed for both sessions. A-side items are paced `pace` x
 * realtime (V9 TEST-TTS-002 injection precedent) so at the switch instant the
 * harness waterline pins ~200 staged old-gen frames while ~2 s of old PCM is
 * still in flight. B-side items are front-inserted (unshift): the two service
 * processes are independent event sources and the switch stream is forwarded
 * the moment it arrives — a strict A-then-B FIFO would instead drain the whole
 * old stream before the generation bump ever reached the harness and would not
 * exercise the late-arrival seam at all. */
class FeedPump {
  #queue: Array<{ buf: Buffer; dueMs: number }> = [];
  #pumping = false;
  #stdin: NodeJS.WritableStream;
  #pace: number;
  #t0 = 0;
  #cumAudioS = 0;
  #cumPacedS = 0;

  supplied_audio_s = 0;
  chunks_written = 0;
  chunks_queued = 0;

  constructor(stdin: NodeJS.WritableStream, pace: number) {
    this.#stdin = stdin;
    this.#pace = pace;
  }

  push(chunk: Buffer, role: "A" | "B"): void {
    let dueMs = 0;
    const audioS = chunk.byteLength / 2 / 16000; // negotiated 16k s16le mono
    this.#cumAudioS += audioS;
    if (role === "A" && this.#pace > 0) {
      if (this.#t0 === 0) this.#t0 = Date.now();
      this.#cumPacedS += audioS;
      dueMs = this.#t0 + (this.#cumPacedS / this.#pace) * 1000;
    }
    const item = { buf: chunk, dueMs };
    if (role === "B") this.#queue.unshift(item);
    else this.#queue.push(item);
    this.chunks_queued += 1;
    void this.#drain();
  }

  /** Switch instant: old-stream items still queued (in flight client-side) are
   * flushed to the harness at full speed — they arrive AFTER the generation
   * bump and must all be rejected wholesale at the chunk seam. */
  release(): void {
    this.#pace = 0;
    for (const item of this.#queue) item.dueMs = 0;
  }

  async finish(timeoutMs: number): Promise<void> {
    const deadline = Date.now() + timeoutMs;
    while (this.#queue.length > 0 || this.#pumping) {
      if (Date.now() >= deadline) break;
      const { promise, resolve } = Promise.withResolvers<void>();
      setTimeout(resolve, 20);
      await promise;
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
      this.chunks_written += 1;
    }
    this.supplied_audio_s = this.#cumAudioS;
    this.#pumping = false;
  }
}

// ---------- one dual-session switch phase ----------

interface SegmentRecord {
  segment_id: string;
  text_id: string;
  speak_t_ms: number;
  first_audio_ms: number | null;
  audio_chunks: number;
  audio_bytes: number;
  segment_done_t_ms: number | null;
}

interface SessionStream {
  role: "A" | "B";
  gen: number;
  provider: TtsServiceProvider;
  session: TtsServiceSession;
  records: Map<string, SegmentRecord>;
  errorEvents: Extract<TtsEvent, { type: "error" }>[];
  eventCount: number;
  eventsPath: string;
  terminalEventCount: number | null; // count observed at terminal moment (cancel/kill)
  consumerDone: Promise<void>;
}

class Phase {
  a: Args;
  label: string;
  run0 = performance.now();
  tSwitchMs = 0;
  pump: FeedPump;
  harness: HarnessHandle;
  streamA!: SessionStream;
  streamB!: SessionStream;
  #wakeups: Array<() => boolean> = [];
  switch: Record<string, unknown> = {};
  isolation: Record<string, unknown> = {};
  #pumpClosed = false;

  constructor(a: Args, label: string) {
    this.a = a;
    this.label = label;
    this.harness = spawnHarness(a, label, 180);
    this.pump = new FeedPump(this.harness.child.stdin, 1.5);
  }

  async openStreams(voiceA: string, voiceB: string, sessionId: string): Promise<void> {
    this.streamA = await this.#openStream("A", 1, voiceA, `${sessionId}-a`);
    this.streamB = await this.#openStream("B", 2, voiceB, `${sessionId}-b`);
  }

  async #openStream(role: "A" | "B", gen: number, voice: string, sessionId: string): Promise<SessionStream> {
    const a = this.a;
    const provider = new TtsServiceProvider({
      bin: a.serviceBin,
      engine: "ltvox",
      args: ["--model-dir", a.modelDir],
      style: a.style,
      spawnTimeoutMs: 30_000,
    });
    const session = (await provider.open({
      signal: new AbortController().signal,
      session_id: sessionId,
      epoch: 2,
      voice: { voice_id: voice, language: "zh-CN", rate: 1 },
      format: { sample_rate: 16000, channels: 1, format: "s16le" },
    })) as TtsServiceSession;
    const st: SessionStream = {
      role, gen, provider, session,
      records: new Map(),
      errorEvents: [],
      eventCount: 0,
      eventsPath: `${a.outDir}/events-${this.label}-${role === "A" ? "a" : "b"}.jsonl`,
      terminalEventCount: null,
      consumerDone: Promise.resolve(),
    };
    this.#startConsumer(st);
    return st;
  }

  #startConsumer(st: SessionStream): void {
    const log = createWriteStream(st.eventsPath);
    st.consumerDone = (async () => {
      try {
        for await (const ev of st.session.events()) {
          const t = performance.now() - this.run0;
          const rec = "segment_id" in ev ? st.records.get(ev.segment_id) : undefined;
          log.write(
            JSON.stringify({
              t_ms: Number(t.toFixed(2)),
              type: ev.type,
              segment_id: "segment_id" in ev ? ev.segment_id : null,
              chunk_index: ev.type === "audio" ? ev.chunk_index : null,
              bytes: ev.type === "audio" ? ev.data.byteLength : null,
              code: ev.type === "error" ? ev.error.code : null,
              epoch: ev.epoch,
            }) + "\n",
          );
          st.eventCount += 1;
          if (ev.type === "audio" && ev.data.byteLength > 0) {
            if (rec && rec.first_audio_ms === null) rec.first_audio_ms = Number((t - rec.speak_t_ms).toFixed(2));
            if (rec) {
              rec.audio_chunks += 1;
              rec.audio_bytes += ev.data.byteLength;
            }
            this.pump.push(frame(st.gen, ev.data), st.role);
          } else if (ev.type === "segment_done" && rec) {
            if (rec.segment_done_t_ms === null) rec.segment_done_t_ms = Number(t.toFixed(2));
          } else if (ev.type === "error") {
            st.errorEvents.push(ev);
          }
          this.wake();
        }
      } catch (e) {
        console.error(`consumer ${st.role} threw: ${(e as Error).message}`);
      }
      this.wake();
    })();
  }

  beginSegment(st: SessionStream, index: number, textId: string, text: string): void {
    const segmentId = `e4007-${st.role.toLowerCase()}-${String(index + 1).padStart(3, "0")}`;
    const rec: SegmentRecord = {
      segment_id: segmentId, text_id: textId, speak_t_ms: 0,
      first_audio_ms: null, audio_chunks: 0, audio_bytes: 0, segment_done_t_ms: null,
    };
    st.records.set(segmentId, rec);
    rec.speak_t_ms = performance.now() - this.run0;
    void st.session.speak({ segment_id: segmentId, revision: 1, text, final: true }).catch((e) => {
      console.error(`speak ${segmentId} failed: ${(e as Error).message}`);
    });
  }

  wake(): void {
    this.#wakeups = this.#wakeups.filter((check) => !check());
  }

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

  sleep(ms: number): Promise<void> {
    const { promise, resolve } = Promise.withResolvers<void>();
    setTimeout(() => {
      this.wake();
      resolve();
    }, ms);
    return promise;
  }

  /** Snapshot everything the isolation evidence needs at the switch instant. */
  captureSwitchState(): void {
    const pidA = this.streamA.session.servicePid ?? -1;
    const pidB = this.streamB.session.servicePid ?? -1;
    const sockA = procSocketDir(pidA);
    const sockB = procSocketDir(pidB);
    const memA = procMemfdInodes(pidA);
    const memB = procMemfdInodes(pidB);
    const inodeSet = (xs: Array<{ dev: string; inode: string }>) =>
      [...new Set(xs.map((x) => `${x.dev}:${x.inode}`))].sort();
    this.isolation = {
      pid_a: pidA,
      pid_b: pidB,
      distinct_pids: pidA !== pidB && pidA > 0 && pidB > 0,
      both_alive_at_switch: procAlive(pidA) && procAlive(pidB),
      socket_dir_a: sockA ? basename(sockA.dir) : null,
      socket_dir_b: sockB ? basename(sockB.dir) : null,
      distinct_socket_dirs: !!sockA && !!sockB && sockA.dir !== sockB.dir,
      socket_dirs_exist: !!sockA && !!sockB && existsSync(sockA.dir) && existsSync(sockB.dir),
      vm_rss_kb_a: procVmRssKb(pidA),
      vm_rss_kb_b: procVmRssKb(pidB),
      memfd_inodes_a: inodeSet(memA),
      memfd_inodes_b: inodeSet(memB),
      ring_memfd_disjoint: inodeSet(memA).length > 0 && inodeSet(memB).length > 0 &&
        inodeSet(memA).every((x) => !inodeSet(memB).includes(x)),
      service_pids_seen_by_pgrep: servicePids().filter((p) => p === pidA || p === pidB).length,
    };
  }

  /** Idempotent teardown for EVERY exit path (CODING_STANDARDS §4: subprocess
   * and temp-dir cleanup must not sit behind an assertion): closes both
   * sessions (which reaps the service process and its 0700 scratch dir) and
   * stops the harness child. On the normal path finish()/close() have already
   * run, so this is a no-op there. */
  async cleanup(): Promise<void> {
    await Promise.resolve(this.streamA?.session.close().catch(() => {}));
    await Promise.resolve(this.streamB?.session.close().catch(() => {}));
    if (this.harness.child.exitCode === null && this.harness.child.signalCode === null) {
      this.harness.child.kill("SIGTERM");
      const { promise, resolve } = Promise.withResolvers<void>();
      const timer = setTimeout(() => {
        this.harness.child.kill("SIGKILL");
        resolve();
      }, 5000);
      void once(this.harness.child, "exit").then(() => {
        clearTimeout(timer);
        resolve();
      });
      await promise;
    }
  }

  async finish(opts: { endA: boolean }): Promise<Record<string, unknown>> {
    const a = this.a;
    if (opts.endA) {
      await this.streamA.session.end().catch(() => {});
    }
    await this.streamB.session.end().catch(() => {});
    await this.streamB.consumerDone;
    // The pump must end only after BOTH consumers finished (A may still be
    // streaming after the switch; its late chunks are the stale-path input).
    await this.streamA.consumerDone;
    if (!this.#pumpClosed) {
      await this.pump.finish(60_000);
      this.#pumpClosed = true;
    }
    const harnessExit = await waitForHarness(this.harness, 5);
    return {
      harness_stats: readHarnessStats(this.harness.statsPath),
      harness_exit: harnessExit,
      events_a: basename(this.streamA.eventsPath),
      events_b: basename(this.streamB.eventsPath),
      ledger_file: `ledger-${this.label}.jsonl`,
      segments_a: [...this.streamA.records.values()],
      segments_b: [...this.streamB.records.values()],
      error_events_a: this.streamA.errorEvents.map((e) => ({ code: e.error.code, retryable: e.error.retryable })),
      error_events_b: this.streamB.errorEvents.map((e) => ({ code: e.error.code, retryable: e.error.retryable })),
      events_a_after_terminal: this.streamA.terminalEventCount === null
        ? null
        : this.streamA.eventCount - this.streamA.terminalEventCount,
      events_b_total: this.streamB.eventCount,
      pump_supplied_audio_s: Number(this.pump.supplied_audio_s.toFixed(3)),
      pump_chunks_written: this.pump.chunks_written,
      client_stats_a: this.streamA.session.clientStats,
      client_stats_b: this.streamB.session.clientStats,
    };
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

// ---------- phases ----------

interface CorpusItem { id: string; subset: string; text: string; chars_cjk: number }

function loadItems(a: Args): CorpusItem[] {
  const corpus = JSON.parse(readFileSync(a.corpus, "utf8")) as {
    corpus_sha256: string;
    items: Array<CorpusItem & { corpus_sha256?: string }>;
  };
  return corpus.items.filter((it) => it.subset === a.subset);
}

const SWITCH_AFTER_FIRST_CHUNK_MS = 4000; // with the 1.5x supply pace the old
// stream has played ~3.6 s, the staging ring sits at the 200-frame waterline
// and ~3 s of A PCM is still in flight when the B segment is submitted.

async function runPhase(
  a: Args,
  label: string,
  items: CorpusItem[],
  injection: "none" | "cancel" | "kill9",
): Promise<Record<string, unknown>> {
  // Teardown lives in the finally: a mid-phase throw (including the kill -9
  // stage between the SIGKILL and phase.finish) must never strand the two
  // service processes or the harness child.
  const phase = new Phase(a, label);
  try {
  phase.run0 = performance.now();
  const pidsBefore = new Set(servicePids());
  await phase.openStreams(a.voiceA, a.voiceB, `e4-007-${label}`);
  const spawned = servicePids().filter((p) => !pidsBefore.has(p));
  const pidA = phase.streamA.session.servicePid ?? -1;
  const pidB = phase.streamB.session.servicePid ?? -1;
  const sockA = procSocketDir(pidA);
  const sockB = procSocketDir(pidB);

  // A: twelve back-to-back segments (~57 s of speech at the engine's natural
  // >>1x rate; every chunk the client has received by the switch instant is
  // still undelivered PCM) supplied to the harness at a paced 1.5x: by t=4.0 s
  // the waterline pins ~200 staged old-gen frames, ~3.6 s has played and ~20 s
  // of old PCM is in flight between the client queue, the kernel pipe and the
  // staging ring. At the switch the pump releases the queue backlog at full
  // speed so the late-arrival seam is exercised organically (rejected wholesale
  // at the chunk seam AND dropped at the sink); the cancel/kill injections land
  // mid-switch on an open session whose delivered PCM is still being filtered.
  // (Mid-synthesis cancellation itself is TEST-TTS-005 E3 territory, #58.)
  for (let i = 0; i < 12; i += 1) {
    const it = items[i];
    phase.beginSegment(phase.streamA, i, it.id, it.text);
  }
  const anyAudio = () =>
    [...phase.streamA.records.values()].some((r) => r.first_audio_ms !== null);
  await phase.waitFor(anyAudio, 60_000, "A first audio");
  const firstAudioT = performance.now() - phase.run0;
  await phase.sleep(SWITCH_AFTER_FIRST_CHUNK_MS - firstAudioT);

  // B: submit one segment (distinct voice/process). Its first audio chunk
  // carries generation=2 -> harness bumps playback_generation at the segment
  // boundary; A's in-flight + staged PCM is filtered at the two seams.
  const bText = items[12];
  phase.beginSegment(phase.streamB, 0, bText.id, bText.text);
  const bFirstChunk = () => (phase.streamB.records.size > 0 &&
    [...phase.streamB.records.values()][0].first_audio_ms !== null);
  await phase.waitFor(bFirstChunk, 30_000, "B first audio (switch trigger)");
  phase.captureSwitchState();
  phase.pump.release();
  const tSwitchMs = Number((performance.now() - phase.run0).toFixed(2));
  phase.tSwitchMs = tSwitchMs;
  phase.switch = {
    injected: injection,
    t_switch_ms: tSwitchMs,
    a_segments_at_switch: phase.streamA.records.size,
    a_audio_bytes_at_switch: [...phase.streamA.records.values()].reduce((x, r) => x + r.audio_bytes, 0),
    // A-side PCM still queued behind the waterline gate at the switch instant
    // (the organic late-arrival stream that must go through the stale seams):
    a_queued_chunks_at_switch: phase.pump.chunks_queued - phase.pump.chunks_written,
    a_audio_chunks_at_switch: [...phase.streamA.records.values()].reduce((x, r) => x + r.audio_chunks, 0),
  };

  // ---- fault injection: mid-switch, right after the switch was triggered ----
  let injectTms = 0;
  if (injection === "cancel") {
    injectTms = performance.now() - phase.run0;
    await phase.streamA.session.cancel("e4-007-switch-inject");
    phase.streamA.terminalEventCount = phase.streamA.eventCount;
    await phase.sleep(600); // settle window: any further A event would violate
    // the V3 terminal-uniqueness semantics being re-verified here.
  } else if (injection === "kill9") {
    injectTms = performance.now() - phase.run0;
    process.kill(pidA, "SIGKILL");
    const errOne = () => phase.streamA.errorEvents.length >= 1;
    await phase.waitFor(errOne, 30_000, "A single UNAVAILABLE after kill -9");
    phase.streamA.terminalEventCount = phase.streamA.eventCount;
    await phase.sleep(600);
  }

  // Let A run to natural segment completion in the baseline phase (its late
  // PCM keeps exercising the stale path); B always completes.
  await phase.waitFor(
    () => [...phase.streamB.records.values()].every((r) => r.segment_done_t_ms !== null) ||
      phase.streamB.errorEvents.length > 0,
    120_000,
    "B segment_done",
  );
  // B must keep playing after the switch: give the harness one drain cycle of
  // real playback time before closing (B output frames are a switch-quality
  // judgement input).
  const bRec = [...phase.streamB.records.values()][0];
  if (bRec && bRec.first_audio_ms !== null) {
    const needMs = (bRec.audio_bytes / 2 / 16000) * 1000 + 2500;
    const waited = performance.now() - phase.run0 - tSwitchMs;
    if (waited < needMs) await phase.sleep(needMs - waited);
  }

  const tail = await phase.finish({ endA: injection === "none" });
  await phase.streamA.session.close().catch(() => {});
  await phase.streamB.session.close().catch(() => {});

  // ---- leak assertions: pids + temp dirs (recorded exact paths) ----
  const leaked = {
    pid_a_gone: !procAlive(pidA),
    pid_b_gone: !procAlive(pidB),
    socket_dir_a_gone: !sockA || !existsSync(sockA.dir),
    socket_dir_b_gone: !sockB || !existsSync(sockB.dir),
    stray_service_pids: servicePids().length,
  };
  return {
    phase: label,
    injection,
    voices: { a: a.voiceA, b: a.voiceB },
    isolation: { ...phase.isolation, spawned_service_processes: spawned.length, pid_a: pidA, pid_b: pidB },
    switch: { ...phase.switch, inject_t_ms: Number(injectTms.toFixed(2)) },
    leaked,
    ...tail,
  };
  } finally {
    await phase.cleanup();
  }
}

async function main(): Promise<number> {
  const a = parseArgs(process.argv.slice(2));
  mkdirSync(a.outDir, { recursive: true });
  const items = loadItems(a);
  if (items.length < 14) throw new Error("corpus base subset too small for 007 phases");
  console.log(`E4-007 driver start node=${a.node} out=${a.outDir}`);
  const startedAt = new Date().toISOString();
  const phases: Array<Record<string, unknown>> = [];
  let rc = 0;
  for (const plan of [
    { label: "natural", injection: "none" as const },
    { label: "cancel", injection: "cancel" as const },
    { label: "kill9", injection: "kill9" as const },
  ]) {
    let rec: Record<string, unknown>;
    try {
      rec = await runPhase(a, plan.label, items, plan.injection);
    } catch (e) {
      rec = { phase: plan.label, injection: plan.injection, driver_error: (e as Error).message };
      rc = 1;
    }
    phases.push(rec);
    const hs = (rec.harness_stats ?? {}) as Record<string, unknown>;
    console.log(
      `phase ${plan.label}: stale_frames=${hs.discarded_stale_frames} stale_chunks=${hs.stale_chunks} ` +
        `bumps=${hs.generation_bumps} exit=${rec.harness_exit ?? "?"} driver_err=${rec.driver_error ?? "none"}`,
    );
    const { promise: settle, resolve: done } = Promise.withResolvers<void>(); // serial settle
    setTimeout(done, 1500);
    await settle;
  }
  const finalOrphans = servicePids();
  writeFileSync(
    `${a.outDir}/EV-TTS-007-driver.json`,
    JSON.stringify({
      test: "TEST-TTS-007",
      env_level: "E4",
      run_started_at: startedAt,
      engine: "ltvox (real, pinned upstream; fake/E3 excluded)",
      process_model: "one dedicated diis-tts-ltvox-service OS process per session (docs/20 §进程与拓扑, RK-13)",
      switch_mechanism: "generation bump at segment boundary on the shared harness (no explicit_stop)",
      playback_target_node: a.node,
      negotiated_format: { sample_rate: 16000, channels: 1, format: "s16le" },
      supply_pace_x_realtime: 1.5,
      switch_after_first_chunk_ms: SWITCH_AFTER_FIRST_CHUNK_MS,
      phases,
      final_orphan_service_pids: finalOrphans,
    }, null, 2) + "\n",
    "utf8",
  );
  return rc;
}

process.exitCode = await main();
