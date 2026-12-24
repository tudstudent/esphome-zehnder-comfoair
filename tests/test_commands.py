"""Owned ordinary canonical configuration/native checks, foreground only."""
from pathlib import Path
import os
import subprocess
import sys
import json
import yaml
import importlib.metadata

SOURCE = Path(__file__).resolve().parents[1]
ROOT = SOURCE / 'tests/.esphome/commands-normal'
ROOT.mkdir(parents=True, exist_ok=True)
OUT = ROOT / 'evidence'
OUT.mkdir(exist_ok=True)
assert os.geteuid() == 1000 and sys.version_info[:2] == (3, 13)
assert importlib.metadata.version('esphome') == '2026.10.1'
assert len(Path('/proc/net/route').read_text().splitlines()) == 1
os.environ.update(PYTHONDONTWRITEBYTECODE='1', ESPHOME_DEFAULT_COMPILE_PROCESS_LIMIT='1',
    XDG_CACHE_HOME=str(ROOT / 'cache'), ESPHOME_DATA_DIR=str(ROOT / 'data'))
results = []
def run(label, argv):
    with (OUT / (label + '.log')).open('wb') as stream:
        result = subprocess.run([str(x) for x in argv], stdout=stream, stderr=subprocess.STDOUT)
    results.append(dict(label=label, argv=[str(x) for x in argv], exit=result.returncode))
    (OUT / 'RESULTS.json').write_text(json.dumps(results, indent=2))
    print(label, result.returncode, flush=True)
    if result.returncode:
        print((OUT / (label + '.log')).read_text()[-14000:])
        raise SystemExit(1)

name = 's-command-normal'
build = ROOT / 'build'
config = dict(esphome=dict(name=name, build_path=str(build)), host={}, logger=dict(level='DEBUG'),
    external_components=[dict(source=dict(type='local', path=str(SOURCE / 'components'))),
                         dict(source=dict(type='local', path=str(SOURCE / 'tests/components')))],
    canbus=[dict(platform='test_canbus', id='test_bus', can_id=0, bit_rate='50kbps')],
    zehnder_comfoair_q=dict(id='comfoair', canbus_id='test_bus', request_ids=[], request_interval='never',
        on_frame=yaml.safe_load((SOURCE / 'packages/canbus.yml').read_text())['zehnder_comfoair_q']['on_frame']),
    zehnder_comfoair_rmi=dict(id='common_rmi', zehnder_id='comfoair'),
    zehnder_comfoair_command=dict(id='commands', rmi_id='common_rmi', concurrency=1, outcome_capacity=2,
        properties={key: dict(profile='comfoair', peer=1, unit=unit, subunit=1, property=prop)
            for key, unit, prop in [('passive',29,4),('comfort',29,6),('protection',29,7),('mode',29,8),('filter',28,3)]}),
    select=[dict(platform='zehnder_comfoair_command', id='mode_select', name='Requested Mode', command_id='commands',
        target_key='mode', options=['Adaptive','Fixed'], values=[0,1], initial_option='Adaptive', restore_value=False)])
