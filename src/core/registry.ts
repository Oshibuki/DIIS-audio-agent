import type {
  AnyProvider, CapabilityRequirement, ProviderKind, ProviderRegistry, Support,
} from "../../schemas/diis-v0.3.schema.ts";

/** 能力三态协商：只接受显式 "yes"；"unknown" 一律按 "no" 处理（docs/03 能力协商）。 */
export function capabilitySatisfies(value: Support): boolean {
  return value === "yes";
}

export class ProviderRegistryImpl implements ProviderRegistry {
  #byId = new Map<string, AnyProvider>();
  register(p: AnyProvider): void {
    const id = p.capabilities().provider_id;
    if (this.#byId.has(id)) throw new Error(`duplicate provider_id: ${id}`);
    this.#byId.set(id, p);
  }
  get(providerId: string): AnyProvider | undefined { return this.#byId.get(providerId); }
  all(): AnyProvider[] { return [...this.#byId.values()]; }
  match(req: CapabilityRequirement): AnyProvider[] {
    const kindMatch = (p: AnyProvider): boolean => p.kind === (req.kind as ProviderKind);
    return this.all().filter((p) => {
      const c = p.capabilities();
      if (!kindMatch(p)) return false;
      if (req.language && !c.languages.includes(req.language)) return false;
      if (req.local_only && c.location !== "local") return false;
      for (const key of req.need ?? []) {
        if (!capabilitySatisfies(c[key] as Support)) return false;
      }
      return true;
    });
  }
}
