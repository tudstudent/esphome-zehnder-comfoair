"""Explicit count/record LOG traversal through the canonical reader/result owner."""
import copy
import importlib.util
import sys
from pathlib import Path
import yaml
ROOT=Path(__file__).resolve().parents[1]
def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module
support=load('log_traversal_support',ROOT/'tests/test_error_bitmap.py')
support.BUILD=ROOT/'tests/.esphome'/('log-traversal-'+support.MODE)
BUILD=support.BUILD
GROUPS=[dict(operation='log_count',profile='common',peer=1,cache=True),
        dict(operation='log_record',profile='common',peer=1,index=0,text_capacity=16,cache=True,expose=True),
        dict(operation='log_record',profile='common',peer=2,index=0x1234,text_capacity=8,cache=False),
        dict(operation='log_count',profile='common',peer=3,cache=True)]
def plan_checks():
    compiler=support.compiler();plan=compiler.compile_reads(GROUPS,2);cap=plan['capacities']
    assert cap['log']==3 and cap['log_bytes']==23 and cap['reply']==23 and cap['request']==6 and cap['value']==4 and cap['text']==16
    assert cap['cache']==cap['sample']==cap['bitmap']==cap['timer_evaluation']==0
    assert compiler.compile_reads([],0)['capacities']['log_bytes']==0
    for edit in ({'profile':'comfoair'},{'peer':True},{'peer':0},{'selector':1},{'intent':True},{'expose':True,'cache':False}):
        case=copy.deepcopy(GROUPS);case[0].update(edit)
        try:compiler.compile_reads(case,2)
        except ValueError:pass
        else:raise AssertionError(edit)
    for edit in ({'index':-1},{'index':65536},{'index':True},{'text_capacity':0},{'text_capacity':250},{'text_capacity':True}):
        case=copy.deepcopy(GROUPS);case[1].update(edit)
        try:compiler.compile_reads(case,2)
        except ValueError:pass
        else:raise AssertionError(edit)
    compiler.compile_reads([dict(operation='log_record',profile='common',peer=63,index=65535,text_capacity=249,cache=True)],1)
    print('PASS: tagged LOG selection/local budgets and pure schema rejection; no selector override or host-presence inference')
def main():
    BUILD.mkdir(parents=True,exist_ok=True);plan_checks()
    binary=BUILD/'log-traversal-values'
    support.command('typed-compile',['g++','-std=c++17','-Wall','-Wextra','-Werror',*support.FLAGS,'-I',ROOT,ROOT/'tests/log_traversal_values.cpp','-o',binary])
    support.command('typed-execute',[binary])
    callback=[dict(then=[{'lambda':'''zehnder_comfoair_q::ReadSelection selected; zehnder_comfoair_q::ZehnderComfoAirRead::Log value;
esphome::test_canbus::check(id(q_errors)->copy_selection(index,selected),"raw event resolves selected target");
if (selected.target.operation==zehnder_comfoair_q::ReadOperationKind::LOG) { esphome::test_canbus::check(id(q_errors)->copy_log(selected.target.log,value) && value.commit_id==commit_id,"raw event resolves exact committed LOG result independent of expose"); ++id(log_events); }'''}])]
    code='log_traversal_test::run(*id(q_errors),*id(test_bus)); esphome::test_canbus::check(id(log_events)==3,"only successful cached LOG samples notify"); std::exit(esphome::test_canbus::failures?1:0);'
    path=support.base_config('log-traversal',GROUPS,2,code,include_checks=False,on_reported=callback,
        globals_config=[dict(id='log_events',type='int',restore_value=False,initial_value='0')])
    config=yaml.safe_load(path.read_text());config['esphome']['includes']=[str(ROOT/'tests/log_traversal_checks.h')]
    path.write_text(yaml.safe_dump(config,sort_keys=False,width=100000))
    support.command('native-compile',[sys.executable,'-B','-m','esphome','compile',path])
    defines=(BUILD/'log-traversal/src/esphome/core/defines.h').read_text()
    assert '#define ZEHNDER_READ_LOG_CAPACITY 3' in defines and '#define ZEHNDER_READ_LOG_BYTES_CAPACITY 23' in defines
    support.command('native-execute',[BUILD/'log-traversal/.pioenvs/log-traversal/program'],30)
    if support.MODE=='normal':
        groups=GROUPS+[
            dict(peer=1,properties=[dict(profile='comfoair',unit=28,subunit=1,property=3,cache=True)]),
            dict(peer=4,profile='comfoair',operation='error_bitmap',cache=True),
            dict(operation='timer_evaluation',profile='comfoair',peer=5,subunit=9,index=2,cache=True),
            dict(peer=6,properties=[dict(profile='common',unit=2,subunit=1,property=5,cache=True)]),
            dict(peer=7,operation='multi_get',properties=[dict(profile='comfoair',unit=1,subunit=1,property=20,text_capacity=16,cache=True),
                                                        dict(profile='comfoair',unit=26,subunit=1,property=4,text_capacity=8,cache=True)])]
        path=support.base_config('log-composed',groups,2,
            'log_traversal_test::run(*id(q_errors),*id(test_bus)); log_traversal_test::composed(*id(q_errors),*id(commands),*id(test_bus)); esphome::test_canbus::check(id(log_events)==3,"only LOG commits count toward LOG notifications"); std::exit(esphome::test_canbus::failures?1:0);',
            include_checks=False,on_reported=callback,globals_config=[dict(id='log_events',type='int',restore_value=False,initial_value='0')])
        config=yaml.safe_load(path.read_text());config['esphome']['includes']=[str(ROOT/'tests/log_traversal_checks.h'),str(ROOT/'tests/log_traversal_composed.h')]
        config['zehnder_comfoair_command']=dict(id='commands',rmi_id='q_rmi',concurrency=1,outcome_capacity=1,
            controller_actions=dict(rf=dict(profile='comfoair',peer=2,action='rf_request')))
        path.write_text(yaml.safe_dump(config,sort_keys=False,width=100000))
        support.command('composed-compile',[sys.executable,'-B','-m','esphome','compile',path])
        support.command('composed-execute',[BUILD/'log-composed/.pioenvs/log-composed/program'],30)
if __name__=='__main__':main()
