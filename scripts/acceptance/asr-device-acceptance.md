> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[定位](#定位) [前置条件](#前置条件) [一次性构建](#一次性构建) [执行](#执行) [产出与回填](#产出与回填) [禁止事项](#禁止事项)

## 定位

本手册只在**目标设备**执行，产出 E4 证据。沙箱（无 sherpa、无模型、无声卡）只能产出 E3，两者不得混用。度量口径见 [docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md)，切片与依赖见 [Issue #51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)。

## 前置条件

| 项 | 检查方式 |
|---|---|
| sherpa 头文件与本机预编译库一致 | 已完成 V6（[#44](https://github.com/Oshibuki/DIIS-audio-agent/issues/44)），`ldd` 只解析一组 sherpa + ORT |
| 模型在持久盘 | `test -d "$DIIS_SHERPA_MODEL_DIR"`，且路径不含 `/tmp` |
| 语料清单已生成 | 四份 `manifest.json`（V8，[#50](https://github.com/Oshibuki/DIIS-audio-agent/issues/50)） |
| 构建开启真引擎 | `DIIS_BUILD_SHERPA_ASR=ON`（默认关闭，沙箱与 CI 不依赖 sherpa） |
| 依赖安装 | **由人确认**：本手册不静默安装任何包，也不设置 `LD_LIBRARY_PATH` |

## 一次性构建

```
cmake -S native -B build/native -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DDIIS_BUILD_MODEL_SERVICES=ON \
  -DDIIS_BUILD_SHERPA_ASR=ON
cmake --build build/native
ctest --test-dir build/native --output-on-failure
```

构建成功后 `ldd` 复核一次：出现两组 `libonnxruntime.so` 即视为混链，必须停下修 RPATH，不得靠环境变量绕过。

## 执行

一条命令完成"起服务 → 跑清单 → 出指标"：

```
scripts/acceptance/asr_e4_run.sh \
  --manifest <corpus>/zh-base/manifest.json \
  --harness build/native/services/asr/diis-asr-harness \
  --service build/native/services/asr/diis-asr-service \
  --evidence-id EV-ASR-003 \
  --digits keep
```

- `--digits hanzi` 仅用于 `zh-num` 子集（阿拉伯数字转汉字后比较，报告须注明）。
- 脚本在跑之前会打印依赖说明并要求 `y` 确认；`--yes` 只用于已经确认过依赖的重复运行。
- 四个子集分别跑一次，`--evidence-id` 取 `EV-ASR-003..006`；第二候选另记（V10）。V6 的 sherpa 构建与独立推理自检见 [EV-ASR-002](../../evidence/asr/EV-ASR-002.md) 与 `scripts/acceptance/sherpa-selfcheck.sh`。

## 产出与回填

| 产出 | 位置 | 是否入 git |
|---|---|---|
| 事件日志 `*-events.jsonl` | `evidence/asr/raw/` | 否（含逐帧时间戳，体积大） |
| 指标 `*-metrics.json` | `evidence/asr/raw/` | 是 |
| 服务 stdout | `evidence/asr/raw/*.stdout.txt` | 是（小） |
| 证据记录 `EV-ASR-00N.md` | `evidence/asr/` | 是 |

证据记录按 [模板](../../templates/EVIDENCE-RECORD-TEMPLATE.md) 写，必须包含：执行命令、指标 JSON 摘要、判定结果（PASS/FAIL/BLOCKED）、以及"本次为 E4"的说明。首字保留率要给出有 prime 与无 prime 两组数字；CER 真人/合成分表。

## 禁止事项

- 不得把 E3（沙箱假引擎）结果写成 E4。
- 不得把模型、头文件或依赖放进 `/tmp`（重启即丢）。
- 不得用 `LD_LIBRARY_PATH` 混入第二套 ORT。
- 不得提交音频、切片或模型权重；`.gitignore` 与运行脚本都会检查。
- 不得在缺语料的子集上给出 CER 数字；缺料一律标 `BLOCKED` 并计数。
