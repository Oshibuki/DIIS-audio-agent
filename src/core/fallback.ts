import type { FallbackPolicy, FallbackRule, ProviderCapabilities } from "../../schemas/diis-v0.3.schema.ts";

export function createFallbackPolicy(rules: FallbackRule[], caps: Map<string, ProviderCapabilities>): FallbackPolicy {
  return {
    next(kind, failedId, error, tried) {
      const rule = rules.find((r) => r.kind === kind);
      if (!rule || !rule.on.includes(error.code) || tried.length >= rule.max_attempts) return null;
      const failed = caps.get(failedId);
      return rule.chain.find((id) => {
        const c = caps.get(id);
        if (!c || id === failedId || tried.includes(id)) return false;
        // 未授权时禁止本地降级到云端（不变量 9）。
        return !(failed?.location === "local" && c.location === "cloud" && !rule.allow_cloud_upload);
      }) ?? null;
    },
  };
}
