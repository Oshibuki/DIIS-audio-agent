#!/usr/bin/env bash
# P4-V6 (#44): target-device standalone sherpa-onnx ABI + inference self-check.
# Proves RK-14 without touching diis-asr-service, LD_LIBRARY_PATH, or /tmp.
set -euo pipefail
# Redirection to tee happens at the bottom via run_all, so set -o pipefail
# preserves the script's exit status.

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${REPO_ROOT}/build/native-sherpa-selfcheck"
OUT_FILE="${REPO_ROOT}/evidence/asr/raw/EV-ASR-002-selfcheck.stdout.txt"
NUM_THREADS=2
EXPECT_VERSION="1.13.8"

# Portable defaults: no /home/<user> literal. Override via flag or env.
MODEL_DIR="${DIIS_SHERPA_MODEL_DIR:-}"
if [[ -z "${MODEL_DIR}" ]]; then
  for candidate in "${HOME}"/WorkBuddy/spaces/*/ltvox-personal-voice/tools/asr/models/bilingual-zh-en-int8; do
    if [[ -d "${candidate}" ]]; then MODEL_DIR="${candidate}"; break; fi
  done
fi
WAV=""

usage() {
  cat <<'EOF'
usage: scripts/acceptance/sherpa-selfcheck.sh [--model-dir <dir>] [--wav <file>]
                                              [--num-threads N] [--out <file>]
                                              [--expect-version <ver>]
EOF
}

while (( $# )); do
  case "$1" in
    --model-dir) MODEL_DIR="$2"; shift 2 ;;
    --wav) WAV="$2"; shift 2 ;;
    --num-threads) NUM_THREADS="$2"; shift 2 ;;
    --out) OUT_FILE="$2"; shift 2 ;;
    --expect-version) EXPECT_VERSION="$2"; shift 2 ;;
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
if [[ -z "${WAV}" ]]; then
  WAV="${MODEL_DIR}/test_wavs/1.wav"
fi
if [[ ! -f "${WAV}" ]]; then
  echo "FAIL WAV not found: ${WAV}" >&2
  exit 1
fi

mkdir -p "$(dirname "${OUT_FILE}")"

run_all() {
echo "=== P4-V6 (#44) sherpa-onnx standalone self-check (E4) ==="
echo "DATE $(date -Is)"
echo "HEADER_DIR ${REPO_ROOT}/native/services/asr/sherpa/include/sherpa-onnx/c-api"
echo "MODEL_DIR ${MODEL_DIR}"
echo "WAV ${WAV}"
echo "LD_LIBRARY_PATH(at entry) ${LD_LIBRARY_PATH:-<unset>}"

echo
echo "=== Official header provenance & SHA-256 ==="
sha256sum "${REPO_ROOT}"/native/services/asr/sherpa/include/sherpa-onnx/c-api/*

echo
echo "=== Configure & build (DIIS_BUILD_SHERPA_SELFCHECK=ON) ==="
cmake -S "${REPO_ROOT}/native" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DDIIS_BUILD_AUDIO_WORKER=OFF \
  -DDIIS_BUILD_SHERPA_SELFCHECK=ON
cmake --build "${BUILD_DIR}"

BIN="${BUILD_DIR}/services/asr/selfcheck/diis-sherpa-selfcheck"
SHERPA_LIB_DIR="$(grep '^DIIS_SHERPA_LIB_DIR:PATH=' "${BUILD_DIR}/CMakeCache.txt" | cut -d= -f2-)"
echo "DIIS_SHERPA_LIB_DIR ${SHERPA_LIB_DIR}"
if [[ "${SHERPA_LIB_DIR}" == /tmp/* || "${SHERPA_LIB_DIR}" == "/tmp" ]]; then
  echo "FAIL sherpa lib dir must not be under /tmp (RK-14)"
  exit 1
fi

echo
echo "=== Prebuilt library SHA-256 (fixed directory, no rebuild) ==="
sha256sum "${SHERPA_LIB_DIR}/libsherpa-onnx-c-api.so" "${SHERPA_LIB_DIR}/libonnxruntime.so"

echo
echo "=== Model weights SHA-256 (persistent disk) ==="
sha256sum "${MODEL_DIR}"/encoder-epoch-99-avg-1.int8.onnx \
          "${MODEL_DIR}"/decoder-epoch-99-avg-1.onnx \
          "${MODEL_DIR}"/joiner-epoch-99-avg-1.int8.onnx \
          "${MODEL_DIR}"/tokens.txt

echo
echo "=== ELF dynamic section (RPATH pin) ==="
readelf -d "${BIN}" | grep -iE 'rpath|runpath|needed'

echo
echo "=== ldd (env -u LD_LIBRARY_PATH) ==="
LDD_OUT="$(env -u LD_LIBRARY_PATH ldd "${BIN}")"
printf '%s\n' "${LDD_OUT}"

SHERPA_COUNT="$(printf '%s\n' "${LDD_OUT}" | grep -c 'libsherpa-onnx-c-api.so =>' || true)"
ORT_COUNT="$(printf '%s\n' "${LDD_OUT}" | grep -c 'libonnxruntime.so =>' || true)"
SYS_ORT_COUNT="$(printf '%s\n' "${LDD_OUT}" | grep -c 'libonnxruntime.so\.' || true)"
echo "CHECK sherpa_c_api_count=${SHERPA_COUNT} bundled_ort_count=${ORT_COUNT} system_ort_soname_count=${SYS_ORT_COUNT}"
if [[ "${SHERPA_COUNT}" != 1 || "${ORT_COUNT}" != 1 || "${SYS_ORT_COUNT}" != 0 ]]; then
  echo "FAIL mixed or missing sherpa/ORT linkage (RK-14)"
  exit 1
fi
if ! printf '%s\n' "${LDD_OUT}" | grep -qF "${SHERPA_LIB_DIR}/libsherpa-onnx-c-api.so"; then
  echo "FAIL sherpa C API not resolved from fixed directory"
  exit 1
fi
if ! printf '%s\n' "${LDD_OUT}" | grep -qF "${SHERPA_LIB_DIR}/libonnxruntime.so"; then
  echo "FAIL bundled ORT not resolved from fixed directory"
  exit 1
fi
if ! readelf -d "${BIN}" | grep -qF "Library rpath: [${SHERPA_LIB_DIR}]"; then
  echo "FAIL DT_RPATH does not pin fixed sherpa/ORT directory"
  exit 1
fi
echo "PASS single coherent sherpa + ORT from fixed directory; LD_LIBRARY_PATH not used"

echo
echo "=== Independent inference self-check ==="
env -u LD_LIBRARY_PATH "${BIN}" \
  --model-dir "${MODEL_DIR}" \
  --wav "${WAV}" \
  --num-threads "${NUM_THREADS}" \
  --expect-version "${EXPECT_VERSION}"
echo
echo "=== ALL CHECKS PASS ==="
}

run_all 2>&1 | tee "${OUT_FILE}"
