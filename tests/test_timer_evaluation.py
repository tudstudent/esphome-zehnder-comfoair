"""Explicit mutating timer evaluation; only the physical CAN bus is a test double."""
import copy
import importlib.util
import json
from pathlib import Path
import sys
import yaml
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('timer_support',ROOT/'tests/test_error_bitmap.py')
support=importlib.util.module_from_spec(spec);spec.loader.exec_module(support)
support.BUILD=ROOT/'tests/.esphome'/('timer-evaluation-'+support.MODE)
BUILD=support.BUILD
command=support.command
def group(**changes):
    return dict(dict(operation='timer_evaluation',profile='comfoair',peer=1,subunit=9,index=2,cache=True,expose=False),**changes)
GROUPS=[group(),group(peer=2,subunit=1,index=11,expose=True),group(subunit=10,index=1,cache=False)]
DENIED={
    'client:unit29-getcount':(41,128,4), 'client:unit29-getentry':(41,129,None)}
def plan_checks():
    compiler=support.compiler();plan=compiler.compile_reads(GROUPS,2)
    cap=plan['capacities']
    assert cap['timer_evaluation']==2 and cap['timer_evaluation_bytes']==14
    assert cap['request']==4 and cap['reply']==14 and cap['value']==5 and cap['cache']==0
    for sub,max_index in enumerate([11,1,1,1,1,1,1,1,2,1],1):
        compiler.compile_reads([group(subunit=sub,index=max_index)],1)
    bad=[group(index=255),group(index=0),group(subunit=11),group(subunit=0),group(peer=0),group(peer=64),
         group(index=True),group(index=3),group(profile='common'),group(opcode=131),group(intent=True),
         group(read_part='actual'),group(properties=[]),group(read_constructor='client:unit15-gettimerentry'),
         group(cache=False,expose=True)]
    for case in bad:
        try:compiler.compile_reads([case],1)
        except ValueError:pass
        else:raise AssertionError(f'unsupported timer selection admitted: {case}')
    catalogue=json.loads((ROOT/'components/zehnder_comfoair_read/read_definitions.json').read_text())
    rows={r['key']:r for r in catalogue['read_constructors']}
    for key,action in [('client:u18-getpowersensor','power_request'),('client:u24-getperipherals','peripheral_request'),
        ('client:u1b-getrf80','rf_request'),('client:u1b-getrf81','rf_transition'),
        ('client:u1c-getfilter80','filter_mode1_action'),('client:u1c-getfilter81','filter_mode2_action1'),
        ('client:u1c-getfilter83','filter_request'),('client:u2a-get81','telemetry_action')]:
        assert rows[key]['send_authorized'] and rows[key]['constructor_selectable'] is False
        assert rows[key]['shared_command_action']==action and rows[key]['project_activation']=='EXPLICIT_UNKNOWN_EFFECTS_ACK'
    for key,(unit,opcode,bound) in DENIED.items():
        row=rows[key]
        assert row['unit']==unit and row['opcode']==opcode and row['send_authorized'] is True
        assert row['safety']=='mutating' and row['effect'] and row['project_activation']=='EXPLICIT_MARKER_WRITE_ACK_SERVER_LOOKUP_REQUIRED' and row['gate']
        result=row['result_contract']
        assert result['full_result_bound_bytes']==bound and result['success'] and result['failure'] and result['bound_basis']
        if unit==41:
            assert row['request_fields'][0]==dict(name='selector',type='uint8',width=1,value=0)
            assert type(row['request_fields'][0]['value']) is int
        else:assert not row['request_fields']
        for override in ({},{'opcode':opcode},{'operation':'timer_evaluation'}):
            try:compiler.compile_reads([dict(peer=1,properties=[dict(read_constructor=key,**override)])],1)
            except ValueError:pass
            else:raise AssertionError(f'denied constructor admitted: {key}')
    entry=rows['client:unit29-getentry']
    assert entry['request_fields'][1]['type']=='uint16' and entry['request_fields'][1]['width']==2
    assert entry['local_reply_text_max_bytes'] is None and 'client text budget16' in entry['result_contract']['bound_basis']
    assert 'status1' in entry['result_contract']['failure']
    assert 'initialize' in rows['client:u1b-getrf80']['effect']
    assert 'not simply' in rows['client:u1c-getfilter81']['effect']
    assert 'no application state1/2' in rows['client:u1c-getfilter83']['effect']
    assert 'no value argument' in rows['client:u2a-get81']['gate']
    print('PASS: timer declaration/schema; two explicit LOG retrieval records and eight explicit-command inventory links remain distinct')
def pure():
    binary=BUILD/'timer-evaluation-store-checks'
    command('timer-pure-compile',['g++','-std=c++17','-Wall','-Wextra','-Werror',*support.FLAGS,
        '-I',ROOT,ROOT/'tests/timer_evaluation_store_checks.cpp','-o',binary])
    command('timer-pure-execute',[binary])
def native():
    callback=[{'then':[{'lambda':
        'using namespace zehnder_comfoair_q; ReadSelection selected; ZehnderComfoAirRead::TimerEvaluation sample; '
        'esphome::test_canbus::check(id(q_errors)->copy_selection(index,selected) && '
        'id(q_errors)->copy_timer_evaluation(selected.target.timer_evaluation,sample) && sample.present && sample.commit_id==commit_id, '
        '"timer callback copies complete committed result"); '
        'esphome::test_canbus::check(!id(q_errors)->request_timer_evaluation(selected.target.timer_evaluation, '
        'TimerEvaluationIntent::ACKNOWLEDGE_POSSIBLE_DELETE_AND_DIRTY) && '
        '!id(q_errors)->cancel_timer_evaluation(selected.target.timer_evaluation),"timer callback cannot reenter start/cancel"); '
        '++id(timer_notifications);'}]}]
    code=('timer_evaluation_test::run(*id(q_errors),*id(test_bus)); '
          'esphome::test_canbus::check(id(timer_notifications)==3,"one raw notification per cached commit, independent of expose; none for uncached/error"); '
          'std::exit(esphome::test_canbus::failures?EXIT_FAILURE:EXIT_SUCCESS);')
    path=support.base_config('timer-evaluation',GROUPS,2,code,include_checks=False,on_reported=callback,
        globals_config=[dict(id='timer_notifications',type='int',restore_value=False,initial_value='0')])
    config=yaml.safe_load(path.read_text());config['esphome']['includes']=[str(ROOT/'tests/timer_evaluation_checks.h')]
    path.write_text(yaml.safe_dump(config,sort_keys=False,width=100000))
    command('timer-native-compile',[sys.executable,'-B','-m','esphome','compile',path])
    support.generated('timer-evaluation',support.compiler().compile_reads(GROUPS,2),composition=True,callback=1)
    directory=BUILD/'timer-evaluation/src'
    defines=(directory/'esphome/core/defines.h').read_text()
    assert '#define ZEHNDER_READ_TIMER_EVALUATION_CAPACITY 2' in defines
    assert '#define ZEHNDER_READ_TIMER_EVALUATION_BYTES_CAPACITY 14' in defines
    main=(directory/'main.cpp').read_text()
    assert main.count('ReadSelection::for_timer_evaluation(')==3
    command('timer-native-execute',[BUILD/'timer-evaluation/.pioenvs/timer-evaluation/program'],30)
if __name__=='__main__':
    BUILD.mkdir(parents=True,exist_ok=True);plan_checks();pure();native()
