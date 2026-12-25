/**
 * P4-V7 (#48) target-machine tests: unmodified src/asr/ client against
 * diis-asr-service running SherpaOnlineEngine (DIIS_BUILD_SHERPA_ASR=ON).
 *
 * Default OFF so CI/sandbox keeps zero sherpa dependency. Enable on the target
 * device with:
 *   DIIS_SHERPA_ASR_TEST=1 DIIS_SHERPA_MODEL_DIR=/path/to/bilingual-zh-en-int8 \
 *   node --test --experimental-strip-types tests/contract/asr-sherpa-service.test.ts
 *
 * Note on evidence level: this file verifies engine wiring, dual-track final
 * uniqueness and client/IPC compatibility (E4 device boundary self-check for
 * #48). It intentionally does NOT assert formal E4 PASS of TEST-ASR-001/002/003
 * (formal E4 runs belong to V9 / #51 with frozen corpus manifests and CER).
 */
import test from "node:test";
import assert from "node:assert/strict";
import { chmodSync, existsSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import type { ASRSession, AsrEvent, AudioFrame } from "../../schemas/diis-v0.3.schema.ts";
import { AsrServiceProvider } from "../../src/asr/provider.ts";
import { spawnAsrService, type AsrServiceProcess } from "../../src/asr/spawn.ts";

const ENABLED = process.env.DIIS_SHERPA_ASR_TEST === "1";
const MODEL_DIR = process.env.DIIS_SHERPA_MODEL_DIR ?? "";
const SERVICE_BIN =
  process.env.DIIS_SHERPA_ASR_SERVICE_BIN ?? "build/native-sherpa/services/asr/diis-asr-service";
const PCM16K = { sample_rate: 16000, channels: 1, format: "s16le" } as const;

function loadWav16k(path: string): Int16Array {
  const b = readFileSync(path);
  assert.equal(b.toString("ascii", 0, 4), "RIFF");
  assert.equal(b.toString("ascii", 8, 12), "WAVE");
  let format = 0;
  let channels = 0;
  let bits = 0;
  let rate = 0;
  let dataOff = -1;
  let dataLen = 0;
  for (let pos = 12; pos + 8 <= b.length; ) {
    const id = b.toString("ascii", pos, pos + 4);
    const len = b.readUInt32LE(pos + 4);
    const body = pos + 8;
    if (id === "fmt ") {
      format = b.readUInt16LE(body);
      channels = b.readUInt16LE(body + 2);
      rate = b.readUInt32LE(body + 4);
      bits = b.readUInt16LE(body + 14);
    } else if (id === "data") {
      dataOff = body;
      dataLen = len;
      break;
    }
    pos = body + len + (len & 1);
  }
  assert.ok(format === 1 && channels === 1 && bits === 16 && rate === 16000 && dataOff >= 0, "16k mono s16 wav");
  const out = new Int16Array(Math.floor(dataLen / 2));
  for (let i = 0; i < out.length; i++) out[i] = b.readInt16LE(dataOff + i * 2);
  return out;
}

function frame16k(samples: Int16Array, seq: number): AudioFrame {
  const data = new Uint8Array(320);
  const view = new DataView(data.buffer);
  for (let i = 0; i < 160; i++) view.setInt16(i * 2, samples[i] ?? 0, true);
  return {
    ...PCM16K,
    source_id: "mic",
    generation: 1,
    sequence: seq,
    start_sample: seq * 160,
    end_sample: (seq + 1) * 160,
    discontinuity: false,
    monotonic_timestamp_ns: String(seq * 10_000_000),
    data,
  };
}

function silenceSamples(ms: number): Int16Array {
  return new Int16Array(Math.floor(ms * 16));
}

function concatSamples(a: Int16Array, b: Int16Array): Int16Array {
  const out = new Int16Array(a.length + b.length);
  out.set(a, 0);
  out.set(b, a.length);
  return out;
}

const sleep = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms));

class Collector {
  readonly items: AsrEvent[] = [];
  #waiters: Array<() => void> = [];
  readonly task: Promise<void>;

