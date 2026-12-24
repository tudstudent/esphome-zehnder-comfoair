from pathlib import Path
import os,sys,json,subprocess,copy,importlib.metadata
import yaml
SOURCE=Path(__file__).resolve().parents[1]; ROOT=SOURCE/'tests/.esphome/timer-normal'; ROOT.mkdir(parents=True,exist_ok=True); OUT=ROOT/'evidence'; OUT.mkdir(exist_ok=True)
assert os.geteuid()==1000 and sys.version_info[:2]==(3,13) and importlib.metadata.version('esphome')=='2026.10.1'
assert len(Path('/proc/net/route').read_text().splitlines())==1
os.environ.update(PYTHONDONTWRITEBYTECODE='1',ESPHOME_DEFAULT_COMPILE_PROCESS_LIMIT='1',XDG_CACHE_HOME=str(ROOT/'cache'),ESPHOME_DATA_DIR=str(ROOT/'data'))
results=[]
def run(label,argv,expected=0):
    with (OUT/(label+'.log')).open('wb') as stream: result=subprocess.run([str(x) for x in argv],stdout=stream,stderr=subprocess.STDOUT)
    results.append(dict(label=label,argv=[str(x) for x in argv],exit=result.returncode,expected=expected))
    (OUT/'RESULTS.json').write_text(json.dumps(results,indent=2)); print(label,result.returncode,flush=True)
    if result.returncode!=expected:
        print((OUT/(label+'.log')).read_text()[-16000:]);raise SystemExit(1)

name='t-real-ui-normal'
config=dict(esphome=dict(name=name,build_path=str(ROOT/name)),host={},logger=dict(level='DEBUG'),
    external_components=[dict(source=dict(type='local',path=str(SOURCE/'components'))),dict(source=dict(type='local',path=str(SOURCE/'tests/components')))],
    canbus=[dict(platform='test_canbus',id='test_bus',can_id=0,bit_rate='50kbps')],
    zehnder_comfoair_q=dict(id='comfoair',canbus_id='test_bus',request_ids=[],request_interval='never',
        pdo_selection=[dict(endpoint=81,receive='wildcard',cache=True,expose=False)],
        on_frame=yaml.safe_load((SOURCE/'packages/canbus.yml').read_text())['zehnder_comfoair_q']['on_frame']),
    text_sensor=[dict(platform='template',id=key,update_interval='never') for key in ('fan_level','temperature_profile','operating_mode')],
    sensor=[dict(platform='template',id=key,update_interval='never') for key in ('fan_level_raw','extract_air_temp')])
config['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda': '''
using namespace zehnder_comfoair_q; using esphome::test_canbus::check;
check(id(test_bus).sent.empty(), "all actual timer/SET/Auto/fan/climate packages have no startup control write");
check(!id(comfoair_commands).is_failed() && !id(comfoair_rmi).is_failed(), "single owner and actual selected timer/program configuration ready");
auto result=id(comfoair_commands).submit_timer("away",TimerArguments::enable(0,0xffffffff),ExplicitCommandIntent::user_action());
check(result.accepted() && id(test_bus).sent.size()==2,"ordinary Away WIRE1/11 ACTION uses exactly two frames");
id(test_bus).receive_frame(make_rmi_response_expectation(id(test_bus).sent.back().can_id),{});
CommandSnapshot snapshot;
check(id(comfoair_commands).copy_requested("away",snapshot) && snapshot.phase==CommandPhase::ACKNOWLEDGED &&
      snapshot.admission==CommandAdmission::ALLOW_SERVER_CHECK_REQUIRED && snapshot.obligation==ServerObligation::MODULE_READY &&
      snapshot.outcome.origin==RmiOutcomeOrigin::REMOTE,"actual timer result copies explicit server obligation and empty ACK, never APPLIED");
check(!id(comfoair_commands).copy_outcome(result.handle,snapshot),"configured real timer UI consumer releases result credit");
std::exit(esphome::test_canbus::failures?1:0);
'''}])]

BASE_CONFIG=copy.deepcopy(config)

