# ADR-007 Gemini 接入方式

> 文档版本 0.3.0 ｜ 状态：见“状态”节 ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)

## 状态

Proposed（P1 审查裁决：维持 BidiGenerateContent 优先的原则方向，显式延期至 P9 入口复查官方资料后终裁；属已明确裁决与排期的非 P1 阻塞性延期项，受 ADR-010 Gemini 可选支线约束，P1/P2 契约不依赖其终裁结果）（日期 2026-12-25）

## 背景

存在 BidiGenerateContent 与新发布的 Live Interactions（v1beta）两套接口。

## 问题

首个 Adapter 用哪套？

## 决策

P9 先做 BidiGenerateContent WebSocket（默认模型 gemini-live-1，可配置）；事件映射层同时为 Interactions 预留 profile。均用服务端 WebSocket。

## 替代方案

直接用 Interactions；用 WebRTC。

## 优点

接口较成熟，有 resumption handle 文档。

## 缺点

Interactions 是官方示例推荐方向，日后可能迁移。

## 接口影响

仅 Adapter 内部。

## 迁移策略

P9 开始复查后可改判。

## 验收要求

TEST-LIVE-001..009。
