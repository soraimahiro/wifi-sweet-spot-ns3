"""Synthetic handoff tests. Run inside WSL with python3 tools/test_extension.py."""
import tempfile,sys,json,zipfile,csv,unittest
from pathlib import Path
from unittest.mock import patch
import extension as e

class Study(unittest.TestCase):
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
                with zipfile.ZipFile(next(root.glob(f'extension-member{n}-*-core.zip'))) as z:
                    self.assertEqual(sum(f.endswith('/done.json') for f in z.namelist()),105)
                with zipfile.ZipFile(next(root.glob(f'extension-member{n}-*-B.zip'))) as z:
                    self.assertEqual(sum(f.endswith('/done.json') for f in z.namelist()),55)
            cli('collect','--scope','all')
            with (root/'all-runs.csv').open() as f:self.assertEqual(len(list(csv.DictReader(f))),800)
            e.run(d,c,rev)
            (d/'run_summary.json').write_text('{}')
            with self.assertRaises(ValueError): e.run(d,c,rev)
            with self.assertRaises(ValueError): cli('5','--check')

if __name__=='__main__':unittest.main()