config['esphome']['on_boot'] = [dict(priority=-100, then=[{'lambda': r'''
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    auto &bus = *id(test_bus);
    check(bus.sent.empty(), "no startup or restored-display command");
    check(!id(commands).is_failed(), "command setup valid");
    const char *keys[] = {"passive", "comfort", "protection", "mode", "filter"};
    for (unsigned i = 0; i < 5; ++i) {
      auto result = i == 4 ? id(commands).submit(keys[i], CommandValue::u16(180), ExplicitCommandIntent::user_action()) :
          id(commands).submit(keys[i], CommandValue::u8(1), ExplicitCommandIntent::user_action());
      check(result.accepted(), "canonical selected SET admitted");
      CommandSnapshot snapshot;
      check(id(commands).copy_requested(keys[i], snapshot) && snapshot.pending, "command-owned pending request");
      bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {});
      check(id(commands).consume_outcome(result.handle, snapshot) && snapshot.phase == CommandPhase::ACKNOWLEDGED && snapshot.outcome.origin == RmiOutcomeOrigin::REMOTE && !snapshot.pending,
          "empty ACK terminal is acknowledged, not applied");
    }
    check(bus.sent.size() == 5 && bus.requests.empty(), "five explicit SETs, no confirmation or feedback requests");
    std::exit(esphome::test_canbus::failures ? 1 : 0);
'''}])]
import copy
original = config['esphome']['on_boot'][0]['then'][0]['lambda']
for index, key in enumerate(('passive', 'comfort', 'protection', 'mode', 'filter')):
    fixture = copy.deepcopy(config)
    del fixture['select']
    name = 's-' + key + '-normal'
    fixture['esphome']['name'] = name
    fixture['esphome']['build_path'] = str(ROOT / name)
    code = original.replace('unsigned i = 0; i < 5; ++i', f'unsigned i = {index}; i < {index + 1}; ++i')
    code = code.replace('bus.sent.size() == 5', 'bus.sent.size() == 1')
    fixture['esphome']['on_boot'][0]['then'][0]['lambda'] = code
    path = ROOT / (name + '.yaml')
    path.write_text(yaml.safe_dump(fixture, sort_keys=False))
    run(name + '-schema', [sys.executable, '-B', '-m', 'esphome', 'config', path])
    run(name + '-compile', [sys.executable, '-B', '-m', 'esphome', 'compile', path])
    run(name + '-run', [ROOT / name / '.pioenvs' / name / 'program'])


def native(label, fixture, code, owner=True):
    if os.environ.get('S_ONLY') and label not in os.environ['S_ONLY'].split(','):
        return
    fixture = copy.deepcopy(fixture)
    fixture['esphome']['name'] = label
    fixture['esphome']['build_path'] = str(ROOT / label)
    fixture['esphome']['on_boot'] = [dict(priority=-100, then=[{'lambda': code}])]
    path = ROOT / (label + '.yaml')
    path.write_text(yaml.safe_dump(fixture, sort_keys=False))
    run(label + '-schema', [sys.executable, '-B', '-m', 'esphome', 'config', path])
    run(label + '-compile', [sys.executable, '-B', '-m', 'esphome', 'compile', path])
    main = (ROOT / label / 'src/main.cpp').read_text()
    defines = (ROOT / label / 'src/esphome/core/defines.h').read_text()
    assert ('USE_ZEHNDER_COMFOAIR_RMI_OWNER' in defines) == owner
    if not owner:
        assert '::ZehnderComfoAirRmi' not in main and 'ZEHNDER_RMI_SESSION_CAPACITY' not in defines
    run(label + '-run', [ROOT / label / '.pioenvs' / label / 'program'])

prefix = '''using namespace zehnder_comfoair_q; using esphome::test_canbus::check;
auto &bus = *id(test_bus); CommandSnapshot snapshot;
check(bus.sent.empty(), "no boot/restoration/feedback writes");
'''
finish = '\nstd::exit(esphome::test_canbus::failures ? 1 : 0);'
fixture = copy.deepcopy(config)
fixture['select'][0].update(target_key='passive', options=['On','Auto only','Off'], values=[2,1,0], initial_option='On', restore_value=True)
native('s-ui-normal', fixture, prefix + '''
check(id(mode_select).current_option() == "On", "normal default option retained");
auto call = id(mode_select).make_call(); call.set_option("Off"); call.perform();
check(bus.sent.size() == 1 && id(mode_select).current_option() == "Off", "accepted local request publishes without ACK wait");
auto pref = id(mode_select).make_entity_preference<std::size_t>(); std::size_t saved = 99;
check(pref.load(&saved) && saved == 2, "accepted request persists original option index");
auto rejected_call = id(mode_select).make_call(); rejected_call.set_option("Auto only"); rejected_call.perform();
check(bus.sent.size() == 1 && id(mode_select).current_option() == "Off" && pref.load(&saved) && saved == 2,
      "local busy rejection neither publishes nor persists");
check(id(commands).copy_requested("passive", snapshot) && snapshot.pending && snapshot.requested.numeric.raw == 0,
      "rejection leaves admitted requested snapshot unchanged");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {});
check(id(commands).copy_requested("passive", snapshot) && snapshot.phase == CommandPhase::ACKNOWLEDGED,
      "adapter consumes credit while terminal requested history remains");
check(!id(commands).copy_outcome(snapshot.handle, snapshot), "adapter releases actual completion credit");
''' + finish)

