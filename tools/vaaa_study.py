"""Five matched RngRun blocks. Invoke from ns-3.48 with the repo in scratch/wifi-sweet-spot."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import zipfile

REPO = Path(__file__).resolve().parents[1]
METHODS = ('vaaa','four-delay','noagg','always','m1','m1-orig','m2','m2-double')
# Original test411/412/431/433 sweep plus the high-load study extension.
B_LOADS = (*range(2, 21, 2), 40)
SCENARIOS = ('A', *(f'B{n}' for n in B_LOADS), 's1','s2a','s2b','s3','s4')
PAPER = 'sweet-spot-paper'
REAL = 'wifi-realistic-scenarios'


def cases(seed):
    for sc in SCENARIOS:
        for method in METHODS:
            yield sc, method, 1, 1, seed
            if sc == 's1' and method not in ('noagg','always'):
                yield sc, method, 0, 1, seed
            if sc == 's3' and method == 'four-delay':
                yield sc, method, 1, 0, seed


def tag(case):
    sc, method, ctrl, reset, seed = case
    return f'{sc}_algo-{method}_ctrlsta-{ctrl}_resetho-{reset}_seed-{seed}'


def command(case, revision):
    sc, method, ctrl, reset, seed = case
    algo = 'm2' if method == 'm2-double' else method
    options = [f'--algo={algo}']
    if algo == 'm2':
        options += ['--m2Increase=' + ('2.0' if method == 'm2-double' else '1.618'),
                    '--m2Decrease=0.618']
    if sc.startswith('s'):
        return [REAL, f'--scenario={sc}', *options, f'--controlStas={ctrl}',
                f'--resetOnHandoff={reset}', '--simTime=0', f'--gitCommit={revision}',
                '--outputPrefix=run']
    script = 'exp1.sh' if sc == 'A' else 'exp2.sh'
    common = re.search(r'^COMMON="([^"]+)"', (REPO/'sh'/script).read_text(), re.M)[1].split()
    if sc != 'A':
        common += ['--numberVoIPupload='+sc[1:], '--numberTCPdownload='+sc[1:]]
    return [PAPER, *common, *options, '--nativeCohortAudit=1',
            '--outputFileName=run', '--outputFileSurname=paper']


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def runtime():
    if Path('VERSION').read_text().strip() != '3.48':
        raise RuntimeError('Use the patched ns-3.48 tree')
    hashes = json.loads((REPO/'runtime/sources.json').read_text())
    for path, expected in hashes.items():
        if digest(Path(path)) != expected:
            raise RuntimeError('Runtime source differs: '+path)
    return digest(REPO/'runtime/sources.json')


def validate(folder, case):
    sc, method, ctrl, reset, seed = case
    if method == 'vaaa':
        prefix = 'run' if sc.startswith('s') else 'run_paper'
        audit = json.loads((folder/(prefix+'_vaaa.json')).read_text())
        if (audit['controller'] != 'vaaa' or audit['failures'] or audit['builds'] <= 0
                or audit['voice_creations'] <= 0 or not 0 <= audit['limited_builds'] <= audit['builds']):
            raise ValueError('Invalid VAAA decisions in '+str(folder))
    if sc.startswith('s'):
        row = json.loads((folder/'run_summary.json').read_text())
        expected = [sc, 'm2' if method == 'm2-double' else method, seed, ctrl, reset,
                    120 if sc == 's3' else 45, 5]
        if [row[k] for k in ('scenario','algo','rng_run','control_stas','reset_on_handoff',
                             'sim_time_s','warmup_s')] != expected:
            raise ValueError(folder)
        if sc == 's3' and row['handoff_count'] < 5:
            raise ValueError('Check roaming configuration: '+str(folder))
        if not (folder/'run_packets.csv').stat().st_size:
            raise ValueError(folder)
    else:
        if len((folder/'run_average.txt').read_text().splitlines()) != 1:
            raise ValueError(folder)
        audit = json.loads((folder/'run_paper_native_cohort_stats.json').read_text())
        if not audit['valid'] or audit['stop_ns'] != (181 if sc == 'A' else 61) * 10**9:
            raise ValueError(folder)
        for suffix in ('KPIs.txt','native_tcp_endpoints.csv'):
            if not (folder/('run_paper_'+suffix)).stat().st_size:
                raise ValueError(folder)


def run(case, root, revision, fingerprint):
    folder = root/tag(case)
    argv = command(case, revision)
    info = dict(revision=revision, runtime=fingerprint, argv=argv, rng_run=case[-1])
    done = folder/'done.json'
    if done.exists():
        if json.loads(done.read_text()) != info:
            raise ValueError('Incompatible cached case: '+str(folder))
        validate(folder, case)
        return
    folder.mkdir(parents=True, exist_ok=False)
    with (folder/'run.log').open('w') as log:
        subprocess.run(['./ns3','run','--no-build','--cwd',str(folder),' '.join(argv)],
                       env=dict(os.environ, NS_GLOBAL_VALUE=f'RngRun={case[-1]}'),
                       stdout=log, stderr=subprocess.STDOUT, check=True)
    validate(folder, case)
    done.write_text(json.dumps(info, indent=2))
    print('Completed', folder.name, flush=True)


def checked_case(root, case, revision):
    folder = root/tag(case)
    info = json.loads((folder/'done.json').read_text())
    if info != dict(revision=revision, runtime=digest(REPO/'runtime/sources.json'),
                    argv=command(case, revision), rng_run=case[-1]):
        raise ValueError(f'Incompatible revision, runtime or arguments: {folder}')
    validate(folder, case)
    return info


def handoff(root, member, revision, pack=False):
    """Check one member without building ns-3 or starting simulations."""
    plan = list(cases(member))
    errors = []
    for case in plan:
        try:
            checked_case(root, case, revision)
        except (OSError, ValueError, KeyError, TypeError) as exc:
            errors.append(f'{tag(case)}: {exc}')
    if errors:
        raise ValueError(f'{len(errors)} of {len(plan)} cases missing or invalid under {root}. '
                         'Check out/vaaa-study and the Git revision.\n' + '\n'.join(errors[:3]))
    print(f'Validated member {member}: {len(plan)} cases, '
          f'{sum(c[1] == "vaaa" for c in plan)} VAAA, revision {revision}')
    if not pack:
        return
    archive = root/f'vaaa-member{member}-{revision[:7]}.zip'
    # Keep per-case paths. Never include other members, plots or previous ZIPs.
    with zipfile.ZipFile(archive, 'x', zipfile.ZIP_DEFLATED, compresslevel=1) as z:
        for case in plan:
            for path in sorted((root/tag(case)).iterdir()):
                if (path.is_file() and not path.is_symlink() and
                        (path.name in ('done.json','run.log') or path.name.startswith('run_'))):
                    z.write(path, path.relative_to(root))
    print(f'Send {archive}')


def collect(root, revision):
    rows = {}
    for seed in range(1,6):
        for case in cases(seed):
            folder = root/tag(case)
            info = checked_case(root, case, revision)
            rows[folder.name] = info
            if case[0].startswith('s'):
                dest = root/'realistic'/case[0]
                dest.mkdir(parents=True, exist_ok=True)
                summary = json.loads((folder/'run_summary.json').read_text())
                summary['algo'] = case[1]  # distinguish the two m2 factor pairs in plots
                (dest/(folder.name+'_summary.json')).write_text(json.dumps(summary,indent=2))
                for suffix in ('packets.csv','ampdu.txt','handoffs.csv','chunks.csv'):
                    src = folder/('run_'+suffix)
                    if src.exists():
                        shutil.copyfile(src, dest/(folder.name+'_'+suffix))
            else:
                rows[folder.name]['paper_average'] = (folder/'run_average.txt').read_text().strip()
    (root/'index.json').write_text(json.dumps(rows, indent=2))
    print('Verified', len(rows), 'cases')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('member', choices=['1','2','3','4','5','collect'])
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--out', type=Path, default=Path('out/vaaa-study'))
    actions = parser.add_mutually_exclusive_group()
    actions.add_argument('--run', action='store_true', help='Run the member plan on patched ns-3.48')
    actions.add_argument('--check', action='store_true', help='Verify member results without running')
    actions.add_argument('--pack', action='store_true', help='Verify and create a member ZIP')

    args = parser.parse_args()
    revision = subprocess.check_output(['git','-C',REPO,'rev-parse','HEAD'],text=True).strip()
    root = args.out.resolve()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    if args.member == 'collect' and (args.run or args.check or args.pack):
        parser.error('collect takes no member actions')
    if args.member == 'collect':
        collect(root, revision)
    elif args.check or args.pack:
        try:
            handoff(root, int(args.member), revision, args.pack)
        except (ValueError, OSError) as exc:
            parser.error(str(exc))
    elif not args.run:
        for case in cases(int(args.member)):
            print(tag(case), *command(case, revision))
    else:
        print(f'VAAA study, member {args.member}, {len(list(cases(int(args.member))))} cases, '
              f'revision {revision}, results in {root}', flush=True)
        fingerprint = runtime()
        for target in (PAPER, REAL):
            subprocess.run(['./ns3','build',f'scratch/wifi-sweet-spot/cc/{target}.cc'],check=True)
        with ThreadPoolExecutor(args.jobs) as pool:
            list(pool.map(lambda c: run(c,root,revision,fingerprint), cases(int(args.member))))

        handoff(root, int(args.member), revision)
