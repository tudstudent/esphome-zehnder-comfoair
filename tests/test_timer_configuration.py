"""Structured configuration/admission facts only, no protocol input or fake providers."""
import importlib.util
import json
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('commands',ROOT/'components/zehnder_comfoair_command/command_codegen.py')
compiler=importlib.util.module_from_spec(spec);spec.loader.exec_module(compiler)

class TimerConfiguration(unittest.TestCase):
    def timer(self,sub=1,index=11): return dict(away=dict(profile='comfoair',peer=1,subunit=sub,index=index))
    def test_domain_and_facts(self):
        facts=json.loads((ROOT/'components/zehnder_comfoair_command/action_definitions.json').read_text())['actions']
        self.assertEqual(len(facts),39)
        ordinary=[x for x in facts if x['unit']==21 and x['opcode'] in (132,133)]
        self.assertEqual(len(ordinary),2)
        for row in ordinary:
            self.assertEqual(row['eligibility'],'review-only');self.assertFalse(row['send_authorized']);self.assertEqual(row['gate']['kind'],'module-ready')
        for sub in range(1,11):
            maximum=11 if sub==1 else 2 if sub==9 else 1
            plan=compiler.compile_commands({},timers=self.timer(sub,maximum))
            self.assertEqual(plan['request'],13);self.assertEqual(plan['selections'][0]['property'],maximum)
            for invalid in (0,maximum+1,255):
                with self.assertRaises(ValueError): compiler.compile_commands({},timers=self.timer(sub,invalid))
    def test_no_blanket_action_or_condition_override(self):
        for entry in (dict(profile='comfoair',peer=1,unit=44,subunit=1,index=1),dict(profile='comfocool',peer=1,subunit=1,index=1),
                      dict(profile='comfoair',peer=1,subunit=1,index=1,opcode=131)):
            with self.assertRaises(ValueError): compiler.compile_commands({},timers=dict(target=entry))
    def test_actual_program_credits(self):
        timers={key:dict(profile='comfoair',peer=1,subunit=sub,index=index) for key,sub,index in
            [('boost',1,6),('manual',8,1),('fan',1,1),('supply',6,1),('extract',7,1)]}
        programs=dict(auto=dict(kind='auto',boost='boost',manual='manual',fan='fan'),balance=dict(kind='balance',supply='supply',extract='extract'))
        plan=compiler.compile_commands({},timers=timers,programs=programs)
        self.assertEqual((plan['concurrency'],plan['outcomes'],plan['children']),(2,7,7))
        for concurrency,outcomes in ((1,7),(2,6)):
            with self.assertRaises(ValueError): compiler.compile_commands({},concurrency,outcomes,timers,programs)
    def test_zero_selected(self):
        plan=compiler.compile_commands({},timers=dict(unused=dict(enabled=False)))
        self.assertEqual((plan['concurrency'],plan['outcomes'],plan['children'],plan['request']),(0,0,0,0))

if __name__=='__main__': unittest.main()
