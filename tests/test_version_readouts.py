from pathlib import Path
import os,sys,json,subprocess,re,copy,importlib.metadata,hashlib
import yaml
SOURCE=Path(__file__).resolve().parents[1];ROOT=SOURCE/'tests/.esphome/version-readouts';ROOT.mkdir(parents=True,exist_ok=True);OUT=ROOT/'evidence';OUT.mkdir(exist_ok=True)
assert os.geteuid()==1000 and sys.version_info[:2]==(3,13) and importlib.metadata.version('esphome')=='2026.10.1'
assert len(Path('/proc/net/route').read_text().splitlines())==1
os.environ.update(PYTHONDONTWRITEBYTECODE='1',ESPHOME_DEFAULT_COMPILE_PROCESS_LIMIT='1',XDG_CACHE_HOME=str(ROOT/'cache'),ESPHOME_DATA_DIR=str(ROOT/'data'),
    ASAN_OPTIONS='halt_on_error=1:detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
pins={p.relative_to(SOURCE).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in SOURCE.rglob('*') if p.is_file() and '.esphome' not in p.parts and '__pycache__' not in p.parts}
(OUT/'SOURCE-PINS.json').write_text(json.dumps(pins,indent=2))
(OUT/'ENVIRONMENT.json').write_text(json.dumps(dict(uid=os.geteuid(),python=sys.version,esphome=importlib.metadata.version('esphome'),
    network_namespace=os.readlink('/proc/self/ns/net'),route=Path('/proc/net/route').read_text(),bytecodeoff=True,build_limit=1),indent=2))
results=[]
def run(label,argv,expected=0):
    with (OUT/(label+'.log')).open('wb') as stream: result=subprocess.run([str(x) for x in argv],stdout=stream,stderr=subprocess.STDOUT)
    results.append(dict(label=label,argv=[str(x) for x in argv],exit=result.returncode,expected=expected))
    (OUT/'RESULTS.json').write_text(json.dumps(results,indent=2));print(label,result.returncode,flush=True)
    if result.returncode!=expected:
        print((OUT/(label+'.log')).read_text()[-16000:]);raise SystemExit(1)

def base(name,flags):
    return dict(esphome=dict(name=name,build_path=str(ROOT/name),build_flags=flags),host={},logger=dict(level='DEBUG'),
        external_components=[dict(source=dict(type='local',path=str(SOURCE/'components'))),dict(source=dict(type='local',path=str(SOURCE/'tests/components')))],
        canbus=[dict(platform='test_canbus',id='test_bus',can_id=0,bit_rate='50kbps')],
        zehnder_comfoair_q=dict(id='comfoair',canbus_id='test_bus',request_ids=[],request_interval='never',
            on_frame=yaml.safe_load((SOURCE/'packages/canbus.yml').read_text())['zehnder_comfoair_q']['on_frame']))

def remove_block(code,marker):
    start=code.index(marker);begin=code.index('{',start);depth=1;end=begin+1
    while depth:
        depth+=(code[end]=='{')-(code[end]=='}');end+=1
    return code[:start]+code[end:]

def compose(order,controls,mode='normal'):
    flags={'normal':[],'asan':['-fsanitize=address,undefined','-fno-omit-frame-pointer'],
        'bounds':['-fsanitize=bounds','-fno-sanitize-recover=all','-D_GLIBCXX_ASSERTIONS']}[mode]
    name=f'r-{order}-'+('ui-' if controls else '')+mode
    config=base(name,flags)
    combined=order!='alone';versions_first=order!='settings-first'
    code=(SOURCE/'tests/version_ui_checks.cpp').read_text()
    if not controls: code=remove_block(code,'    if(commands && test=="command") {')
    if not combined:
        code=remove_block(code,'    if(combined) {')
        marker='} else if(test.rfind("settings",0)==0) {'
        start=code.index(marker)
        tail=remove_block(code[start+2:],'else if(test.rfind("settings",0)==0) {')
        code=code[:start]+'} '+tail
    config['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda':code}])]
    if controls:
        config['text_sensor']=[dict(platform='template',id=key,update_interval='never') for key in ('fan_level','temperature_profile','operating_mode')]
        config['sensor']=[dict(platform='template',id=key,update_interval='never') for key in ('fan_level_raw','extract_air_temp')]
    packages=[]
    if combined:
        original=(SOURCE/'packages/reported-settings.yml').read_text();counter=[0]
        def inject(match):
            i=counter[0];counter[0]+=1
            return match.group(0)+f'\n    id: settings_button{i}'
        fixture=re.sub(r'^    name: (?:Read|Show).*$',inject,original,flags=re.M)
        assert counter[0]==7 and re.sub(r'\n    id: settings_button[0-6]','',fixture)==original
        path=ROOT/(name+'-settings.yml');path.write_text(fixture)
        packages=[SOURCE/'packages/version_readouts.yml',path] if versions_first else [path,SOURCE/'packages/version_readouts.yml']
    else: packages=[SOURCE/'packages/version_readouts.yml']
    if controls: packages += [SOURCE/'packages'/name for name in ('select.yml','switch.yml','button.yml','fan.yml','climate.yml')]
    path=ROOT/(name+'.yaml');path.write_text(yaml.safe_dump(config,sort_keys=False)+'\npackages:\n'+''.join(f'  p{i}: !include {package}\n' for i,package in enumerate(packages)))
    run(name+'-schema',[sys.executable,'-B','-m','esphome','config',path])
    run(name+'-compile',[sys.executable,'-B','-m','esphome','compile',path])
    main=(ROOT/name/'src/main.cpp').read_text();defines=(ROOT/name/'src/esphome/core/defines.h').read_text()
    assert len(re.findall(r'new\([^)]*\) zehnder_comfoair_q::ZehnderComfoAirRead\(\)',main))==1
    assert len(re.findall(r'new\([^)]*\) zehnder_comfoair_q::ZehnderComfoAirRmi\(\)',main))==1
    assert 'configure_frame_listeners(3)' in main
    for field,value in (('GROUP',10 if combined else 5),('CACHE',8 if combined else 5),('SAMPLE',4),('DESCRIPTOR',2 if combined else 0)):
        assert re.search(r'#define ZEHNDER_READ_'+field+r'_CAPACITY '+str(value)+r'\b',defines)
    assert '#define ZEHNDER_RMI_READ_SESSION_CAPACITY 1' in defines
    cases=[f'version{i}' for i in range(5)]+['error','timeout']
    if combined: cases += [f'settings{i}' for i in range(5)]
    if controls: cases += ['command']
    if os.environ.get('R_ONLY'): cases=os.environ['R_ONLY'].split(',')
    for case in cases:
        env=['/usr/bin/env','R_CASE='+case,'ESPHOME_PREFDIR='+str(ROOT/'prefs'/name/case)]
        if combined: env.append('R_COMBINED=1')
        if versions_first: env.append('R_VERSIONS_FIRST=1')
        if controls: env.append('R_COMMANDS=1')
        run(name+'-'+case,[*env,ROOT/name/'.pioenvs'/name/'program'])

