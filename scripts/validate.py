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
    if os.path.exists(_mp):
        _cm=json.load(open(_mp,encoding='utf-8'))
        check(f'asr-corpus-{_subset}-schema',_asr_v.is_valid(_cm) and _cm.get('subset')==_subset)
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
print('TOTAL_FAIL',len(fails)); sys.exit(1 if fails else 0)
