# ADR-004 AEC 保护下的插话

> 文档版本 0.3.0 ｜ 状态：见“状态”节 ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)

## 状态

Accepted（插话保护规则 Accepted 且 P1 复核通过）；AEC 具体实现选型 Proposed —— P1 裁决为非本阶段阻塞性延期项，按原计划留 P6 双方案 POC 终裁（WebRTC APM 运行库在但缺 dev 头文件、PipeWire 内置 echo-cancel 模块，禁止擅自 sudo 安装；接口 `AECProvider` 已冻结，选型不影响 P1/P2 契约）（日期 2026-12-25）

## 背景

外放回声会被 VAD 当作用户。

## 问题

何时允许自动打断？

## 决策

仅当 AEC CONVERGED、无参考缺口、参考代次匹配、near-end 明确且达最短时长；否则 explicit_stop_only。

## 替代方案

裸 VAD；依赖厂商打断事件。

## 优点

误触发低、行为可解释。

## 缺点

AEC 不佳时无法语音打断。

## 接口影响

AecObservation、TurnDecisionProvider。

## 迁移策略

PipeWire 模块与进程内 APM 经 POC 选型（OQ-07）。

## 验收要求

TEST-BRG-001..008。
