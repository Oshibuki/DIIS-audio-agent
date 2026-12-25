# EV-CON-002 文档与 Schema 校验

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[原始结果](#原始结果)

## 原始结果

```text
$ python3 scripts/validate.py
PASS schema-meta-validation 5 files
PASS sample-valid 
PASS sample-missing-field-rejected 
PASS sample-bad-payload-rejected 
PASS markdown-links-fences-headers 173 files []
PASS test-ids-unique 84
PASS test-references-exist []
PASS every-test-traced-to-requirement []
PASS required-files 169 required; missing []
PASS phase-coverage-P0-P13 
PASS realtime-not-derived-from-asr-tts 
PASS no-vendor-sdk-imports []
PASS realtime-mock-no-asr-tts-import 
TOTAL_FAIL 0
```

Mermaid 语法解析（mermaid 11.4.1 parse，脚本不随包分发，未验证渲染外观）：

```text
mermaid blocks=16 failed=0
```
