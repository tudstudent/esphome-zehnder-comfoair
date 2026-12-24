"""PDO-only census, selection axes and actual ESPHome schema checks."""
import copy
import importlib.util
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / 'components/zehnder_comfoair_q'
spec = importlib.util.spec_from_file_location('pdo_selection_test_compiler', COMPONENT / 'selection_codegen.py')
compiler = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = compiler
spec.loader.exec_module(compiler)
checks = 0

def check(condition):
    global checks
    checks += 1
    assert condition

def rejected(entries, documents=None):
    try:
        compiler.compile_pdo_selections(entries, documents)
    except compiler.PdoSelectionError:
        check(True)
    else:
        raise AssertionError(f'not rejected: {entries}')

def main():
    documents = json.loads((COMPONENT / 'pdo_definitions.json').read_text())
    check(set(documents) == {'common','comfoair','comfocool','comfofond','comfohood'})
    rows = [r for d in documents.values() for r in d['pdo_definitions']]
    check(len(rows) == 180)
    check(sum(r['registration'] == 'registered' for r in rows) == 174)
    check(sum('receive' in r['bridge_roles'] for r in rows) == 150)
    check(sum(r['bridge_roles'] == ['input'] for r in rows) == 24)
    check(sum(r['registration'] == 'not-registered' for r in rows) == 6)
    check(sum(r['conditional'] for r in rows) == 5)
    for row in rows:
        entry = {'endpoint': row['id'], 'receive': 'wildcard', 'cache': True, 'expose': True}
        if 'receive' not in row['bridge_roles']:
            rejected([entry])
            continue
        plan = compiler.compile_pdo_selections([entry])
        check(plan.rx_capacity == 1 and plan.cache_capacity == 1)
        definition = plan.selections[0].definition
        check(definition.representation == row['representation']['type'].upper())
        check(definition.registered_length == row['representation']['width'])
        check((definition.condition != 'NONE') == row['conditional'])
        check(definition.receive_gate == row.get('receive_gate'))
        disabled = compiler.compile_pdo_selections([{'endpoint':row['id'],'receive':'none'}])
        check(disabled.rx_capacity == 0 and disabled.cache_capacity == 0)
        receive_only = compiler.compile_pdo_selections([{'endpoint':row['id'],'receive':'wildcard'}])
        check(receive_only.rx_capacity == 1 and receive_only.cache_capacity == 0)
    check(compiler.compile_pdo_selections([]).rx_capacity == 0)
    exact = [{'endpoint':81,'receive':'exact','node':n,'cache':True} for n in (0,1,63)]
    check(compiler.compile_pdo_selections(exact).cache_capacity == 3)
    for entries in (
        [{'endpoint':81,'receive':'wildcard','cache':False,'expose':True}],
        [{'endpoint':81,'receive':'none','cache':True}],
        [{'endpoint':81,'receive':'exact','node':64}],
        [{'endpoint':81,'receive':'wildcard','node':1}],
        [{'endpoint':81,'receive':'wildcard'},{'endpoint':81,'receive':'exact','node':1}],
        [{'endpoint':81,'receive':'wildcard'}]*2,
        [{'endpoint':True,'receive':'wildcard'}],
        [{'endpoint':81,'receive':'wildcard','cache':1}],
        [{'endpoint':81,'receive':'wildcard','type':'UINT16'}],
        [{'endpoint':81,'receive':'wildcard','control':False}],
        [{'endpoint':16383,'receive':'wildcard'}], [None], {}, None,
    ):
        rejected(entries)
    for mutation in ('width','type','selector','signedness','endianness'):
        docs = copy.deepcopy(documents)
        row = next(r for r in docs['common']['pdo_definitions'] if r['id']==81)
        row['representation'][mutation] = 999 if mutation in ('width','selector') else 'invalid'
        rejected([{'endpoint':81,'receive':'wildcard'}], docs)
    rejected([], {'common':{'rmi_units':[]}})
    # Actual ESPHome schema must preserve strict axes, not coerce invalid input.
    from esphome import config_validation as cv
    spec = importlib.util.spec_from_file_location('pdo_real_component_schema', COMPONENT / '__init__.py')
    component = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = component
    spec.loader.exec_module(component)
    for selection in ([], [{'endpoint':81,'receive':'none'}], exact):
        config = component.CONFIG_SCHEMA({'pdo_selection':selection,'request_ids':[]})
        check(config['request_ids'] == [])
    for invalid in ([{'endpoint':81,'receive':'wildcard','cache':1}],
                    [{'endpoint':81,'receive':'wildcard','expose':True}]):
        try:
            component.CONFIG_SCHEMA({'pdo_selection':invalid})
        except cv.Invalid:
            check(True)
        else:
            raise AssertionError('schema coercion bypass')
    source = (COMPONENT / 'selection_codegen.py').read_text()
    check('catalogue_codegen' not in source and 'rmi_units' not in source)
    print(f'PASS: {checks} PDO census/selection/schema checks')

if __name__ == '__main__':
    main()
