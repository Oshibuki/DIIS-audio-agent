#!/usr/bin/env python3
"""Analyze same-material route A / route B POC measurements (non-Test-ID).

Computes external ERLE from the aligned probe timeline:
  ERLE(t) = 10*log10( sum(mic^2) / sum(residual^2) ), 100 ms sliding window
  (50 ms hop), far-end-only windows (reference active), 16-bit quantization
  floor cap when the residual window is digital zero.

Also merges probe JSON statistics (health/convergence/near_end/gate decisions,
CPU, RSS/PSS), live PipeWire process CPU/PSS deltas, snapshot diff assertions
and alignment metadata into one raw data JSON for evidence.
"""
import argparse
import array
import json
import math
import os
import statistics
import time

try:  # optional speedup for long (10 min) captures; pure-Python fallback below
    import numpy as _np
except Exception:  # pragma: no cover - environment dependent
    _np = None


RATE = 48000
FRAME_SAMPLES = 480
CHANNELS = 2
FRAME_INTERLEAVED = FRAME_SAMPLES * CHANNELS
QUANT_FLOOR_POWER = (1.0 / 32768.0) ** 2 / 12.0
SILENCE_DB = -120.0


def pcm_frame_count(path):
    return os.path.getsize(path) // (FRAME_INTERLEAVED * 2)


def frame_power_db(path, frames=None):
    """Return list of per-10ms-frame mean power in dBFS."""
    total = pcm_frame_count(path)
    if frames is not None:
        total = min(total, frames)
    if _np is not None:
        mm = _np.memmap(path, dtype="<i2", mode="r")
        frames_per_chunk = 2000
        out = []
        for start in range(0, total, frames_per_chunk):
            n = min(frames_per_chunk, total - start)
            s = start * FRAME_INTERLEAVED
            e = s + n * FRAME_INTERLEAVED
            chunk = _np.asarray(mm[s:e], dtype=_np.float64) / 32768.0
            chunk = chunk.reshape(n, FRAME_SAMPLES, CHANNELS)
            p = _np.mean(chunk * chunk, axis=(1, 2))
            out.extend((10.0 * _np.log10(p + 1e-12)).tolist())
        return out
    arr = array.array("h")
    with open(path, "rb") as f:
        arr.frombytes(f.read())
    out = []
    for i in range(total):
        s = i * FRAME_INTERLEAVED
        e = s + FRAME_INTERLEAVED
        chunk = arr[s:e]
        acc = 0.0
        for x in chunk:
            acc += float(x) * float(x)
        mean = acc / FRAME_INTERLEAVED / (32768.0 * 32768.0)
        out.append(10.0 * math.log10(mean + 1e-12))
    return out


def percentile(values, p):
    if not values:
        return None
    vals = sorted(values)
    idx = p * (len(vals) - 1)
    lo = int(math.floor(idx))
    hi = int(math.ceil(idx))
    return vals[lo] * (1.0 - (idx - lo)) + vals[hi] * (idx - lo)


def erle_windows(ref_db, raw_db, clean_db, window=10, hop=5,
                 ref_active_db=-40.0, silence_db=-70.0):
    """100 ms windows (10 frames), 50 ms hop, far-end-only (reference active)."""
    n = min(len(ref_db), len(raw_db), len(clean_db))
    series = []
    for start in range(0, n - window + 1, hop):
        rdb = ref_db[start:start + window]
        # window is far-end-only when the reference window has active energy
        rmean = sum(rdb) / window
        if rmean <= ref_active_db:
            continue
        rp = sum(10.0 ** (v / 10.0) for v in raw_db[start:start + window]) / window
        cp = sum(10.0 ** (v / 10.0) for v in clean_db[start:start + window]) / window
        residual_zero = cp <= 1e-20
        eff_cp = max(cp, QUANT_FLOOR_POWER)
        erle = 10.0 * math.log10((rp + 1e-20) / eff_cp)
        series.append({
            "frame_start": start,
            "t_ms": start * 10,
            "ref_db": round(rmean, 3),
            "raw_db": round(10.0 * math.log10(rp + 1e-20), 3),
            "clean_db": round(10.0 * math.log10(eff_cp), 3),
            "erle_db": round(erle, 3),
            "residual_zero": residual_zero,
        })
    return series


