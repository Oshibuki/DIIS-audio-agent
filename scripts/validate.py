import json,glob,re,os,sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'))
sys.path.insert(0,'scripts'); from _data import TESTS,PHASES,REQS
from jsonschema import Draft202012Validator
from referencing import Registry, Resource
res={}; fails=[]
def check(name,ok,detail=''):
    print(('PASS' if ok else 'FAIL'),name,detail); ok or fails.append(name)
S={os.path.basename(f):json.load(open(f)) for f in glob.glob('schemas/*.json')}
for k,v in S.items(): Draft202012Validator.check_schema(v)
FROZEN_SCHEMAS={'event-envelope.schema.json','audio-frame.schema.json','provider-events.schema.json','conversation-events.schema.json','agent-events.schema.json'}
check('schema-meta-validation',set(S)==FROZEN_SCHEMAS,
      f'unexpected={sorted(set(S)-FROZEN_SCHEMAS)} missing={sorted(FROZEN_SCHEMAS-set(S))}')
reg=Registry().with_resources([(v['$id'],Resource.from_contents(v)) for v in S.values()])
V=lambda n:Draft202012Validator(S[n],registry=reg)
env=dict(protocol_version="0.3",event_id="e",correlation_id="c",session_id="s",epoch=0,monotonic_timestamp_ns="1",type="turn.started",payload={"turn_id":"t"})
check('sample-valid',V('event-envelope.schema.json').is_valid(env) and V('conversation-events.schema.json').is_valid(env))
check('sample-missing-field-rejected',all(not V('event-envelope.schema.json').is_valid({k:x for k,x in env.items() if k!=m}) for m in env))
check('sample-bad-payload-rejected',not V('conversation-events.schema.json').is_valid({**env,"payload":{}}))

# P4 ASR corpus manifest: lives in schemas/asr/ so the frozen five stay frozen.
_asr_schema=json.load(open('schemas/asr/corpus-manifest.schema.json'))
Draft202012Validator.check_schema(_asr_schema)
_asr_v=Draft202012Validator(_asr_schema)
_manifest=json.load(open('tests/fixtures/asr/manifest-sample.json'))
check('asr-manifest-sample-valid',_asr_v.is_valid(_manifest))
_broken=json.loads(json.dumps(_manifest))
del _broken['items'][0]['ref_text']
check('asr-manifest-missing-ref-rejected',not _asr_v.is_valid(_broken))
_bad_subset=json.loads(json.dumps(_manifest)); _bad_subset['subset']='zh-other'
check('asr-manifest-unknown-subset-rejected',not _asr_v.is_valid(_bad_subset))
# P4-V8 (#50): validate the four committed corpus manifests against the frozen schema.
for _subset in ('zh-base','zh-num','zh-mix','zh-proper'):
    _mp=f'evidence/asr/corpus/{_subset}.json'
    _ok=os.path.exists(_mp)
    _cm=json.load(open(_mp,encoding='utf-8')) if _ok else None
    check(f'asr-corpus-{_subset}-schema',_ok and _asr_v.is_valid(_cm) and _cm.get('subset')==_subset)
md=[f for f in glob.glob('**/*.md',recursive=True) if not f.startswith(('node_modules','.venv','.workbuddy-ai'))]
no_header_exact=('AGENTS.md','GLOSSARY.md')
broken=[]
for f in md:
    s=re.sub(r'```.*?```','',open(f).read(),flags=re.S)
    for l in re.findall(r'\]\(([^)\s]+)\)',s):
        if l.startswith(('http','#')): continue
        if not os.path.exists(os.path.join(os.path.dirname(f),l.split('#')[0])): broken.append((f,l))
    if open(f).read().count('```')%2: broken.append((f,'unclosed fence'))
    if f.startswith('docs/agents/') or f in no_header_exact: continue
    if '> 文档版本' not in open(f).read() or '**目录**' not in open(f).read(): broken.append((f,'header'))
check('markdown-links-fences-headers',not broken,f'{len(md)} files {broken[:5]}')
ids={t['id'] for t in TESTS}; check('test-ids-unique',len(ids)==len(TESTS),str(len(ids)))
def expand(txt):
    out=set()
    for d,a,b in re.findall(r'TEST-([A-Z]+)-(\d{3})(?:\.\.(\d{3}))?',txt):
        for i in range(int(a),int(b or a)+1): out.add(f'TEST-{d}-{i:03d}')
    return out
unknown=set()
for f in md: unknown|=expand(open(f).read())-ids
check('test-references-exist',not unknown,str(sorted(unknown)))
cov=set()
for r in REQS:
    for x in r[4].split(','): cov|=expand('TEST-'+x)
