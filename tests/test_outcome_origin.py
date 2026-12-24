"""Pure structured outcome units and static provenance-path inspection, no bus input."""
from pathlib import Path
import json
import os
import re
import subprocess

SOURCE = Path(__file__).resolve().parents[1]
OUT = SOURCE / 'tests/.esphome/outcome-origin'
OUT.mkdir(parents=True, exist_ok=True)
engine = (SOURCE / 'components/zehnder_comfoair_rmi/rmi_engine.h').read_text()
command = (SOURCE / 'components/zehnder_comfoair_command/zehnder_comfoair_command.h').read_text()
value = (SOURCE / 'components/zehnder_comfoair_command/command_value.h').read_text()
reader = (SOURCE / 'components/zehnder_comfoair_read/zehnder_comfoair_read.h').read_text()
calls = re.findall(r'complete_error_\((?:\*session|session), RmiOutcomeOrigin::(LOCAL|REMOTE), ([^;]+)\);', engine)
assert len(calls) == 11 and sum(origin == 'REMOTE' for origin, _ in calls) == 1
assert [body for origin, body in calls if origin == 'REMOTE'] == ['rmi_error_from_byte(code), code']
remote_branch = engine[engine.index('        if (identifier.error) {'):engine.index('        if (session->kind == RmiRequestKind::SET || session->kind == RmiRequestKind::ACTION)')]
assert 'complete_error_(*session, RmiOutcomeOrigin::REMOTE, rmi_error_from_byte(code), code);' in remote_branch
assert 'complete_error_(*session, RmiOutcomeOrigin::LOCAL, RmiError::MALFORMED, 0x29);' in remote_branch
assert 'RmiOutcomeStatus status, RmiOutcomeOrigin origin, RmiError error, uint8_t code)' in engine
assert 'session.outcome.origin = origin;' in engine
for status in ('TRANSPORT_ERROR', 'TIMEOUT', 'CANCELLED'):
    assert f'RmiOutcomeStatus::{status}, RmiOutcomeOrigin::LOCAL,' in engine
assert engine.count('RmiOutcomeStatus::OK, RmiOutcomeOrigin::REMOTE,') == 3
assert 'set_outcome_(index, RmiOutcomeStatus::ERROR, origin, error, code);' in engine
assert 'r.snapshot.outcome=outcome;' in command
assert 'r.snapshot.phase=command_phase_for_outcome(outcome);' in command
assert 'RmiOutcome outcome = incoming;' in reader and 'outcomes_[active->group] = {true, outcome};' in reader
assert 'outcome.status = RmiOutcomeStatus::ERROR;\n                outcome.origin = RmiOutcomeOrigin::LOCAL;' in reader
helper = value[value.index('inline CommandPhase command_phase_for_outcome'):value.index('struct CommandSnapshot')]
assert all(token not in helper for token in ('error_code', 'can_id', 'extended', 'length', 'RmiError::', '0x29'))
(OUT / 'STATIC-ORIGIN-PATHS.json').write_text(json.dumps(dict(error_calls=calls, sole_remote_path='validated error-reply branch',
    local_paths='all other executor complete_error calls and existing read typed-result validation',
    copies='owner routes unchanged; command and read retain full outcome including explicit origin',
    classification='status and explicit origin only; no code/length/CAN flag inference'), indent=2) + '\n')
results = []
for mode, flags in (
    ('normal', []),
    ('asan', ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']),
    ('bounds', ['-fsanitize=bounds', '-fno-sanitize-recover=all', '-D_GLIBCXX_ASSERTIONS']),
):
    binary = OUT / ('outcome-origin-' + mode)
    for stage, argv in (
        ('compile', ['g++', '-std=c++20', '-Wall', '-Wextra', *flags, '-I' + str(SOURCE), str(SOURCE / 'tests/outcome_origin_checks.cpp'), '-o', str(binary)]),
        ('run', [str(binary)]),
    ):
        env = {**os.environ, 'ASAN_OPTIONS': 'halt_on_error=1:detect_leaks=0', 'UBSAN_OPTIONS': 'halt_on_error=1:print_stacktrace=1'}
        with (OUT / (mode + '-' + stage + '.log')).open('wb') as stream:
            result = subprocess.run(argv, stdout=stream, stderr=subprocess.STDOUT, env=env)
        results.append(dict(mode=mode, stage=stage, argv=argv, exit=result.returncode))
        (OUT / 'RESULTS.json').write_text(json.dumps(results, indent=2) + '\n')
        print(mode, stage, result.returncode, flush=True)
        assert result.returncode == 0, (mode, stage)
print('PASS: static origin-setting paths and structured outcome/phase units; no frame generation/feed or protocol-input experiments')
