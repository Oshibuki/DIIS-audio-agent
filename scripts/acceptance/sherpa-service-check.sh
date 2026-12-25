#!/usr/bin/env bash
# P4-V7 (#48): target-device verification of SherpaOnlineEngine inside diis-asr-service.
# Produces E4 evidence for the five #48 acceptance criteria (dual-track final
# uniqueness, first-partial-before-audio-end device self-test, seam/client/IPC
# compatibility, conservative & configurable threads, process RSS/PSS memory).
# It does NOT run the V9 four-subset CER suite and does NOT mark TEST-ASR-001/002/
# 003/004/009 PASS (those belong to #51).

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${SHERPA_BUILD_DIR:-${REPO_ROOT}/build/native-sherpa}"
OUT_FILE="${REPO_ROOT}/evidence/asr/raw/EV-ASR-010-selftest.stdout.txt"
SUMMARY_FILE="${REPO_ROOT}/evidence/asr/raw/EV-ASR-010-summary.json"
NUM_THREADS_CUSTOM="${NUM_THREADS_CUSTOM:-4}"

MODEL_DIR="${DIIS_SHERPA_MODEL_DIR:-}"
if [[ -z "${MODEL_DIR}" ]]; then
  for candidate in "${HOME}"/WorkBuddy/spaces/*/ltvox-personal-voice/tools/asr/models/bilingual-zh-en-int8; do
    if [[ -d "${candidate}" ]]; then MODEL_DIR="${candidate}"; break; fi
  done
fi

usage() {
  cat <<'EOF'
usage: scripts/acceptance/sherpa-service-check.sh [--model-dir <dir>] [--out <file>]
EOF
}

while (( $# )); do
  case "$1" in
    --model-dir) MODEL_DIR="$2"; shift 2 ;;
    --out) OUT_FILE="$2"; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) echo "unknown argument: $1" >&2; usage; exit 1 ;;
  esac
done

if [[ -z "${MODEL_DIR}" || ! -d "${MODEL_DIR}" ]]; then
  echo "FAIL model dir not found; pass --model-dir or set DIIS_SHERPA_MODEL_DIR" >&2
  exit 1
fi
if [[ "${MODEL_DIR}" == /tmp/* || "${MODEL_DIR}" == "/tmp" ]]; then
  echo "FAIL model dir must not be under /tmp (RK-14)" >&2
  exit 1
fi
for wav in 1.wav 2.wav 3.wav 46.wav; do
  [[ -f "${MODEL_DIR}/test_wavs/${wav}" ]] || { echo "FAIL missing ${wav}" >&2; exit 1; }
done

SVC_BIN="${BUILD_DIR}/services/asr/diis-asr-service"
HARNESS_BIN="${BUILD_DIR}/services/asr/diis-asr-harness"
RUN_TMP="$(mktemp -d "${TMPDIR:-/tmp}/diis-v7-check.XXXXXX")"
chmod 700 "${RUN_TMP}"
SVC_PID=""

cleanup() {
  if [[ -n "${SVC_PID}" ]] && kill -0 "${SVC_PID}" 2>/dev/null; then
    kill "${SVC_PID}" 2>/dev/null || true
    wait "${SVC_PID}" 2>/dev/null || true
  fi
  SVC_PID=""
  rm -rf "${RUN_TMP}"
}
trap cleanup EXIT INT TERM

stop_service() {
  if [[ -n "${SVC_PID}" ]]; then
    kill "${SVC_PID}" 2>/dev/null || true
    wait "${SVC_PID}" 2>/dev/null || true
    SVC_PID=""
  fi
}

sample_mem() {
  local phase="$1" pid="$2"
  python3 - "${phase}" "${pid}" <<'PY'
import sys
phase, pid = sys.argv[1], sys.argv[2]
fields = {}
with open(f"/proc/{pid}/status", encoding="utf-8") as f:
    for line in f:
        if line.startswith(("VmRSS:", "VmHWM:")):
            k, v = line.split(":", 1)
            fields[k] = int(v.strip().split()[0])
pss = 0
try:
    with open(f"/proc/{pid}/smaps_rollup", encoding="utf-8") as f:
        for line in f:
            if line.startswith("Pss:"):
                pss = int(line.split()[1])
                break
except FileNotFoundError:
    pass
print(f"MEM_SAMPLE phase={phase} pid={pid} rss_kb={fields.get('VmRSS', 0)} pss_kb={pss} hwm_kb={fields.get('VmHWM', 0)}")
PY
}

SVC_SEQ=0
start_service() {
  stop_service
  SVC_SEQ=$((SVC_SEQ + 1))
  local sock="${RUN_TMP}/asr-${SVC_SEQ}.sock"
  SVC_OUT="${RUN_TMP}/svc-${SVC_SEQ}.out"
  SVC_ERR="${RUN_TMP}/svc-${SVC_SEQ}.err"
  env -u LD_LIBRARY_PATH "${SVC_BIN}" --socket "${sock}" "$@" >"${SVC_OUT}" 2>"${SVC_ERR}" &
  SVC_PID=$!
  for _ in $(seq 1 200); do
    if grep -q LISTENING "${SVC_OUT}" 2>/dev/null; then break; fi
    if ! kill -0 "${SVC_PID}" 2>/dev/null; then
      echo "FAIL service exited early:" >&2
      cat "${SVC_ERR}" >&2
      exit 1
    fi
    sleep 0.1
  done
  grep -q LISTENING "${SVC_OUT}" || { echo "FAIL service not listening" >&2; exit 1; }
  SVC_SOCK="${sock}"
  echo "SERVICE_STARTED pid=${SVC_PID} args=$*"
  grep -E '^ENGINE ' "${SVC_ERR}" || true
  sample_mem "after_model_init_${SVC_SEQ}" "${SVC_PID}"
}

run_harness() {
  env -u LD_LIBRARY_PATH "${HARNESS_BIN}" --socket "${SVC_SOCK}" "$@"
}

assert_clip() {
  python3 -c '
import sys, json
path, mode = sys.argv[1], sys.argv[2]
clips = []
for line in open(path, encoding="utf-8"):
    if line.startswith("CLIP_JSON "):
        clips.append(json.loads(line[len("CLIP_JSON "):]))
assert len(clips) == 1, f"expected 1 CLIP_JSON, got {len(clips)}"
c = clips[0]
assert not c.get("blocked"), f"clip blocked: {c}"
assert c["error_events"] == 0 and c["service_error_count"] == 0, f"errors: {c}"
if mode == "finalize":
    assert c["partial_events"] >= 1 and c["final_events"] == 1 and c["service_final_count"] == 1, c
elif mode == "endpoint":
    assert c["final_events"] == 1 and c["service_final_count"] == 1, c
    assert not c["endpoint_timeout"], c
    assert c["service_finalize_timeout_count"] == 0, c
elif mode == "streaming_first_partial":
    assert c["partial_events"] >= 1 and c["final_events"] == 1, c
    assert c["first_partial_before_audio_end"] is True, c
    assert c["first_partial_rel_ms"] < 0, c
print("ASSERT_PASS mode={} id={} partials={} finals={} first_partial_rel_ms={}".format(
    mode, c["id"], c["partial_events"], c["final_events"], c["first_partial_rel_ms"]))
' "$1" "$2"
}

run_all() {
  echo "=== P4-V7 (#48) sherpa-onnx service integration & dual-track check (E4) ==="
  echo "DATE $(date -Is)"
  echo "HOST $(uname -a)"
  echo "CPU $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
  echo "MODEL_DIR ${MODEL_DIR}"
  echo "BUILD_DIR ${BUILD_DIR}"

  echo
  echo "=== Configure, build (DIIS_BUILD_SHERPA_ASR=ON) & native ctest ==="
  cmake -S "${REPO_ROOT}/native" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DDIIS_BUILD_MODEL_SERVICES=ON \
    -DDIIS_BUILD_SHERPA_ASR=ON
  cmake --build "${BUILD_DIR}"
  DIIS_SHERPA_MODEL_DIR="${MODEL_DIR}" ctest --test-dir "${BUILD_DIR}" --output-on-failure

  echo
  echo "=== RPATH and ldd single sherpa + ORT verification ==="
  readelf -d "${SVC_BIN}" | grep -iE 'rpath|runpath|needed'
  SHERPA_LIB_DIR="$(grep '^DIIS_SHERPA_LIB_DIR:PATH=' "${BUILD_DIR}/CMakeCache.txt" | cut -d= -f2-)"
  echo "DIIS_SHERPA_LIB_DIR ${SHERPA_LIB_DIR}"
  LDD_OUT="$(env -u LD_LIBRARY_PATH ldd "${SVC_BIN}")"
  printf '%s\n' "${LDD_OUT}" | grep -E 'sherpa|onnxruntime' || true
  printf '%s\n' "${LDD_OUT}" | grep -qF "${SHERPA_LIB_DIR}/libsherpa-onnx-c-api.so"
  printf '%s\n' "${LDD_OUT}" | grep -qF "${SHERPA_LIB_DIR}/libonnxruntime.so"
  SYS_ORT="$(printf '%s\n' "${LDD_OUT}" | grep -c 'libonnxruntime\.so\.' || true)"
  [[ "${SYS_ORT}" == "0" ]] || { echo "FAIL system ORT soname in ldd"; exit 1; }
  echo "PASS DT_RPATH pins single sherpa + bundled ORT"

  echo
  echo "=== 1. Short sentence partial+final, default threads (no --num-threads flag) ==="
  start_service --engine sherpa --model-dir "${MODEL_DIR}"
  grep -q 'num_threads=2' "${SVC_ERR}" || { echo "FAIL default num_threads != 2"; cat "${SVC_ERR}"; exit 1; }
  echo "PASS default num_threads=2 verified from running service stderr"
  H1="${RUN_TMP}/h1.out"
  run_harness --wav "${MODEL_DIR}/test_wavs/1.wav" --utterance-id v7-finalize-1 \
    --pace realtime --events "${RUN_TMP}/h1-events.jsonl" >"${H1}" 2>&1
  cat "${H1}"
  assert_clip "${H1}" finalize
  sample_mem "after_finalize_1_default2" "${SVC_PID}"

  echo
  echo "=== 2. Streaming first partial before audio end self-test (10 ms realtime frames) ==="
  for wav in 2.wav 3.wav; do
    HS="${RUN_TMP}/s-${wav}.out"
    run_harness --wav "${MODEL_DIR}/test_wavs/${wav}" --utterance-id "v7-stream-${wav%.wav}" \
      --pace realtime --events "${RUN_TMP}/s-${wav}-events.jsonl" >"${HS}" 2>&1
    assert_clip "${HS}" streaming_first_partial
    grep '^CLIP_JSON ' "${HS}"
  done
  sample_mem "after_streaming_selftest" "${SVC_PID}"

  echo
  echo "=== 3. Endpoint-only final (NO asr.finalize sent) ==="
  HE="${RUN_TMP}/ep.out"
  run_harness --wav "${MODEL_DIR}/test_wavs/2.wav" --utterance-id v7-endpoint-only \
    --pace realtime --tail-silence-ms 3000 --wait-endpoint-ms 8000 \
    --events "${RUN_TMP}/ep-events.jsonl" >"${HE}" 2>&1
  cat "${HE}"
  assert_clip "${HE}" endpoint
  sample_mem "after_endpoint_only" "${SVC_PID}"

  echo
  echo "=== 4. Endpoint first + late finalize via native harness (idempotent late finalize) ==="
  # Offline push of speech + trailing silence triggers endpoint during push;
  # subsequent asr.finalize must not emit a second final.
  HEP="${RUN_TMP}/ep-late.out"
  run_harness --wav "${MODEL_DIR}/test_wavs/2.wav" --utterance-id v7-endpoint-late-fin \
    --pace offline --tail-silence-ms 3000 --finalize-after-ms 0 --settle-ms 600 \
    --events "${RUN_TMP}/ep-late-events.jsonl" >"${HEP}" 2>&1
  cat "${HEP}"
  assert_clip "${HEP}" finalize
  sample_mem "after_endpoint_late_finalize" "${SVC_PID}"

  echo
  echo "=== 5. Custom --num-threads configurable (${NUM_THREADS_CUSTOM} threads) ==="
  stop_service
  start_service --engine sherpa --model-dir "${MODEL_DIR}" --num-threads "${NUM_THREADS_CUSTOM}"
  grep -q "num_threads=${NUM_THREADS_CUSTOM}" "${SVC_ERR}" || { echo "FAIL custom num_threads not applied"; exit 1; }
  HT="${RUN_TMP}/t.out"
  run_harness --wav "${MODEL_DIR}/test_wavs/46.wav" --utterance-id v7-threads-custom \
    --pace offline --events "${RUN_TMP}/t-events.jsonl" >"${HT}" 2>&1
  assert_clip "${HT}" finalize
  grep '^CLIP_JSON ' "${HT}"
  sample_mem "after_custom_threads" "${SVC_PID}"

  echo
  echo "=== 6. Anti-ORT-mixing under hostile LD_LIBRARY_PATH (/proc maps check) ==="
  SYS_ORT="/usr/lib/x86_64-linux-gnu/libonnxruntime.so.1.21.0"
  if [[ -f "${SYS_ORT}" ]]; then
    mkdir -p "${RUN_TMP}/hostile-ort"
    ln -s "${SYS_ORT}" "${RUN_TMP}/hostile-ort/libonnxruntime.so"
    stop_service
    # Launch deliberately with LD_LIBRARY_PATH pointing at an ORT 1.21 symlink dir.
    SVC_SEQ=$((SVC_SEQ + 1))
    SOCK="${RUN_TMP}/asr-${SVC_SEQ}.sock"
    LD_LIBRARY_PATH="${RUN_TMP}/hostile-ort" "${SVC_BIN}" \
      --socket "${SOCK}" --engine sherpa --model-dir "${MODEL_DIR}" \
      >"${RUN_TMP}/h-ort.out" 2>"${RUN_TMP}/h-ort.err" &
    SVC_PID=$!
    for _ in $(seq 1 200); do
      grep -q LISTENING "${RUN_TMP}/h-ort.out" 2>/dev/null && break
      sleep 0.1
    done
    SVC_SOCK="${SOCK}"
    H_ORT="${RUN_TMP}/hort.out"
    run_harness --wav "${MODEL_DIR}/test_wavs/46.wav" --utterance-id v7-hostile-ld --pace offline >"${H_ORT}" 2>&1
    assert_clip "${H_ORT}" finalize
    python3 - "${SVC_PID}" "${SHERPA_LIB_DIR}" <<'PY'
import sys
pid, libdir = sys.argv[1], sys.argv[2]
mapped = set()
with open(f"/proc/{pid}/maps", encoding="utf-8") as f:
    for line in f:
        if "onnxruntime" in line or "sherpa" in line:
            p = line.split()[-1]
            if p.startswith("/"):
                mapped.add(p)
for m in sorted(mapped):
    print("MAPPED_SO", m)
assert any(m == f"{libdir}/libonnxruntime.so" for m in mapped), f"bundled ORT not mapped: {mapped}"
assert all("hostile-ort" not in m for m in mapped), f"hostile ORT mapped! {mapped}"
print("PASS /proc/<pid>/maps maps only the pinned bundled ORT despite LD_LIBRARY_PATH")
PY
    sample_mem "after_hostile_ld_library_path" "${SVC_PID}"
  else
    echo "SKIP hostile LD_LIBRARY_PATH test (system ORT 1.21 path not present)"
  fi
  stop_service

  echo
  echo "=== 7. Unmodified TS AsrServiceProvider client against sherpa service (AC4 + races) ==="
  DIIS_SHERPA_ASR_TEST=1 DIIS_SHERPA_MODEL_DIR="${MODEL_DIR}" \
    DIIS_SHERPA_ASR_SERVICE_BIN="${SVC_BIN}" \
    node --test --experimental-strip-types tests/contract/asr-sherpa-service.test.ts

  echo
  echo "=== ALL P4-V7 CHECKS PASS ==="
}

cd "${REPO_ROOT}"
mkdir -p "$(dirname "${OUT_FILE}")"
run_all 2>&1 | tee "${OUT_FILE}"

python3 - "${OUT_FILE}" "${SUMMARY_FILE}" "${MODEL_DIR}" <<'PY'
import json, re, sys
log_path, out_path, model_dir = sys.argv[1], sys.argv[2], sys.argv[3]
clips, mem = [], []
num_threads_lines = []
for line in open(log_path, encoding="utf-8"):
    line = line.rstrip("\n")
    if line.startswith("CLIP_JSON "):
        clips.append(json.loads(line[len("CLIP_JSON "):]))
    elif line.startswith("MEM_SAMPLE "):
        entry = dict(kv.split("=", 1) for kv in line.split()[1:])
        mem.append(entry)
    elif line.startswith("ENGINE sherpa "):
        # ADR-016: replace the machine-specific model dir with a stable placeholder
        # so the committed machine-readable summary carries no hardcoded user path.
        num_threads_lines.append(line.replace(model_dir, "<MODEL_DIR>"))
summary = {
    "evidence_id": "EV-ASR-010",
    "level": "E4",
    "slice": "P4-V7 (#48)",
    "claim_formal_test_pass": False,
    "engine": "SherpaOnlineEngine",
    "sherpa_version": "1.13.8",
    "ort_version": "1.28.2",
    "engine_stderr_lines": num_threads_lines,
    "clips": clips,
    "memory_samples_kb": mem,
}
with open(out_path, "w", encoding="utf-8") as f:
    json.dump(summary, f, ensure_ascii=False, indent=2)
    f.write("\n")
print("WROTE", out_path)
PY
