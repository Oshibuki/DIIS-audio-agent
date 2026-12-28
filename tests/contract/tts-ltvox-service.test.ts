/**
 * P5-V5 (#60) real-engine opt-in target-device test — LtVox upstream bridge.
 *
 * Mirrors the P4-V6 sherpa opt-in discipline (asr-sherpa-service.test.ts):
 * CI default is SKIP. Running requires a target-device build with
 * DIIS_BUILD_LTVOX_TTS=ON against the validated pinned checkout
 * (Apache-2.0, commit 811d669b07eebcf96c9ad2b72fa022823eeef1c5) plus the
 * on-disk model blobs. Set DIIS_LTVOX_TTS_TEST=1, DIIS_LTVOX_MODEL_DIR and
 * (optionally) DIIS_LTVOX_TTS_SERVICE_BIN to run.
 *
 * 本文件仅 #60 切片的目标机自测与 E4 手动验证记录，不宣告 TEST-TTS-001..007
 * 任何正式 PASS；正式 E4 验收判据由后续切片（#63/#64/#65）执行。
 *
 * 计时口径：本文件是与真实子进程/真实合成赛跑的 E4 集成测试，跨进程边界无法
 * 用假定时器确定时间；只 await 真实事件信号（EventGate），setTimeout 仅作
 * 超时保险丝，不做固定 sleep。
 */
import test from "node:test";
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import {
  chmodSync,
  copyFileSync,
  existsSync,
  mkdirSync,
  mkdtempSync,
  readFileSync,
  rmSync,
  statSync,
  writeFileSync,
} from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import type { ProviderCapabilities, TtsEvent } from "../../schemas/diis-v0.3.schema.ts";
import { TtsServiceProvider } from "../../src/tts/provider.ts";
import { spawnTtsService } from "../../src/tts/spawn.ts";
import { PCM16K } from "../../src/testing/mocks/support.ts";
import { ttsOpen } from "./tts-conformance.ts";

const ENABLED = process.env.DIIS_LTVOX_TTS_TEST === "1";
const MODEL_DIR = process.env.DIIS_LTVOX_MODEL_DIR ?? "";
const SERVICE_BIN =
  process.env.DIIS_LTVOX_TTS_SERVICE_BIN ?? "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service";
const EVIDENCE_DIR = process.env.DIIS_LTVOX_EVIDENCE_DIR ?? "build/evidence-ltvox/service";

// One Chinese sentence per voice; 01 male, 02/03 female (docs/20 §声线).
const VOICES = ["ltvox-01", "ltvox-02", "ltvox-03"] as const;
const SENTENCES: Record<(typeof VOICES)[number], string> = {
  "ltvox-01": "你好，我是男声演示，今天的天气非常晴朗。",
  "ltvox-02": "你好，我是女声演示，我们一起出去散步吧。",
  "ltvox-03": "第三声线测试：中文合成与流式输出均正常。",
};

/** Honest capability table: no clone/fine-tune/rate surface, style 0..3 is a
 * provider option, output formats start at the engine-native 16 kHz. */
const EXPECTED_TTS_CAPABILITIES: ProviderCapabilities = {
  provider_id: "tts-ltvox-local",
  kind: "tts",
  protocol_version: "0.3",
  location: "local",
  streaming: "yes",
  cancellation: "yes",
  session_resume: "no",
  partial_results: "no",
  revision: "yes",
  tool_calling: "no",
  barge_in_signal: "no",
  timestamps: "no",
  text_audio_alignment: "no",
  languages: ["zh-CN", "en"],
  input_formats: [],
  output_formats: [
    { sample_rate: 16000, channels: 1, format: "s16le" },
    { sample_rate: 24000, channels: 1, format: "s16le" },
    { sample_rate: 48000, channels: 1, format: "s16le" },
  ],
  max_session_seconds: null,
  context_limit_tokens: null,
  resource_profile: { expected_rss_mb: null, needs_gpu: false, needs_network: false },
};

interface VoiceRecord {
  voice_id: string;
  text: string;
  style: number;
  audio_chunks: number;
  pcm_bytes: number;
  pcm_sha256: string;
  first_audio_ms: number;
  segment_done: true;
  error_events: number;
  pcm_path: string;
}

