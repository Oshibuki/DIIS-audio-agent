/**
 * 表驱动状态机内核（docs/05：未列出的 (状态, 事件) 组合一律为非法转换：忽略、记录并计数，绝不隐式跳转）。
 * 供 12 类状态机共用，TEST-CON-006 通过遍历状态机表验证 100% 合法与非法转换覆盖。
 */
export interface Transition {
  from: string;
  event: string;
  to: string;
}

export interface StateMachineSpec {
  readonly name: string;
  readonly states: readonly string[];
  readonly initial: string;
  readonly transitions: readonly Transition[];
  /** docs/05 中显式列出的非法转换，用于测试断言。 */
  readonly explicitIllegal?: readonly { from: string; event: string; note: string }[];
  readonly timeout?: string;
  readonly retry?: string;
  readonly cancel?: string;
  readonly failureRecovery?: string;
  readonly testCases?: readonly string[];
}

export interface FireResult {
  ok: boolean;
  from: string;
  to: string;
  event: string;
  reason: "ok" | "illegal_transition";
}

export class StateMachine {
  readonly spec: StateMachineSpec;
  #state: string;
  #table = new Map<string, Map<string, string>>();
  #illegalCount = 0;
  #log: FireResult[] = [];

  constructor(spec: StateMachineSpec) {
    this.spec = spec;
    this.#state = spec.initial;
    for (const s of spec.states) this.#table.set(s, new Map());
    for (const t of spec.transitions) {
      const m = this.#table.get(t.from);
      if (!m) throw new Error(`${spec.name}: unknown from-state ${t.from}`);
      if (!spec.states.includes(t.to)) throw new Error(`${spec.name}: unknown to-state ${t.to}`);
      m.set(t.event, t.to);
    }
  }

  get state(): string { return this.#state; }
  get illegal_count(): number { return this.#illegalCount; }
  get log(): readonly FireResult[] { return this.#log; }

  can(event: string): boolean { return this.#table.get(this.#state)?.has(event) ?? false; }
  targetOf(from: string, event: string): string | undefined { return this.#table.get(from)?.get(event); }

  /** 合法转换执行并跳转；非法转换忽略（保持原状态）、记录并计数。 */
  fire(event: string): FireResult {
    const from = this.#state;
    const to = this.#table.get(from)?.get(event);
    const result: FireResult = to !== undefined
      ? { ok: true, from, to, event, reason: "ok" }
      : { ok: false, from, to: from, event, reason: "illegal_transition" };
    if (to !== undefined) this.#state = to;
    else this.#illegalCount++;
    this.#log.push(result);
    return result;
  }

  /** 逐条触发表中所有合法边，返回覆盖率（每条边至少被验证一次）。 */
  verifyAllLegalTransitions(): { total: number; verified: number; failures: string[] } {
    const failures: string[] = [];
    let verified = 0;
    for (const t of this.spec.transitions) {
      this.#state = t.from;
      const r = this.fire(t.event);
      if (r.ok && r.to === t.to) verified++;
      else failures.push(`${this.spec.name}: ${t.from} --${t.event}--> expected ${t.to}, got ${r.to}`);
    }
    this.#state = this.spec.initial;
    return { total: this.spec.transitions.length, verified, failures };
  }

  /** 断言所有显式非法转换被拒绝且不改变状态。 */
  verifyExplicitIllegal(): { total: number; rejected: number; failures: string[] } {
    const failures: string[] = [];
    const list = this.spec.explicitIllegal ?? [];
    for (const x of list) {
      this.#state = x.from;
      const r = this.fire(x.event);
      if (!r.ok && this.#state === x.from) { /* rejected as required */ }
      else failures.push(`${this.spec.name}: illegal ${x.from} --${x.event}--> was accepted (${r.to})`);
    }
    this.#state = this.spec.initial;
    return { total: list.length, rejected: list.length - failures.length, failures };
  }

  reset(): void { this.#state = this.spec.initial; }
}
