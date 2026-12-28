#!/usr/bin/env bash
# CODING_STANDARDS §4 兜底：契约套件为每个 session 独占 spawn TTS/ASR 服务子进程；
# 任一用例中途泄漏会让孤儿进程带着 UDS/tmp 目录活到套件外。套件结束后按服务镜像名
# 扫描，非空即红——不依赖每个测试自觉写 finally。
set -euo pipefail
pattern='(^|/)(diis-tts-ltvox-service|diis-asr-service)( |$)'
if pgrep -f "$pattern" >/dev/null 2>&1; then
  echo "guard: contract 套件结束后仍存活的 DIIS 服务进程：" >&2
  pgrep -af "$pattern" >&2
  exit 1
fi
echo "guard: 无孤儿 DIIS 服务进程"
