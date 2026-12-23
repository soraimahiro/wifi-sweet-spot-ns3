"""Standalone five-member AP-only extension. Default action prints the assignments."""
import argparse, csv, hashlib, json, math, os, subprocess, zipfile
from pathlib import Path
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
import vaaa_study as old

repo=old.REPO
VAAA_METHODS=('vaaa','vaaa-practical','vaaa-window','vaaa-window-practical')
BASELINE='four-delay'
# Preserve the full launch order used by the original extension fingerprint.
methods=(*VAAA_METHODS,BASELINE)
FOCUSED_LOADS=('B4','B8','B12','B16','B20')
FOCUSED_METHODS=('vaaa-practical','vaaa-window-practical',BASELINE)

def cases(member):
    seed=member+5
    for sc in old.SCENARIOS:
        for phase in ([-1,0,1000,3000] if sc.startswith('s') else [-1]):
            for method in methods:
                yield sc,phase,method,seed

def select_cases(members,scope):
    """Every scope selects existing cases without changing IDs or arguments."""
    plan=[c for member in members for c in cases(member)]
    if scope=='all':
        return plan
    if scope=='report':
        return [c for c in plan if not c[0].startswith('B') or c[0] in FOCUSED_LOADS]
    if scope=='B-focused':
        return [c for c in plan if c[0] in FOCUSED_LOADS and c[2] in FOCUSED_METHODS]
    if scope not in ('core','B'):
        raise ValueError(scope)
    return [c for c in plan if c[0].startswith('B')==(scope=='B')]

def tag(c):
    sc,p,m,s=c
    return f'{sc}-{"continuous" if p<0 else "spurt"+str(p)}-{m}-run{s}'

# Before this fix the ID included the text of both Python runners. Map only
# the exact simulation inputs and launch plan from c0dab8a to that original ID.
LEGACY_RELEASE = 'c10c8b657524200e15b20cf60214bc6c54e9a96839cccfa3e8551454db1ac634'
LEGACY_INPUTS = '631ecd17f960009f8d91cebfc16732f928b8a1d7a6cabf20dab71ff964091872'

def simulation_id():
    h=hashlib.sha256(b"vaaa-extension-simulation-v1\0")
    files=[repo/'CMakeLists.txt',repo/'sh/exp1.sh',repo/'sh/exp2.sh']
    for folder in ['cc','lib','runtime']:
        files+=sorted(p for p in (repo/folder).iterdir() if p.suffix in ['.cc','.h','.json','.patch'])
    for f in files:
        h.update(f.relative_to(repo).as_posix().encode()+b'\0'+f.read_bytes().replace(b'\r\n',b'\n')+b'\0')
    # Include RngRun, case assignment and every effective CLI option. Use a
    # placeholder for the metadata label, which is itself derived from this ID.
    for member in range(1,6):
        for c in cases(member):
            h.update(json.dumps([member,c,tag(c),argv(c,'<release>')],separators=(',',':')).encode()+b'\0')
    return h.hexdigest()

def release():
    key=simulation_id()
    # 9202370 changed just the post-run plot command in sh/exp1.sh.
    # Accept that exact input set, keeping future simulation changes distinct.
    if key=='3824c995aa82ffb8afd243e726fb045d1e10c5f394e6d20d36f70956219c39e1':
        return '20545bf132e67f670c30e0c997dcfbdb1dc679a49a7007eb09d6b759876e021d'
    return LEGACY_RELEASE if key==LEGACY_INPUTS else key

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
        # forecast counts builds offered a finite cap. forecasts counts windows
        # scored on the next observation. Voice and bulk may use different APs.
        for z in logs:
            require(0<=int(z['forecast'])<=int(z['builds']),(d,'forecast'))
            if window:
                require(int(z['forecasts'])>=0,(d,'forecasts'))
        for col in ['up','builds']+(['down'] if real else [])+(['forecasts' if window else 'forecast']):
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

