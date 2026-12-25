/** src/asr/ 出口：diis-asr-service 的 ASRProvider/ASRSession 客户端与开发用进程启动器。 */
import type { ProviderRegistry } from "../../schemas/diis-v0.3.schema.ts";
import { AsrServiceProvider, type AsrServiceProviderOptions } from "./provider.ts";

export * from "./protocol.ts";
export * from "./connection.ts";
export * from "./frame-ring.ts";
export * from "./provider.ts";
export * from "./spawn.ts";

/** Registers the real ASR provider; callers own the Registry instance. */
export function registerAsrServiceProvider(
  registry: ProviderRegistry,
  options: AsrServiceProviderOptions,
): AsrServiceProvider {
  const provider = new AsrServiceProvider(options);
  registry.register(provider);
  return provider;
}
