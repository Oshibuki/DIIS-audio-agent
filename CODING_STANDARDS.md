# Coding Standards

> 文档版本 0.1.1 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](docs/00-DOCUMENT-INDEX.md)

**目录**：[终态事件唯一](#1-终态事件唯一) · [恢复状态绑定连接身份](#2-恢复状态绑定连接身份) · [事件处理先匹配身份](#3-事件处理先匹配身份) · [测试资源必须-finally-清理](#4-测试资源必须-finally-清理) · [故障注入按触发点命名并配行为测试](#5-故障注入按触发点命名并配行为测试) · [e3-与-e4-口径](#6-e3-与-e4-口径) · [文档语义同步](#7-文档语义同步)

面向 reviewer。机械规则（格式、类型、死代码、链接、Schema）由 `npm run check` 与 CI 执行；本文只列需要判断的规则。

## 1. 终态事件唯一

每个进入 `finalize` 的已 `claim` utterance 恰好一个 `final` 或一个 `error`，二者不并存、不缺失。`release` 是显式放弃，不产出 terminal。修改该语义时同步 `docs/05`、`docs/11`、`docs/18` 与相关证据，并搜索 `每个.*claim`、`terminal` 检查旧表述。

## 2. 恢复状态绑定连接身份

重连/重试判断必须绑定请求发出时的连接或显式恢复状态；禁止用全局 `#recovering`、`#finalizing` 之类的标志决定是否重试。恢复只尝试一次；连续失败进入 `UNAVAILABLE`（`retryable=false`），不得无限重试。

## 3. 事件处理先匹配身份

`asr.final` / `asr.error` 在清除 claim 或预滚状态前，先匹配 `utterance_id`；只有无 id 的错误才允许按当前 claim 处理。旧 epoch 事件按 epoch fencing 丢弃并计数。

## 4. 测试资源必须 `finally` 清理

启动子进程、临时目录、ring 或 socket 的测试，必须在 `finally` 中停止进程并删除临时目录，不能把清理放在断言之后。工厂函数在调用方已提供路径或句柄时，不得额外分配资源。

## 5. 故障注入按触发点命名并配行为测试

`--crash-on-first-accept`、`--crash-on-finalize`、`--crash-after-accepts N` 等名称必须对应真实触发点；新增注入必须有一个行为测试覆盖恢复或失败路径。无 `docs/11` Test ID 的行为断言，证据中必须明确标注，不冒充任何 TEST 通过。

## 6. E3 与 E4 口径

沙箱只产 E3；CER、准确率、首字延迟、首字不劣化与模型首字准确率（观察项）等 E4 指标不得在沙箱产出或冒充。证据必须写明等级与设备条件；目标机未执行时状态保持 `NOT RUN` 或 `BLOCKED`。

## 7. 文档语义同步

改动控制面字段、状态机、能力声明或终态语义时，更新 `docs/03`、`docs/05`、`docs/18`、`docs/19` 与 `lifecycle/P*/03-TEST-REPORT.md`。`validate.py` 只校验结构、链接与 Test ID，不校验语义；reviewer 需人工比对。