fixture = copy.deepcopy(config); del fixture['select']
fixture['zehnder_comfoair_read'] = dict(id='reader', rmi_id='common_rmi', concurrency=1, groups=[dict(peer=1,
    properties=[dict(profile='comfoair', unit=28, subunit=1, property=3, cache=True)])])
native('s-both-normal', fixture, prefix + '''
check(id(reader).request(0), "real read client shares execution owner");
auto read_reply = make_rmi_response_expectation(bus.sent.back().can_id);
auto command = id(commands).submit("filter", CommandValue::u16(180), ExplicitCommandIntent::user_action());
check(command.accepted(), "simultaneous command uses shared session routing");
auto set_reply = make_rmi_response_expectation(bus.sent.back().can_id);
bus.receive_frame(read_reply, {150,0});
ZehnderComfoAirRead::Sample source;
check(id(reader).copy_reported(0, source) && source.value.raw == 150, "real exact reported store populated by read only");
const auto commit = source.commit_id;
bus.receive_frame(set_reply, {});
check(id(commands).consume_outcome(command.handle, snapshot) && snapshot.phase == CommandPhase::ACKNOWLEDGED,
      "command completion routed to command-owned outcome");
check(id(reader).copy_reported(0, source) && source.value.raw == 150 && source.commit_id == commit,
      "SET ACK does not synthesize reported or descriptor state");
check(bus.sent.size() == 2 && bus.requests.empty(), "no implicit confirmation GET or feedback write");
''' + finish)

fixture = copy.deepcopy(config); del fixture['select']
fixture['zehnder_comfoair_command']['outcome_capacity'] = 1
native('s-credits-normal', fixture, prefix + '''
for (float value : {-1.0f, 0.5f, 65536.0f, NAN, INFINITY})
  check(id(commands).submit_number("filter", value, ExplicitCommandIntent::user_action()).status == CommandSubmitStatus::INVALID_ARGUMENT,
        "number rejects nonfinite/fractional/UI overflow before conversion");
check(bus.sent.empty(), "invalid structured values have no transport effects");
auto command = id(commands).submit("filter", CommandValue::u16(65535), ExplicitCommandIntent::user_action());
check(command.accepted() && bus.sent.back().data[4] == 255 && bus.sent.back().data[5] == 255, "checked exact UINT16 upper local bound");
check(id(commands).submit("filter", CommandValue::u16(0), ExplicitCommandIntent::user_action()).status == CommandSubmitStatus::BUSY,
      "pending same target rejects explicitly without queue");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {});
check(id(commands).submit("passive", CommandValue::u8(1), ExplicitCommandIntent::user_action()).status == CommandSubmitStatus::NO_CAPACITY,
      "unconsumed outcome reserves capacity before further effects");
check(bus.sent.size() == 1 && id(commands).consume_outcome(command.handle, snapshot), "consumer explicitly releases retained outcome");
''' + finish)

fixture = copy.deepcopy(config); del fixture['select'], fixture['zehnder_comfoair_rmi']
fixture['zehnder_comfoair_command'] = dict(id='commands', concurrency=0, outcome_capacity=0, properties={})
fixture['zehnder_comfoair_read'] = dict(id='reader', concurrency=0, groups=[])
native('s-selected-none', fixture, prefix + '''
check(!id(commands).is_failed() && !id(reader).is_failed(), "selected-none command/read IDs remain usable");
check(id(commands).submit("filter", CommandValue::u16(1), ExplicitCommandIntent::user_action()).status == CommandSubmitStatus::NO_SELECTION,
      "selected-none command has explicit no-selection result");
check(!id(commands).copy_requested("filter", snapshot) && !id(commands).cancel(1), "selected-none public lifecycle needs no owner");
''' + finish, owner=False)

