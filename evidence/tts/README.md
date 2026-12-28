# tts 证据

> 文档版本 0.4.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态)

## 状态

已落 7 条 E4 记录：[EV-TTS-001](EV-TTS-001.md)（P5-V5 #60，LtVox 真引擎三声线合成、上游只读与拒启校验；非 TEST-TTS 正式判据）、[EV-TTS-002](EV-TTS-002.md)（P5-V7 #62，PipeWire 播放链路与背压/generation 底座目标机自测；非 TEST-TTS 正式判据）、[EV-TTS-003](EV-TTS-003.md)（P5-V8 #63，**TEST-TTS-001 E4 正式跑分 PASS**：N=30 首包 p50=3.3 ms、p95=5.22 ms，阈值 1.0 s 跑分前冻结）、[EV-TTS-004](EV-TTS-004.md)（P5-V8 #63，**TEST-TTS-006 E4 正式跑分 PASS**：24k/48k 协商重采样实播，时长误差两路 0.0000%）、[EV-TTS-005](EV-TTS-005.md)（P5-V9 #64，**TEST-TTS-002 E4 正式跑分 PASS**：快/慢三场景峰值 ≤200 帧且 dropped=0，快合成欠载=0，慢合成欠载 676 帧如实记录）、[EV-TTS-006](EV-TTS-006.md)（P5-V9 #64，**TEST-TTS-004 E4 正式跑分 PASS**：连续采样 2,518 次前沿违例=0）、[EV-TTS-007](EV-TTS-007.md)（P5-V10 #65，**TEST-TTS-007 E4 正式跑分 PASS**：双独立 OS 进程 LtVox session 段边界切换，`pw_stream` 逐帧账本新旧代重叠样本三轮均=0，注入下零泄漏）。`TEST-TTS-001..007` 的 E4 侧记录至此齐备（001/002/004/006/007 五条正式跑分 + 001/007 修复轮重跑口径）。E3 判据侧两条由 #68 门禁收尾补登：[EV-TTS-009](EV-TTS-009.md)（**TEST-TTS-005 E3 PASS**：取消与 `-15` 三态，ctest + 契约 Mock/真实双路径）与 [EV-TTS-010](EV-TTS-010.md)（**TEST-TTS-003 E3 PASS**：revision 窗口，ctest + 契约双路径），均明确标注 E3 级、不冒充 E4 判据数字。记录格式见 [模板](../../templates/EVIDENCE-RECORD-TEMPLATE.md)。

P5-V11（#66，离线评估口径、非 TEST ID）入库产物：冻结评测文本集清单 [corpus/tts-eval-corpus.json](corpus/tts-eval-corpus.json)（120 条，`corpus_sha256` 全候选共用）、证据 Schema [tts-corpus-manifest.schema.json](tts-corpus-manifest.schema.json) / [tts-batch-manifest.schema.json](tts-batch-manifest.schema.json)（`evidence/tts/` 位置约定见 docs/21 §测试到证据的映射）、`raw/` 下 LtVox 三声线与 MeloTTS 批清单、MeloTTS 来源与 OOV 预检、参考 CER 各候选报告与汇总，以及汇总报告骨架 [P5-V11-EVAL-REPORT.md](P5-V11-EVAL-REPORT.md) 与盲听答题表模板 [blind-answer-sheet.md](blind-answer-sheet.md)。音频与映射表留持久盘不入库；EV 证据编号已随 #67/#68 按 docs/13 台账登记（盲听为 [EV-TTS-008](EV-TTS-008.md)）。

P5-V12（#67 工具切片）新增交互式盲听评分工具 `scripts/acceptance/tts-blind-score.py`（入口 `npm run eval:tts:blind-score`）：逐条顺序播放盲包 160 条（pw-play 优先、回退 aplay），只显编号/盲听码/子集与文本，评分阶段代码不打开 `<EVAL_ROOT>/blind/mapping.json`、不显示候选（单测 `test_mapping_never_opened_while_scoring_all_but_last` 门控）；进度实时落盘 `<EVAL_ROOT>/blind/scores/scores.json`（每样本终稿一个整数分，中断续评）；评满后自动解盲（按清单校验盲序与 mapping sha256 再揭示），生成汇总 [blind-mos-summary.md](blind-mos-summary.md)（已回收解盲定稿，160/160 评分）与 `raw/blind-scores-final.json` 分数终稿。MOS 分数一律由负责人本人录入，AI 不代评。

P5-V12 定稿（#67 本工单）：负责人盲听 160 条回收解盲后，音质报告定稿 [P5-V12-QUALITY-REPORT.md](P5-V12-QUALITY-REPORT.md)（docs/21 §报告口径必含表全集：验收总表、首包/性能、格式/切换、CER 参考含 style 0/2/3 补跑、MOS 汇总、第二候选同集对比、OQ-12 TTS 侧结论与缺口；E3/E4/人工三口径分道声明），证据记录 [EV-TTS-008.md](EV-TTS-008.md)（人工盲听口径，已登记 `docs/13` 台账）。[blind-mos-summary.md](blind-mos-summary.md) 的 ≤2 分清单「根因」列已按文本模式＋同句 CER 对照**起草回填**（全部标注「起草待复听」，分数未改动）；style 泳道 CER 数字落 `raw/cer-ltvox-<nn>-style<N>.json`×9 与 `raw/cer-style-summary.json`。选型裁决登记 `lifecycle/P5/04` DEC-P5-010（主推荐 ltvox-03；MeloTTS 定位 P10 备用切换候选）。

> 纪律：二进制证据（WAV/PCM/模型）不入库；`raw/` 下 `*.pcm`/`*.wav` 由根 `.gitignore` 排除，仅提交文本（md/json/txt）。
