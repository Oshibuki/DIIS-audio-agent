/**
 * P6 simulation own-stream link readiness (DEC-P6-013, E3 only).
 *
 * The simulation relinker (`brg-e4-sim-relink.py`) moves ONLY our harness
 * streams onto the self-built simulation nodes. WirePlumber ignores
 * target.object on the target machine and routes a newly created stream to the
 * default physical sink/source first, so the relinker must undo that route.
 * The driver uses `simLinksSettled` to hold the harness playback start gate
 * until all four own-stream links are settled and no foreign link touches our
 * stream ports, which makes the relink race deterministic: a late capture
 * relink can never land inside the playback measurement window.
 */

export interface SimLinkTargets {
  playbackStream?: string;
  playbackSink: string;
  captureStream?: string;
  captureSource: string;
}

const DEFAULT_STREAM = "diis_barge_in_harness";

function captureNodeOf(captureSource: string): string {
  return captureSource.endsWith(".monitor")
    ? captureSource.slice(0, -".monitor".length)
    : captureSource;
}

/** Parse `pw-link -l` into directed `out_port -> in_port` links. */
export function parsePwLinkListing(text: string): Set<string> {
  const links = new Set<string>();
  let owner: string | null = null;
  for (const raw of text.split("\n")) {
    if (raw.trim().length === 0) continue;
    if (!/^[ \t]/.test(raw)) {
      owner = raw.trim();
      continue;
    }
    if (owner === null) continue;
    const line = raw.trim();
    if (line.startsWith("|->")) {
      const partner = line.slice(3).trim();
      links.add(`${owner}->${partner}`);
    } else if (line.startsWith("|<-")) {
      const partner = line.slice(3).trim();
      links.add(`${partner}->${owner}`);
    }
  }
  return links;
}

export function desiredSimLinks(targets: SimLinkTargets): string[] {
  const playbackStream = targets.playbackStream ?? DEFAULT_STREAM;
  const captureStream = targets.captureStream ?? DEFAULT_STREAM;
  const captureNode = captureNodeOf(targets.captureSource);
  return [
    `${playbackStream}:output_FL->${targets.playbackSink}:playback_FL`,
    `${playbackStream}:output_FR->${targets.playbackSink}:playback_FR`,
    `${captureNode}:monitor_FL->${captureStream}:input_FL`,
    `${captureNode}:monitor_FR->${captureStream}:input_FR`,
  ];
}

/** True iff our stream ports link exactly to the simulation nodes. */
export function simLinksSettled(text: string, targets: SimLinkTargets): boolean {
  const links = parsePwLinkListing(text);
  const desired = desiredSimLinks(targets);
  for (const link of desired) {
    if (!links.has(link)) return false;
  }
  const playbackStream = targets.playbackStream ?? DEFAULT_STREAM;
  const captureStream = targets.captureStream ?? DEFAULT_STREAM;
  const ours = [...links].filter((link) => {
    const [outPort, inPort] = link.split("->");
    return outPort.startsWith(`${playbackStream}:`)
      || outPort.startsWith(`${captureStream}:`)
      || inPort.startsWith(`${playbackStream}:`)
      || inPort.startsWith(`${captureStream}:`);
  });
  return ours.length === desired.length && desired.every((link) => ours.includes(link));
}