if __name__=='__main__':
    mode=os.environ.get('R_MODE','normal')
    compositions=[('alone',False),('versions-first',False),('settings-first',False),('versions-first',True),('settings-first',True)]
    if os.environ.get('R_SKIP_ALONE'): compositions=compositions[1:]
    if os.environ.get('R_COMPOSITION'):
        value=os.environ['R_COMPOSITION'];compositions=[(value.replace('-ui',''),value.endswith('-ui'))]
    for order,controls in compositions: compose(order,controls,mode)
    assert all(hashlib.sha256((SOURCE/name).read_bytes()).hexdigest()==pin for name,pin in pins.items())
    (OUT/'SOURCE-VERIFY.json').write_text(json.dumps(dict(original_source_files_unchanged=True,source_files=len(pins))))

for mode,flags in (('normal',[]),('asan',['-fsanitize=address,undefined','-fno-omit-frame-pointer']),
                  ('bounds',['-fsanitize=bounds','-fno-sanitize-recover=all','-D_GLIBCXX_ASSERTIONS'])):
    binary=ROOT/('version-format-'+mode)
    run('format-'+mode+'-compile',['g++','-std=c++20','-Wall','-Wextra',*flags,'-I'+str(SOURCE),SOURCE/'tests/version_format_checks.cpp','-o',binary])
    run('format-'+mode+'-run',[binary])

name='r-entity-free'
config=base(name,[])
config['zehnder_comfoair_rmi']=dict(id='comfoair_rmi',zehnder_id='comfoair')
groups=[dict(peer=1,operation='get',properties=[dict(profile=p,unit=u,subunit=1,property=v,cache=True)]) for p,u,v in
        [('comfoair',1,6),('comfoair',1,7),('comfoair',1,9),('comfoair',1,10),('common',2,5)]]
