import type { AgentBackendPort, AgentEvent, AgentTaskSpec, AgentState } from "../../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue, caps } from "./support.ts";
import { FaultRuntime, NO_FAULTS, type FaultInjectionConfig } from "./faults.ts";

interface Task { spec: AgentTaskSpec; state: AgentState; q: BoundedQueue<AgentEvent>; seq: number }

/** 不执行任何命令或文件操作；仅模拟生命周期。 */
export class MockAgentProvider implements AgentBackendPort {
  readonly kind = "agent";
  readonly id = "mock-agent";
  readonly faults: FaultRuntime;
  #tasks = new Map<string, Task>(); #keys = new Map<string, string>();
  constructor(faults: FaultInjectionConfig = NO_FAULTS) { this.faults = new FaultRuntime(faults); }
  capabilities() { return caps(this.id, "agent", { cancellation: "yes" }); }
  async health() {
    const err = this.faults.before("health");
    return err ? { ok: false, detail: err.message } : { ok: true };
  }
  async create(spec: AgentTaskSpec) {
    const err = this.faults.before("create");
    if (err) throw new Error(`${err.code}: ${err.message}`);
    const hit = this.#keys.get(spec.idempotency_key);
    if (hit) return { task_id: hit, created: false };
    const task_id = `t${this.#tasks.size + 1}`;
    this.#tasks.set(task_id, { spec, state: "CREATED", q: new BoundedQueue(this.faults.queueCapacity), seq: 0 });
    this.#keys.set(spec.idempotency_key, task_id);
    return { task_id, created: true };
  }
  async activate(id: string) {
    const t = this.#must(id);
    if (t.state !== "CREATED") return;
    if (t.spec.policy.require_approval.includes("shell") && t.spec.policy.allow_shell) {
      t.state = "AWAITING_APPROVAL";
      t.q.push({ type: "approval_required", task_id: id, seq: ++t.seq, approval_id: "a1", action: "shell", detail: "模拟 shell 请求" });
      return;
    }
    this.#run(id, t);
  }
  async approve(id: string, _a: string, decision: "accept" | "decline") {
    const t = this.#must(id);
    if (t.state !== "AWAITING_APPROVAL") return;
    if (decision === "accept") this.#run(id, t); else this.#end(id, t, "CANCELLED", "审批被拒绝");
  }
  async cancel(id: string, reason: string) {
    const t = this.#must(id);
    if (!["SUCCEEDED", "FAILED", "CANCELLED", "TIMED_OUT"].includes(t.state)) this.#end(id, t, "CANCELLED", reason);
  }
  state(id: string) { return this.#tasks.get(id)?.state; }
  events(id: string) { return this.#must(id).q[Symbol.asyncIterator](); }
  #run(id: string, t: Task) {
    const e = this.faults.before("activate");
    if (e) { this.#endFailed(id, t, e.code, e.message); return; }
    t.state = "ACTIVE";
    t.q.push({ type: "progress", task_id: id, seq: ++t.seq, text: "处理中" });
    this.#end(id, t, "SUCCEEDED", "模拟完成");
  }
  #end(id: string, t: Task, state: "SUCCEEDED" | "CANCELLED", summary: string) {
    t.state = state; t.q.push({ type: "terminal", task_id: id, seq: ++t.seq, state, summary }); t.q.close();
  }
  #endFailed(id: string, t: Task, code: string, summary: string) {
    t.state = "FAILED"; t.q.push({ type: "terminal", task_id: id, seq: ++t.seq, state: "FAILED", summary: `${code}: ${summary}` }); t.q.close();
  }
  #must(id: string): Task { const t = this.#tasks.get(id); if (!t) throw new Error("INVALID_ARGUMENT: unknown task"); return t; }
}
