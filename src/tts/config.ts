/**
 * TS-side service launch configuration for `diis-tts-ltvox-service`
 * (docs/20 §可移植配置, spec §TS 侧路径解析, issue #57/#58). Model/blob paths
 * arrive either from explicit `TtsServiceProviderOptions` fields or from the
 * `DIIS_TTS_*` environment overrides; both go through the shared P2 portable path
 * resolver (`src/config/paths.ts`) so relative paths, `~`, `${HOME}` and
 * `${DIIS_ROOT}` expand identically everywhere, hardcoded user homes are rejected,
 * and a model path under `/tmp` is refused at open/construct time rather than at
 * engine init. The service binary itself keeps the same override precedence
 * (`bin` option → `DIIS_TTS_SERVICE_BIN` → repo-relative default).
 */
import { homedir } from "node:os";

import {
  expandWhitelistVars,
  isUnderTmp,
  resolvePortablePath,
  nodePathFS,
  type PathFS,
  type PathResolverEnv,
} from "../config/paths.ts";

export interface TtsPathOptions {
  bin?: string;
  /** Convenience: `<dir>` populated with `models/u16`, `speech16.lex`, `01.spk`… */
  modelDir?: string;
  acousticPath?: string;
  vocoderPath?: string;
  lexiconPath?: string;
  spkDir?: string;
  spk01?: string;
  spk02?: string;
  spk03?: string;
  /** Service default voice (`ltvox-01|02|03`), mirrored to `--voice`. */
  voice?: string;
}

export type TtsConfigEnv = Record<string, string | undefined>;

export interface TtsLaunchResult {
  ok: boolean;
  bin: string;
  /** CLI args to prepend to any caller-supplied `options.args`. */
  args: string[];
  error?: string;
}

const DEFAULT_BIN = "build/native/services/tts-ltvox/diis-tts-ltvox-service";

function toPathEnv(env: TtsConfigEnv): PathResolverEnv {
  const out: PathResolverEnv = {};
  const home = env.HOME ?? homedir();
  if (home) out.HOME = home;
  if (env.DIIS_ROOT) out.DIIS_ROOT = env.DIIS_ROOT;
  if (env.XDG_RUNTIME_DIR) out.XDG_RUNTIME_DIR = env.XDG_RUNTIME_DIR;
  return out;
}

/**
 * Resolve the service binary. Plain relative paths (the repo default) are left
 * untouched so they keep resolving against the process cwd; `~`/`${HOME}`/
 * `${DIIS_ROOT}` are expanded and an expanded path under `/tmp` is refused.
 */
export function resolveServiceBin(options: TtsPathOptions, env: TtsConfigEnv): string {
  const raw = options.bin ?? env.DIIS_TTS_SERVICE_BIN ?? DEFAULT_BIN;
  const expanded = expandWhitelistVars(raw, toPathEnv(env));
  const value = expanded.ok && expanded.path !== undefined ? expanded.path : raw;
  return value;
}

interface PathEntry {
  flag: string;
  option?: keyof TtsPathOptions;
  envVar: string;
  kind: "file" | "dir";
}

// `value` entries are non-path tokens (the voice id) validated for the whitelist
// separately by the service; they are forwarded verbatim.
const MODEL_ENTRIES: readonly PathEntry[] = [
  { flag: "--model-dir", option: "modelDir", envVar: "DIIS_TTS_MODEL_DIR", kind: "dir" },
  { flag: "--acoustic", option: "acousticPath", envVar: "DIIS_TTS_ACOUSTIC", kind: "file" },
  { flag: "--vocoder", option: "vocoderPath", envVar: "DIIS_TTS_VOCODER", kind: "file" },
  { flag: "--lexicon", option: "lexiconPath", envVar: "DIIS_TTS_LEXICON", kind: "file" },
  { flag: "--spk-dir", option: "spkDir", envVar: "DIIS_TTS_SPK_DIR", kind: "dir" },
  { flag: "--spk-01", option: "spk01", envVar: "DIIS_TTS_SPK_01", kind: "file" },
  { flag: "--spk-02", option: "spk02", envVar: "DIIS_TTS_SPK_02", kind: "file" },
  { flag: "--spk-03", option: "spk03", envVar: "DIIS_TTS_SPK_03", kind: "file" },
];

/**
 * Turn resolved model/blob paths into service CLI args. Any path that fails the
 * portable resolver (hardcoded home, unwhitelisted variable, missing file, or a
 * `/tmp` location) makes the whole launch config fail so `open()` rejects rather
 * than spawning a doomed child (docs/20 §资源与配置; issue #57 拒启 acceptance).
 *
 * Options take precedence over the environment, which is in turn read from `env`
 * (defaults to `process.env`). `fs` is injectable for unit tests.
 */
export function resolveTtsLaunchConfig(
  options: TtsPathOptions,
  env: TtsConfigEnv = process.env,
  fs: PathFS = nodePathFS(),
): TtsLaunchResult {
  const bin = resolveServiceBin(options, env);
  if (isUnderTmp(bin)) {
    return { ok: false, bin, args: [], error: `service binary under /tmp forbidden: ${bin}` };
  }
  const baseDir = env.DIIS_ROOT ?? undefined;
  const pathEnv = toPathEnv(env);
  const args: string[] = [];

  for (const entry of MODEL_ENTRIES) {
    const raw = (entry.option ? options[entry.option] : undefined) ?? env[entry.envVar];
    if (raw === undefined || raw === "") continue;
    const result = resolvePortablePath({
      raw,
      baseDir,
      mustExist: true,
      requireFile: entry.kind === "file",
      forbidTmp: true,
      env: pathEnv,
      fs,
    });
    if (!result.ok || result.path === undefined) {
      return { ok: false, bin, args: [], error: `${entry.flag} ${result.error ?? "unresolved"}` };
    }
    args.push(entry.flag, result.path);
  }

  const voice = options.voice ?? env.DIIS_TTS_VOICE;
  if (voice !== undefined && voice !== "") args.push("--voice", voice);

  return { ok: true, bin, args };
}
