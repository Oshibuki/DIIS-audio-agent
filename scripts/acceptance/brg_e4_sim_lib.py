#!/usr/bin/env python3
"""P6 software-simulation pipeline helpers (DEC-P6-013, E3 only).

Kept pure/stdlib so tests/python can exercise the calibration freeze, the
simulation summary adaptation and the own-stream relinker plan without a
device or PipeWire instance. Nothing here relaxes the formal E4 freeze or
claims an E4 PASS: simulation evidence is always labelled E3-sim.
"""
import copy
import json
import sys
from pathlib import Path

SIM_SCHEMA = "diis.brg-e4-sim-freeze.v1"
SIM_DEC = "DEC-P6-013"
SIM_EVIDENCE_LEVEL = "E3-sim"
SIM_FORMAL_E4 = False

SIM_PLAYBACK_SINK = "diis-sim-playback"
SIM_MIC_SINK = "diis-sim-mic"
SIM_CAPTURE_SOURCE = "diis-sim-mic.monitor"
SIM_LOOPBACK_SOURCE = "diis-sim-playback.monitor"
SIM_LOOPBACK_SINK = "diis-sim-mic"
SIM_NEAR_END_SINK = "diis-sim-mic"
SIM_RELINK_STREAM = "diis_barge_in_harness"

SIM_STIMULUS_SOURCE_NOTE = (
    "software simulation: fixture tone bursts injected into the diis-sim-mic "
    "null-sink; presence verified at diis-sim-mic.monitor capture boundary"
)

# Formal frozen values (evidence/p6/brg-e4-freeze.json, DEC-P6-005 rev 2).
EXPECTED_V10 = {
    "001": {"interruptions_per_10min_max": 1},
    "002": {"miss_rate_max": 0.1, "p95_ms_max": 300.0},
    "009": {"min_playback_seconds": 7200, "bin_seconds": 1800,
            "interference_items": 20},
    "010": {"cells_total": 60, "sentences": 10, "conditions": 6},
}

EXPECTED_LOCKED = {
    "playback_tone_hz": 4000.0,
    "playback_tone_level": 0.9,
    "external_loopback_threshold_dbfs": -54.0,
    "silence_hold_ms": 50,
    "tone_present_dbfs": -52.0,
    "tone_present_frames": 3,
    "stimulus_probe_hz": 3000.0,
    "stimulus_present_dbfs": -56.0,
    "stimulus_amplitude": 0.9,
    "stimulus_duration_ms": 250,
    "stimulus_gap_ms": 450,
    "stimulus_window_tail_ms": 350,
    "trials_per_level": 10,
    "interruptions_per_session": 20,
    "levels": [
        {"name": "low", "prime_frames": 40},
        {"name": "mid", "prime_frames": 110},
        {"name": "high", "prime_frames": 195},
    ],
    "thresholds": {
        "BRG-003": {"auto_interrupts_max": 0},
        "BRG-007": {"p95_ms_max": 50.0, "proposed_p95_ms_max": 50.0},
        "BRG-008": {"p95_ms_max": 250.0, "proposed_p95_ms_max": 250.0},
    },
}


def load_sim_freeze(path=None):
    if path is None:
        path = Path(__file__).resolve().parents[2] / "evidence" / "p6" / "brg-e4-sim-freeze.json"
    freeze = json.loads(Path(path).read_text(encoding="utf-8"))
    # 001/002/009/010 require the frozen v10 block. It is inherited unchanged
    # from the formal freeze (DEC-P6-008/009/010); the simulation freeze never
    # carries its own copy that could drift or widen thresholds/sample sizes.
    if not isinstance(freeze.get("v10"), dict):
        formal_path = (Path(__file__).resolve().parents[2]
                       / "evidence" / "p6" / "brg-e4-freeze.json")
        if formal_path.is_file():
            formal = json.loads(formal_path.read_text(encoding="utf-8"))
            if isinstance(formal.get("v10"), dict):
                freeze["v10"] = copy.deepcopy(formal["v10"])
    return freeze


def _check_add(checks, name, ok, detail=""):
    checks.append((name, bool(ok), detail))


def _close(a, b, tol=1e-9):
    try:
        return abs(float(a) - float(b)) <= tol
    except (TypeError, ValueError):
        return False