import re
name='t-full-normal'
config['esphome'].update(name=name,build_path=str(ROOT/name),includes=[str(SOURCE/'tests/timer_ui_helpers.h')])
mode=os.environ.get('T_MODE','normal')
config['esphome']['build_flags']={'normal':[],'asan':['-fsanitize=address,undefined','-fno-omit-frame-pointer'],
    'bounds':['-fsanitize=bounds','-fno-sanitize-recover=all','-D_GLIBCXX_ASSERTIONS']}[mode]
os.environ.update(ASAN_OPTIONS='halt_on_error=1:detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
config['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda':(SOURCE/'tests/timer_ui_checks.cpp').read_text()}])]
config['zehnder_comfoair_command']=dict(on_program_outcome=[dict(then=[{'lambda': '''
if (id(comfoair_commands).copy_program(handle,t_test::result)) {t_test::result_seen=true;++t_test::result_count;}
'''}])])
button=(SOURCE/'packages/button.yml').read_text()
counter=[0]
def ident(match):
    i=counter[0];counter[0]+=1
    return match.group(0)+f'\n    id: test_button{i}'
button=re.sub(r'^    name:.*$',ident,button,flags=re.M)
assert counter[0]==9
assert re.sub(r'\n    id: test_button[0-8]','',button)==(SOURCE/'packages/button.yml').read_text()
(ROOT/'fixture_button.yml').write_text(button)
packages=('select.yml','switch.yml','fixture_button.yml','fan.yml','climate.yml','filter_lifetime.yml','temperature_profile_mode.yml','reported-settings.yml')
path=ROOT/(name+'.yaml')
path.write_text(yaml.safe_dump(config,sort_keys=False)+'\npackages:\n'+''.join(
    f'  p{i}: !include {(ROOT/package) if package=="fixture_button.yml" else SOURCE/"packages"/package}\n' for i,package in enumerate(packages)))
run(name+'-schema',[sys.executable,'-B','-m','esphome','config',path])
run(name+'-compile',[sys.executable,'-B','-m','esphome','compile',path])
program=ROOT/name/'.pioenvs'/name/'program'
cases=['boot',*[f'button{i}' for i in range(9)],*[f'balance{i}' for i in range(3)],'fan_select','profile_select',
    'manual','away_on','away_off','fan_equal','fan_off','fan_speed','fan_missing','auto','auto_skip','auto_repeat','stop',
    *[f'set{i}' for i in range(5)],'climate_heat','climate_cool','climate_idle','save_restore','restore']
if os.environ.get('T_ONLY'): cases=os.environ['T_ONLY'].split(',')
for case in cases:
    run(name+'-'+case,['/usr/bin/env','T_CASE='+case,'ESPHOME_PREFDIR='+str(ROOT/'prefs'/('save_restore' if case=='restore' else case)),program])

base=copy.deepcopy(BASE_CONFIG)
del base['text_sensor'],base['sensor']
base['zehnder_comfoair_rmi']=dict(id='comfoair_rmi',zehnder_id='comfoair')
base['zehnder_comfoair_command']=dict(id='commands',rmi_id='comfoair_rmi',concurrency=3,outcome_capacity=7,
    properties=dict(filter=dict(profile='comfoair',peer=1,unit=28,subunit=1,property=3)),
    timers={key:dict(profile='comfoair',peer=1,subunit=sub,index=index) for key,sub,index in
        [('fan',1,1),('boost',1,6),('manual',8,1),('profile',3,1),('away',1,11),('bypass',2,1),('supply',6,1),('extract',7,1)]},
    programs=dict(auto=dict(kind='auto',boost='boost',manual='manual',fan='fan'),balance=dict(kind='balance',supply='supply',extract='extract')))
base['zehnder_comfoair_read']=dict(id='reader',rmi_id='comfoair_rmi',concurrency=1,groups=[dict(peer=1,properties=[dict(profile='comfoair',unit=28,subunit=1,property=3,cache=True)]),
    dict(peer=1,properties=[dict(profile='comfoair',unit=28,subunit=1,property=3,read_part='range',cache=True)])])