for terminal in ('error', 'timeout', 'cancel'):
    fixture = copy.deepcopy(config); del fixture['select']
    action = {
        'error': 'bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id) | (1u << 15), {0x11});',
        'timeout': 'esphome::delay(1001); id(commands).loop();',
        'cancel': 'check(id(commands).cancel(command.handle), "public cancellation completes pending command");',
    }[terminal]
    phase = {'error':'SERVER_ERROR', 'timeout':'TIMEOUT', 'cancel':'CANCELLED'}[terminal]
    native('s-' + terminal + '-normal', fixture, prefix + '''
auto command = id(commands).submit("filter", CommandValue::u16(180), ExplicitCommandIntent::user_action());
check(command.accepted(), "ordinary explicit request admitted before terminal result");
''' + action + f'''
check(id(commands).consume_outcome(command.handle, snapshot) && snapshot.phase == CommandPhase::{phase} && snapshot.attempted,
      "post-transmission terminal outcome retains attempted request, never proves no device change");
check(bus.sent.size() == 1 && bus.requests.empty(), "no retry, compensating write, or implicit confirmation");
''' + finish)

fixture = copy.deepcopy(config); del fixture['select'], fixture['zehnder_comfoair_rmi'], fixture['canbus'], fixture['zehnder_comfoair_q']
fixture['zehnder_comfoair_command'] = dict(id='commands', concurrency=0, outcome_capacity=0, properties={})
fixture['zehnder_comfoair_read'] = dict(id='reader', concurrency=0, groups=[])
native('s-rootless-none', fixture, '''using namespace zehnder_comfoair_q;
CommandSnapshot snapshot;
if (id(commands).is_failed() || id(reader).is_failed() || id(commands).copy_requested("none", snapshot) || id(commands).cancel(1)) std::exit(1);
std::puts("PASS: rootless selected-none read/command IDs need no owner, session, listener or root"); std::exit(0);
''', owner=False)

for label, change in (
    ('s-unused-owner', lambda f: f.pop('zehnder_comfoair_command')),
    ('s-command-missing-parent', lambda f: f['zehnder_comfoair_command'].pop('rmi_id')),
    ('s-command-overconcurrency', lambda f: f['zehnder_comfoair_command'].update(concurrency=4)),
):
    if os.environ.get('S_ONLY') and label not in os.environ['S_ONLY'].split(','): continue
    fixture = copy.deepcopy(config); del fixture['select']
    change(fixture)
    if label == 's-command-overconcurrency':
        fixture['zehnder_comfoair_command']['outcome_capacity'] = 4
        fixture['zehnder_comfoair_read'] = dict(id='reader', rmi_id='common_rmi', concurrency=1, groups=[dict(peer=1,
            properties=[dict(profile='comfoair', unit=28, subunit=1, property=3, cache=True)])])
    path = ROOT / (label + '.yaml'); path.write_text(yaml.safe_dump(fixture, sort_keys=False))
    with (OUT / (label + '.log')).open('wb') as stream:
        result = subprocess.run([sys.executable, '-B', '-m', 'esphome', 'config', str(path)], stdout=stream, stderr=subprocess.STDOUT)
    results.append(dict(label=label, exit=result.returncode, expected=2))
    (OUT / 'RESULTS.json').write_text(json.dumps(results, indent=2))
    assert result.returncode == 2, label
    print(label, result.returncode, 'expected', flush=True)

