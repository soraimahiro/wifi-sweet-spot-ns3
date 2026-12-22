"""Collect the five-method AP-only comparison from four verified raw directories."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
from statistics import mean

import extension as e

REFINED = '20545bf132e67f670c30e0c997dcfbdb1dc679a49a7007eb09d6b759876e021d'


def collect(original, window, practical_window, loads):
    runs, flows = [], []
    pairs, positions = {}, {}
    groups = defaultdict(list)
    roots = {'vaaa-window': window, 'vaaa-window-practical': practical_window}
    for scenario, phase, method, seed in e.select_cases(range(1, 6), 'all'):
        is_load = scenario.startswith('B')
        if is_load and scenario not in e.FOCUSED_LOADS:
            continue
        root = loads if is_load else roots.get(method, original)
        release = REFINED if is_load or method in roots else e.LEGACY_RELEASE
        case = scenario, phase, method, seed
        folder = root / e.tag(case)
        data = e.verify(folder, case, release)
        per_flow = data.pop('flows')
        pair = scenario, phase, seed
        traffic = data['attempts'], data['tx_hash']
        e.require(pairs.setdefault(pair, traffic) == traffic, case)
        if is_load:
            count = int(scenario[1:])
            pos = e.initial_positions(folder, count)
            e.require(positions.setdefault(pair, pos) == pos, case)
            e.require(len(per_flow) == count and data['attempts'] == 3000 * count, case)
        for key in ('attempts', 'late', 'missing'):
            e.require(sum(f[key] for f in per_flow.values()) == data[key], case)
        data['release'] = release
        runs.append(data)
        groups[scenario, phase, method].append(data)
        for flow, metrics in per_flow.items():
            flows.append(dict(scenario=scenario, phase_us=phase, method=method,
                              run=seed, flow=flow, **metrics, release=release))

    summary = []
    for (scenario, phase, method), rows in groups.items():
        e.require(len(rows) == 5 and {r['run'] for r in rows} == set(range(6, 11)), rows)
        averages = {'mean_' + k: round(mean(r[k] for r in rows), 6)
                    for k in ('miss_pct', 'missing_pct', 'p95_ms', 'mbps')}
        summary.append(dict(scenario=scenario, phase_us=phase, method=method,
                            runs=len(rows), **averages, release=rows[0]['release']))
    e.require((len(pairs), len(runs), len(flows), len(summary)) == (130, 650, 2925, 130),
              'Unexpected coverage')
    return {'runs': runs, 'flows': flows, 'summary': summary}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('original', 'window', 'practical_window', 'loads', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    tables = collect(args.original, args.window, args.practical_window, args.loads)
    args.output.mkdir(parents=True, exist_ok=False)
    for name, rows in tables.items():
        with (args.output / (name + '.csv')).open('w', newline='', encoding='utf-8') as f:
            writer = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator='\n')
            writer.writeheader()
            writer.writerows(rows)
