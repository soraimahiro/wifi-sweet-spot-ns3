"""Synthetic handoff tests. Run inside WSL with python3 tools/test_extension.py."""
import tempfile,sys,json,zipfile,csv,unittest
from pathlib import Path
from unittest.mock import patch
import extension as e

class Study(unittest.TestCase):
    def test_report_scope(self):
        members=range(1,6)
        report=e.select_cases(members,'report')
        self.assertEqual(len(report),650)
        self.assertEqual(set(report),set(e.select_cases(members,'core')) |
                         {c for c in e.select_cases(members,'B') if c[0] in e.FOCUSED_LOADS})
        for member in members:
            self.assertEqual(len(e.select_cases([member],'report')),130)

    def test_window_release(self):
        refined='20545bf132e67f670c30e0c997dcfbdb1dc679a49a7007eb09d6b759876e021d'
        self.assertEqual(e.release(),refined)
        with patch.object(e,'simulation_id',return_value=e.LEGACY_INPUTS):
            self.assertEqual(e.release(),e.LEGACY_RELEASE)
        original=e.argv
        with patch.object(e,'argv',lambda c,r: original(c,r)+['--warmup=6']):
            self.assertNotEqual(e.release(),refined)
        with patch.object(e,'measure',side_effect=AssertionError):
            self.assertEqual(e.release(),refined)

    def test_sparse_window(self):
        rev=e.LEGACY_RELEASE
        for sc in ['B2','B4']:
            with self.subTest(sc=sc),tempfile.TemporaryDirectory() as td:
                root=Path(td)
                c=(sc,-1,'vaaa-window-practical',6)
                peer=(sc,-1,'vaaa',6)
                k=int(sc[1:])
                d=root/e.tag(c)
                ref=root/e.tag(peer)
                for folder in [d,ref]:
                    folder.mkdir()
                    for name in ['run.log','run_paper_KPIs.txt','run_paper_native_tcp_endpoints.csv']:
                        (folder/name).write_text('fixture')
                    (folder/'run_average.txt').write_text('Total TCP download throughput [bps] 1234567\n')
                    counts=dict(complete_cohort_creations=k,complete_cohort_late_received=0,complete_cohort_not_received=0)
                    (folder/'run_paper_native_cohort_stats.json').write_text(json.dumps(
                        dict(valid=True,stop_ns=61*10**9,whole_run_and_complete_cohort=counts)))
                    (folder/'run_paper_native_cohort_tx.csv').write_text(
                        'flow_id,attempt_id,physical_tx_ns,in_complete_deadline_cohort,first_rx_ns\n'+
                        ''.join(f'{i},{i},1000000000,1,1002000000\n' for i in range(k)))
                    (folder/'run_paper_positions.txt').write_text('header\n'+''.join(
                        f'1.25 {i} 10000 10 20\n' for i in range(2*k)))
                (ref/'run_paper_vaaa.json').write_text(json.dumps(
                    dict(controller='vaaa',builds=1,limited_builds=0,voice_creations=k,failures=0)))
                (ref/'done.json').write_text(json.dumps(dict(info=e.metadata(peer,rev),
                    files=e.manifest(ref),metrics=e.measure(ref,peer,rev))))
                def local(forecast=0,forecasts=5446,builds=21925,window=1,up=5450):
                    (d/'run_paper_local.csv').write_text('ap,window,up,builds,forecast,forecasts\n'+
                        f'0,{window},{up},0,0,{forecasts}\n1,{window},0,{builds},{forecast},0\n'+
                        ''.join(f'{i},{window},0,0,0,0\n' for i in range(2,16)))
                for bad in [dict(forecasts=0),dict(builds=0),dict(up=0),dict(window=0),
                            dict(forecast=-1),dict(forecast=21926)]:
                    local(**bad)
                    with self.assertRaises(ValueError): e.measure(d,c,rev)
                local()
                positions=d/'run_paper_positions.txt'
                good=positions.read_text()
                positions.write_text(good.replace('10 20','40 20'))
                with self.assertRaises(ValueError): e.recover_b(root,[c],rev)
                self.assertFalse((d/'done.json').exists())
                positions.write_text(good)
                with patch.object(e.subprocess,'run',side_effect=AssertionError):
                    e.recover_b(root,[c],rev)
                    original=(d/'done.json').read_bytes()
                    e.recover_b(root,[c],rev)
                    e.run(d,c,rev)
                    self.assertEqual(original,(d/'done.json').read_bytes())
                    local(forecasts=5445)
                    with self.assertRaises(ValueError): e.recover_b(root,[c],rev)

    def test_plan(self):
        tags=set()
        for n in range(1,6):
            plan=list(e.cases(n))
            self.assertEqual(len(plan),160)
            for c in plan:
                sc,p,m,seed=c
                self.assertEqual(seed,n+5)
                args=e.argv(c,'test')
                self.assertEqual(args.count('--controlStas=0'),1)
                self.assertEqual(args.count('--latencyBudget=0.004'),1)
                self.assertIn('--algo='+m,args)
                if sc.startswith('s'): self.assertIn('--phaseUs='+str(p),args)
                else: self.assertEqual(p,-1)
                tags.add(e.tag(c))
        self.assertEqual(len(tags),800)
        self.assertEqual(len({e.old.tag(c) for n in range(1,6) for c in e.old.cases(n)}),715)

    def test_focused_b(self):
        members=range(1,6)
        expected={(f'B{load}',-1,algo,seed)
                  for load in (4,8,12,16,20)
                  for algo in ('vaaa-practical','vaaa-window-practical','four-delay')
                  for seed in range(6,11)}
        focused=e.select_cases(members,'B-focused')
        self.assertEqual(len(focused),75)
        self.assertEqual(set(focused),expected)
        self.assertTrue(expected < set(e.select_cases(members,'B')))
        for n in members:
            self.assertEqual(e.select_cases([n],'B-focused'),[c for c in focused if c[-1]==n+5])
        self.assertEqual(e.select_cases(members,'all'),[c for n in members for c in e.cases(n)])

    def test_handoff(self):
        rev=e.release()
        with tempfile.TemporaryDirectory() as td:
            root=Path(td)/rev[:12]
            def cli(*args):
                with patch.object(sys,'argv',['extension.py','--out',td,*args]):e.main()
            for n in range(1,6):
                for c in e.cases(n):
                    sc,p,m,seed=c
                    d=root/e.tag(c)
                    d.mkdir(parents=True)
                    def emit(name,data): (d/name).write_text(json.dumps(data))
                    real=sc.startswith('s')
                    base='run' if real else 'run_paper'
                    k=(4 if sc.startswith('s2') else 2) if real else (1 if sc=='A' else int(sc[1:]))
                    if real:
                        emit('run_summary.json',dict(scenario=sc,algo=m,git_commit=rev,rng_run=seed,
                            control_stas=False,reset_on_handoff=True,warmup_s=5,sim_time_s=120 if sc=='s3' else 45,
                            handoff_count=6,tcp=dict(total_mbps=10)))
                        (d/'run_attempts.csv').write_text(''.join(f'voip{i},1,6000000000\n' for i in range(k)))
                        (d/'run_packets.csv').write_text('flow,seq,tx_s,delay_ms\nvoip0,1,6,4.0\n')
                    else:
                        emit(base+'_native_cohort_stats.json',dict(valid=True,stop_ns=(181 if sc=='A' else 61)*10**9))
                        (d/'run_average.txt').write_text('Total TCP download throughput [bps] 1234567\n')
                        for suf in ['KPIs.txt','native_tcp_endpoints.csv']:(d/(base+'_'+suf)).write_text('fixture')
                        (d/'run_paper_positions.txt').write_text('header\n'+''.join(
                            f'1.25 {i} 10000 10 20\n' for i in range(2*k)))
                        (d/(base+'_native_cohort_tx.csv')).write_text('flow_id,attempt_id,physical_tx_ns,in_complete_deadline_cohort,first_rx_ns\n'+''.join(f'{i},{i},1000000000,1,1004000001\n' for i in range(k)))
                    if m in ('vaaa','vaaa-window'):
                        emit(base+'_vaaa.json',dict(controller=m,builds=1,limited_builds=1,voice_creations=k,failures=0))
                        if m=='vaaa-window':
                            (d/(base+'_windows.csv')).write_text('forecasts,hits\n'+'2,1\n'*k)
                    if m.endswith('practical'):
                        (d/(base+'_local.csv')).write_text('window,up,down,builds,forecasts,forecast\n'+str(int('window' in m))+',2,2,1,2,1\n')
                    values=e.measure(d,c,rev)
                    self.assertEqual(values['missing'],k-1 if real else 0)
                    self.assertEqual(values['late'],0 if real else k)
                    emit('done.json',dict(info=e.metadata(c,rev),files=e.manifest(d),metrics=values))
                cli(str(n),'--pack')
                cli(str(n),'--pack','--scope','B')
                cli(str(n),'--pack','--scope','B-focused')
                with zipfile.ZipFile(next(root.glob(f'extension-member{n}-*-B-focused.zip'))) as z:
                    self.assertEqual(sum(f.endswith('/done.json') for f in z.namelist()),15)
                with zipfile.ZipFile(next(root.glob(f'extension-member{n}-*-core.zip'))) as z:
                    self.assertEqual(sum(f.endswith('/done.json') for f in z.namelist()),105)
                with zipfile.ZipFile(next(root.glob(f'extension-member{n}-*-B.zip'))) as z:
                    self.assertEqual(sum(f.endswith('/done.json') for f in z.namelist()),55)
            cli('collect','--scope','B-focused')
            with (root/'B-focused-runs.csv').open() as f:self.assertEqual(len(list(csv.DictReader(f))),75)
            cli('collect','--scope','core')
            with (root/'core-runs.csv').open() as f:self.assertEqual(len(list(csv.DictReader(f))),525)
            cli('collect','--scope','report')
            with (root/'report-runs.csv').open() as f:self.assertEqual(len(list(csv.DictReader(f))),650)
            cli('collect','--scope','all')
            with (root/'all-runs.csv').open() as f:self.assertEqual(len(list(csv.DictReader(f))),800)
            e.run(d,c,rev)
            (d/'run_summary.json').write_text('{}')
            with self.assertRaises(ValueError): e.run(d,c,rev)
            with self.assertRaises(ValueError): cli('5','--check')

if __name__=='__main__':unittest.main()