def summarize_erle(series):
    vals = [w["erle_db"] for w in series]
    if not vals:
        return {
            "windows": 0, "median_db": None, "p10_db": None, "p90_db": None,
            "mean_db": None, "min_db": None, "max_db": None,
            "digital_zero_windows": 0, "quantization_floor_cap_db": None,
            "erle_convergence_ms": None,
        }
    median = statistics.median(vals)
    threshold = median - 3.0
    # First time ERLE reaches median-3 dB and stays >= threshold for 1 s.
    run = 0
    converged_ms = None
    hop_ms = (series[1]["t_ms"] - series[0]["t_ms"]) if len(series) > 1 else 50
    needed = max(1, int(round(1000.0 / hop_ms)))
    for idx, w in enumerate(series):
        if w["erle_db"] >= threshold:
            run += 1
            if run >= needed and converged_ms is None:
                converged_ms = series[idx - needed + 1]["t_ms"]
                break
        else:
            run = 0
    zero_count = sum(1 for w in series if w["residual_zero"])
    return {
        "windows": len(series),
        "median_db": round(median, 3),
        "p10_db": round(percentile(vals, 0.10), 3),
        "p90_db": round(percentile(vals, 0.90), 3),
        "mean_db": round(statistics.mean(vals), 3),
        "min_db": round(min(vals), 3),
        "max_db": round(max(vals), 3),
        "digital_zero_windows": zero_count,
        "quantization_floor_cap_db": round(
            10.0 * math.log10(1.0 / QUANT_FLOOR_POWER), 3),
        "erle_convergence_ms": converged_ms,
        "convergence_threshold_db": round(threshold, 3),
    }


def load_json(path):
    if not path or not os.path.exists(path):
        return None
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def probe_summary(stats):
    if not stats:
        return None
    return {
        "provider_id": stats.get("provider_id"),
        "estimated_health": stats.get("estimated_health"),
        "health_basis": stats.get("health_basis"),
        "near_end_source": stats.get("near_end_source"),
        "frames": stats.get("frames"),
        "audio_duration_s": stats.get("audio_duration_s"),
        "reference_attached_frame": stats.get("reference_attached_frame"),
        "converged_frame": stats.get("converged_frame"),
        "convergence_ms": stats.get("convergence_ms"),
        "health_counts": stats.get("health_counts"),
        "health_transitions": stats.get("health_transitions"),
        "near_end_counts": stats.get("near_end_counts"),
        "near_end_transitions_count": len(stats.get("near_end_transitions", [])),
        "gate": stats.get("gate"),
        "cpu": stats.get("cpu"),
        "memory": stats.get("memory"),
        "counters": stats.get("counters"),
        "apm_internal": stats.get("apm_internal"),
        "pw_probe": stats.get("pw_probe"),
    }