name='t-headless-normal'
base['esphome'].update(name=name,build_path=str(ROOT/name))
base['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda':r'''
using namespace zehnder_comfoair_q;using esphome::test_canbus::check;
auto &bus=*id(test_bus);auto &client=*id(commands);
const std::string test=std::getenv("T_CASE");
const auto intent=ExplicitCommandIntent::user_action();
check(bus.sent.empty(),"headless selected command/read owner never initiates traffic at boot");
ProgramSnapshot program;CommandSnapshot snapshot;
if(test=="partial_first" || test=="partial_second") {
    bus.fail_at_send=test=="partial_first"?1:2;
    const auto result=commands.submit_balance("balance",1,intent);
    check(result.accepted(),"both balance starts admitted/reserved before any physical transmission");
    check(commands.copy_program(result.handle,program) && program.partial && program.failure==CommandSubmitStatus::TRANSPORT_ERROR && program.dispatch_closed,
          "normal partial transport failure is explicit, never rollback or APPLIED");
    if(test=="partial_first") {
        check(bus.sent.size()==2 && program.complete && program.children[0].command.attempted &&
              program.children[1].state==ProgramChildState::NOT_ATTEMPTED && !program.children[1].command.attempted,
              "failure in first child stops unsent partner after reserved preflight");
    } else {
        check(bus.sent.size()==3 && !program.complete && program.children[0].state==ProgramChildState::PENDING && program.children[1].command.attempted,
              "already-sent first child remains independently observable after partner transport failure");
        bus.receive_frame(make_rmi_response_expectation(bus.sent[1].can_id),{});
    }
    check(commands.consume_program(result.handle,program) && program.complete,"custom caller consumes complete retained partial child ledger");
} else if(test=="busy_pair") {
    auto a=commands.submit_timer("boost",TimerArguments::enable(3,900),intent);
    auto b=commands.submit_timer("profile",TimerArguments::enable(2,0xffffffff),intent);
    check(a.accepted() && b.accepted(),"two ordinary explicit timer requests use concrete owner capacity");
    const auto before=bus.sent.size();
    auto pair=commands.submit_balance("balance",0,intent);
    check(pair.status==CommandSubmitStatus::BUSY && bus.sent.size()==before,"cannot reserve both starts: neither balance child is sent");
    check(commands.consume_program(pair.handle,program) && program.failure==CommandSubmitStatus::BUSY && !program.partial &&
          program.children[0].state==ProgramChildState::NOT_ATTEMPTED && program.children[1].state==ProgramChildState::NOT_ATTEMPTED,
          "failed preflight retains truthful unsent children without changing requested history");
    check(commands.copy_requested("boost",snapshot) && snapshot.pending,"unrelated sent request remains observable");
} else if(test=="auto_stop") {
    auto result=commands.begin_auto("auto",intent);
    check(result.accepted() && commands.skip_auto(result.handle,0) && commands.auto_step(result.handle,1),"fixed Auto token reserves all five credits before normal stages");
    const auto before=bus.sent.size();
    check(commands.stop_program(result.handle) && bus.sent.size()==before,"stop closes original context without compensating device writes");
    check(commands.copy_program(result.handle,program) && !program.complete && program.children[0].state==ProgramChildState::SKIPPED &&
          program.children[1].state==ProgramChildState::PENDING && program.children[2].state==ProgramChildState::NOT_ATTEMPTED,
          "condition-skip, in-flight and stopped-unsent children remain distinct");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{});
    check(commands.consume_program(result.handle,program) && program.partial && program.failure==CommandSubmitStatus::STOPPED,"in-flight child completion remains owned after stop");
} else if(test=="invalid_stage") {
    auto result=client.begin_auto("auto",intent);
    check(result.accepted() && !client.auto_pair(result.handle) && bus.sent.empty(),"structured out-of-order stage rejects without transmission");
    check(client.consume_program(result.handle,program) && program.failure==CommandSubmitStatus::INVALID_ARGUMENT && program.complete &&
          program.children[0].state==ProgramChildState::NOT_ATTEMPTED,"local stage admission failure closes context and releases unused reserved credits");
} else if(test=="timer11" || test=="timer1e" || test=="timer29") {
    const uint8_t code=test=="timer11"?0x11:test=="timer1e"?0x1e:0x29;
    auto result=commands.submit_timer("away",TimerArguments::enable(0,0xffffffff),intent);
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id)|(1u<<15),{code});
    check(result.accepted() && commands.consume_outcome(result.handle,snapshot) && snapshot.phase==CommandPhase::SERVER_ERROR &&
          snapshot.outcome.origin==RmiOutcomeOrigin::REMOTE && snapshot.outcome.error_code==code && snapshot.operation_pre_mutation_rejected==(code==0x11),
          "only actual remote timer0x11 has exact-operation pre-mutation qualification; other failures remain unknown");
    if(code==0x11) {
        auto property=commands.submit("filter",CommandValue::u16(180),intent);
        bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id)|(1u<<15),{0x11});
        check(property.accepted() && commands.consume_outcome(property.handle,snapshot) && !snapshot.operation_pre_mutation_rejected,
              "same remote code for property SET has no timer-specific no-mutation qualification");
    }
} else if(test=="source_isolation") {
    check(id(reader).request(0),"independent ACTUAL read starts");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{150,0});
    ZehnderComfoAirRead::Sample source;check(id(reader).copy_reported(0,source) && source.value.raw==150,"exact source seeded independently");
    const auto commit=source.commit_id;
    check(id(reader).request(1),"independent RANGE read starts");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{150,0,0,0,244,1,1,0});
    auto timer=commands.submit_timer("away",TimerArguments::enable(0,0xffffffff),intent);
    const auto timer_reply=make_rmi_response_expectation(bus.sent.back().can_id);
    auto property=commands.submit("filter",CommandValue::u16(300),intent);
    const auto property_reply=make_rmi_response_expectation(bus.sent.back().can_id);
    check(timer.accepted() && property.accepted(),"explicit TIMER and PROPERTY targets share one owner without identity collision");
    bus.receive_frame(timer_reply,{});bus.receive_frame(property_reply,{});
    check(commands.consume_outcome(timer.handle,snapshot) && snapshot.target.kind==CommandTargetKind::TIMER,"timer completion stays command-owned");
    check(commands.consume_outcome(property.handle,snapshot) && snapshot.target.kind==CommandTargetKind::PROPERTY,"property completion retains distinct target kind");
    ZehnderComfoAirRead::Descriptor descriptor;
    check(id(reader).copy_reported(0,source) && source.value.raw==150 && source.commit_id==commit &&
          id(reader).copy_descriptor(1,descriptor) && descriptor.maximum.raw==500,"timer/SET ACK cannot modify ACTUAL or descriptor authority");
}
check(bus.requests.empty(),"no mutating timer read, implicit GET, retry or rollback");
std::exit(esphome::test_canbus::failures?1:0);
'''}])]
base['esphome']['on_boot'][0]['then'][0]['lambda']=base['esphome']['on_boot'][0]['then'][0]['lambda'].replace('commands.','client.')
path=ROOT/(name+'.yaml');path.write_text(yaml.safe_dump(base,sort_keys=False))
if not os.environ.get('T_COMPOSITIONS_ONLY'):
    run(name+'-schema',[sys.executable,'-B','-m','esphome','config',path])
    run(name+'-compile',[sys.executable,'-B','-m','esphome','compile',path])
    for case in ('partial_first','partial_second','busy_pair','auto_stop','invalid_stage','timer11','timer1e','timer29','source_isolation'):
        run(name+'-'+case,['/usr/bin/env','T_CASE='+case,'ESPHOME_PREFDIR='+str(ROOT/'prefs'/case),ROOT/name/'.pioenvs'/name/'program'])

