/**
 * ADR-013 minimal local Web console (P6, issue #75).
 * - HTTP is bound to 127.0.0.1 only; any other bind value is refused.
 * - Requests to /api/* require a random token stored in a 0600 file.
 * - The stop button invokes `playback.explicit_stop` with source
 *   `non_voice_confirmation`; the read-only view renders AEC health, near-end
 *   state, gate reason, the StopReceipt, and physical silence separately.
 * The backend is injected (real UDS control client or the mock path).
 */
import { createHash, randomBytes, timingSafeEqual } from "node:crypto";
import {
  chmodSync, lstatSync, mkdirSync, readFileSync, writeFileSync,
} from "node:fs";
import http from "node:http";
import { dirname } from "node:path";

import type { PlaybackControlBackend, PlaybackControlStatus } from "./types.ts";
import { PlaybackControlError } from "./types.ts";

export interface PlaybackConsoleOptions {
  backend: PlaybackControlBackend;
  tokenFile: string;
  /** Only 127.0.0.1 is accepted (ADR-013); any other value is rejected. */
  bind?: string;
  port?: number;
}

export interface PlaybackConsoleHandle {
  readonly url: string;
  readonly port: number;
  readonly bind: string;
  readonly token: string;
  close(): Promise<void>;
}

const TOKEN_MODE_MASK = 0o077;

/** Returns the token from `tokenFile`, creating a random 0600 file when absent. */
export function ensureControlToken(tokenFile: string): string {
  const dir = dirname(tokenFile);
  if (dir !== "" && dir !== ".") mkdirSync(dir, { recursive: true, mode: 0o700 });
  try {
    const info = lstatSync(tokenFile);
    if (info.isSymbolicLink() || !info.isFile()) {
      throw new Error(`token file ${tokenFile} must be a regular file`);
    }
    if ((info.mode & TOKEN_MODE_MASK) !== 0) {
      throw new Error(
        `token file ${tokenFile} must be 0600 (found 0${(info.mode & 0o777).toString(8)})`,
      );
    }
    const token = readFileSync(tokenFile, "utf8").trim();
    if (token.length === 0 || /\s/.test(token)) {
      throw new Error(`token file ${tokenFile} must contain a single non-empty token`);
    }
    return token;
  } catch (error) {
    const code = (error as NodeJS.ErrnoException).code;
    if (code !== "ENOENT") throw error;
  }
  const token = randomBytes(32).toString("hex");
  writeFileSync(tokenFile, `${token}\n`, { mode: 0o600, flag: "wx" });
  chmodSync(tokenFile, 0o600);
  return token;
}

function sendJson(res: http.ServerResponse, status: number, body: unknown): void {
  const payload = Buffer.from(JSON.stringify(body));
  res.writeHead(status, {
    "Content-Type": "application/json; charset=utf-8",
    "Content-Length": payload.length,
    "Cache-Control": "no-store",
    "X-Content-Type-Options": "nosniff",
  });
  res.end(payload);
}

function tokenFromHeaders(headers: http.IncomingHttpHeaders): string | undefined {
  const auth = headers.authorization;
  if (typeof auth === "string" && auth.startsWith("Bearer ")) return auth.slice(7).trim();
  const direct = headers["x-diis-token"];
  if (typeof direct === "string") return direct.trim();
  return undefined;
}

function tokenMatches(provided: string | undefined, expected: string): boolean {
  if (provided === undefined || provided.length === 0) return false;
  const a = createHash("sha256").update(provided).digest();
  const b = createHash("sha256").update(expected).digest();
  return timingSafeEqual(a, b);
}

async function handleRequest(
  req: http.IncomingMessage,
  res: http.ServerResponse,
  backend: PlaybackControlBackend,
  token: string,
  html: string,
): Promise<void> {
  req.resume();
  const url = new URL(req.url ?? "/", "http://127.0.0.1");
  if (req.method === "GET" && (url.pathname === "/" || url.pathname === "/index.html")) {
    const page = Buffer.from(html);
    res.writeHead(200, {
      "Content-Type": "text/html; charset=utf-8",
      "Content-Length": page.length,
      "Cache-Control": "no-store",
      "X-Content-Type-Options": "nosniff",
    });
    res.end(page);
    return;
  }
  if (url.pathname === "/api/status" || url.pathname === "/api/stop") {
    if (!tokenMatches(tokenFromHeaders(req.headers), token)) {
      sendJson(res, 401, { error: "unauthorized", message: "control token required" });
      return;
    }
    if (url.pathname === "/api/status") {
      if (req.method !== "GET") {
        sendJson(res, 405, { error: "method_not_allowed" });
        return;
      }
      try {
        const status: PlaybackControlStatus = await backend.status();
        sendJson(res, 200, status);
      } catch (error) {
        const message = error instanceof Error ? error.message : String(error);
        sendJson(res, 503, { error: "backend_unavailable", message });
      }
      return;
    }
    if (req.method !== "POST") {
      sendJson(res, 405, { error: "method_not_allowed" });
      return;
    }
    try {
      // ADR-013 interface impact: explicit stop is recorded with source
      // non_voice_confirmation; physical silence is never implied here.
      const receipt = await backend.explicitStop("non_voice_confirmation");
      sendJson(res, 200, {
        type: "playback.stop_receipt",
        receipt,
        source: "non_voice_confirmation",
      });
    } catch (error) {
      const code = error instanceof PlaybackControlError ? error.code : "UNAVAILABLE";
      const message = error instanceof Error ? error.message : String(error);
      sendJson(res, 503, { type: "playback.error", code, message });
    }
    return;
  }
  sendJson(res, 404, { error: "not_found" });
}

export async function startPlaybackConsole(options: PlaybackConsoleOptions): Promise<PlaybackConsoleHandle> {
  const bind = options.bind ?? "127.0.0.1";
  if (bind !== "127.0.0.1") {
    throw new Error("playback console must bind 127.0.0.1 only (ADR-013: no public or non-loopback listener)");
  }
  const port = options.port ?? 0;
  if (!Number.isInteger(port) || port < 0 || port > 65535) {
    throw new Error(`invalid console port: ${port}`);
  }
  const token = ensureControlToken(options.tokenFile);
  const html = readFileSync(new URL("./console.html", import.meta.url), "utf8");
  const backend = options.backend;
  const server = http.createServer((req, res) => {
    void handleRequest(req, res, backend, token, html).catch((error) => {
      if (!res.headersSent) {
        sendJson(res, 500, {
          error: "internal_error",
          message: error instanceof Error ? error.message : String(error),
        });
      } else {
        res.destroy();
      }
    });
  });
  await new Promise<void>((resolve, reject) => {
    server.once("error", reject);
    server.listen({ host: bind, port }, () => resolve());
  });
  const address = server.address();
  if (address === null || typeof address === "string" || address.address !== "127.0.0.1") {
    await new Promise<void>((resolve) => server.close(() => resolve()));
    throw new Error("playback console bound outside 127.0.0.1");
  }
  let closed = false;
  return {
    url: `http://127.0.0.1:${address.port}/`,
    port: address.port,
    bind,
    token,
    close: async () => {
      if (closed) return;
      closed = true;
      server.closeAllConnections();
      await new Promise<void>((resolve) => server.close(() => resolve()));
    },
  };
}