def proc_summary(delta):
    if not delta:
        return None
    return {
        "wall_ms": delta.get("wall_ms"),
        "total_cpu_ms": delta.get("total_cpu_ms"),
        "total_cpu_percent": delta.get("total_cpu_percent"),
        "total_pss_delta_kb": delta.get("total_pss_delta_kb"),
        "total_rss_delta_kb": delta.get("total_rss_delta_kb"),
        "processes": delta.get("processes"),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", required=True)
    ap.add_argument("--out", default=None)
    ap.add_argument("--csv", default=None)
    ap.add_argument("--evidence-meta", default=None)
    args = ap.parse_args()

    d = args.dir
    alignment = load_json(os.path.join(d, "alignment.json")) or {}
    material = load_json(os.path.join(d, "material.json")) or {}
    run_meta = load_json(os.path.join(d, "run_meta.json")) or {}
    snapshot_diff = load_json(os.path.join(d, "snapshot-diff.json"))
    route_a_stats = load_json(os.path.join(d, "stats_route_a.json"))
    route_b_stats = load_json(os.path.join(d, "stats_route_b.json"))
    proc_idle = load_json(os.path.join(d, "proc_idle.json"))
    proc_playback = load_json(os.path.join(d, "proc_playback.json"))
    proc_mem_load = load_json(os.path.join(d, "proc_mem_load.json"))
    proc_post_unload = load_json(os.path.join(d, "proc_post_unload.json"))

    probe_frames = alignment.get("probe_frames")
    if probe_frames is None:
        probe_frames = pcm_frame_count(os.path.join(d, "probe_capture_raw.pcm"))

    ref_db = frame_power_db(os.path.join(d, "probe_ref.pcm"), probe_frames)
    raw_db = frame_power_db(os.path.join(d, "probe_capture_raw.pcm"), probe_frames)
    clean_b_db = frame_power_db(
        os.path.join(d, "probe_capture_clean_b.pcm"), probe_frames)
    clean_a_path = os.path.join(d, "clean_a.pcm")
    clean_a_db = frame_power_db(clean_a_path, probe_frames)

    series_a = erle_windows(ref_db, raw_db, clean_a_db)
    series_b = erle_windows(ref_db, raw_db, clean_b_db)

    if args.csv:
        os.makedirs(os.path.dirname(os.path.abspath(args.csv)), exist_ok=True)
        bmap = {w["t_ms"]: w for w in series_b}
        amap = {w["t_ms"]: w for w in series_a}
        times = sorted(set(amap) | set(bmap))
        with open(args.csv, "w", encoding="utf-8") as f:
            f.write("t_ms,route_a_erle_db,route_b_erle_db,route_a_residual_zero,"
                    "route_b_residual_zero,ref_db,raw_db\n")
            for t in times:
                wa = amap.get(t)
                wb = bmap.get(t)
                refv = wa["ref_db"] if wa else (wb["ref_db"] if wb else "")
                rawv = wa["raw_db"] if wa else (wb["raw_db"] if wb else "")
                f.write("%s,%s,%s,%s,%s,%s,%s\n" % (
                    t,
                    wa["erle_db"] if wa else "",
                    wb["erle_db"] if wb else "",
                    wa["residual_zero"] if wa else "",
                    wb["residual_zero"] if wb else "",
                    refv, rawv))

    proc_play = proc_summary(proc_playback)
    pipewire_pulse_play = None
    if proc_playback:
        for p in proc_playback.get("processes", []):
            if p["comm"].startswith("pipewire-pulse") or "pipewire-pulse" in p.get("cmdline", ""):
                pipewire_pulse_play = p
    route_b_live = {
        "note": (
            "route B DSP runs in the PipeWire server process (module-echo-cancel "
            "loaded via pactl in pipewire-pulse), not in the audio-worker client"
        ),
        "idle": proc_summary(proc_idle),
        "playback": proc_play,
        "memory_load": proc_summary(proc_mem_load),
        "post_unload": proc_summary(proc_post_unload),
        "pipewire_pulse_playback": pipewire_pulse_play,
        "module_cpu_delta_vs_idle_percent": (
            round(proc_play["total_cpu_percent"] - proc_idle["total_cpu_percent"], 4)
            if proc_play and proc_idle else None
        ),
    }

    summary_a = summarize_erle(series_a)
    summary_b = summarize_erle(series_b)
    echo_onset_ms = None
    if alignment:
        echo_onset_ms = round(
            alignment.get("raw_echo_onset_frame", 0) * 10.0 -
            alignment.get("trim_start_channel_sample", 0) / RATE * 1000.0, 3)
        for s in (summary_a, summary_b):
            if s.get("erle_convergence_ms") is None:
                continue
            s["erle_convergence_from_echo_onset_ms"] = round(
                s["erle_convergence_ms"] - (echo_onset_ms or 0), 3)
    for s in (summary_a, summary_b):
        s["echo_onset_ms"] = echo_onset_ms

    result = {
        "schema": "diis.aec-poc.summary.v1",
        "non_test_id": True,
        "evidence_kind": "non-TEST-ID POC evaluation evidence (OQ-07/ADR-021)",
        "analyzed_at_unix": time.time(),
        "run_meta": run_meta,
        "material": material,
        "alignment": alignment,
        "probe_timeline": {
            "frames": probe_frames,
            "duration_s": round(probe_frames * 0.01, 3),
            "echo_onset_ms": echo_onset_ms,
        },
        "snapshot_diff": snapshot_diff,
        "route_a": {
            "route": "in-process WebRTC APM (DIIS_BUILD_AEC, libwebrtc-audio-processing v1.3)",
            "probe": probe_summary(route_a_stats),
            "external_erle": summary_a,
        },
        "route_b": {
            "route": "PipeWire module-echo-cancel runtime POC (system module, estimated health)",
            "probe": probe_summary(route_b_stats),
            "external_erle": summary_b,
            "live_runtime": route_b_live,
        },
    }
    out_path = args.out or os.path.join(d, "aec_poc_summary.json")
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(result, f, ensure_ascii=False, indent=2, sort_keys=True)
        f.write("\n")
    print(json.dumps({
        "out": out_path,
        "route_a_erle_median_db": summary_a.get("median_db"),
        "route_a_erle_p10_db": summary_a.get("p10_db"),
        "route_a_convergence_ms": (route_a_stats or {}).get("convergence_ms"),
        "route_a_erle_convergence_ms": summary_a.get("erle_convergence_ms"),
        "route_a_gate": (route_a_stats or {}).get("gate"),
        "route_b_erle_median_db": summary_b.get("median_db"),
        "route_b_erle_p10_db": summary_b.get("p10_db"),
        "route_b_convergence_ms": (route_b_stats or {}).get("convergence_ms"),
        "route_b_erle_convergence_ms": summary_b.get("erle_convergence_ms"),
        "route_b_gate": (route_b_stats or {}).get("gate"),
        "snapshot_all_ok": (snapshot_diff or {}).get("all_ok"),
    }, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
