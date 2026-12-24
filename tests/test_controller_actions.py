"""Named no-argument actions and actual server obligations on the common owner."""
import copy
import importlib.util
import sys
from pathlib import Path
import yaml

ROOT = Path(__file__).resolve().parents[1]
def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
    return module
support = load("flag_test_support", ROOT/"tests/test_error_bitmap.py")
support.BUILD = ROOT/"tests/.esphome"/("flag-actions-"+support.MODE)
BUILD = support.BUILD
compiler = load("flag_command_codegen", ROOT/"components/zehnder_comfoair_command/command_codegen.py")
SELECTIONS = dict(power=dict(profile="comfoair",peer=1,action="power_request"),
                  peripheral=dict(profile="comfoair",peer=2,action="peripheral_request"))
EXTRA = ("rf_request","rf_transition","filter_mode1_action","filter_mode2_action1","filter_mode2_action0","filter_request","telemetry_action")
SELECTIONS.update({action:dict(profile="common" if action=="telemetry_action" else "comfoair",peer=peer,action=action)
                   for peer,action in enumerate(EXTRA,3)})

def plan_checks():
    plan = compiler.compile_commands({},2,2,controller_actions=SELECTIONS)
    assert len(plan["selections"])==9 and plan["request"]==3 and plan["concurrency"]==2 and plan["outcomes"]==2
    assert compiler.compile_commands({})["request"]==0
    for edit in ({"peer":0},{"peer":True},{"action":"rf_start"},{"profile":"common"},{"opcode":128},{"mode":1},{"server_ready":True}):
        invalid=copy.deepcopy(SELECTIONS); invalid["power"].update(edit)
        try: compiler.compile_commands({},controller_actions=invalid)
        except ValueError: pass
        else: raise AssertionError(edit)
    invalid=copy.deepcopy(SELECTIONS); invalid["duplicate"]=dict(invalid["power"])
    try: compiler.compile_commands({},controller_actions=invalid)
    except ValueError: pass
    else: raise AssertionError("duplicate target")
    disabled={key:dict(value,enabled=False) for key,value in SELECTIONS.items()}
    zero=compiler.compile_commands({},0,0,controller_actions=disabled)
    assert zero["selections"]==[] and zero["request"]==0 and zero["concurrency"]==zero["outcomes"]==0
    telemetry=next(s for s in plan["selections"] if s["action"]=="telemetry_action")
    assert telemetry["unit"]==42 and telemetry["property"]==129 and telemetry["width"]==0
    # Existing real timer and numeric SET plans remain composable with new actions.
    mixed=compiler.compile_commands(dict(filter=dict(profile="comfoair",peer=1,unit=28,subunit=1,property=3)),
        timers=dict(fan=dict(profile="comfoair",peer=1,subunit=1,index=1)),controller_actions=SELECTIONS)
    assert [s["kind"] for s in mixed["selections"]]==["property","timer"]+["controller_action"]*9
    assert mixed["request"]==13
    print("PASS: selected contracts, exact budgets, pure schema rejections and mixed existing command plan")

def main():
    BUILD.mkdir(parents=True,exist_ok=True)
    plan_checks()
    binary=BUILD/"flag-action-value-checks"
    support.command("typed-compile",["g++","-std=c++17","-Wall","-Wextra","-Werror",*support.FLAGS,"-I",ROOT,ROOT/"tests/controller_action_value_checks.cpp","-o",binary])
    support.command("typed-execute",[binary])
    path=support.base_config("flag-actions",[],0,
        "controller_action_test::run(*id(commands),*id(test_bus)); controller_action_test::extended(*id(commands),*id(test_bus)); std::exit(esphome::test_canbus::failures?1:0);",include_checks=False)
    config=yaml.safe_load(path.read_text())
    config["esphome"]["includes"]=[str(ROOT/"tests/controller_action_checks.h")]
    config["zehnder_comfoair_command"]=dict(id="commands",rmi_id="q_rmi",concurrency=2,outcome_capacity=2,controller_actions=SELECTIONS)
    path.write_text(yaml.safe_dump(config,sort_keys=False,width=100000))
    support.command("native-compile",[sys.executable,"-B","-m","esphome","compile",path])
    defines=(BUILD/"flag-actions/src/esphome/core/defines.h").read_text()
    assert "#define ZEHNDER_RMI_COMMAND_SESSION_CAPACITY 2" in defines
    assert "#define ZEHNDER_RMI_READ_SESSION_CAPACITY 0" in defines
    assert "#define ZEHNDER_RMI_REQUEST_CAPACITY 3" in defines
    assert "#define ZEHNDER_COMMAND_OUTCOME_CAPACITY 2" in defines
    support.command("native-execute",[BUILD/"flag-actions/.pioenvs/flag-actions/program"],30)
    if support.MODE=="normal":
        groups=[dict(peer=1,properties=[dict(profile="comfoair",unit=28,subunit=1,property=3,cache=True)])]
        path=support.base_config("flag-composed",groups,1,
            "controller_action_test::run(*id(commands),*id(test_bus)); controller_action_test::extended(*id(commands),*id(test_bus)); controller_action_test::composed(*id(commands),*id(q_errors),*id(test_bus)); std::exit(esphome::test_canbus::failures?1:0);",include_checks=False)
        config=yaml.safe_load(path.read_text())
        config["esphome"]["includes"]=[str(ROOT/"tests/controller_action_checks.h")]
        config["zehnder_comfoair_command"]=dict(id="commands",rmi_id="q_rmi",concurrency=2,outcome_capacity=2,controller_actions=SELECTIONS,
            properties=dict(filter=dict(profile="comfoair",peer=1,unit=28,subunit=1,property=3)),
            timers=dict(fan=dict(profile="comfoair",peer=1,subunit=1,index=1)))
        path.write_text(yaml.safe_dump(config,sort_keys=False,width=100000))
        support.command("composed-compile",[sys.executable,"-B","-m","esphome","compile",path])
        support.command("composed-execute",[BUILD/"flag-composed/.pioenvs/flag-composed/program"],30)
        path=support.base_config("controller-zero",[],0,
            'using namespace zehnder_comfoair_q; esphome::test_canbus::check(!id(commands)->is_failed() && id(test_bus)->sent.empty() && id(commands)->submit_controller_action("none", ExplicitControllerMutationIntent::acknowledge_unknown_effects(ExplicitCommandIntent::user_action())).status==CommandSubmitStatus::NO_SELECTION,"zero selection has usable ID/API without owner or traffic"); std::exit(esphome::test_canbus::failures?1:0);',
            owner=False,include_checks=False)
        config=yaml.safe_load(path.read_text())
        config["zehnder_comfoair_command"]=dict(id="commands",concurrency=0,outcome_capacity=0,controller_actions={})
        path.write_text(yaml.safe_dump(config,sort_keys=False,width=100000))
        support.command("zero-compile",[sys.executable,"-B","-m","esphome","compile",path])
        defines=(BUILD/"controller-zero/src/esphome/core/defines.h").read_text()
        assert "#define USE_ZEHNDER_COMFOAIR_RMI_OWNER" not in defines
        assert "#define ZEHNDER_COMMAND_SELECTION_CAPACITY 0" in defines
        support.command("zero-execute",[BUILD/"controller-zero/.pioenvs/controller-zero/program"],30)

if __name__=="__main__": main()