groups.append(dict(peer=1,operation='multi_get',properties=[dict(profile='comfoair',unit=26,subunit=1,property=4,cache=True,text_capacity=32)]))
config['zehnder_comfoair_read']=dict(id='reported_settings',rmi_id='comfoair_rmi',concurrency=1,groups=groups)
(ROOT/'version_guard_include.h').write_text('#include "esphome/components/zehnder_comfoair_read/reported_version_serving.h"\n')
config['esphome']['includes']=[str(ROOT/'version_guard_include.h')]
config['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda':r'''
using namespace zehnder_comfoair_q;using esphome::test_canbus::check;
auto &bus=*id(test_bus);auto &read=*id(reported_settings);
check(bus.sent.empty(),"entity-free selected reader has no automatic request");
check(!read.request({1,26,1,4},RmiGetType::ACTUAL) && bus.sent.empty(),"identity request cannot turn an explicit grouped TEXT selection into hidden grouped traffic");
check(read.request(5) && bus.sent.back().data[0]==2,"genuine explicit group-index API retains the admitted grouped TEXT operation");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{'A','B',0});
ZehnderComfoAirRead::Sample source;
check(read.copy_reported({1,26,1,4},source) && source.representation==Representation::TEXT && source.text_length==2 && source.length==3 &&
      source.encoded[0]=='A' && source.encoded[1]=='B' && source.encoded[2]==0,"selected grouped TEXT raw copy remains exact and separate");
check(read.request({1,1,1,6},RmiGetType::ACTUAL) && bus.sent.back().data[0]==1,"identity request resolves selected SINGLE VERSION without entities");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{1,0,0,1});
check(read.copy_reported({1,1,1,6},source) && source.value.raw==0x01000001 && source.representation==Representation::VERSION && source.length==4,
      "entity-free exact VERSION value above float precision remains available");
struct Publisher {unsigned calls=0;void publish_state(const std::string &) {++calls;}} publisher;
check(!serve_reported_version(&read,0,source.commit_id,{1,1,1,6},&publisher) && publisher.calls==0,"unexposed selected cache cannot be served by optional text publisher");
const auto count=bus.sent.size();ZehnderComfoAirRead::Descriptor descriptor;
check(!read.request({1,1,1,6},RmiGetType::RANGE) && !read.copy_descriptor({1,1,1,6},RmiGetType::RANGE,descriptor) && bus.sent.size()==count,
      "unselected read part never infers another group or invents ACTUAL/descriptor authority");
std::exit(esphome::test_canbus::failures?1:0);
'''}])]
path=ROOT/(name+'.yaml');path.write_text(yaml.safe_dump(config,sort_keys=False))
run(name+'-schema',[sys.executable,'-B','-m','esphome','config',path])
run(name+'-compile',[sys.executable,'-B','-m','esphome','compile',path])
defines=(ROOT/name/'src/esphome/core/defines.h').read_text();assert 'USE_TEXT_SENSOR' not in defines and 'USE_SENSOR\n' not in defines
run(name+'-run',[ROOT/name/'.pioenvs'/name/'program'])

for disabled in (False,True):
    name='r-disabled-id' if disabled else 'r-empty-id'
    config=dict(esphome=dict(name=name,build_path=str(ROOT/name)),host={},logger={},
        external_components=[dict(source=dict(type='local',path=str(SOURCE/'components')))],
        zehnder_comfoair_read=dict(id='reported_settings',concurrency=0,groups=[dict(enabled=False)] if disabled else []))
    config['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda': '''
using namespace zehnder_comfoair_q;ZehnderComfoAirRead::Sample source;ZehnderComfoAirRead::Descriptor descriptor;RmiOutcome outcome;
if(id(reported_settings).is_failed() || id(reported_settings).request({1,1,1,6},RmiGetType::ACTUAL) ||
   id(reported_settings).copy_reported({1,1,1,6},source) || id(reported_settings).copy_descriptor({1,1,1,6},RmiGetType::RANGE,descriptor) ||
   id(reported_settings).copy_outcome({1,1,1,6},RmiGetType::ACTUAL,outcome)) std::exit(1);
std::puts("PASS: empty/disabled reader identity API retains absence without root, owner or execution buffers");std::exit(0);
'''}])]
    path=ROOT/(name+'.yaml');path.write_text(yaml.safe_dump(config,sort_keys=False))
    run(name+'-schema',[sys.executable,'-B','-m','esphome','config',path])
    run(name+'-compile',[sys.executable,'-B','-m','esphome','compile',path])
    defines=(ROOT/name/'src/esphome/core/defines.h').read_text();assert 'USE_ZEHNDER_COMFOAIR_RMI_OWNER' not in defines and 'ZEHNDER_RMI_SESSION_CAPACITY' not in defines
    run(name+'-run',[ROOT/name/'.pioenvs'/name/'program'])

