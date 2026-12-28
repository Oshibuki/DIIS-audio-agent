/**
 * Agent Profile 与主配置校验（docs/17「Agent Profile 配置 Schema 规范」、ADR-014/016）。
 * 配置类 Schema 以 TS 类型 + 手写校验器实现，不新增第 6 个 JSON Schema（validate.py len(S)==5）。
 */
import { hasHardcodedUserHome, resolveCommand, resolvePortablePath, type PathFS, type PathResolverEnv } from "./paths.ts";

export interface AgentProfile {
  id: string;
  command: string;
  args: string[];
  base_dir?: string;
  search_path?: string[];
  cwd?: string;
  workspace_roots: string[];
  env?: Record<string, string>;
  env_allowlist?: string[];
  model?: string | null;
  startup_timeout_ms?: number;
  prompt_timeout_ms?: number;
  approval_timeout_ms?: number;
  max_concurrent_tasks?: number;
  max_output_bytes?: number;
}

export interface ConfigValidation {
  ok: boolean;
  errors: string[];
  profile?: AgentProfile;
}

/** docs/04:132 / docs/22 §门控与状态机 internal barge-in configuration. */
export type WhenAecUnavailable = "explicit_stop_only";

export interface BargeInConfig {
  min_near_end_ms: number;
  when_aec_unavailable: WhenAecUnavailable;
}

export const DEFAULT_BARGEIN_CONFIG: Readonly<BargeInConfig> = Object.freeze({
  min_near_end_ms: 150,
  when_aec_unavailable: "explicit_stop_only",
});

/**
 * Resolves the internal `bargein` section with the frozen docs/04 defaults.
 * Missing fields take defaults; present fields must be valid (unknown
 * `when_aec_unavailable` values are refused rather than silently ignored).
 */
export function resolveBargeInConfig(raw: unknown): ConfigValidation & { config?: BargeInConfig } {
  const errors: string[] = [];
  if (raw === undefined) return { ok: true, errors, config: { ...DEFAULT_BARGEIN_CONFIG } };
  if (!isRecord(raw)) return { ok: false, errors: ["bargein: must be an object"] };
  const minNearEnd = raw.min_near_end_ms ?? DEFAULT_BARGEIN_CONFIG.min_near_end_ms;
  if (!isPositiveInt(minNearEnd)) {
    errors.push("bargein.min_near_end_ms: must be a positive integer");
  }
  const whenUnavailable = raw.when_aec_unavailable ?? DEFAULT_BARGEIN_CONFIG.when_aec_unavailable;
  if (whenUnavailable !== "explicit_stop_only") {
    errors.push("bargein.when_aec_unavailable: must be explicit_stop_only");
  }
  if (errors.length > 0) return { ok: false, errors };
  return {
    ok: true,
    errors,
    config: {
      min_near_end_ms: minNearEnd as number,
      when_aec_unavailable: whenUnavailable as WhenAecUnavailable,
    },
  };
}

const isRecord = (v: unknown): v is Record<string, unknown> => typeof v === "object" && v !== null && !Array.isArray(v);
const isStringArray = (v: unknown): v is string[] => Array.isArray(v) && v.every((x) => typeof x === "string");
const isPositiveInt = (v: unknown): v is number => typeof v === "number" && Number.isInteger(v) && v > 0;

export function validateAgentProfile(raw: unknown, o: { env?: PathResolverEnv; fs?: PathFS } = {}): ConfigValidation {
  const errors: string[] = [];
  if (!isRecord(raw)) return { ok: false, errors: ["profile must be an object"] };
  const p = raw;
  if (typeof p.id !== "string" || !p.id) errors.push("id: required non-empty string");
  if (typeof p.command !== "string" || !p.command) errors.push("command: required non-empty string");
  else if (hasHardcodedUserHome(p.command)) errors.push("command: hardcoded user home path forbidden");
  if (!isStringArray(p.args)) errors.push("args: required string[]");
  if (!isStringArray(p.workspace_roots) || p.workspace_roots.length === 0) errors.push("workspace_roots: required non-empty string[]");
  else for (const root of p.workspace_roots) {
    const r = resolvePortablePath({ raw: root, mustExist: true, env: o.env, fs: o.fs });
    if (!r.ok) errors.push(`workspace_roots: ${r.error}`);
  }
  if (p.base_dir !== undefined && typeof p.base_dir !== "string") errors.push("base_dir: must be string");
  if (p.search_path !== undefined && !isStringArray(p.search_path)) errors.push("search_path: must be string[]");
  if (p.cwd !== undefined && typeof p.cwd !== "string") errors.push("cwd: must be string");
  if (p.env !== undefined && (!isRecord(p.env) || Object.values(p.env).some((v) => typeof v !== "string"))) {
    errors.push("env: must be Record<string,string>");
  }
  if (p.env_allowlist !== undefined && !isStringArray(p.env_allowlist)) errors.push("env_allowlist: must be string[]");
  if (p.model !== undefined && p.model !== null && typeof p.model !== "string") errors.push("model: must be string | null");
  for (const k of ["startup_timeout_ms", "prompt_timeout_ms", "approval_timeout_ms", "max_concurrent_tasks", "max_output_bytes"] as const) {
    if (p[k] !== undefined && !isPositiveInt(p[k])) errors.push(`${k}: must be a positive integer`);
  }
  // 命令可解析性校验（不执行命令，仅做 search_path + X_OK 静态查找）。
  if (typeof p.command === "string" && p.command.length > 0 && !hasHardcodedUserHome(p.command)) {
    const cmd = resolveCommand({ command: p.command, searchPath: isStringArray(p.search_path) ? p.search_path : undefined, env: o.env, fs: o.fs });
    if (!cmd.ok) errors.push(`command: ${cmd.error}`);
  }
  return errors.length === 0 ? { ok: true, errors, profile: p as unknown as AgentProfile } : { ok: false, errors };
}

/** 主配置关键红线校验：privacy.allow_cloud_audio 硬红线 + model 无默认值 + 禁硬编码用户路径。 */
export function validateMainConfig(raw: unknown): { ok: boolean; errors: string[] } {
  const errors: string[] = [];
  if (!isRecord(raw)) return { ok: false, errors: ["config must be an object"] };
  const privacy = raw.privacy;
  if (!isRecord(privacy) || privacy.allow_cloud_audio !== false) {
    errors.push("privacy.allow_cloud_audio must be explicitly false (hard red line)");
  }
  const llm = raw.llm;
  if (isRecord(llm) && typeof llm.model === "string" && llm.model.length === 0) {
    errors.push("llm.model must not be empty; no code default (Q17)");
  }
  const bargein = resolveBargeInConfig(raw.bargein);
  errors.push(...bargein.errors);
  const scan = (v: unknown, path: string) => {
    if (typeof v === "string") { if (hasHardcodedUserHome(v)) errors.push(`${path}: hardcoded user home path forbidden`); return; }
    if (Array.isArray(v)) { v.forEach((x, i) => scan(x, `${path}[${i}]`)); return; }
    if (isRecord(v)) { for (const [k, x] of Object.entries(v)) scan(x, `${path}.${k}`); }
  };
  scan(raw, "config");
  return { ok: errors.length === 0, errors };
}