check('every-test-traced-to-requirement',not ids-cov,str(sorted(ids-cov)))
core="""README.md CHANGELOG.md docs/00-DOCUMENT-INDEX.md docs/01-PRODUCT-REQUIREMENTS.md docs/02-RESEARCH-AND-ARCHITECTURE-DECISIONS.md docs/03-DIIS-0.3-INTERFACE-SPECIFICATION.md docs/04-SYSTEM-ARCHITECTURE.md docs/05-STATE-MACHINES.md docs/06-PROVIDER-LIFECYCLE-AND-SWITCHING.md docs/07-GEMINI-LIVE-ADAPTER.md docs/08-AGENT-GATEWAY.md docs/09-RESOURCE-BUDGET-AND-PERFORMANCE.md docs/10-ROADMAP-AND-WBS.md docs/11-ACCEPTANCE-TEST-SPECIFICATION.md docs/12-SECURITY-AND-OPERATIONS.md docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md docs/14-CODING-AGENT-HANDOFF.md docs/15-DOCUMENT-LIFECYCLE-MANAGEMENT.md schemas/diis-v0.3.schema.ts schemas/event-envelope.schema.json schemas/audio-frame.schema.json schemas/provider-events.schema.json schemas/conversation-events.schema.json schemas/agent-events.schema.json examples/mock-asr-provider.ts examples/mock-tts-provider.ts examples/mock-llm-provider.ts examples/mock-realtime-provider.ts examples/mock-agent-provider.ts examples/provider-switching-example.ts examples/fallback-policy-example.ts tests/contract-test-plan.md tests/acceptance-test-matrix.md tests/test-fixtures-specification.md prompts/MASTER-CODING-AGENT-PROMPT.md lifecycle/DOCUMENT-LIFECYCLE-MATRIX.md lifecycle/PHASE-GATES.md evidence/README.md traceability/REQUIREMENT-TRACEABILITY.md traceability/DOCUMENT-TRACEABILITY.md""".split()
core+=[f"prompts/{p['prompt']}.md" for p in PHASES]
core+=[f"templates/{x}-TEMPLATE.md" for x in "PHASE-PLAN IMPLEMENTATION-LOG TEST-REPORT PHASE-ACCEPTANCE HANDOFF ADR EVIDENCE-RECORD RISK-REGISTER TRACEABILITY-MATRIX RELEASE-NOTES".split()]
core+=[f"adr/ADR-{x}.md" for x in "001-PROVIDER-NEUTRAL-ARCHITECTURE 002-DUAL-SPEECH-ROUTE 003-AUDIO-TIMEBASE-AND-EVENT-IDENTITY 004-AEC-PROTECTED-BARGE-IN 005-PLAYBACK-DELIVERY-LEDGER 006-RESOURCE-BUDGET INDEX".split()]
core+=[f"lifecycle/P{i}/{n}.md" for i in range(14) for n in "00-PHASE-PLAN 01-INPUT-AND-DEPENDENCIES 02-IMPLEMENTATION-LOG 03-TEST-REPORT 04-DEVIATIONS-AND-DECISIONS 05-PHASE-ACCEPTANCE 06-NEXT-PHASE-HANDOFF".split()]
miss=[f for f in core if not os.path.isfile(f)]
check('required-files',not miss,f'{len(core)} required; missing {miss}')
check('phase-coverage-P0-P13',[p['n'] for p in PHASES]==list(range(14)))
ts=open('schemas/diis-v0.3.schema.ts').read()
check('realtime-not-derived-from-asr-tts',bool(re.search(r'interface RealtimeSpeechProvider extends Provider<"realtime">',ts)) and not re.search(r'Realtime\w* extends (ASR|TTS)',ts))
code=glob.glob('schemas/*.ts')+glob.glob('examples/*.ts')
imports=[(f,m) for f in code for m in re.findall(r'from "([^"]+)"',open(f).read()) if not m.startswith(('.','node:'))]
check('no-vendor-sdk-imports',not imports,str(imports))
rt=open('examples/mock-realtime-provider.ts').read(); check('realtime-mock-no-asr-tts-import','mock-asr' not in rt and 'mock-tts' not in rt)
# 阶段状态同步规则（docs/15「阶段状态同步」）：每阶段门禁通过后须同步的状态镜像文件
# 必须携带完全一致的「当前阶段状态：」规范行，防止 README/docs/14/AGENTS.md 过期误导。
status_files=['docs/10-ROADMAP-AND-WBS.md','README.md','docs/14-CODING-AGENT-HANDOFF.md','AGENTS.md']
def status_line(f):
    hits=[]
    for l in open(f).read().splitlines():
        m=re.match(r'^\s*>\s*当前阶段状态：(.+)',l)
        if m: hits.append(re.sub(r'\s+','',m.group(1)))
    return hits[0] if len(hits)==1 else None