fixture = copy.deepcopy(config)
del fixture['select'], fixture['zehnder_comfoair_command'], fixture['zehnder_comfoair_rmi']
fixture['zehnder_comfoair_q']['pdo_selection'] = [dict(endpoint=81, receive='wildcard', cache=True, expose=False)]
package_paths = [('controls','select.yml'),('filter','filter_lifetime.yml'),('mode','temperature_profile_mode.yml'),('reported','reported-settings.yml')]
fixture['text_sensor'] = [dict(platform='template', id=key, update_interval='never') for key in ('fan_level', 'temperature_profile')]
name = 's-real-packages'
fixture['esphome'].update(name=name, build_path=str(ROOT / name))
fixture['esphome']['on_boot'] = [dict(priority=900, then=[{'lambda': '''
if (std::getenv("S_RESTORE")) {
  std::size_t old_index = 2;
  auto pref = id(temperature_passive_select).make_entity_preference<std::size_t>(); pref.save(&old_index);
}
'''}]), dict(priority=-100, then=[{'lambda': r'''
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
check(bus.sent.empty() && bus.requests.empty(), "all actual packages have no startup/restore/feedback writes");
bus.receive(81, std::vector<uint8_t>{180,0,0,0});
const auto *pdo = id(comfoair).get_raw_state({81,true,0,0});
check(pdo && pdo->value.raw == 180, "canonical valid selected PDO source stored without an entity");
const auto pdo_commit = pdo ? pdo->commit_id : 0;
check(id(reported_settings).request(0), "independent explicit ACTUAL read seeds exact reported source");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {150,0});
ZehnderComfoAirRead::Sample source;
check(id(reported_settings).copy_reported(0, source) && source.value.raw == 150, "reported source available separately from request display");
const auto source_commit = source.commit_id;
check(id(reported_settings).request(3), "independent explicit RANGE read seeds descriptor");
bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {150,0,0,0,244,1,1,0});
ZehnderComfoAirRead::Descriptor descriptor;
check(id(reported_settings).copy_descriptor(3, descriptor) && descriptor.maximum.raw == 500, "descriptor remains separately typed");
const bool restore = std::getenv("S_RESTORE") != nullptr;
check(id(temperature_passive_select).current_option() == (restore ? "Off" : "On"), "existing preference identity/index or normal initial option preserved");
check(id(humidity_comfort_select).current_option() == "On" && id(humidity_protection_select).current_option() == "On" &&
      id(temperature_profile_mode_requested).current_option() == "Adaptive" && id(filter_lifetime_requested).state == 150,
      "all normal requested initial displays preserved independently of device state");
const unsigned chosen = std::getenv("S_CONTROL") ? std::atoi(std::getenv("S_CONTROL")) : 0;
if (!restore) {
  const char *key = nullptr;
  if (chosen < 3) {
    CommandSelect *selects[] = {id(temperature_passive_select), id(humidity_comfort_select), id(humidity_protection_select)};
    auto call = selects[chosen]->make_call(); call.set_option("Off"); call.perform();
    key = chosen == 0 ? "temperature_passive" : chosen == 1 ? "humidity_comfort" : "humidity_protection";
    check(selects[chosen]->current_option() == "Off", "actual select publishes only admitted explicit request");
  } else if (chosen == 3) {
    auto call = id(temperature_profile_mode_requested).make_call(); call.set_option("Fixed"); call.perform();
    key = "temperature_profile_mode";
  } else {
    auto call = id(filter_lifetime_requested).make_call(); call.set_value(300); call.perform();
    key = "filter_lifetime";
    check(id(filter_lifetime_requested).state == 300, "actual requested-only number publishes admitted local input");
  }
  const std::vector<std::vector<uint8_t>> expected = {
    {3,29,1,4,0}, {3,29,1,6,0}, {3,29,1,7,0}, {3,29,1,8,1}, {3,28,1,3,44,1}};
  check(bus.sent.size() == 3 && std::vector<uint8_t>(bus.sent.back().data, bus.sent.back().data + bus.sent.back().can_data_length_code) == expected[chosen],
      "actual UI binding sends its exact UINT8 or little-endian UINT16 SET bytes");
  CommandSnapshot snapshot;
  check(id(comfoair_commands).copy_requested(key, snapshot) && snapshot.pending, "actual caller reaches command-owned pending lifecycle");
  bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {});
  check(id(comfoair_commands).copy_requested(key, snapshot) && snapshot.phase == CommandPhase::ACKNOWLEDGED && snapshot.outcome.origin == RmiOutcomeOrigin::REMOTE &&
        !id(comfoair_commands).copy_outcome(snapshot.handle, snapshot), "actual UI consumer releases completion credit without APPLIED fiction");
  check(bus.sent.size() == 3 && bus.requests.empty(), "only two explicit read seeds plus one explicit SET, no confirmation/retry/feedback writes");
  pdo = id(comfoair).get_raw_state({81,true,0,0});
  check(pdo && pdo->value.raw == 180 && pdo->commit_id == pdo_commit && pdo->encoded_length == 4 && pdo->encoded[0] == 180,
        "every actual SET leaves exact PDO bytes/value/commit unchanged");
  check(id(reported_settings).copy_reported(0, source) && source.value.raw == 150 && source.commit_id == source_commit &&
        id(reported_settings).copy_descriptor(3, descriptor) && descriptor.maximum.raw == 500,
        "every actual SET leaves reported ACTUAL and descriptor authority unchanged");
}
std::exit(esphome::test_canbus::failures ? 1 : 0);
'''}])]
path = ROOT / (name + '.yaml')
path.write_text(yaml.safe_dump(fixture, sort_keys=False) + '\npackages:\n' + ''.join(
    f'  {key}: !include {SOURCE / "packages" / package}\n' for key, package in package_paths))