def validate_sim_freeze(freeze, formal_freeze=None):
    """Return [(name, ok, detail)] for the simulation freeze.

    No threshold may be widened relative to the formal freeze / docs/23 frozen
    values; only simulated path parameters (nodes, gain, latency) are sim-only.
    """
    checks = []
    if not isinstance(freeze, dict):
        _check_add(checks, "sim-schema", False, "freeze is not an object")
        return checks
    _check_add(checks, "sim-schema", freeze.get("schema") == SIM_SCHEMA,
               f"schema={freeze.get('schema')!r}")
    _check_add(checks, "sim-dec", freeze.get("dec") == SIM_DEC,
               f"dec={freeze.get('dec')!r}")
    _check_add(checks, "sim-evidence-level-e3",
               freeze.get("evidence_level") == "E3" and freeze.get("formal_e4") is False,
               f"evidence_level={freeze.get('evidence_level')!r} "
               f"formal_e4={freeze.get('formal_e4')!r}")
    _check_add(checks, "sim-frozen-before-data",
               bool(freeze.get("recorded_at")) and
               freeze.get("recorded_before_formal_data") is True,
               f"recorded_at={freeze.get('recorded_at')!r} "
               f"before={freeze.get('recorded_before_formal_data')!r}")

    sim = freeze.get("simulation") if isinstance(freeze.get("simulation"), dict) else {}
    node_ok = (
        sim.get("playback_sink") == SIM_PLAYBACK_SINK
        and sim.get("mic_sink") == SIM_MIC_SINK
        and sim.get("capture_source") == SIM_CAPTURE_SOURCE
        and sim.get("loopback_source") == SIM_LOOPBACK_SOURCE
        and sim.get("loopback_sink") == SIM_LOOPBACK_SINK
        and sim.get("near_end_sink") == SIM_NEAR_END_SINK
        and all("alsa_" not in str(sim.get(k, "")) and "pci-" not in str(sim.get(k, ""))
                for k in ("playback_sink", "mic_sink", "capture_source",
                          "loopback_source", "loopback_sink", "near_end_sink"))
    )
    _check_add(checks, "sim-nodes-own-null-sinks", node_ok,
               f"playback={sim.get('playback_sink')!r} capture={sim.get('capture_source')!r}")
    gain = sim.get("echo_path_gain")
    latency = sim.get("loopback_latency_msec")
    params_ok = (
        isinstance(gain, (int, float)) and not isinstance(gain, bool)
        and 0.0 < float(gain) <= 1.0
        and isinstance(latency, (int, float)) and not isinstance(latency, bool)
        and 0 <= float(latency) <= 50
    )
    _check_add(checks, "sim-loopback-params", params_ok,
               f"gain={gain!r} latency_msec={latency!r}")

    locked = dict(EXPECTED_LOCKED)
    if isinstance(formal_freeze, dict):
        for key in locked:
            if key in formal_freeze:
                locked[key] = formal_freeze[key]
    thr_ok = (
        freeze.get("external_loopback_threshold_dbfs") == locked["external_loopback_threshold_dbfs"]
        and freeze.get("tone_present_dbfs") == locked["tone_present_dbfs"]
        and freeze.get("tone_present_frames") == locked["tone_present_frames"]
        and freeze.get("silence_hold_ms") == locked["silence_hold_ms"]
        and freeze.get("stimulus_probe_hz") == locked["stimulus_probe_hz"]
        and freeze.get("stimulus_present_dbfs") == locked["stimulus_present_dbfs"]
        and freeze.get("stimulus_amplitude") == locked["stimulus_amplitude"]
        and freeze.get("stimulus_duration_ms") == locked["stimulus_duration_ms"]
        and freeze.get("stimulus_gap_ms") == locked["stimulus_gap_ms"]
        and freeze.get("stimulus_window_tail_ms") == locked["stimulus_window_tail_ms"]
        and freeze.get("trials_per_level") == locked["trials_per_level"]
        and freeze.get("interruptions_per_session") == locked["interruptions_per_session"]
        and freeze.get("levels") == locked["levels"]
        and freeze.get("playback_tone_hz") == locked["playback_tone_hz"]
        and freeze.get("thresholds") == locked["thresholds"]
    )
    _check_add(checks, "sim-thresholds-not-widened", thr_ok,
               f"thresholds={freeze.get('thresholds')!r}")
    tone_equiv = (
        isinstance(gain, (int, float)) and not isinstance(gain, bool)
        and _close(freeze.get("playback_tone_level"), float(locked["playback_tone_level"]) * float(gain))
    )
    _check_add(checks, "sim-source-attenuation-equivalence", tone_equiv,
               f"tone_level={freeze.get('playback_tone_level')!r} "
               f"formal_level={locked['playback_tone_level']!r} gain={gain!r}")
    v10 = freeze.get("v10") if isinstance(freeze.get("v10"), dict) else {}
    v10_thr = v10.get("thresholds") if isinstance(v10.get("thresholds"), dict) else {}
    v10_samples = v10.get("samples") if isinstance(v10.get("samples"), dict) else {}
    t1 = v10_thr.get("BRG-001") if isinstance(v10_thr.get("BRG-001"), dict) else {}
    t2 = v10_thr.get("BRG-002") if isinstance(v10_thr.get("BRG-002"), dict) else {}
    t9 = v10_thr.get("BRG-009") if isinstance(v10_thr.get("BRG-009"), dict) else {}
    t10 = v10_thr.get("BRG-010") if isinstance(v10_thr.get("BRG-010"), dict) else {}
    s1 = v10_samples.get("BRG-001") if isinstance(v10_samples.get("BRG-001"), dict) else {}
    s2 = v10_samples.get("BRG-002") if isinstance(v10_samples.get("BRG-002"), dict) else {}
    s9 = v10_samples.get("BRG-009") if isinstance(v10_samples.get("BRG-009"), dict) else {}
    s10 = v10_samples.get("BRG-010") if isinstance(v10_samples.get("BRG-010"), dict) else {}
    sched = s2.get("schedule") if isinstance(s2.get("schedule"), list) else []
    sentences = s10.get("sentences") if isinstance(s10.get("sentences"), list) else []
    conditions = s10.get("conditions") if isinstance(s10.get("conditions"), list) else []
    v10_ok = (
        v10.get("recorded_before_formal_data") is True
        and t1.get("interruptions_per_10min_max") == EXPECTED_V10["001"]["interruptions_per_10min_max"]
        and t2.get("miss_rate_max") == EXPECTED_V10["002"]["miss_rate_max"]
        and t2.get("p95_ms_max") == EXPECTED_V10["002"]["p95_ms_max"]
        and t9.get("report_only") is True and t9.get("pass_threshold") is None
        and t10.get("report_only") is True and t10.get("pass_threshold") is None
        and t10.get("cells_total") == EXPECTED_V10["010"]["cells_total"]
        and s1.get("rounds") == 3 and s1.get("round_seconds") == 600
        and s2.get("interruptions") == 50 and len(sched) == 50
        and len({(x.get("id"), x.get("take")) for x in sched
                 if isinstance(x, dict)}) == 50
        and s9.get("min_playback_seconds") == EXPECTED_V10["009"]["min_playback_seconds"]
        and s9.get("bin_seconds") == EXPECTED_V10["009"]["bin_seconds"]
        and s9.get("interference_items") == EXPECTED_V10["009"]["interference_items"]
        and s10.get("cells_total") == EXPECTED_V10["010"]["cells_total"]
        and len(sentences) == EXPECTED_V10["010"]["sentences"]
        and len(conditions) == EXPECTED_V10["010"]["conditions"]
        and len({(x.get("volume"), round(float(x.get("distance_m", 0.0)), 3))
                 for x in conditions if isinstance(x, dict)}) == 6
    )
    _check_add(checks, "sim-v10-thresholds-samples-not-widened", v10_ok,
               f"001={t1.get('interruptions_per_10min_max')} "
               f"002=({t2.get('miss_rate_max')},{t2.get('p95_ms_max')}) "
               f"009_min_s={s9.get('min_playback_seconds')} "
               f"010_cells={s10.get('cells_total')} schedule={len(sched)}")
    if isinstance(formal_freeze, dict):
        formal_v10 = formal_freeze.get("v10") if isinstance(formal_freeze.get("v10"), dict) else {}
        same = freeze.get("thresholds") == formal_freeze.get("thresholds")
        for key in ("external_loopback_threshold_dbfs", "tone_present_dbfs",
                    "silence_hold_ms", "stimulus_present_dbfs", "stimulus_duration_ms",
                    "stimulus_gap_ms", "trials_per_level", "interruptions_per_session",
                    "levels"):
            same = same and freeze.get(key) == formal_freeze.get(key)
        v10_same = bool(v10) and all(
            v10.get(key) == formal_v10.get(key)
            for key in ("thresholds", "samples", "tts_playback", "aec",
                        "min_near_end_ms", "energy_enter_dbfs", "energy_exit_dbfs",
                        "gap_max_missing_frames", "convergence_timeout_ms",
                        "max_observation_gap_ms", "stimulus")
        )
        _check_add(checks, "sim-formal-freeze-unchanged", same and v10_same,
                   "simulation freeze must not alter formal threshold/instrument values "
                   f"(top={same} v10_same={v10_same})")
    return checks


