"""Structured SET configuration tests; no bus traffic or policy overrides."""
import importlib.util
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('command_codegen', ROOT / 'components/zehnder_comfoair_command/command_codegen.py')
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)


class CommandConfiguration(unittest.TestCase):
    def selection(self, unit=29, prop=4):
        return dict(target=dict(profile='comfoair', peer=1, unit=unit, subunit=1, property=prop))

    def test_existing_five(self):
        for unit, prop, width, lo, hi in ((29,4,1,0,2),(29,6,1,0,2),(29,7,1,0,2),(29,8,1,0,1),(28,3,2,0,65535)):
            row = compiler.compile_commands(self.selection(unit, prop), 1, 1)['selections'][0]
            self.assertEqual((row['width'], row['minimum'], row['maximum']), (width, lo, hi))
            self.assertEqual(row['request_only'], unit == 28)

    def test_empty_and_disabled(self):
        self.assertEqual(compiler.compile_commands({}, 0, 0)['request'], 0)
        self.assertEqual(compiler.compile_commands(dict(unused=dict(enabled=False)), 0, 0)['selections'], [])
        with self.assertRaises(ValueError): compiler.compile_commands({}, 1, 1)

    def test_explicit_capacities(self):
        for concurrency, outcomes in ((0,0),(2,2),(1,0)):
            with self.assertRaises(ValueError): compiler.compile_commands(self.selection(), concurrency, outcomes)

    def test_catalogue_is_not_five_row_roster(self):
        facts = json.loads((ROOT / 'components/zehnder_comfoair_command/command_definitions.json').read_text())['properties']
        self.assertEqual(len(facts), 71)
        admitted, excluded = [], []
        for fact in facts:
            scope = fact['subunit_scope']
            subunit = scope.get('first', 0)
            config = dict(target=dict(profile=fact['profile'], peer=1, unit=fact['unit'], subunit=subunit, property=fact['property']))
            try: compiler.compile_commands(config, 1, 1)
            except ValueError: excluded.append((fact['profile'], fact['unit'], fact['property']))
            else: admitted.append((fact['profile'], fact['unit'], fact['property']))
        self.assertGreater(len(admitted), 5)
        print('Retained SET facts=71, numeric established-domain selections=%d, unsupported/conditional/review domains=%d' % (len(admitted), len(excluded)))


if __name__ == '__main__': unittest.main()
