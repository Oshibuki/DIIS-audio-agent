# EV-CON-003 P1 架构与接口冻结审查及工具链自检

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围与等级](#范围与等级) · [原始结果](#原始结果) · [外部仓库与契约零改动复核](#外部仓库与契约零改动复核)


## 范围与等级


- 对应阶段与任务：P1（P1.1 文档审查、P1.2 ADR 裁决、P1.3 布局与构建配置、P1.4 兼容性策略）。
- 证据等级：E3（目标机本地自动化自检，含 Node/TS、JSON Schema、CMake 配置与 `validate.py` 文档/契约治理校验）+ 文档审查。
- **边界声明**：本证据中的 SMOKE-001..010 为 E3 Mock 示例冒烟，CMake 仅做 configure/generate 未编译模型目标，`validate.py` 为文档与静态契约治理检查；**均不代表任何 `TEST-CON-*`、`TEST-AUD-*` 或阶段验收测试已 PASS**。P1 验收依据为 `lifecycle/P1/05` 的人工签字（当前 PENDING APPROVAL）。
- 环境：Linux x86_64（Deepin 25，目标机本机）；Node.js `v22.12.0`、TypeScript `5.9.3`、CMake `3.31.4`、Ninja `1.12.1`、GCC `12.3.0`；基线 HEAD 为 P0 完成 commit `b912777733925f2fdb79efba9336374b984f96d3`（P1 改动在工作区未提交）。

## 原始结果


以下输出为 2026-12-25 在仓库根目录实际执行采集（完整整理亦见 `lifecycle/P1/03-TEST-REPORT.md`）：

```text
$ ./node_modules/.bin/tsc -p . --noEmit
(exit=0)
$ node --experimental-strip-types examples/contract-smoke.ts
PASS SMOKE-001 ASR partial→final 保留 sample range
PASS SMOKE-002 ASR cancel 后无事件且幂等
PASS SMOKE-003 TTS 分段输出
PASS SMOKE-004 LLM 取消
PASS SMOKE-005 Realtime 事件序列
PASS SMOKE-006 Agent 幂等与审批拒绝
PASS SMOKE-007 Barge-in fail-closed 全部拒绝分支
PASS SMOKE-008 Delivery 三态与 exactly-once
PASS SMOKE-009 Fallback 不得静默上云
PASS SMOKE-010 Switching 回滚与迟到事件
total=10 failed=0
(node:96908) ExperimentalWarning: Type Stripping is an experimental feature and might change at any time
(Use `node --trace-warnings ...` to show where the warning was created)
(exit=0)
$ git diff --exit-code HEAD -- schemas/ && ls schemas/*.json | wc -l
schemas diff exit=0 (empty diff); schemas/*.json count=5
$ cmake -S native -B build/native-p1-check -G Ninja
-- The CXX compiler identification is GNU 12.3.0
-- Detecting CXX compiler ABI info
-- Detecting CXX compiler ABI info - done
-- Check for working CXX compiler: /usr/bin/c++ - skipped
-- Detecting CXX compile features
-- Detecting CXX compile features - done
-- Configuring done (0.2s)
-- Generating done (0.0s)
-- Build files have been written to: /home/chjlxxc/CodeBuddy/DIIS-audio-agent/build/native-p1-check
(exit=0)
```

## 外部仓库与契约零改动复核


```text
$ GIT_OPTIONAL_LOCKS=0 git -C /home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit rev-parse HEAD
2d7fea6f17cea0f7115cec0714791ccdc40b7313 (exit=0)
$ GIT_OPTIONAL_LOCKS=0 git -C /home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit status --porcelain
M runtime/cloud/state_machine.cpp
 M runtime/turn/live_source.hpp
 M runtime/turn/wav_source.cpp
 M runtime/turn/wav_source.hpp
 M tools/turn/resident_loop.cpp
?? .claude/
?? tools/soak/
(exit=0；与 P0 调查前他人遗留状态逐项一致，无我方新增改动)
$ .venv/bin/python scripts/finalize.py
190 md (exit=0)
$ .venv/bin/python scripts/validate.py
PASS schema-meta-validation 5 files
PASS sample-valid 
PASS sample-missing-field-rejected 
PASS sample-bad-payload-rejected 
PASS markdown-links-fences-headers 194 files []
PASS test-ids-unique 84
PASS test-references-exist []
PASS every-test-traced-to-requirement []
PASS required-files 169 required; missing []
PASS phase-coverage-P0-P13 
PASS realtime-not-derived-from-asr-tts 
PASS no-vendor-sdk-imports []
PASS realtime-mock-no-asr-tts-import 
TOTAL_FAIL 0
(exit=0)
```