function requirePrereqs(): void {
  assert.ok(MODEL_DIR.length > 0, "DIIS_LTVOX_MODEL_DIR must point at the on-disk models/ dir");
  assert.ok(existsSync(join(MODEL_DIR, "u16", "acoustic.shared")), "models/u16/acoustic.shared missing");
  assert.ok(existsSync(join(MODEL_DIR, "speech16.lex")), "models/speech16.lex missing");
  assert.ok(existsSync(SERVICE_BIN), `missing ltvox service binary: ${SERVICE_BIN} (npm run test:ltvox:target)`);
}

/**
 * Wakes the waiter whenever a new event lands on the session stream. The
 * condition check and next() registration run in one synchronous block, so a
 * single-slot resolver cannot lose a wakeup (there is one consumer).
 */
class EventGate {
  #wake: (() => void) | undefined;

  notify(): void {
    const wake = this.#wake;
    this.#wake = undefined;
    wake?.();
  }

  /** Resolves on the next notify(); rejects after timeoutMs (fuse only). */
  next(timeoutMs: number, label: string): Promise<void> {
    // Executor form is required here: the resolver is stored on the gate.
    return new Promise((resolve, reject) => {
      const fuse = setTimeout(() => reject(new Error(`timeout waiting for ${label}`)), timeoutMs);
      this.#wake = () => {
        clearTimeout(fuse);
        resolve();
      };
    });
  }
}

async function synthesizeVoice(voiceId: (typeof VOICES)[number]): Promise<VoiceRecord> {
  const provider = new TtsServiceProvider({
    bin: SERVICE_BIN,
    engine: "ltvox",
    args: ["--model-dir", MODEL_DIR],
    style: 1,
    spawnTimeoutMs: 30_000,
  });
  const open = ttsOpen({
    session_id: `ltvox-${voiceId}`,
    epoch: 2,
    voice: { voice_id: voiceId, language: "zh-CN", rate: 1 },
    format: PCM16K,
  });
  const session = await provider.open(open);
  const gate = new EventGate();
  const seen: TtsEvent[] = [];
  let firstAudioAt = 0;
  let speakAt = 0;
  const consumed = (async () => {
    for await (const event of session.events()) {
      if (event.type === "audio" && firstAudioAt === 0) firstAudioAt = Date.now();
      seen.push(event);
      gate.notify();
    }
  })();
  try {
    speakAt = Date.now();
    await session.speak({ segment_id: "seg-1", revision: 1, text: SENTENCES[voiceId], final: true });
    while (!seen.some((event) => event.type === "segment_done")) {
      const err = seen.find((event) => event.type === "error");
      assert.equal(err, undefined, `real engine emitted no error event (${voiceId})`);
      await gate.next(120_000, `segment_done (${voiceId})`);
    }
    const audio = seen.filter((event) => event.type === "audio");
    assert.ok(audio.length >= 1, `at least one audio chunk for ${voiceId}`);
    let pcm = Buffer.alloc(0);
    for (const event of audio) {
      if (event.type !== "audio") continue;
      assert.equal(event.epoch, open.epoch, "audio epoch equals open epoch");
      assert.equal(event.segment_id, "seg-1");
      assert.equal(event.format.sample_rate, 16000, "engine-native 16 kHz");
      assert.equal(event.format.channels, 1);
      assert.equal(event.format.format, "s16le");
      assert.ok(event.data.byteLength > 0, "chunk is non-zero length");
      assert.equal(event.data.byteLength % 2, 0, "s16le frames are even bytes");
      pcm = Buffer.concat([pcm, Buffer.from(event.data)]);
    }
    const done = seen.find((event) => event.type === "segment_done");
    assert.ok(done && done.type === "segment_done" && done.revision === 1, "segment_done carries revision 1");
    await session.end();
    await consumed;
    assert.equal(seen.filter((event) => event.type === "error").length, 0, "zero error events");
    assert.equal(
      seen.filter((event) => event.type === "segment_done").length,
      1,
      "exactly one segment_done",
    );

    mkdirSync(EVIDENCE_DIR, { recursive: true });
    const pcmPath = join(EVIDENCE_DIR, `${voiceId}-zh.pcm`);
    writeFileSync(pcmPath, pcm);
    return {
      voice_id: voiceId,
      text: SENTENCES[voiceId],
      style: 1,
      audio_chunks: audio.length,
      pcm_bytes: pcm.byteLength,
      pcm_sha256: createHash("sha256").update(pcm).digest("hex"),
      first_audio_ms: firstAudioAt - speakAt,
      segment_done: true,
      error_events: 0,
      pcm_path: pcmPath,
    };
  } finally {
    await session.close();
  }
}

