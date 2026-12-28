/** P6 simulation own-stream link readiness (E3, DEC-P6-013).
 *
 * The driver holds the harness playback start gate until our harness streams
 * are linked exactly to the simulation nodes, so a late capture relink cannot
 * land inside the playback measurement window. These tests pin the `pw-link
 * -l` parser and the settle predicate used by that gate.
 */
import assert from "node:assert/strict";
import { test } from "node:test";

import {
  desiredSimLinks,
  parsePwLinkListing,
  simLinksSettled,
} from "../../scripts/acceptance/brg-e4-sim-links.ts";

const TARGETS = {
  playbackSink: "diis-sim-playback",
  captureSource: "diis-sim-mic.monitor",
};

const SETTLED_LISTING = `\
diis_barge_in_harness:output_FL
  |-> diis-sim-playback:playback_FL
diis_barge_in_harness:output_FR
  |-> diis-sim-playback:playback_FR
diis_barge_in_harness:input_FL
  |<- diis-sim-mic:monitor_FL
diis_barge_in_harness:input_FR
  |<- diis-sim-mic:monitor_FR
`;

const FOREIGN_LISTING = `\
diis_barge_in_harness:output_FL
  |-> diis-sim-playback:playback_FL
  |-> alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL
diis_barge_in_harness:output_FR
  |-> diis-sim-playback:playback_FR
diis_barge_in_harness:input_FL
  |<- diis-sim-mic:monitor_FL
diis_barge_in_harness:input_FR
  |<- diis-sim-mic:monitor_FR
`;

const PHYSICAL_ROUTE_LISTING = `\
alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL
  |<- diis_barge_in_harness:output_FL
alsa_output.pci-0000_03_00.6.analog-stereo:playback_FR
  |<- diis_barge_in_harness:output_FR
alsa_input.pci-0000_03_00.6.analog-stereo:capture_FL
  |-> diis_barge_in_harness:input_FL
alsa_input.pci-0000_03_00.6.analog-stereo:capture_FR
  |-> diis_barge_in_harness:input_FR
`;

test("parsePwLinkListing reads both link directions", () => {
  const links = parsePwLinkListing(SETTLED_LISTING);
  assert.deepEqual(
    [...links].sort(),
    [
      "diis-sim-mic:monitor_FL->diis_barge_in_harness:input_FL",
      "diis-sim-mic:monitor_FR->diis_barge_in_harness:input_FR",
      "diis_barge_in_harness:output_FL->diis-sim-playback:playback_FL",
      "diis_barge_in_harness:output_FR->diis-sim-playback:playback_FR",
    ],
  );
  assert.equal(desiredSimLinks(TARGETS).length, 4);
});

test("simLinksSettled accepts the exact own-stream simulation links", () => {
  assert.equal(simLinksSettled(SETTLED_LISTING, TARGETS), true);
});

test("simLinksSettled rejects a stream still routed to the physical default", () => {
  assert.equal(simLinksSettled(PHYSICAL_ROUTE_LISTING, TARGETS), false);
});

test("simLinksSettled rejects a foreign link alongside the simulation link", () => {
  assert.equal(simLinksSettled(FOREIGN_LISTING, TARGETS), false);
});

test("simLinksSettled rejects missing harness ports or partial links", () => {
  const partial = `\
diis_barge_in_harness:output_FL
  |-> diis-sim-playback:playback_FL
diis_barge_in_harness:output_FR
  |-> diis-sim-playback:playback_FR
diis_barge_in_harness:input_FL
  |<- diis-sim-mic:monitor_FL
`;
  assert.equal(simLinksSettled(partial, TARGETS), false);
  const simOnly = `\
diis-sim-playback:playback_FL
diis-sim-mic:monitor_FL
`;
  assert.equal(simLinksSettled(simOnly, TARGETS), false);
});