def _freeze_payload(freeze):
    sim = freeze.get("simulation") if isinstance(freeze.get("simulation"), dict) else {}
    return {
        "schema": sim.get("schema"),
        "evidence_level": sim.get("evidence_level", "E3"),
        "formal_e4": False,
        "playback_sink": sim.get("playback_sink"),
        "mic_sink": sim.get("mic_sink"),
        "capture_source": sim.get("capture_source"),
        "loopback_source": sim.get("loopback_source"),
        "loopback_sink": sim.get("loopback_sink"),
        "loopback_latency_msec": sim.get("loopback_latency_msec"),
        "echo_path_gain": sim.get("echo_path_gain"),
        "echo_path_gain_db": sim.get("echo_path_gain_db"),
        "echo_path_gain_applied_at": sim.get("echo_path_gain_applied_at"),
        "near_end_sink": sim.get("near_end_sink"),
        "corpus_root_convention": sim.get("corpus_root_convention"),
        "raw_root_convention": sim.get("raw_root_convention"),
        "v10_source": freeze.get("v10_source"),
        "extension_dec": freeze.get("extension_dec"),
    }


def adapt_simulation_summary(summary, freeze, case, formal_freeze=None):
    """Relabel a driver-analyzer summary as E3 simulation (never E4 PASS)."""
    out = copy.deepcopy(summary)
    raw_verdict = out.get("verdict")
    checks = []
    for name, ok, detail in validate_sim_freeze(freeze, formal_freeze):
        checks.append({"name": name, "ok": ok, "detail": detail})
    out["env_level"] = SIM_EVIDENCE_LEVEL
    out["evidence_level"] = "E3"
    out["formal_e4"] = SIM_FORMAL_E4
    out["simulation"] = True
    out["simulation_freeze_dec"] = freeze.get("dec") if isinstance(freeze, dict) else None
    out["simulation_freeze_recorded_at"] = (
        freeze.get("recorded_at") if isinstance(freeze, dict) else None)
    out["simulation_params"] = _freeze_payload(freeze) if isinstance(freeze, dict) else {}
    out["verdict_raw"] = raw_verdict
    out["claims_e4_pass"] = False
    out["claims_pass"] = False
    out["sim_pass"] = raw_verdict == "PASS"

    measurement = out.get("measurement")
    if not isinstance(measurement, dict):
        measurement = {}
        out["measurement"] = measurement
    measurement["simulation"] = _freeze_payload(freeze) if isinstance(freeze, dict) else {}
    if case == "003":
        stim = measurement.get("stimulus")
        if isinstance(stim, dict):
            stim["source"] = SIM_STIMULUS_SOURCE_NOTE
        measurement["path"] = "software-simulated acoustic loop (null-sinks + module-loopback)"
    elif case in ("007-008", "smoke"):
        measurement["external_loopback"] = (
            "diis-sim-mic.monitor (capture stream in the software-simulated loop)")
        measurement["path"] = "software-simulated acoustic loop (null-sinks + module-loopback)"
    elif case in ("001", "002", "009", "010"):
        measurement["path"] = "software-simulated acoustic loop (null-sinks + module-loopback)"
        measurement["near_end"] = (
            "pw-play --target=0 + own-stream pw-link -> diis-sim-mic (simulated corpus takes)")
        if case in ("002", "010"):
            stim = measurement.get("stimulus")
            if isinstance(stim, dict):
                stim["source"] = SIM_STIMULUS_SOURCE_NOTE
        if case == "001":
            measurement["playback_material"] = (
                "real ltvox TTS synthesis (LtVox via src/tts, 48 kHz mono s16le PCM from the "
                "frozen v10.tts_playback manifest) looped by diis-barge-in-harness --pcm in the "
                "software-simulated loop (E3, not the physical default Sink)")
            measurement["playback_material_source"] = (
                "real ltvox TTS playback PCM from frozen v10.tts_playback looped by the harness "
                "in the software-simulated loop")
        if case == "009":
            measurement["interference_source"] = (
                "zh-barge-sim simulation corpus (barge-nonvoice / barge-bg, synthetic=true) "
                "looped through diis-sim-mic")
    manual = out.get("manual_review")
    if isinstance(manual, dict):
        manual = dict(manual)
        manual["note"] = (
            "E3 software-simulation evidence: formal E4 owner listening review is not "
            "applicable; formal device runs remain separate and unchanged")
        out["manual_review"] = manual

    existing = out.get("checks") if isinstance(out.get("checks"), list) else []
    all_checks = list(existing) + [dict(c) for c in checks]
    out["checks"] = all_checks
    out["sim_checks"] = checks
    sim_ok = all(c["ok"] for c in checks) and all(c["ok"] for c in existing)
    if case == "smoke":
        out["verdict"] = "SIM_INFO" if sim_ok else "SIM_FAIL"
    elif case in ("009", "010"):
        out["sim_report_complete"] = raw_verdict == "REPORT"
        out["verdict"] = "SIM_PASS" if (raw_verdict == "REPORT" and sim_ok) else "SIM_FAIL"
    else:
        out["verdict"] = "SIM_PASS" if (raw_verdict == "PASS" and sim_ok) else "SIM_FAIL"
    out["sim_pass"] = out["verdict"] == "SIM_PASS"
    if case == "009":
        # Keep the committed E3 summary small: long-run 009 has ~1-2k segments;
        # per-segment full check lists, clip lists and loopback metadata stay in
        # the raw output directory (persistent disk), while the summary keeps
        # the aggregate report, 30 min bins, interrupt events and compact
        # per-segment rows with any failed check names for audit.
        segs = out.get("segments")
        if isinstance(segs, list):
            compact_segments = []
            for seg in segs:
                if not isinstance(seg, dict):
                    continue
                failed = [c.get("name") for c in (seg.get("checks") or [])
                          if isinstance(c, dict) and not c.get("ok")]
                compact_segments.append({
                    "id": seg.get("id"),
                    "active_seconds": seg.get("active_seconds"),
                    "interrupts": seg.get("interrupts"),
                    "auto_stops": seg.get("auto_stops"),
                    "stop_source": seg.get("stop_source"),
                    "disc_frames": seg.get("disc_frames"),
                    "prestart_disc_frames": seg.get("prestart_disc_frames"),
                    "max_gap_ms": seg.get("max_gap_ms"),
                    "armed_after_ms": seg.get("armed_after_ms"),
                    "ok": seg.get("ok"),
                    "failed_checks": failed,
                })
            out["segments"] = compact_segments
        out.pop("clips_by_bin", None)
        manual_review = out.get("manual_review")
        if isinstance(manual_review, dict):
            manual_review = dict(manual_review)
            manual_review.pop("interrupt_events", None)
            out["manual_review"] = manual_review
        out["raw_detail_note"] = (
            "full per-segment checks, clip list, interrupt_events per segment and loopback "
            "artifacts remain in the raw output directory (persistent disk); this committed "
            "summary keeps the aggregate E3 report, 30 min bins, interrupt events, compact "
            "segments and discarded_attempts disclosure")
    return out