def initial_positions(d,count):
    # The paper driver does not write RngRun in its summary. Check the first
    # position of every STA against a verified method from the same block.
    with (d/'run_paper_positions.txt').open() as f:
        next(f, None)
        rows=[next(f,'').split()[:5] for _ in range(2*count)]
    require(all(len(row)==5 for row in rows) and len({row[1] for row in rows})==2*count,
            (d,'incomplete positions'))
    return rows

def recover_b(root,plan,rev):
    """Opt-in repair of old validation failures only. Never launch ns-3."""
    require(rev==LEGACY_RELEASE,'Recovery requires the original c10c8b657524 simulation')
    recovered=0
    for c in plan:
        sc,phase,method,seed=c
        d=root/tag(c)
        if not sc.startswith('B') or method!='vaaa-window-practical' or not d.is_dir():
            continue
        if (d/'done.json').exists():
            verify(d,c,rev)
            continue
        require((d/'run.log').is_file(),(d,'missing log'))
        data=measure(d,c,rev)
        with (d/'run_paper_local.csv').open() as f:
            logs=list(csv.DictReader(f))
        require(len(logs)==16 and {int(z['ap']) for z in logs}==set(range(16))
                and sum(int(z['forecast']) for z in logs)==0,(d,'not a zero-cap-count failure'))
        peer=(sc,phase,'vaaa',seed)
        ref=root/tag(peer)
        other=verify(ref,peer,rev)
        count=int(sc[1:])
        require(initial_positions(d,count)==initial_positions(ref,count),(d,'STA positions mismatch'))
        require(data['tx_hash']==other['tx_hash'] and data['attempts']==other['attempts'],
                (d,'voice cohort mismatch'))
        stats=read(d/'run_paper_native_cohort_stats.json')['whole_run_and_complete_cohort']
        require(stats['complete_cohort_creations']==data['attempts'] and
                stats['complete_cohort_late_received']==data['late'] and
                stats['complete_cohort_not_received']==data['missing'],(d,'native counts mismatch'))
        record=dict(info=metadata(c,rev),files=manifest(d),metrics=data,
                    recovery=dict(reason='forecast=0',verified_against=ref.name))
        with (d/'done.json').open('x') as f:
            json.dump(record,f,indent=2)
        recovered+=1
        print('Recovered',d.name)
    print('Recovered',recovered,'cases without simulation')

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
    positions={}
    results=[]
    for c in plan:
        data=verify(root/tag(c),c,rev)
        k=c[0],c[1],c[-1]
        require(seen.setdefault(k,data['tx_hash'])==data['tx_hash'],'Source traffic mismatch '+tag(c))
        if c[0].startswith('B'):
            pos=initial_positions(root/tag(c),int(c[0][1:]))
            require(positions.setdefault(k,pos)==pos,'Initial positions mismatch '+tag(c))
        results.append(data)
    return results

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('member',choices=['1','2','3','4','5','collect'])
    p.add_argument('--out',type=Path,default=Path('out/vaaa-extension'))
    p.add_argument('--scope',choices=['core','B-focused','B','report','all'],default='core',
                   help='report covers core and five loads with all five methods. B-focused covers only the three local comparisons at those loads.')
    p.add_argument('--jobs',type=int,default=2)
    a=p.add_mutually_exclusive_group()
    for key in ['run','check','pack','recover-b']:a.add_argument('--'+key,action='store_true')
    args=p.parse_args()
    rev=release()
    root=args.out.resolve()/rev[:12]
    collect=args.member=='collect'
    if args.recover_b and (collect or args.scope!='B'):
        p.error('--recover-b requires a member number and --scope B')
    if collect and (args.run or args.check or args.pack):p.error('collect takes no actions')
    if args.jobs<1:p.error('jobs must be positive')
    members=range(1,6) if collect else [int(args.member)]
    plan=select_cases(members,args.scope)
    print('Release',rev,'cases',len(plan),'folder',root)
    if args.recover_b:
        recover_b(root,plan,rev)
        return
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
