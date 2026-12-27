/** Software-simulation zh-barge corpus generator (DEC-P6-013, E3 only):
 * deterministic synthetic signals for barge-nonvoice/barge-bg, WAV wrapping,
 * padding, root policy and metadata. The 20 barge-true items are synthesised
 * with the real ltvox service at run time and are not spawned here. */
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";

import {
  DEFAULT_SIM_SEED, SIM_GENERATOR_VERSION, assertPersistentSimRoot, buildSimulationMeta,
  defaultSimCorpusRoot, encodeWavS16leMono, padPcmMono, planSimulationItems, simTakeFile,
  syntheticSignalPcm,
} from "../../scripts/acceptance/zh-barge-sim-gen.ts";

const REPO_ROOT = join(import.meta.dirname, "..", "..");
const CHECKLIST = JSON.parse(
  readFileSync(join(REPO_ROOT, "evidence", "p6", "corpus", "zh-barge.json"), "utf8"),
) as {
  items: Array<{ id: string; subset: string; category: string; text: string | null; cue: string | null }>;
};

test("defaultSimCorpusRoot uses XDG_DATA_HOME and rejects temporary roots", () => {
  assert.equal(
    defaultSimCorpusRoot({ XDG_DATA_HOME: "/mnt/data" }),
    "/mnt/data/diis/corpus/zh-barge-sim",
  );
  assert.match(defaultSimCorpusRoot({}), /\.local\/share\/diis\/corpus\/zh-barge-sim$/);
  assert.equal(assertPersistentSimRoot("/mnt/data/diis/corpus/zh-barge-sim"),
    "/mnt/data/diis/corpus/zh-barge-sim");
  assert.throws(() => assertPersistentSimRoot("/tmp/zh-barge-sim"), /temporary/);
  assert.throws(() => assertPersistentSimRoot("/var/tmp/x"), /temporary/);
});

test("planSimulationItems keeps 20 real-TTS true items and 20 synthetic interference items", () => {
  const plan = planSimulationItems(CHECKLIST);
  assert.equal(plan.length, 40);
  assert.equal(plan.filter((p) => p.source === "ltvox_tts").length, 20);
  assert.equal(plan.filter((p) => p.source === "deterministic_signal").length, 20);
  assert.ok(plan.filter((p) => p.source === "ltvox_tts").every((p) => p.item.subset === "barge-true"));
  assert.ok(plan.filter((p) => p.source === "deterministic_signal")
    .every((p) => p.item.subset !== "barge-true"));
  assert.equal(simTakeFile(plan[0].item, "take01"), "barge-true-01-take01.wav");
});

test("syntheticSignalPcm is deterministic per item+seed, non-silent and bounded", () => {
  const synthetic = planSimulationItems(CHECKLIST)
    .filter((p) => p.source === "deterministic_signal").map((p) => p.item);
  assert.equal(synthetic.length, 20);
  for (const item of synthetic) {
    const a = syntheticSignalPcm(item, DEFAULT_SIM_SEED, 48000);
    const b = syntheticSignalPcm(item, DEFAULT_SIM_SEED, 48000);
    assert.ok(a.byteLength > 48000 * 2 * 0.2, `${item.id} too short`);
    assert.ok(a.byteLength % 2 === 0, `${item.id} odd s16 bytes`);
    assert.deepEqual(a, b, `${item.id} not deterministic`);
    let peak = 0;
    let nonzero = 0;
    for (let i = 0; i < a.byteLength; i += 2) {
      const v = a.readInt16LE(i);
      peak = Math.max(peak, Math.abs(v));
      if (v !== 0) nonzero += 1;
    }
    assert.ok(peak > 100, `${item.id} silent`);
    assert.ok(peak <= 32767, `${item.id} clipped`);
    assert.ok(nonzero > 100, `${item.id} mostly silent`);
  }
  const first = synthetic[0];
  const differentSeed = syntheticSignalPcm(first, DEFAULT_SIM_SEED + 1, 48000);
  assert.notDeepEqual(syntheticSignalPcm(first, DEFAULT_SIM_SEED, 48000), differentSeed);
  const second = synthetic[1];
  assert.notDeepEqual(syntheticSignalPcm(first, DEFAULT_SIM_SEED, 8000),
    syntheticSignalPcm(second, DEFAULT_SIM_SEED, 8000));
});

test("padPcmMono adds leading/trailing silence and enforces a minimum duration", () => {
  const pcm = Buffer.alloc(480 * 2, 7);
  const padded = padPcmMono(pcm, 48000, { leadMs: 100, tailMs: 100, minDurationMs: 500 });
  assert.equal(padded.byteLength, 24000 * 2);
  assert.equal(padded.subarray(0, 4800 * 2).every((b) => b === 0), true);
  assert.deepEqual(padded.subarray(4800 * 2, 4800 * 2 + pcm.byteLength), pcm);
  const exact = padPcmMono(pcm, 48000, { leadMs: 0, tailMs: 0, minDurationMs: 0 });
  assert.deepEqual(exact, pcm);
});

test("encodeWavS16leMono emits a canonical 44-byte PCM header", () => {
  const pcm = Buffer.from([1, 0, 2, 0, 3, 0]);
  const wav = encodeWavS16leMono(pcm, 48000);
  assert.equal(wav.subarray(0, 4).toString("ascii"), "RIFF");
  assert.equal(wav.readUInt32LE(4), 36 + pcm.length);
  assert.equal(wav.subarray(8, 12).toString("ascii"), "WAVE");
  assert.equal(wav.subarray(12, 16).toString("ascii"), "fmt ");
  assert.equal(wav.readUInt16LE(20), 1);
  assert.equal(wav.readUInt16LE(22), 1);
  assert.equal(wav.readUInt32LE(24), 48000);
  assert.equal(wav.readUInt32LE(28), 48000 * 2);
  assert.equal(wav.readUInt16LE(32), 2);
  assert.equal(wav.readUInt16LE(34), 16);
  assert.equal(wav.subarray(36, 40).toString("ascii"), "data");
  assert.equal(wav.readUInt32LE(40), pcm.length);
  assert.deepEqual(wav.subarray(44), pcm);
});

test("buildSimulationMeta marks E3 simulation facts (never formal E4)", () => {
  const meta = buildSimulationMeta({
    seed: DEFAULT_SIM_SEED,
    generatedOn: "2026-12-27",
    tts: { voiceId: "ltvox-01", style: 1, sampleRate: 48000 },
  });
  assert.equal(meta.simulation, true);
  assert.equal(meta.evidence_level, "E3");
  assert.equal(meta.formal_e4, false);
  assert.equal(meta.tts_synthesis_allowed, true);
  assert.equal(meta.tts_engine, "ltvox");
  assert.equal(meta.tts_voice_id, "ltvox-01");
  assert.equal(meta.tts_style, 1);
  assert.equal(meta.seed, DEFAULT_SIM_SEED);
  assert.deepEqual(meta.generator, {
    name: "scripts/acceptance/zh-barge-sim-gen.ts",
    version: SIM_GENERATOR_VERSION,
  });
  const params = meta.params as Record<string, unknown>;
  assert.equal(params.wav_format, "s16le mono 48000");
  assert.equal(params.barge_true !== undefined, true);
  assert.equal(params.barge_nonvoice !== undefined, true);
  assert.equal(params.barge_bg !== undefined, true);
});