def parse_link_listing(text):
    """Parse `pw-link -l` into (ports, links) where links are (out_port, in_port)."""
    ports = set()
    links = set()
    owner = None
    for raw in text.splitlines():
        if not raw.strip():
            continue
        if not raw.startswith((" ", "\t")):
            owner = raw.strip()
            ports.add(owner)
            continue
        if owner is None:
            continue
        line = raw.strip()
        if line.startswith("|->"):
            partner = line[3:].strip()
            ports.add(partner)
            links.add((owner, partner))
        elif line.startswith("|<-"):
            partner = line[3:].strip()
            ports.add(partner)
            links.add((partner, owner))
    return ports, links


def _source_node_of_capture(capture_source):
    return capture_source[:-len(".monitor")] if capture_source.endswith(".monitor") else capture_source


def desired_relink_links(playback_stream=SIM_RELINK_STREAM,
                         playback_sink=SIM_PLAYBACK_SINK,
                         capture_stream=SIM_RELINK_STREAM,
                         capture_source=SIM_CAPTURE_SOURCE):
    """Return the four own-stream links the simulation relinker must hold."""
    monitor_node = _source_node_of_capture(capture_source)
    return {
        (f"{playback_stream}:output_FL", f"{playback_sink}:playback_FL"),
        (f"{playback_stream}:output_FR", f"{playback_sink}:playback_FR"),
        (f"{monitor_node}:monitor_FL", f"{capture_stream}:input_FL"),
        (f"{monitor_node}:monitor_FR", f"{capture_stream}:input_FR"),
    }


