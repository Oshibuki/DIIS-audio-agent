import type { TurnDecisionProvider } from "../../schemas/diis-v0.3.schema.ts";

/** Fail-closed：任何证据缺失都不自动打断（docs/05 Barge-in 强制规则）。 */
export const protectedBargeIn: TurnDecisionProvider = {
  decideBargeIn(o, c) {
    const no = (reason: Exclude<ReturnType<TurnDecisionProvider["decideBargeIn"]>["reason"], "OK">) => ({ interrupt: false, reason });
    if (!c.playing) return no("NOT_PLAYING");
    if (o.health === "UNAVAILABLE") return no("AEC_UNAVAILABLE");
    if (o.health !== "CONVERGED") return no("AEC_NOT_CONVERGED");
    if (o.reference_gap) return no("REFERENCE_GAP");
    if (o.reverse_generation !== c.reference_generation) return no("REVERSE_GENERATION_MISMATCH");
    if (o.near_end === "UNKNOWN") return no("NEAR_END_UNKNOWN");
    if (o.near_end !== "NEAR_END") return no("NO_NEAR_END");
    if (o.near_end_duration_ms < c.min_duration_ms) return no("TOO_SHORT");
    return { interrupt: true, reason: "OK" };
  },
};
