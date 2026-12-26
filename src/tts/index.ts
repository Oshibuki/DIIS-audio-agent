/** src/tts/ 出口：diis-tts-ltvox-service 的 TTSProvider/TTSSession 客户端与每 session 独占进程启动器。 */
import type { ProviderRegistry } from "../../schemas/diis-v0.3.schema.ts";
import { TtsServiceProvider, type TtsServiceProviderOptions } from "./provider.ts";

export * from "./protocol.ts";
export * from "./connection.ts";
export * from "./frame-ring.ts";
export * from "./provider.ts";
export * from "./spawn.ts";

/** Registers the real TTS provider; callers own the Registry instance. */
export function registerTtsServiceProvider(
  registry: ProviderRegistry,
  options: TtsServiceProviderOptions = {},
): TtsServiceProvider {
  const provider = new TtsServiceProvider(options);
  registry.register(provider);
  return provider;
}
