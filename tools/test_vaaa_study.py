"""Run with python3 tools/test_vaaa_study.py. No ns-3 or network required."""
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock
import zipfile

import vaaa_study as study


class TeamStudy(unittest.TestCase):
    def test_plan(self):
        tags = set()
        for member in range(1, 6):
            plan = list(study.cases(member))
            self.assertEqual(len(plan), 143)
            self.assertEqual(sum(c[1] == 'vaaa' for c in plan), 18)
            self.assertEqual(sum(c[1] == 'four-delay' for c in plan), 19)
            for case in plan:
                sc, method, ctrl, reset, seed = case
                self.assertEqual(seed, member)
                tags.add(study.tag(case))
                args = study.command(case, 'test')
                if method == 'vaaa':
                    self.assertIn('--algo=vaaa', args)
                if method in ('m2', 'm2-double'):
                    self.assertIn('--algo=m2', args)
                    self.assertIn('--m2Increase=' + ('2.0' if method == 'm2-double' else '1.618'), args)
                if sc.startswith('B'):
                    for flag in ('numberTCPdownload', 'numberVoIPupload'):
                        self.assertIn(f'--{flag}={sc[1:]}', args)
            self.assertEqual({int(c[0][1:]) for c in plan if c[0].startswith('B')},
                             {2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 40})
        self.assertEqual(len(tags), 715)

    def test_scenarios(self):
        self.assertEqual(study.scenario_set('all'), study.SCENARIOS)
        self.assertEqual(study.scenario_set('B,core'), study.SCENARIOS)
        self.assertEqual(study.scenario_set('s3, A'), ('A', 's3'))
        core = list(study.cases(1, study.scenario_set('core')))
        self.assertEqual(len(core), 55)
        self.assertFalse(any(c[0].startswith('B') for c in core))
        self.assertEqual(len(list(study.cases(1, study.scenario_set('B')))), 88)
        self.assertEqual(study.label(study.SCENARIOS), '')
        self.assertEqual(study.label(study.scenario_set('core')), '-core')
        self.assertEqual(study.label(('A', 's3')), '-A+s3')
        for bad in ('B30', 'x', ''):
            with self.assertRaises(ValueError):
                study.scenario_set(bad)

    def test_revision(self):
        case = ('s1', 'vaaa', 1, 1, 2)
        fp = study.digest(study.REPO/'runtime/sources.json')
        old, new = 'a' * 40, 'b' * 40
        info = dict(revision=old, runtime=fp, argv=study.command(case, old), rng_run=2)
        # Unknown commits never match, so an unrelated revision is rejected.
        self.assertFalse(study.compatible(info, case, new, fp))
        with mock.patch.object(study, 'same_simulation', lambda a, b: True):
            # Same simulation sources: the --gitCommit label alone does not invalidate a case.
            self.assertTrue(study.compatible(info, case, new, fp))
            self.assertFalse(study.compatible(dict(info, runtime='x'), case, new, fp))
            self.assertFalse(study.compatible(dict(info, rng_run=3), case, new, fp))
            self.assertFalse(study.compatible(dict(info, argv=info['argv'] + ['--x=1']), case, new, fp))
        self.assertFalse(study.same_simulation('--output=x', new))
        head = subprocess.check_output(['git', '-C', study.REPO, 'rev-parse', 'HEAD'], text=True).strip()
        self.assertTrue(study.same_simulation(head, head))

    def test_partial_pack(self):
        core = study.scenario_set('core')
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for case in study.cases(1, core):
                self.fixture(root, case)
            study.handoff(root, 1, 'test', pack=True, scenarios=core)
            with zipfile.ZipFile(root/'vaaa-member1-test-core.zip') as archive:
                self.assertEqual(sum(n.endswith('/done.json') for n in archive.namelist()), 55)
            with self.assertRaises(ValueError):
                study.handoff(root, 1, 'test')

    def fixture(self, root, case):
        sc, method, ctrl, reset, seed = case
        folder = root/study.tag(case)
        folder.mkdir()
        def save(name, data):
            (folder/name).write_text(json.dumps(data))
        save('done.json', dict(revision='test', runtime=study.digest(study.REPO/'runtime/sources.json'),
                               argv=study.command(case, 'test'), rng_run=seed))
        if sc.startswith('s'):
            save('run_summary.json', dict(algo='m2' if method == 'm2-double' else method,
                 scenario=sc, control_stas=ctrl, reset_on_handoff=reset, rng_run=seed,
                 sim_time_s=120 if sc == 's3' else 45, warmup_s=5, handoff_count=6))
            (folder/'run_packets.csv').write_text('fixture')
        else:
            save('run_paper_native_cohort_stats.json',
                 dict(valid=True, stop_ns=(181 if sc == 'A' else 61) * 10**9))
            for name in ('run_average.txt', 'run_paper_KPIs.txt', 'run_paper_native_tcp_endpoints.csv'):
                (folder/name).write_text('fixture')
        if method == 'vaaa':
            prefix = 'run' if sc.startswith('s') else 'run_paper'
            save(prefix+'_vaaa.json', dict(controller='vaaa', builds=4, limited_builds=2,
                                           voice_creations=3, failures=0))

    def test_handoff(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            merged = root/'merged'
            for member in range(1, 6):
                for case in study.cases(member):
                    self.fixture(root, case)
                study.handoff(root, member, 'test', pack=True)
                with zipfile.ZipFile(root/f'vaaa-member{member}-test.zip') as archive:
                    self.assertIsNone(archive.testzip())
                    self.assertEqual(sum(n.endswith('/done.json') for n in archive.namelist()), 143)
                    archive.extractall(merged)
            study.collect(merged, 'test')
            self.assertEqual(len(json.loads((merged/'index.json').read_text())), 715)
            self.assertEqual(len(list((merged/'realistic').glob('*/*_summary.json'))), 235)
            with self.assertRaises(ValueError):
                study.handoff(merged, 1, 'wrong')
            (merged/study.tag(('A', 'vaaa', 1, 1, 1))/'run_paper_vaaa.json').unlink()
            with self.assertRaises(ValueError):
                study.handoff(merged, 1, 'test', pack=True)
            self.assertFalse((merged/'vaaa-member1-test.zip').exists())


if __name__ == '__main__':
    unittest.main()
