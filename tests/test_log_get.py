"""Explicit conditional LOG property GET on the real shared owner/reader/store."""
import importlib.util
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('bitmap_test_support', ROOT/'tests/test_error_bitmap.py')
support = importlib.util.module_from_spec(spec)
spec.loader.exec_module(support)
support.BUILD = ROOT/'tests/.esphome'/('log-get-'+support.MODE)
BUILD = support.BUILD
command = support.command

def prop(**changes):
    return dict(dict(profile='common',unit=0x29,subunit=1,property=1,cache=True,expose=False), **changes)

GROUPS = [dict(peer=1,operation='get',properties=[prop(expose=True)]),
          dict(peer=2,operation='get',properties=[prop()]),
          dict(peer=3,operation='get',properties=[prop(cache=False)])]

def plan_checks():
    compiler = support.compiler()
    plan = compiler.compile_reads(GROUPS,2)
    assert all(s['obligation']=='SERVER_LOOKUP_REQUIRED' and s['selector']==1 for s in plan['selections'])
    assert plan['capacities']['cache']==2 and plan['capacities']['sample']==1
    cases = [dict(peer=1,operation='get',properties=[prop(read_part='range')]),
             dict(peer=1,operation='get',properties=[prop(read_part='step')]),
             dict(peer=1,operation='multi_get',properties=[prop()]),
             dict(peer=1,properties=[prop(profile='comfoair')]),
             dict(peer=1,properties=[prop(subunit=0)]),
             dict(peer=1,properties=[prop(property=2)]),
             dict(peer=1,properties=[prop(unit=29)]),
             dict(peer=1,properties=[prop(read_constructor='client:u29-get1')]),
             dict(peer=1,properties=[prop(read_constructor='client:u29-getlogentry')]),
             dict(peer=1,properties=[prop(peer_query=0)]),
             dict(peer=1,operation='set',properties=[prop()]),
             dict(peer=1,operation='get',properties=[prop(unit=0x1B,property=2)]),
             dict(peer=1,operation='get',properties=[prop(unit=0x29,property=0x80)]),
             dict(peer=1,operation='get',properties=[prop(unit=0x29,property=0x81)])]
    for case in cases:
        try: compiler.compile_reads([case],1)
        except ValueError: pass
        else: raise AssertionError(f'unsupported selection admitted: {case}')
    catalogue = json.loads((ROOT/'components/zehnder_comfoair_read/read_definitions.json').read_text())
    fact = next(f for f in catalogue['properties'] if f['profile']=='common' and f['unit']==41 and f['property']==1)
    assert fact['presence']['kind']=='conditional' and fact['presence']['gate']=='logging-status-enabled'
    caller = next(c for c in catalogue['read_constructors'] if c['key']=='client:u29-get1')
    assert caller['send_authorized'] and caller['constructor_selectable'] is False
    print('PASS: narrow declared LOG schema/selection policy; unsupported constructors stay denied')

def pure():
    binary = BUILD/'log-get-store-checks'
    command('log-pure-compile',['g++','-std=c++17','-Wall','-Wextra','-Werror',*support.FLAGS,
        '-I',ROOT,ROOT/'tests/log_get_store_checks.cpp','-o',binary])
    command('log-pure-execute',[binary])

def native():
    code = ('log_get_test::run(*id(q_errors), *id(test_bus)); '
            'esphome::test_canbus::check(id(log_notifications)==2,"only exposed cached successes notify, never errors/uncached/unexposed"); '
            'std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);')
    callback = [{'then':[{'lambda':
        'zehnder_comfoair_q::ZehnderComfoAirRead::Sample s; '
        'esphome::test_canbus::check(id(q_errors)->copy_for_serve(index,commit_id,s) && s.present && s.length==1, '
        '"callback sees complete selected source"); ++id(log_notifications);'}]}]
    globals_config = [dict(id='log_notifications',type='int',restore_value=False,initial_value='0')]
    path = support.base_config('log-get',GROUPS,2,code,include_checks=False,
                               on_reported=callback,globals_config=globals_config)
    import yaml
    config = yaml.safe_load(path.read_text())
    config['esphome']['includes'] = [str(ROOT/'tests/log_get_checks.h')]
    path.write_text(yaml.safe_dump(config,sort_keys=False,width=100000))
    command('log-native-compile',[sys.executable,'-B','-m','esphome','compile',path])
    support.generated('log-get',support.compiler().compile_reads(GROUPS,2),composition=True,callback=1)
    main = (BUILD/'log-get/src/main.cpp').read_text()
    assert main.count('ReadObligation::SERVER_LOOKUP_REQUIRED') >= 3
    command('log-native-execute',[BUILD/'log-get/.pioenvs/log-get/program'],30)

if __name__ == '__main__':
    BUILD.mkdir(parents=True,exist_ok=True)
    plan_checks(); pure(); native()