test("LTVOX E4：capabilities 如实（无克隆/微调/语速，16k mono s16le）", { skip: !ENABLED }, async () => {
  requirePrereqs();
  const provider = new TtsServiceProvider({ bin: SERVICE_BIN, engine: "ltvox" });
  assert.deepEqual(provider.capabilities(), EXPECTED_TTS_CAPABILITIES);
});

test(
  "LTVOX E4：三声线各一段中文 → 非零 16k mono s16le PCM + segment_done",
  { skip: !ENABLED, timeout: 360_000 },
  async () => {
    requirePrereqs();
    const records: VoiceRecord[] = [];
    for (const voice of VOICES) records.push(await synthesizeVoice(voice));
    mkdirSync(EVIDENCE_DIR, { recursive: true });
    writeFileSync(
      join(EVIDENCE_DIR, "ltvox-three-voices.json"),
      JSON.stringify({ slice: "P5-V5 #60", level: "E4 (target device, real engine)", voices: records }, null, 2) + "\n",
    );
  },
);

test(
  "LTVOX 拒启：模型缺失/坏 magic → 服务启动即失败（不降级）",
  { skip: !ENABLED, timeout: 60_000 },
  async () => {
    requirePrereqs();
    const socketDir = mkdtempSync(join(tmpdir(), "diis-ltvox-reject-"));
    chmodSync(socketDir, 0o700);
    // Fixture model dirs live on persistent storage (build/) so the /tmp
    // guard cannot mask the magic/missing-file reasons; /tmp is exercised
    // deliberately as its own case.
    mkdirSync("build", { recursive: true });
    const badModels = mkdtempSync(join("build", "ltvox-reject-models-"));
    try {
      await assert.rejects(
        spawnTtsService({
          bin: SERVICE_BIN,
          engine: "ltvox",
          socketPath: join(socketDir, "missing.sock"),
          args: ["--model-dir", join(badModels, "does-not-exist")],
          timeoutMs: 15_000,
        }),
        /exited before LISTENING \(2\)[\s\S]*init failed[\s\S]*cannot resolve path/,
      );

      // Corrupt the acoustic blob (header magic): the loader must refuse startup.
      const original = Buffer.from(readFileSync(join(MODEL_DIR, "u16", "acoustic.shared")));
      const broken = Buffer.from(original);
      broken.write("BADBADC0", 0, 8, "latin1");
      const brokenPath = join(badModels, "acoustic.shared");
      writeFileSync(brokenPath, broken);
      assert.equal(statSync(brokenPath).size, original.byteLength);
      await assert.rejects(
        spawnTtsService({
          bin: SERVICE_BIN,
          engine: "ltvox",
          socketPath: join(socketDir, "magic.sock"),
          args: [
            "--acoustic", brokenPath,
            "--vocoder", join(MODEL_DIR, "u16", "vocoder16.bin"),
            "--lexicon", join(MODEL_DIR, "speech16.lex"),
            "--spk-dir", join(MODEL_DIR, "u16"),
          ],
          timeoutMs: 15_000,
        }),
        /exited before LISTENING \(2\)[\s\S]*init failed[\s\S]*magic mismatch/,
      );

      // The /tmp guard fires even when every blob exists and is valid there.
      const tmpModels = join(tmpdir(), `diis-ltvox-tmpmodels-${process.pid}`);
      mkdirSync(join(tmpModels, "u16"), { recursive: true });
      copyFileSync(join(MODEL_DIR, "u16", "acoustic.shared"), join(tmpModels, "u16", "acoustic.shared"));
      copyFileSync(join(MODEL_DIR, "u16", "vocoder16.bin"), join(tmpModels, "u16", "vocoder16.bin"));
      for (const s of ["01.spk", "02.spk", "03.spk"]) {
        copyFileSync(join(MODEL_DIR, "u16", s), join(tmpModels, "u16", s));
      }
      copyFileSync(join(MODEL_DIR, "speech16.lex"), join(tmpModels, "speech16.lex"));
      try {
        await assert.rejects(
          spawnTtsService({
            bin: SERVICE_BIN,
            engine: "ltvox",
            socketPath: join(socketDir, "tmpguard.sock"),
            args: ["--model-dir", tmpModels],
            timeoutMs: 15_000,
          }),
          /exited before LISTENING \(2\)[\s\S]*init failed[\s\S]*must not be under \/tmp/,
        );
      } finally {
        rmSync(tmpModels, { recursive: true, force: true });
      }
    } finally {
      rmSync(socketDir, { recursive: true, force: true });
      rmSync(badModels, { recursive: true, force: true });
    }
  },
);