sl={f:status_line(f) for f in status_files}
check('phase-status-sync',all(sl.values()) and len(set(sl.values()))==1,str(sl))
stale=['阶段 P0–P13 | 未开始','P0 未执行','所有阶段状态：未开始','ADR-006 至 ADR-009 为 Proposed']
hits=[(f,p) for f in ['README.md','docs/14-CODING-AGENT-HANDOFF.md'] for p in stale if p in open(f).read()]
check('no-stale-status-phrases',not hits,str(hits))

# ADR-016 / docs/17: no hardcoded user-home absolute path in tracked code, config or
# machine-readable evidence. Historical P0 read-only snapshots (evidence/p0/) and the
# self-test transcript keep the literal path they were produced with; synthetic-user
# fixtures (tests/contract/config-paths.test.ts, tests/unit/brg-e4-tts.test.ts) use
# synthetic users on purpose.
_home_re=re.compile(r'/(?:home|Users|persistent/home)/[A-Za-z0-9][A-Za-z0-9._-]*')
_scan_roots=('scripts','native','src','schemas','examples','tests','evidence')
_scan_skip=('evidence/p0/','tests/contract/config-paths.test.ts','tests/unit/brg-e4-tts.test.ts')
_home_hits=[]
for _root in _scan_roots:
    for _f in glob.glob(f'{_root}/**/*',recursive=True):
        if not os.path.isfile(_f) or any(_f.startswith(s) or _f==s for s in _scan_skip): continue
        if _f.endswith(('.md','.txt','.jsonl','.wav','.pcm','.so','.a','.o','.onnx')): continue
        try: _s=open(_f,encoding='utf-8').read()
        except (UnicodeDecodeError,OSError): continue
        if _home_re.search(_s): _home_hits.append(_f)
check('no-hardcoded-user-home-paths',not _home_hits,str(_home_hits[:8]))

# Evidence ledger (docs/13) and evidence records stay in lockstep: every
# evidence/asr/EV-*.md has a ledger row, and every EV-<domain>-NNN citation in the
# markdown corpus resolves to a committed record or a ledger-only row (doc/arch facts
# such as EV-DOC-001 live in the ledger alone).
_ledger=open('docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md',encoding='utf-8').read()
_ledger_ids=set(re.findall(r'^\|\s*(EV-[A-Z0-9-]+)\s*\|',_ledger,flags=re.M))
_ev_files={os.path.basename(_f)[:-3] for _f in glob.glob('evidence/**/EV-*.md',recursive=True)}
_unledgered=sorted(_ev_files-_ledger_ids)
check('evidence-ledger-covers-records',not _unledgered,str(_unledgered[:8]))
_ev_refs=set()
for _f in md:
    _ev_refs|=set(re.findall(r'EV-[A-Z]+-\d{3}(?:-[A-Z]+)?(?![0-9A-Za-z])',open(_f).read()))
# EV-ASR-003/004 were reserved then retired (DEC-P4-012); docs mention them only to
# record the retirement, so they are allowed as citations without a record file.
_ev_retired={'EV-ASR-003','EV-ASR-004'}
_ev_unknown=sorted(_ev_refs-(_ev_files|_ledger_ids|_ev_retired))
check('evidence-references-exist',not _ev_unknown,str(_ev_unknown))

# Acceptance matrix (tests/acceptance-test-matrix.md) vs the spec (docs/11):
# the status column is a single token (docs/15「状态词汇」: PLANNED/NOT RUN/BLOCKED/FAIL/PASS)
# and must agree with the spec's「结果状态」leading token, so a backfill cannot land in one
# file only. Annotation belongs in the Evidence column, never in the status cell.
_STATUS_TOKENS=('PASS','PLANNED','NOT RUN','BLOCKED','FAIL')
def _lead_token(s):
    s=s.strip().strip('*').strip()
    for _t in _STATUS_TOKENS:
        if s.startswith(_t): return _t
    return None
_matrix_rows={}
for _ln in open('tests/acceptance-test-matrix.md',encoding='utf-8').read().splitlines():
    if not _ln.startswith('| TEST-'): continue
    _cells=[c.strip() for c in _ln.strip().strip('|').split('|')]
    if len(_cells)>=6: _matrix_rows[_cells[0]]=_cells
_bad_tok=[(k,v[4]) for k,v in _matrix_rows.items() if v[4] not in _STATUS_TOKENS]
check('matrix-status-single-token',not _bad_tok,str(_bad_tok[:8]))
_spec_status={}
for _blk in re.split(r'^### ',open('docs/11-ACCEPTANCE-TEST-SPECIFICATION.md',encoding='utf-8').read(),flags=re.M)[1:]:
    _m=re.match(r'(TEST-[A-Z]+-\d{3})',_blk)
    _ms=re.search(r'^\|\s*结果状态\s*\|\s*(.+?)\s*\|\s*$',_blk,flags=re.M)
    if _m and _ms: _spec_status[_m.group(1)]=_ms.group(1)