# Actual compiler denial, not a test-only grant or a VERSION batching experiment.
import importlib.util
spec=importlib.util.spec_from_file_location('read_codegen',SOURCE/'components/zehnder_comfoair_read/read_codegen.py')
compiler=importlib.util.module_from_spec(spec);spec.loader.exec_module(compiler)
for row in json.loads((SOURCE/'components/zehnder_comfoair_read/read_definitions.json').read_text())['properties']:
    if row['type']!='cn_version': continue
    try: compiler.compile_reads([dict(peer=1,operation='multi_get',properties=[dict(profile=row['profile'],unit=row['unit'],subunit=1,property=row['property'],cache=True)])],1)
    except ValueError as error: assert 'multi-GET permission' in str(error)
    else: raise AssertionError('VERSION multi-GET permission fabricated')
print('PASS: all five VERSION multi-GET selections remain denied; no request made')

name='r-settings-only'
config=base(name,[])
original=(SOURCE/'packages/reported-settings.yml').read_text();counter=[0]
def ident(match):
    i=counter[0];counter[0]+=1
    return match.group(0)+f'\n    id: settings_button{i}'
fixture=re.sub(r'^    name: (?:Read|Show).*$',ident,original,flags=re.M)
assert counter[0]==7 and re.sub(r'\n    id: settings_button[0-6]','',fixture)==original
(ROOT/'settings_fixture.yml').write_text(fixture)
config['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda': '''
using namespace zehnder_comfoair_q;using esphome::test_canbus::check;
auto &bus=*id(test_bus);auto &reader=*id(reported_settings);
check(bus.sent.empty(),"omitted VERSION package adds no default requests");
id(settings_button0).press();bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{150,0});
ZehnderComfoAirRead::Sample source;
check(reader.copy_reported({1,28,1,3},source) && source.value.raw==150 && id(filter_lifetime_reported).state==150,
      "original settings package works independently after identity migration");
const auto commit=source.commit_id;
id(settings_button3).press();bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{150,0,0,0,244,1,1,0});
id(settings_button4).press();bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{150,0,0,0,244,1,1,0});
ZehnderComfoAirRead::Descriptor range,step;
check(reader.copy_descriptor({1,28,1,3},RmiGetType::RANGE,range) && reader.copy_descriptor({1,28,1,3},RmiGetType::STEP,step) &&
      range.maximum.raw==500 && step.step.raw==1 && reader.copy_reported({1,28,1,3},source) && source.commit_id==commit,
      "independent identity ACTUAL/RANGE/STEP results preserve original source authority");
check(!reader.request({1,1,1,6},RmiGetType::ACTUAL) && bus.sent.size()==3,"unselected VERSION identity has no added storage or traffic");
std::exit(esphome::test_canbus::failures?1:0);
'''}])]
path=ROOT/(name+'.yaml');path.write_text(yaml.safe_dump(config,sort_keys=False)+'\npackages:\n  settings: !include '+str(ROOT/'settings_fixture.yml')+'\n')
run(name+'-schema',[sys.executable,'-B','-m','esphome','config',path])
run(name+'-compile',[sys.executable,'-B','-m','esphome','compile',path])
defines=(ROOT/name/'src/esphome/core/defines.h').read_text()
assert '#define ZEHNDER_READ_SELECTION_CAPACITY 5' in defines and '#define ZEHNDER_READ_CACHE_CAPACITY 3' in defines and '#define ZEHNDER_READ_SAMPLE_CAPACITY 2' in defines
assert 'USE_TEXT_SENSOR' not in defines
run(name+'-run',[ROOT/name/'.pioenvs'/name/'program'])
run('one-owner-source-contract',[sys.executable,'-B',SOURCE/'tests/test_rmi_owner_source.py'])
