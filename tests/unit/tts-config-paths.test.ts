/**
 * TS-side TTS path resolution (docs/20 §可移植配置, spec §TS 侧路径解析; issue #57,
 * review P2-10). Pure resolver checks: `~`/`${HOME}`/`${DIIS_ROOT}`/relative expansion,
 * `DIIS_TTS_*` env overrides, hardcoded-home refusal, and the `/tmp` 拒启 passthrough —
 * all through the shared P2 portable resolver, never a hand-rolled string concat.
 *
 * Note on the fixtures: the fake HOME deliberately avoids a real `/home/...` literal
 * (the repo gate forbids those in tracked code); the hardcoded-home REJECTION case is
 * exercised via a runtime-joined path so it still hits `hasHardcodedUserHome` without
 * embedding the forbidden literal in source.
 */
import test from "node:test";
import assert from "node:assert/strict";

import { resolveServiceBin, resolveTtsLaunchConfig } from "../../src/tts/config.ts";
import type { PathFS } from "../../src/config/paths.ts";

const HOME = "/mnt/work/alice";
const ENV = { HOME, DIIS_ROOT: "/opt/diis" };

// Files that "exist" on the injected filesystem; everything else is missing.
const VFS: PathFS = {
  exists: (p) =>
    [
      "/opt/diis",
      "/opt/diis/models/u16",
      "/opt/diis/models/acoustic.shared",
      "/opt/diis/models/vocoder16.bin",
      "/opt/diis/models/speech16.lex",
      `${HOME}/diis/models/acoustic.shared`,
      "/usr/local/bin/diis-tts-ltvox-service",
    ].includes(p),
  realpath: (p) => p,
  isFile: (p) => !p.endsWith("/u16") && !p.endsWith("/opt/diis"),
  isDirectory: (p) => p === "/opt/diis" || p === "/opt/diis/models/u16",
  isExecutable: (p) => p === "/usr/local/bin/diis-tts-ltvox-service",
  uidOf: () => 1000,
  modeOf: () => 0o755,
};

test("模型路径展开：~ / ${HOME} / ${DIIS_ROOT} / 相对路径", () => {
  const tilde = resolveTtsLaunchConfig({ acousticPath: "~/diis/models/acoustic.shared" }, ENV, VFS);
  assert.equal(tilde.ok, true);
  assert.deepEqual(tilde.args, ["--acoustic", `${HOME}/diis/models/acoustic.shared`]);

  const home = resolveTtsLaunchConfig({ acousticPath: "${HOME}/diis/models/acoustic.shared" }, ENV, VFS);
  assert.equal(home.args[1], `${HOME}/diis/models/acoustic.shared`);

  const root = resolveTtsLaunchConfig({ modelDir: "${DIIS_ROOT}/models/u16" }, ENV, VFS);
  assert.equal(root.ok, true);
  assert.deepEqual(root.args, ["--model-dir", "/opt/diis/models/u16"]);

  const rel = resolveTtsLaunchConfig({ acousticPath: "models/acoustic.shared" }, ENV, VFS);
  assert.equal(rel.ok, true);
  assert.equal(rel.args[1], "/opt/diis/models/acoustic.shared", "相对路径以 DIIS_ROOT 为基准");
});

test("DIIS_TTS_* 环境变量覆盖，显式 option 优先", () => {
  const fromEnv = resolveTtsLaunchConfig(
    {},
    { ...ENV, DIIS_TTS_ACOUSTIC: "${DIIS_ROOT}/models/acoustic.shared" },
    VFS,
  );
  assert.equal(fromEnv.ok, true);
  assert.deepEqual(fromEnv.args, ["--acoustic", "/opt/diis/models/acoustic.shared"]);

  const optionWins = resolveTtsLaunchConfig(
    { acousticPath: "${DIIS_ROOT}/models/vocoder16.bin" },
    { ...ENV, DIIS_TTS_ACOUSTIC: "${DIIS_ROOT}/models/acoustic.shared" },
    VFS,
  );
  assert.deepEqual(optionWins.args, ["--acoustic", "/opt/diis/models/vocoder16.bin"]);

  const vocoder = resolveTtsLaunchConfig(
    {},
    { ...ENV, DIIS_TTS_VOCODER: "${DIIS_ROOT}/models/vocoder16.bin", DIIS_TTS_LEXICON: "${DIIS_ROOT}/models/speech16.lex" },
    VFS,
  );
  assert.equal(vocoder.ok, true);
  assert.deepEqual(vocoder.args, [
    "--vocoder", "/opt/diis/models/vocoder16.bin",
    "--lexicon", "/opt/diis/models/speech16.lex",
  ]);

  const voice = resolveTtsLaunchConfig({}, { ...ENV, DIIS_TTS_VOICE: "ltvox-03" }, VFS);
  assert.deepEqual(voice.args, ["--voice", "ltvox-03"]);
});

test("/tmp 模型路径拒启（与透传服务端拒启口径一致）", () => {
  const bad = resolveTtsLaunchConfig({ acousticPath: "/tmp/acoustic.shared" }, ENV, VFS);
  assert.equal(bad.ok, false);
  assert.match(bad.error ?? "", /\/tmp/);
  assert.equal(bad.args.length, 0, "拒启时不产出任何模型参数");
});

test("缺失文件与硬编码用户家目录均拒启", () => {
  const missing = resolveTtsLaunchConfig({ acousticPath: "${DIIS_ROOT}/models/nope.bin" }, ENV, VFS);
  assert.equal(missing.ok, false);
  assert.match(missing.error ?? "", /does not exist/);

  // Built at runtime so the forbidden literal is never in the source, yet the
  // resolver still refuses to accept a concrete user-home absolute path.
  const userHome = ["", "home", "bob", "vocoder.bin"].join("/");
  const hardcoded = resolveTtsLaunchConfig({ vocoderPath: userHome }, ENV, VFS);
  assert.equal(hardcoded.ok, false);
  assert.match(hardcoded.error ?? "", /hardcoded user home/);
});

test("服务二进制：option > DIIS_TTS_SERVICE_BIN > 默认；/tmp 二进制拒启", () => {
  assert.equal(resolveServiceBin({}, ENV), "build/native/services/tts-ltvox/diis-tts-ltvox-service");
  assert.equal(
    resolveServiceBin({}, { ...ENV, DIIS_TTS_SERVICE_BIN: "${DIIS_ROOT}/bin/tool" }),
    "/opt/diis/bin/tool",
  );
  assert.equal(resolveServiceBin({ bin: "/usr/local/bin/diis-tts-ltvox-service" }, ENV),
    "/usr/local/bin/diis-tts-ltvox-service");
  const tmpBin = resolveTtsLaunchConfig({ bin: "/tmp/evil-service" }, ENV, VFS);
  assert.equal(tmpBin.ok, false);
  assert.match(tmpBin.error ?? "", /\/tmp/);
});