_mism=sorted((k,v[4],_spec_status.get(k,'<missing>')) for k,v in _matrix_rows.items()
             if _lead_token(v[4])!=_lead_token(_spec_status.get(k,'')))
_missing=[k for k in set(_matrix_rows)^set(_spec_status)]
check('matrix-vs-spec-status',not _mism and not _missing,f'mismatch={_mism[:5]} missing={sorted(_missing)[:5]}')

# Documentation Gate item count is authoritative in docs/15; PHASE-GATES.md and its
#「当前 N 项」note must state the same count, and active docs must not cite an old count.
_d15=open('docs/15-DOCUMENT-LIFECYCLE-MANAGEMENT.md',encoding='utf-8').read()
_gate_line=re.search(r'^## Documentation Gate\n+(.*)$',_d15,flags=re.M)
_gate_n=len([x for x in _gate_line.group(1).split('；') if re.match(r'^\s*\d+\s',x)]) if _gate_line else 0
_pg=open('lifecycle/PHASE-GATES.md',encoding='utf-8').read()
_pg_block=re.search(r'^## Documentation Gate.*?\n(.*?)(?=^## |\Z)',_pg,flags=re.M|re.S)
_pg_n=len(re.findall(r'^- \[[ x]\] ',(_pg_block.group(1) if _pg_block else ''),flags=re.M))
_pg_decl=re.search(r'当前 (\d+) 项',_pg)
_decl_n=int(_pg_decl.group(1)) if _pg_decl else -1
_stale_gate=[f for f in md if not f.startswith(('lifecycle/P0/','lifecycle/P1/'))
             and re.search(r'Documentation Gate (?:8|9|10|11|12) 项',open(f,encoding='utf-8').read())]
check('gate-item-count-sync',_gate_n>0 and _gate_n==_pg_n==_decl_n and not _stale_gate,
      f'docs15={_gate_n} phasegates={_pg_n} decl={_decl_n} stale={_stale_gate[:5]}')
# P5 retro：docs/20、docs/21 属冻结规格基线。文中反引号路径与 `--flag` 必须与仓内
# 现实双向一致（`--stat` 列而未实现、`session.ts` 引用不存在、`--speaker-dir`/`--voice-id`
# 与 `--voice`/`--model-dir` 漂移均为实例）；箭头 `-->` 先剔除防 `--error--` 误报。
_spec_docs=('docs/20-TTS-PROVIDER-DESIGN.md','docs/21-CHINESE-TTS-QUALITY-SPEC.md')
_spec_ext=('.ts','.js','.mjs','.py','.sh','.cpp','.h','.hpp','.c','.json','.jsonl','.md','.cmake','.txt','.yaml','.yml')
_spec_roots=('src/','native/','scripts/','evidence/','tests/','docs/','schemas/','examples/','templates/','adr/','lifecycle/','traceability/')
_spec_missing=[]
_spec_docflags=set()
for _d in _spec_docs:
    _s=re.sub(r'```.*?```','',open(_d,encoding='utf-8').read(),flags=re.S)
    for _t in re.findall(r'`([^`\n]+)`',_s):
        _t=_t.strip()
        _spec_docflags|=set(re.findall(r'--[a-z0-9]+(?:-[a-z0-9]+)*',re.sub(r'--[\w-]*-->|<--[\w-]*--','',_t)))
        if ' ' in _t or any(_c in _t for _c in '{*<>$'): continue
        if not _t.startswith(_spec_roots) or not _t.endswith(_spec_ext): continue
        if not os.path.isfile(_t): _spec_missing.append((_d,_t))
check('spec-paths-exist',not _spec_missing,str(_spec_missing[:8]))
_spec_codeflags=set()
for _f in glob.glob('native/services/tts-ltvox/*.cpp')+glob.glob('native/services/tts-ltvox/*.h'):
    _spec_codeflags|=set(re.findall(r'"(--[a-z0-9]+(?:-[a-z0-9]+)*)"',open(_f,encoding='utf-8').read()))
# 豁免表：代码有而 docs/20 未登记的 flag，逐条写明理由；新增条目属评审面。
_SPEC_FLAG_ALLOW=set()
_flag_doc_miss=sorted(_spec_docflags-_spec_codeflags)
_flag_code_miss=sorted(_spec_codeflags-_spec_docflags-_SPEC_FLAG_ALLOW)
check('spec-cli-flags-match-service',not _flag_doc_miss and not _flag_code_miss,
      f'doc_not_in_code={_flag_doc_miss} code_not_in_doc={_flag_code_miss}')
print('TOTAL_FAIL',len(fails)); sys.exit(1 if fails else 0)