for kind in ('none','command_only','read_only','rootless','neither'):
    if os.environ.get('T_COMPOSITIONS_ONLY') and kind not in os.environ['T_COMPOSITIONS_ONLY'].split(','): continue
    fixture=copy.deepcopy(base); label='t-'+kind.replace('_','-')
    fixture['esphome'].update(name=label,build_path=str(ROOT/label))
    if kind=='command_only': del fixture['zehnder_comfoair_read']
    elif kind=='read_only': del fixture['zehnder_comfoair_command']
    elif kind=='neither': del fixture['zehnder_comfoair_command'],fixture['zehnder_comfoair_read'],fixture['zehnder_comfoair_rmi']
    else:
        del fixture['zehnder_comfoair_rmi']
        fixture['zehnder_comfoair_command']=dict(id='commands',concurrency=0,outcome_capacity=0,properties={},timers={},programs={})
        fixture['zehnder_comfoair_read']=dict(id='reader',concurrency=0,groups=[])
        if kind=='rootless': del fixture['zehnder_comfoair_q'],fixture['canbus']
    code='''using namespace zehnder_comfoair_q; using esphome::test_canbus::check;
'''
    if kind=='neither': code+='check(id(test_bus).sent.empty(),"omitted clients have no execution state or traffic");'
    elif kind in ('none','rootless'):
        code+='''CommandSnapshot snapshot;ProgramSnapshot program;
check(!id(commands).is_failed() && id(commands).begin_auto("auto",ExplicitCommandIntent::user_action()).status==CommandSubmitStatus::NO_SELECTION &&
      !id(commands).copy_program(1,program) && !id(commands).copy_requested("away",snapshot),"selected-none program/command IDs retain absence APIs with no execution owner");
'''
    elif kind=='command_only':
        code+='''auto result=id(commands).submit_timer("away",TimerArguments::enable(0,0xffffffff),ExplicitCommandIntent::user_action());
check(result.accepted() && id(test_bus).sent.size()==2,"command-only selected ACTION needs no read arena");
id(test_bus).receive_frame(make_rmi_response_expectation(id(test_bus).sent.back().can_id),{});
CommandSnapshot snapshot;check(id(commands).consume_outcome(result.handle,snapshot),"headless command-only consumer releases its result");
'''
    else:
        code+='''check(id(reader).request(0),"read-only owner has no legacy lane or timer allocation");
id(test_bus).receive_frame(make_rmi_response_expectation(id(test_bus).sent.back().can_id),{150,0});
ZehnderComfoAirRead::Sample sample;check(id(reader).copy_reported(0,sample) && sample.value.raw==150,"read-only exact source behavior preserved");
'''
    code+='std::exit(esphome::test_canbus::failures?1:0);'
    if kind=='rootless':
        code=code.replace('using esphome::test_canbus::check;','int failures=0;auto check=[&](bool ok,const char *label) {std::printf("%s: %s\\n",ok?"PASS":"FAIL",label);failures+=!ok;};')
        code=code.replace('esphome::test_canbus::failures','failures')
    fixture['esphome']['on_boot']=[dict(priority=-100,then=[{'lambda':code}])]
    path=ROOT/(label+'.yaml');path.write_text(yaml.safe_dump(fixture,sort_keys=False))
    run(label+'-schema',[sys.executable,'-B','-m','esphome','config',path])
    run(label+'-compile',[sys.executable,'-B','-m','esphome','compile',path])
    defines=(ROOT/label/'src/esphome/core/defines.h').read_text()
    assert ('USE_ZEHNDER_COMFOAIR_RMI_OWNER' in defines)==(kind in ('command_only','read_only'))
    run(label+'-run',[ROOT/label/'.pioenvs'/label/'program'])