  constructor(session: ASRSession) {
    this.task = (async () => {
      for await (const event of session.events()) {
        this.items.push(event);
        const waiters = this.#waiters.splice(0);
        for (const w of waiters) w();
      }
    })();
  }

  async waitFor(pred: (items: AsrEvent[]) => boolean, timeoutMs: number): Promise<void> {
    const deadline = Date.now() + timeoutMs;
    while (!pred(this.items)) {
      const remain = deadline - Date.now();
      if (remain <= 0) throw new Error(`waitFor timed out after ${timeoutMs} ms`);
      await Promise.race([
        new Promise<void>((resolve) => this.#waiters.push(resolve)),
        sleep(Math.min(remain, 50)),
      ]);
    }
  }
}

async function feedRealtime(session: ASRSession, pcm: Int16Array, startSeq: number): Promise<number> {
  const frames = Math.ceil(pcm.length / 160);
  const t0 = Date.now();
  for (let i = 0; i < frames; i++) {
    const target = t0 + i * 10;
    const wait = target - Date.now();
    if (wait > 0) await sleep(wait);
    session.push(frame16k(pcm.subarray(i * 160, (i + 1) * 160), startSeq + i));
  }
  return startSeq + frames;
}

async function withSherpaService(
  extraArgs: string[],
  fn: (service: AsrServiceProcess, modelDir: string) => Promise<void>,
): Promise<void> {
  assert.ok(MODEL_DIR && existsSync(MODEL_DIR), "DIIS_SHERPA_MODEL_DIR must point to model dir");
  const bin = SERVICE_BIN;
  assert.ok(existsSync(bin), `missing sherpa service binary: ${bin}`);
  const socketDir = mkdtempSync(join(tmpdir(), "diis-sherpa-"));
  chmodSync(socketDir, 0o700);
  let service: AsrServiceProcess | undefined;
  try {
    service = await spawnAsrService({
      bin,
      socketPath: join(socketDir, "asr.sock"),
      args: ["--engine", "sherpa", "--model-dir", MODEL_DIR, ...extraArgs],
      timeoutMs: 30000,
    });
    await fn(service, MODEL_DIR);
  } finally {
    if (service) await service.stop();
    rmSync(socketDir, { recursive: true, force: true });
  }
}

test(
  "P4-V7 真引擎服务：未修改 TS 客户端短句产出 partial 与 final（行为自测，正式 TEST-ASR-001/002 留 V9）",
  { skip: !ENABLED, timeout: 90_000 },
  async () => {
    await withSherpaService([], async (service) => {
      const provider = new AsrServiceProvider({ socketPath: service.socketPath, input: PCM16K });
      const controller = new AbortController();
      const session = await provider.open({
        session_id: "sherpa-v7-short",
        epoch: 7,
        language: "zh-CN",
        signal: controller.signal,
      });
      const collector = new Collector(session);
      try {
        const wav = process.env.DIIS_SHERPA_WAV || join(MODEL_DIR, "test_wavs", "1.wav");
        const pcm = loadWav16k(wav);
        session.claim("u-short");
        await feedRealtime(session, pcm, 0);
        await session.finalize("u-short");
        await collector.waitFor((evs) => evs.some((e) => e.type === "final"), 5000);
        await sleep(300);

        const finals = collector.items.filter((e) => e.type === "final");
        const partials = collector.items.filter((e) => e.type === "partial");
        const errors = collector.items.filter((e) => e.type === "error");
        assert.equal(errors.length, 0);
        assert.equal(finals.length, 1);
        assert.ok(partials.length >= 1, `expected >=1 partial, got ${partials.length}`);
        assert.ok(finals[0].type === "final" && finals[0].text.length > 0, "non-empty final text");
        for (const ev of collector.items) {
          assert.equal(ev.epoch, 7);
          if ("utterance_id" in ev) assert.equal(ev.utterance_id, "u-short");
        }
      } finally {
        await session.close();
      }
    });
  },
);

test(
  "P4-V7 endpoint 双轨：endpoint 先出 final 后迟到 finalize 幂等，finalize 先到时也只产一个 final",
  { skip: !ENABLED, timeout: 120_000 },
  async () => {
    await withSherpaService([], async (service) => {
      const provider = new AsrServiceProvider({ socketPath: service.socketPath, input: PCM16K });
      const controller = new AbortController();
      const session = await provider.open({
        session_id: "sherpa-v7-dual",
        epoch: 11,
        language: "zh-CN",
        signal: controller.signal,
      });
      const collector = new Collector(session);
      try {
        // Track 1: endpoint final wins on its own; late session.finalize must be a no-op.
        const pcmEp = loadWav16k(join(MODEL_DIR, "test_wavs", "2.wav"));
        session.claim("u-endpoint");
        await feedRealtime(session, concatSamples(pcmEp, silenceSamples(3000)), 0);
        await collector.waitFor(
          (evs) => evs.some((e) => e.type === "final" && e.utterance_id === "u-endpoint"),
          5000,
        );
        const finalsBeforeLate = collector.items.filter(
          (e) => e.type === "final" && e.utterance_id === "u-endpoint",
        ).length;
        assert.equal(finalsBeforeLate, 1, "endpoint produced a final without finalize()");
        await session.finalize("u-endpoint");
        await sleep(400);
        const epEvents = collector.items.filter(
          (e) => "utterance_id" in e && e.utterance_id === "u-endpoint" && e.type !== "partial",
        );
        assert.equal(epEvents.filter((e) => e.type === "final").length, 1);
        assert.equal(epEvents.filter((e) => e.type === "error").length, 0);

        // Track 2: session finalize wins before any endpoint on a fresh utterance.
        const pcmFin = loadWav16k(join(MODEL_DIR, "test_wavs", "46.wav"));
        session.claim("u-finalize");
        await feedRealtime(session, pcmFin, 200);
        await session.finalize("u-finalize");
        await collector.waitFor(
          (evs) => evs.some((e) => e.type === "final" && e.utterance_id === "u-finalize"),
          5000,
        );
        await sleep(600);
        const finEvents = collector.items.filter(
          (e) => "utterance_id" in e && e.utterance_id === "u-finalize" && e.type !== "partial",
        );
        assert.equal(finEvents.filter((e) => e.type === "final").length, 1);
        assert.equal(finEvents.filter((e) => e.type === "error").length, 0);
      } finally {
        await session.close();
      }
    });
  },
);

test(
  "P4-V7 竞争窗口：endpoint 规则与 finalize 几乎同时触发时每个 utterance 恰一个 final",
  { skip: !ENABLED, timeout: 120_000 },
  async () => {
    // Shorten rule2 trailing silence so endpoint and session finalize overlap tightly.
    await withSherpaService(
      ["--rule2-trailing-silence", "0.5", "--rule1-trailing-silence", "1.5"],
      async (service) => {
        const provider = new AsrServiceProvider({ socketPath: service.socketPath, input: PCM16K });
        const speech = loadWav16k(join(MODEL_DIR, "test_wavs", "46.wav"));
        for (let round = 0; round < 4; round++) {
          const controller = new AbortController();
          const session = await provider.open({
            session_id: `sherpa-v7-race-${round}`,
            epoch: 20 + round,
            language: "zh-CN",
            signal: controller.signal,
          });
          const collector = new Collector(session);
          const id = `u-race-${round}`;
          try {
            session.claim(id);
            // Push speech + ~450ms silence, then schedule finalize right at ~500ms
            // trailing silence (endpoint rule2 window) without pre-waiting for final.
            await feedRealtime(session, concatSamples(speech, silenceSamples(450)), 0);
            const finPromise = sleep(60).then(() => session.finalize(id));
            await finPromise;
            await collector.waitFor((evs) => evs.some((e) => "utterance_id" in e && e.utterance_id === id && e.type === "final"), 6000);
            await sleep(500);
            const terminals = collector.items.filter((e) => e.type === "final" || e.type === "error");
            const finals = terminals.filter((e) => e.type === "final");
            const errors = terminals.filter((e) => e.type === "error");
            assert.equal(errors.length, 0, `round ${round} unexpected error`);
            assert.equal(finals.length, 1, `round ${round} must have exactly one final`);
          } finally {
            await session.close();
          }
        }
      },
    );
  },
);
