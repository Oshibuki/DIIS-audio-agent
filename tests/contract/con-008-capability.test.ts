/** TEST-CON-008 Capability Negotiation：按需求匹配，含 unknown，unknown 不匹配，结果与期望集合一致。 */
import test from "node:test";
import assert from "node:assert/strict";
import { ProviderRegistryImpl } from "../../src/core/registry.ts";
import { MockAsrProvider } from "../../src/testing/mocks/mock-asr.ts";
import { MockTtsProvider } from "../../src/testing/mocks/mock-tts.ts";
import { MockLlmProvider } from "../../src/testing/mocks/mock-llm.ts";
import { MockRealtimeProvider } from "../../src/testing/mocks/mock-realtime.ts";
import { MockAgentProvider } from "../../src/testing/mocks/mock-agent.ts";
import { createFallbackPolicy } from "../../src/core/fallback.ts";
import { caps } from "../../src/testing/mocks/support.ts";

test("TEST-CON-008 Registry.match 只接受显式 yes，unknown 按 no 处理", () => {
  const reg = new ProviderRegistryImpl();
  const a1 = new MockAsrProvider("asr-local");
  const llm = new MockLlmProvider("llm-cloud");
  const rt = new MockRealtimeProvider("rt-local");
  for (const p of [a1, llm, rt, new MockTtsProvider(), new MockAgentProvider()]) reg.register(p);

  assert.deepEqual(reg.match({ kind: "asr", need: ["streaming", "partial_results"] }).map((p) => p.capabilities().provider_id), ["asr-local"]);
  assert.deepEqual(reg.match({ kind: "asr", local_only: true, language: "zh-CN" }).map((p) => p.capabilities().provider_id), ["asr-local"]);
  assert.deepEqual(reg.match({ kind: "llm", local_only: true }), []); // cloud 标签排除
  assert.deepEqual(reg.match({ kind: "llm" }).map((p) => p.capabilities().provider_id), ["llm-cloud"]);
  assert.deepEqual(reg.match({ kind: "asr", need: ["tool_calling"] }), []); // "no" 不匹配
  assert.deepEqual(reg.match({ kind: "realtime", need: ["barge_in_signal"] }).map((p) => p.capabilities().provider_id), ["rt-local"]);
});

test("TEST-CON-008 unknown 能力不匹配，且禁止静默上云", () => {
  const m = new Map([
    ["local", caps("local", "asr", { location: "local" })],
    ["cloud", caps("cloud", "asr", { location: "cloud", tool_calling: "unknown" })],
  ]);
  const rule = { kind: "asr" as const, on: ["UNAVAILABLE" as const], chain: ["cloud"], max_attempts: 2, allow_cloud_upload: false };
  const err = { code: "UNAVAILABLE" as const, message: "", retryable: true };
  assert.equal(createFallbackPolicy([rule], m).next("asr", "local", err, []), null);
  assert.equal(createFallbackPolicy([{ ...rule, allow_cloud_upload: true }], m).next("asr", "local", err, []), "cloud");
});
