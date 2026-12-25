import type { DiisError, ProviderKind, SwitchBoundary, SwitchState } from "../../schemas/diis-v0.3.schema.ts";

export interface Switchable { id: string; health(): Promise<{ ok: boolean }> }
export interface SwitchResult { state: SwitchState; boundary: SwitchBoundary; new_epoch: number; active: string; error?: DiisError }
const BOUNDARY: Record<ProviderKind, SwitchBoundary> = { asr: "next_utterance", tts: "next_segment", llm: "next_turn", realtime: "new_session", agent: "next_turn" };

/** 事务式切换：先准备目标，成功后才递增 epoch 并提交；失败保持旧 Provider。 */
export class Switcher {
  #epoch = 0; #busy = false;
  #active: Switchable; readonly kind: ProviderKind;
  constructor(kind: ProviderKind, initial: Switchable) { this.kind = kind; this.#active = initial; }
  get epoch() { return this.#epoch; }
  accepts(eventEpoch: number) { return eventEpoch === this.#epoch; }
  async switchTo(target: Switchable, drainOld: () => Promise<void>): Promise<SwitchResult> {
    const base = { boundary: BOUNDARY[this.kind] };
    const fail = (message: string): SwitchResult => ({ ...base, state: "ROLLED_BACK", new_epoch: this.#epoch, active: this.#active.id,
      error: { code: "UNAVAILABLE", message, retryable: true } });
    if (this.#busy) return fail("已有切换事务");
    this.#busy = true;
    try {
      if (!(await target.health()).ok) return fail("目标健康检查失败");
      await drainOld();                  // 结算旧播放事务
      this.#epoch++; this.#active = target; // 原子提交点
      return { ...base, state: "COMMITTED", new_epoch: this.#epoch, active: target.id };
    } catch (e) { return fail(String(e)); }
    finally { this.#busy = false; }
  }
}
