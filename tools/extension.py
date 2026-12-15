"""Standalone five-member AP-only extension. Default action prints the assignments."""
import argparse, csv, hashlib, json, math, os, subprocess, zipfile
from pathlib import Path
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
import vaaa_study as old

repo=old.REPO
methods=('vaaa','vaaa-practical','vaaa-window','vaaa-window-practical','four-delay')
def cases(member):
    seed=member+5
    for sc in old.SCENARIOS:
        for phase in ([-1,0,1000,3000] if sc.startswith('s') else [-1]):
            for method in methods:
                yield sc,phase,method,seed

def tag(c):
    sc,p,m,s=c
    return f'{sc}-{"continuous" if p<0 else "spurt"+str(p)}-{m}-run{s}'

def release():
    h=hashlib.sha256()
    files=[repo/'CMakeLists.txt',repo/'sh/exp1.sh',repo/'sh/exp2.sh',Path(__file__).resolve(),repo/'tools/vaaa_study.py']
    for folder in ['cc','lib','runtime']:
        files+=sorted(p for p in (repo/folder).iterdir() if p.suffix in ['.cc','.h','.json','.patch'])
    for f in files:
        h.update(f.relative_to(repo).as_posix().encode()+b'\0'+f.read_bytes().replace(b'\r\n',b'\n')+b'\0')
    return h.hexdigest()

def argv(c,rev):
    sc,phase,m,seed=c
    a=old.command((sc,m,0,1,seed),rev)
    if sc.startswith('s'):
        a+=['--latencyBudget=0.004','--warmup=5',f'--phaseUs={phase}']
    else:
        a+=['--controlStas=0']
    return a

def read(p):
    return json.loads(p.read_text())

def require(ok,what):
    if not ok:raise ValueError(str(what))

def metrics(values):
    received=sorted(v for v in values if v is not None)
    n=len(values)
    require(n>0,'Empty voice cohort')
    missing=n-len(received)
    late=sum(x>4 for x in received)
    return dict(attempts=n,missing=missing,late=late,miss_pct=100*(late+missing)/n,
                missing_pct=100*missing/n,p95_ms=received[math.ceil(.95*len(received))-1] if received else None)

def measure(d,c,rev,short=False):
    sc,p,m,seed=c
    real=sc.startswith('s')
    prefix='run' if real else 'run_paper'
    by=defaultdict(list)
    tx={}
    if real:
        row=read(d/'run_summary.json')
        require([row[k] for k in ['scenario','algo','rng_run','control_stas','reset_on_handoff']]==[sc,m,seed,False,True],d)
        warm=row['warmup_s']
        stop=row['sim_time_s']
        if not short:
            require(row['git_commit']==rev and warm==5 and stop==(120 if sc=='s3' else 45),d)
            if sc=='s3':require(row['handoff_count']>=5,'Too few handoffs')
        tcp=row['tcp']['total_mbps']
        rx={}
        with (d/'run_attempts.csv').open() as f:
            for flow,i,t in csv.reader(f):
                k=flow,int(i)
                require(k not in tx and 0<int(t)<stop*1e9,d)
                tx[k]=int(t)
        with (d/'run_packets.csv').open() as f:
            for a in csv.DictReader(f):
                if 'voip' not in a['flow']:continue
                k=a['flow'],int(a['seq'])
                require(abs(float(a['tx_s'])*1e9-tx[k])<=501,d)
                delay=float(a['delay_ms'])
                require(math.isfinite(delay) and delay>=0,d)
                rx.setdefault(k,delay)
        for k,t in tx.items():
            if warm*1e9<=t<stop*1e9:by[k[0]].append(rx.get(k))
        require(len(by)==(4 if sc.startswith('s2') else 2),d)
    else:
        if not short:old.validate(d,(sc,m,0,1,seed))
        audit=read(d/'run_paper_native_cohort_stats.json')
        require(audit['valid'],d)
        avg=(d/'run_average.txt').read_text()
        tcp=float(avg.split('Total TCP download throughput [bps]')[1].split()[0])/1e6
        with (d/'run_paper_native_cohort_tx.csv').open() as f:
            for a in csv.DictReader(f):
                k=a['flow_id'],int(a['attempt_id'])
                require(k not in tx,d)
                t=int(a['physical_tx_ns'])
                tx[k]=t
                if int(a['in_complete_deadline_cohort']):
                    end=int(a['first_rx_ns'])
                    by[k[0]].append((end-t)/1e6 if end>=0 else None)
        require(len(by)==(1 if sc=='A' else int(sc[1:])),d)
    require(math.isfinite(tcp) and tcp>=0,d)
    if m in ('vaaa','vaaa-window'):
        v=read(d/(prefix+'_vaaa.json'))
        require(v['controller']==m and v['failures']==0 and v['builds']>0 and
                0<=v['limited_builds']<=v['builds'] and v['voice_creations']==len(tx),d)
        if m=='vaaa-window':
            with (d/(prefix+'_windows.csv')).open() as f: windows=list(csv.DictReader(f))
            require(len(windows)==len(by) and all(0<=int(x['hits'])<=int(x['forecasts']) and int(x['forecasts'])>0 for x in windows),d)
    if m.endswith('practical'):
        with (d/(prefix+'_local.csv')).open() as f: logs=list(csv.DictReader(f))
        window=m=='vaaa-window-practical'
        require(logs and all(int(z['window'])==window for z in logs),d)
        for col in ['up','forecast','builds']+(['down'] if real else [])+(['forecasts'] if window else []):
            require(sum(int(z[col]) for z in logs)>0,(d,col))
        require(not (d/(prefix+'_vaaa.json')).exists(),'Unexpected oracle')
    # Native attempts use global ordinals. Match per-flow source times independently.
    schedule=sorted((k[0],t) for k,t in tx.items())
    digest=hashlib.sha256(repr(schedule).encode()).hexdigest()
    return dict(scenario=sc,phase_us=p,method=m,run=seed,mbps=tcp,tx_hash=digest,
                **metrics([x for vs in by.values() for x in vs]),flows={f:metrics(vs) for f,vs in by.items()})