def sim_links_settled(listing, playback_stream=SIM_RELINK_STREAM,
                      playback_sink=SIM_PLAYBACK_SINK,
                      capture_stream=SIM_RELINK_STREAM,
                      capture_source=SIM_CAPTURE_SOURCE):
    """True iff OUR harness ports are linked exactly to the simulation nodes.

    All four desired links must be present and no foreign link (e.g. the
    default physical ALSA route WirePlumber creates at stream creation) may
    still touch our stream ports. The driver waits for this predicate before
    releasing the harness playback start gate, so a late relink can never land
    inside the playback measurement window.
    """
    ports, links = parse_link_listing(listing)
    desired = desired_relink_links(playback_stream, playback_sink,
                                   capture_stream, capture_source)
    if not desired <= links:
        return False
    ours = {
        (out_port, in_port) for out_port, in_port in links
        if out_port.startswith(playback_stream + ":")
        or out_port.startswith(capture_stream + ":")
        or in_port.startswith(playback_stream + ":")
        or in_port.startswith(capture_stream + ":")
    }
    return ours == desired


def plan_relinks(listing, playback_stream=SIM_RELINK_STREAM,
                 playback_sink=SIM_PLAYBACK_SINK,
                 capture_stream=SIM_RELINK_STREAM,
                 capture_source=SIM_CAPTURE_SOURCE):
    """Plan links/disconnects for OUR harness streams only (no foreign nodes)."""
    ports, links = parse_link_listing(listing)
    actions = []
    seen = set()

    def add(action, out_port, in_port):
        item = (action, out_port, in_port)
        if item not in seen:
            seen.add(item)
            actions.append(item)

    monitor_node = _source_node_of_capture(capture_source)
    for ch in ("FL", "FR"):
        src = f"{playback_stream}:output_{ch}"
        dst = f"{playback_sink}:playback_{ch}"
        # `pw-link -l` omits ports that currently have no links, so the
        # desired sink/source port may not be listed before the first relink.
        # Only the presence of OUR stream port is required.
        if src in ports:
            for out_port, in_port in sorted(links):
                if out_port == src and in_port != dst:
                    add("disconnect", out_port, in_port)
            if (src, dst) not in links:
                add("link", src, dst)

        inp = f"{capture_stream}:input_{ch}"
        want = f"{monitor_node}:monitor_{ch}"
        if inp in ports:
            for out_port, in_port in sorted(links):
                if in_port == inp and out_port != want:
                    add("disconnect", out_port, in_port)
            if (want, inp) not in links:
                add("link", want, inp)
    return actions


def main(argv=None):
    import argparse
    ap = argparse.ArgumentParser(description="Simulation freeze check (E3, DEC-P6-013)")
    ap.add_argument("--check-freeze", type=Path, required=True)
    ap.add_argument("--formal", type=Path, default=None)
    args = ap.parse_args(argv)
    freeze = load_sim_freeze(args.check_freeze)
    formal = json.loads(args.formal.read_text(encoding="utf-8")) if args.formal else None
    checks = validate_sim_freeze(freeze, formal)
    failed = 0
    for name, ok, detail in checks:
        print(f"{'PASS' if ok else 'FAIL'} {name} {detail}".rstrip())
        if not ok:
            failed += 1
    print("TOTAL_FAIL", failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
