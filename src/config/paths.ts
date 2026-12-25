/**
 * 统一可移植路径解析器（docs/17「配置、路径与跨用户可移植规范」）。
 * 业务代码禁止自行拼接 ~ 或 process.env.HOME；所有路径解析收口于此模块。
 * 绝不启动 shell 做变量展开，只支持白名单变量：~、${HOME}、${DIIS_ROOT}。
 */
import { realpathSync, statSync, accessSync, constants } from "node:fs";
import { homedir } from "node:os";

export interface PathResolverEnv {
  HOME?: string;
  DIIS_ROOT?: string;
  XDG_RUNTIME_DIR?: string;
}

/** 文件系统适配接口，便于单测注入虚拟文件系统。 */
export interface PathFS {
  exists(p: string): boolean;
  realpath(p: string): string;
  isFile(p: string): boolean;
  isDirectory(p: string): boolean;
  isExecutable(p: string): boolean;
  uidOf(p: string): number;
  modeOf(p: string): number;
}

export function nodePathFS(): PathFS {
  return {
    exists: (p) => { try { statSync(p); return true; } catch { return false; } },
    realpath: (p) => realpathSync(p),
    isFile: (p) => { try { return statSync(p).isFile(); } catch { return false; } },
    isDirectory: (p) => { try { return statSync(p).isDirectory(); } catch { return false; } },
    isExecutable: (p) => { try { accessSync(p, constants.X_OK); return true; } catch { return false; } },
    uidOf: (p) => { try { return statSync(p).uid; } catch { return -1; } },
    modeOf: (p) => { try { return statSync(p).mode & 0o777; } catch { return 0; } },
  };
}

export const DEFAULT_SEARCH_PATH = ["~/.local/bin", "~/.npm-global/bin", "/usr/local/bin", "/usr/bin"];
export const HARDCODED_HOME_RE = /^\/(?:home|Users)\/[^/]+(?:\/|$)/;
const ANY_VAR_RE = /\$\{([^}]+)\}/g;

export interface ExpandResult { ok: boolean; path?: string; error?: string }

/** 仅展开白名单变量；出现其它 ${VAR} 一律拒绝（防注入未审查路径）。 */
export function expandWhitelistVars(raw: string, env: PathResolverEnv = {}): ExpandResult {
  if (typeof raw !== "string" || raw.length === 0) return { ok: false, error: "path must be a non-empty string" };
  const home = env.HOME ?? homedir();
  const diisRoot = env.DIIS_ROOT;
  for (const m of raw.matchAll(ANY_VAR_RE)) {
    if (m[1] !== "HOME" && m[1] !== "DIIS_ROOT") return { ok: false, error: `unsupported variable: \${${m[1]}}` };
    if (m[1] === "DIIS_ROOT" && !diisRoot) return { ok: false, error: "DIIS_ROOT is not set" };
  }
  if (raw.includes("${HOME}") && !env.HOME && !homedir()) return { ok: false, error: "HOME is not set" };
  let out = raw.replace(/^\~(?=\/|$)/, home)
    .replaceAll("${HOME}", home)
    .replaceAll("${DIIS_ROOT}", diisRoot ?? "");
  // 展开后仍残留 ~ 或变量视为非法。
  if (out.includes("~") || /\$\{[^}]+\}/.test(out)) return { ok: false, error: "unresolved path token" };
  return { ok: true, path: out };
}

/** 检测配置中硬编码含具体用户名的绝对路径（静态/单测告警）。 */
export function hasHardcodedUserHome(raw: string): boolean {
  return HARDCODED_HOME_RE.test(raw) || /^\/(?:home|Users)\/[^/]+\//.test(raw);
}

/** 日志脱敏：将 home 目录替换为 ~。 */
export function redactHome(path: string, env: PathResolverEnv = {}): string {
  const home = env.HOME ?? homedir();
  return home ? path.replaceAll(home, "~") : path;
}

/** 禁止模型/构建/缓存默认落 /tmp（3 GB tmpfs，重启即丢，RK-14）。 */
export function isUnderTmp(p: string): boolean {
  return p === "/tmp" || p.startsWith("/tmp/") || p.startsWith("/var/tmp/");
}

export interface ResolveOptions {
  raw: string;
  baseDir?: string;
  allowedRoots?: string[];
  mustExist?: boolean;
  requireFile?: boolean;
  requireExecutable?: boolean;
  forbidTmp?: boolean;
  env?: PathResolverEnv;
  fs?: PathFS;
}