def manifest(d):
    return {p.name:old.digest(p) for p in sorted(d.iterdir()) if p.is_file() and p.name!='done.json'}

def metadata(c,rev):
    return dict(case=list(c),release=rev,runtime=old.digest(repo/'runtime/sources.json'),args=argv(c,rev))

def verify(d,c,rev):
    done=read(d/'done.json')
    require(done['info']==metadata(c,rev) and done['files']==manifest(d),d)
    data=measure(d,c,rev)
    require(data==done['metrics'],d)
    return data

def run(d,c,rev):
    if (d/'done.json').exists():
        verify(d,c,rev)
        return
    d.mkdir(parents=True,exist_ok=False)
    with (d/'run.log').open('w') as f:
        subprocess.run(['./ns3','run','--no-build','--cwd',str(d),' '.join(argv(c,rev))],
            env=dict(os.environ,NS_GLOBAL_VALUE='RngRun='+str(c[-1])),stdout=f,stderr=subprocess.STDOUT,check=True)
    data=measure(d,c,rev)
    (d/'done.json').write_text(json.dumps(dict(info=metadata(c,rev),files=manifest(d),metrics=data),indent=2))
    print('Completed',d.name,flush=True)

def table(path,rows):
    with path.open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=rows[0])
        w.writeheader()
        w.writerows(rows)

def checked(root,plan,rev):
    seen={}
    results=[]
    for c in plan:
        data=verify(root/tag(c),c,rev)
        k=c[0],c[1],c[-1]
        require(seen.setdefault(k,data['tx_hash'])==data['tx_hash'],'Source traffic mismatch '+tag(c))
        results.append(data)
    return results

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('member',choices=['1','2','3','4','5','collect'])
    p.add_argument('--out',type=Path,default=Path('out/vaaa-extension'))
    p.add_argument('--scope',choices=['core','B','all'],default='core')
    p.add_argument('--jobs',type=int,default=2)
    a=p.add_mutually_exclusive_group()
    for key in ['run','check','pack']:a.add_argument('--'+key,action='store_true')
    args=p.parse_args()
    rev=release()
    root=args.out.resolve()/rev[:12]
    collect=args.member=='collect'
    if collect and (args.run or args.check or args.pack):p.error('collect takes no actions')
    if args.jobs<1:p.error('jobs must be positive')
    members=range(1,6) if collect else [int(args.member)]
    plan=[c for i in members for c in cases(i)]
    if args.scope!='all':
        plan=[c for c in plan if c[0].startswith('B')==(args.scope=='B')]
    print('Release',rev,'cases',len(plan),'folder',root)
    if args.run:
        old.runtime()
        for target in (old.PAPER,old.REAL):
            subprocess.run(['./ns3','build',f'scratch/wifi-sweet-spot/cc/{target}.cc'],check=True)
        with ThreadPoolExecutor(args.jobs) as pool:
            list(pool.map(lambda c:run(root/tag(c),c,rev),plan))
    elif not (args.check or args.pack or collect):
        for c in plan:print(tag(c),*argv(c,rev))
        return
    results=checked(root,plan,rev)
    print('Validated',len(results),'cases')
    if collect:
        flows=[]
        for row in results:
            for f,m in row.pop('flows').items():
                flows.append({**{k:row[k] for k in ['scenario','phase_us','method','run']},'flow':f,**m})
        table(root/(args.scope+'-runs.csv'),results)
        table(root/(args.scope+'-flows.csv'),flows)
    if args.pack:
        path=root/f'extension-member{args.member}-{rev[:12]}-{args.scope}.zip'
        with zipfile.ZipFile(path,'x',zipfile.ZIP_DEFLATED,compresslevel=1) as z:
            for c in plan:
                for f in sorted((root/tag(c)).iterdir()):
                    if f.is_file() and not f.is_symlink():z.write(f,f.relative_to(root.parent))
        print(path)

if __name__=='__main__':main()