os.environ.update(ASAN_OPTIONS='halt_on_error=1:detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
run('compiler-version',['g++','--version'])
for name in ('test_command_configuration.py','test_timer_configuration.py','test_outcome_origin.py','test_rmi_owner_source.py','test_listener_source_contract.py'):
    run(name,[sys.executable,'-B',SOURCE/'tests'/name])
for mode,flags in (('normal',[]),('asan',['-fsanitize=address,undefined','-fno-omit-frame-pointer']),
    ('bounds',['-fsanitize=bounds','-fno-sanitize-recover=all','-D_GLIBCXX_ASSERTIONS'])):
    program=ROOT/('timer-typed-'+mode)
    run('timer-typed-'+mode+'-compile',['g++','-std=c++20','-Wall','-Wextra',*flags,'-I'+str(SOURCE),SOURCE/'tests/timer_command_checks.cpp','-o',program])
    run('timer-typed-'+mode+'-run',[program])
program=ROOT/'set-typed'
run('set-typed-compile',['g++','-std=c++20','-I'+str(SOURCE),SOURCE/'tests/command_value_checks.cpp','-o',program])
run('set-typed-run',[program])

cases={}
fixture=copy.deepcopy(BASE_CONFIG);fixture['esphome']['on_boot']=[dict(then=[{'lambda':'std::exit(0);'}])]
fixture['zehnder_comfoair_rmi']=dict(id='comfoair_rmi',zehnder_id='comfoair');cases['unused-owner']=(fixture,'no active read or command')
fixture=copy.deepcopy(BASE_CONFIG);fixture['esphome']['on_boot']=[dict(then=[{'lambda':'std::exit(0);'}])]
fixture['zehnder_comfoair_command']=dict(id='commands',timers=dict(away=dict(profile='comfoair',peer=1,subunit=1,index=11)))
cases['missing-parent']=(fixture,'requires canonical rmi_id')
for label,(fixture,diagnostic) in cases.items():
    path=ROOT/(label+'.yaml');path.write_text(yaml.safe_dump(fixture,sort_keys=False))
    run(label,[sys.executable,'-B','-m','esphome','config',path],2)
    assert diagnostic in (OUT/(label+'.log')).read_text()
fixture=copy.deepcopy(BASE_CONFIG);fixture['esphome']['on_boot']=[dict(then=[{'lambda':'std::exit(0);'}])]
fixture['zehnder_comfoair_command']=dict(concurrency=2,outcome_capacity=7)
path=ROOT/'fan-burst-too-small.yaml';path.write_text(yaml.safe_dump(fixture,sort_keys=False)+'\npackages:\n'+''.join(
    f'  p{i}: !include {SOURCE/"packages"/name}\n' for i,name in enumerate(('select.yml','switch.yml','fan.yml'))))
run('fan-burst-too-small',[sys.executable,'-B','-m','esphome','config',path],2)
assert 'three command starts' in (OUT/'fan-burst-too-small.log').read_text()
fixture['zehnder_comfoair_command']=dict(concurrency=3,outcome_capacity=7)
fixture['zehnder_comfoair_read']=dict(id='reader',rmi_id='comfoair_rmi',concurrency=2,groups=[dict(peer=1,properties=[dict(profile='comfoair',unit=28,subunit=1,property=3)]),
    dict(peer=1,properties=[dict(profile='comfoair',unit=29,subunit=1,property=4)])])
path=ROOT/'shared-overcapacity.yaml';path.write_text(yaml.safe_dump(fixture,sort_keys=False)+'\npackages:\n'+''.join(
    f'  p{i}: !include {SOURCE/"packages"/name}\n' for i,name in enumerate(('select.yml','switch.yml','fan.yml'))))
run('shared-overcapacity',[sys.executable,'-B','-m','esphome','config',path],2)
assert 'no silent clamp' in (OUT/'shared-overcapacity.log').read_text()

fixture=copy.deepcopy(BASE_CONFIG);fixture['esphome']['on_boot']=[dict(then=[{'lambda':'std::exit(0);'}])]
fixture['zehnder_comfoair_rmi']=dict(id='comfoair_rmi',zehnder_id='comfoair')
fixture['zehnder_comfoair_command']=dict(id='commands',rmi_id='comfoair_rmi',concurrency=2,outcome_capacity=5,
    timers={key:dict(profile='comfoair',peer=1,subunit=sub,index=index) for key,sub,index in [('boost',1,6),('manual',8,1),('fan',1,1)]},
    programs=dict(auto=dict(kind='auto',boost='boost',manual='manual',fan='fan')))
fixture['output']=[dict(platform='template',id='aux_output',type='float',write_action=[{'lambda':'(void)x;'}])]
fixture['fan']=[dict(platform='speed',id='auxiliary_fan',output='aux_output',speed_count=3)]
path=ROOT/'unrelated-fan.yaml';path.write_text(yaml.safe_dump(fixture,sort_keys=False))
run('unrelated-fan-no-extra-burst',[sys.executable,'-B','-m','esphome','config',path])