export interface ResolveResult { ok: boolean; path?: string; error?: string }

/** 规范化并做 realpath + 允许根目录 + 存在性/文件类型/X_OK 校验。 */
export function resolvePortablePath(o: ResolveOptions): ResolveResult {
  const fs = o.fs ?? nodePathFS();
  const env = o.env ?? {};
  if (hasHardcodedUserHome(o.raw)) {
    return { ok: false, error: `hardcoded user home path forbidden: ${o.raw}` };
  }
  const expanded = expandWhitelistVars(o.raw, env);
  if (!expanded.ok || expanded.path === undefined) return { ok: false, error: expanded.error };

  let candidate = expanded.path;
  if (!candidate.startsWith("/") && o.baseDir) {
    const baseExp = expandWhitelistVars(o.baseDir, env);
    if (!baseExp.ok || baseExp.path === undefined) return { ok: false, error: baseExp.error };
    candidate = joinPosix(baseExp.path, candidate);
  } else if (!candidate.startsWith("/")) {
    return { ok: false, error: "relative path requires baseDir" };
  }
  candidate = normalizePosix(candidate);
  if (o.forbidTmp && isUnderTmp(candidate)) return { ok: false, error: "model/cache path under /tmp forbidden" };

  if (o.mustExist || o.allowedRoots?.length || o.requireFile || o.requireExecutable) {
    if (!fs.exists(candidate)) return { ok: false, error: `path does not exist: ${redactHome(candidate, env)}` };
    let real: string;
    try { real = fs.realpath(candidate); } catch { return { ok: false, error: "realpath failed" }; }
    if (o.allowedRoots?.length && !o.allowedRoots.some((r) => isWithin(real, normalizePosix(r)))) {
      return { ok: false, error: `path escapes allowed roots: ${redactHome(real, env)}` };
    }
    if (o.requireFile && !fs.isFile(real)) return { ok: false, error: "not a regular file" };
    if (o.requireExecutable && (!fs.isFile(real) || !fs.isExecutable(real))) return { ok: false, error: "not an executable regular file (X_OK)" };
    candidate = real;
  }
  return { ok: true, path: candidate };
}

/** 裸命令名 + search_path 查找（仅 command 不含 / 时）；禁止 npx 在线拉包。 */
export function resolveCommand(o: {
  command: string;
  searchPath?: string[];
  allowedRoots?: string[];
  env?: PathResolverEnv;
  fs?: PathFS;
}): ResolveResult {
  const fs = o.fs ?? nodePathFS();
  const env = o.env ?? {};
  if (hasHardcodedUserHome(o.command)) return { ok: false, error: "hardcoded user home path forbidden" };
  if (o.command.includes("/")) return resolvePortablePath({ raw: o.command, requireFile: true, requireExecutable: true, allowedRoots: o.allowedRoots, env, fs });
  if (o.command === "npx" || o.command.startsWith("npx ")) return { ok: false, error: "npx online package fetch forbidden" };
  const dirs = o.searchPath ?? DEFAULT_SEARCH_PATH;
  const tried: string[] = [];
  for (const dir of dirs) {
    const exp = expandWhitelistVars(dir, env);
    if (!exp.ok || exp.path === undefined) continue;
    const candidate = normalizePosix(joinPosix(exp.path, o.command));
    tried.push(redactHome(candidate, env));
    if (fs.exists(candidate) && fs.isFile(candidate) && fs.isExecutable(candidate)) {
      return resolvePortablePath({ raw: candidate, requireFile: true, requireExecutable: true, allowedRoots: o.allowedRoots, env, fs });
    }
  }
  return { ok: false, error: `command not found in search_path; tried: ${tried.join(", ")}` };
}

function joinPosix(a: string, b: string): string { return `${a.replace(/\/+$/, "")}/${b.replace(/^\/+/, "")}`; }
function normalizePosix(p: string): string {
  const parts = p.split("/"); const out: string[] = [];
  for (const part of parts) { if (part === "" || part === ".") continue; if (part === "..") out.pop(); else out.push(part); }
  return "/" + out.join("/");
}
function isWithin(path: string, root: string): boolean {
  const r = root.replace(/\/+$/, "");
  return path === r || path.startsWith(r + "/");
}