run(name + '-schema', [sys.executable, '-B', '-m', 'esphome', 'config', path])
run(name + '-compile', [sys.executable, '-B', '-m', 'esphome', 'compile', path])
program = ROOT / name / '.pioenvs' / name / 'program'
for index in range(5):
    run(name + '-fresh-' + str(index), ['/usr/bin/env', 'S_CONTROL=' + str(index), program])
run(name + '-restore', ['/usr/bin/env', 'S_RESTORE=1', program])
if not os.environ.get('S_SKIP_READ_REGRESSION'):
    run('read-only-neither-empty-regression', [sys.executable, '-B', SOURCE / 'tests/test_empty_reader.py'])

run('command-fact-configuration', [sys.executable, '-B', SOURCE / 'tests/test_command_configuration.py'])
run('sole-owner-source-contract', [sys.executable, '-B', SOURCE / 'tests/test_rmi_owner_source.py'])
run('command-value-compile', ['g++', '-std=c++20', '-Wall', '-Wextra', '-I' + str(SOURCE),
    SOURCE / 'tests/command_value_checks.cpp', '-o', ROOT / 'command_value_checks'])
run('command-value-run', [ROOT / 'command_value_checks'])
fixture = copy.deepcopy(config); del fixture['select']
name = 's-transport-error'
fixture['esphome'].update(name=name, build_path=str(ROOT / name))
fixture['esphome']['on_boot'] = [dict(priority=-100, then=[{'lambda': '''
using namespace zehnder_comfoair_q; using esphome::test_canbus::check;
auto &bus = *id(test_bus); bus.send_result = esphome::canbus::ERROR_FAIL;
auto result = id(commands).submit("filter", CommandValue::u16(180), ExplicitCommandIntent::user_action());
CommandSnapshot snapshot;
check(result.accepted() && bus.sent.size() == 1, "local admission distinct from transport terminal failure");
check(id(commands).consume_outcome(result.handle, snapshot) && snapshot.phase == CommandPhase::TRANSPORT_ERROR && snapshot.attempted,
      "transport failure is observable and never establishes no device change");
check(id(commands).copy_requested("filter", snapshot) && snapshot.requested.numeric.raw == 180 && !snapshot.pending,
      "admitted requested history remains separate from transport outcome");
check(bus.sent.size() == 1 && bus.requests.empty(), "no automatic retry or confirmation after transport failure");
std::exit(esphome::test_canbus::failures ? 1 : 0);
'''}])]
path = ROOT / (name + '.yaml'); path.write_text(yaml.safe_dump(fixture, sort_keys=False))
run(name + '-schema', [sys.executable, '-B', '-m', 'esphome', 'config', path])
run(name + '-compile', [sys.executable, '-B', '-m', 'esphome', 'compile', path])
run(name + '-run', [ROOT / name / '.pioenvs' / name / 'program'])

run('structured-outcome-origin', [sys.executable, '-B', SOURCE / 'tests/test_outcome_origin.py'])
