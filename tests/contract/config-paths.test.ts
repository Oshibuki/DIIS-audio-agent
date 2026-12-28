/** P2.1 配置路径解析器单测：相对路径、白名单展开、search_path、realpath 越界、禁 /tmp、禁硬编码用户名。 */
import test from "node:test";
import assert from "node:assert/strict";
import {
  expandWhitelistVars, hasHardcodedUserHome, redactHome, isUnderTmp,
  resolvePortablePath, resolveCommand, type PathFS,
} from "../../src/config/paths.ts";
import {
  DEFAULT_BARGEIN_CONFIG, resolveBargeInConfig, validateAgentProfile, validateMainConfig,
} from "../../src/config/profile.ts";

const ENV = { HOME: "/home/alice", DIIS_ROOT: "/opt/diis" };

const VFS: PathFS = {
  exists: (p) => ["/opt/diis", "/opt/diis/bin/tool", "/opt/diis/models/m.bin", "/opt/diis/conf/models/m.bin", "/usr/bin/codex-acp", "/etc/secret"].includes(p),
  realpath: (p) => p === "/opt/diis/models/link" ? "/etc/secret" : p,
  isFile: (p) => !p.endsWith("/bin") && !p.endsWith("/models"),
  isDirectory: () => false,
  isExecutable: (p) => p === "/opt/diis/bin/tool" || p === "/usr/bin/codex-acp",
  uidOf: () => 1000,
  modeOf: () => 0o755,
};

test("路径展开：仅白名单变量，~ / ${HOME} / ${DIIS_ROOT}", () => {
  assert.equal(expandWhitelistVars("~/models", ENV).path, "/home/alice/models");
  assert.equal(expandWhitelistVars("${HOME}/a", ENV).path, "/home/alice/a");
  assert.equal(expandWhitelistVars("${DIIS_ROOT}/models", ENV).path, "/opt/diis/models");
  assert.equal(expandWhitelistVars("${FOO}/a", ENV).ok, false);
  assert.equal(expandWhitelistVars("${DIIS_ROOT}/a", { HOME: "/home/alice" }).ok, false);
  assert.equal(hasHardcodedUserHome("/home/bob/x"), true);
  assert.equal(hasHardcodedUserHome("/Users/bob/x"), true);
  assert.equal(hasHardcodedUserHome("${HOME}/x"), false);
  assert.equal(redactHome("/home/alice/x", ENV), "~/x");
  assert.equal(isUnderTmp("/tmp/g2"), true);
  assert.equal(isUnderTmp("/opt/diis/models"), false);
});

test("resolvePortablePath：相对路径、realpath 越界拒绝、禁 /tmp、禁硬编码用户名", () => {
  assert.equal(resolvePortablePath({ raw: "./models/m.bin", baseDir: "${DIIS_ROOT}/conf", env: ENV, fs: VFS }).path, "/opt/diis/conf/models/m.bin");
  assert.equal(resolvePortablePath({ raw: "/home/bob/x", env: ENV, fs: VFS }).ok, false);
  assert.equal(resolvePortablePath({ raw: "/tmp/g2", forbidTmp: true, env: ENV, fs: VFS }).ok, false);
  assert.equal(resolvePortablePath({ raw: "/opt/diis/models/link", allowedRoots: ["/opt/diis"], env: ENV, fs: VFS }).ok, false);
  assert.equal(resolvePortablePath({ raw: "/opt/diis/models/m.bin", allowedRoots: ["/opt/diis"], mustExist: true, requireFile: true, env: ENV, fs: VFS }).ok, true);
  assert.equal(resolvePortablePath({ raw: "/opt/diis/models/missing", mustExist: true, env: ENV, fs: VFS }).ok, false);
});

test("resolveCommand：search_path 裸名查找与 X_OK 校验，禁 npx", () => {
  const ok = resolveCommand({ command: "codex-acp", searchPath: ["/usr/bin", "/opt/diis/bin"], env: ENV, fs: VFS });
  assert.equal(ok.path, "/usr/bin/codex-acp");
  assert.equal(resolveCommand({ command: "npx", env: ENV, fs: VFS }).ok, false);
  assert.equal(resolveCommand({ command: "not-exist", searchPath: ["/usr/bin"], env: ENV, fs: VFS }).ok, false);
});

test("Agent Profile 与主配置校验", () => {
  const good = {
    id: "codex-acp", command: "codex-acp", args: [],
    workspace_roots: ["/opt/diis"], search_path: ["/usr/bin"],
  };
  assert.equal(validateAgentProfile(good, { env: ENV, fs: VFS }).ok, true);
  assert.equal(validateAgentProfile({ ...good, command: "/home/bob/codex-acp" }, { env: ENV, fs: VFS }).ok, false);
  assert.equal(validateAgentProfile({ ...good, workspace_roots: [] }, { env: ENV, fs: VFS }).ok, false);
  assert.equal(validateAgentProfile({ ...good, max_output_bytes: -1 }, { env: ENV, fs: VFS }).ok, false);
  assert.equal(validateMainConfig({ privacy: { allow_cloud_audio: false } }).ok, true);
  assert.equal(validateMainConfig({ privacy: { allow_cloud_audio: true } }).ok, false);
  assert.equal(validateMainConfig({ privacy: { allow_cloud_audio: false }, llm: { model: "/home/bob/m" } }).ok, false);
});

test("bargein 内部配置节：默认 150/explicit_stop_only，非法值拒绝且主配置校验透传", () => {
  assert.deepEqual(DEFAULT_BARGEIN_CONFIG, {
    min_near_end_ms: 150,
    when_aec_unavailable: "explicit_stop_only",
  });
  assert.deepEqual(resolveBargeInConfig(undefined).config, DEFAULT_BARGEIN_CONFIG);
  const custom = resolveBargeInConfig({ min_near_end_ms: 200, when_aec_unavailable: "explicit_stop_only" });
  assert.equal(custom.ok, true);
  assert.equal(custom.config?.min_near_end_ms, 200);
  assert.equal(resolveBargeInConfig({ min_near_end_ms: 0 }).ok, false);
  assert.equal(resolveBargeInConfig({ when_aec_unavailable: "auto_stop" }).ok, false);
  assert.equal(validateMainConfig({ privacy: { allow_cloud_audio: false }, bargein: { min_near_end_ms: -1 } }).ok, false);
  assert.equal(validateMainConfig({
    privacy: { allow_cloud_audio: false },
    bargein: { min_near_end_ms: 150, when_aec_unavailable: "explicit_stop_only" },
  }).ok, true);
});
