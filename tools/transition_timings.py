"""Compare two packaged grass renderers with fixed routes and balanced launch order."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import shutil
import statistics
import subprocess
import sys

from valley_evidence import ROOT, SCRIPTS, ZONES, layouts, read_log, valley
from valley_metrics import MEASUREMENTS, MODES, ROUTES, check, environment

REPORT = ROOT/'docs/valley/continuity'
COUNTS = ('seed', 'trees', 'deadwood', 'shrubs', 'herbs', 'stones', 'grass')
# Reference river, open grassland, dense woodland. Invert the second block
# so both builds occupy every launch position once on each route.
PAIRS = {1337: 'ABBABAAB', 5: 'BAABABBA', 17: 'ABBABAAB'}
KEYS = ('gpu_ms', 'wall_ms')
LABELS = {'A': '0.3.0', 'B': '0.3.1'}


def rows(source):
    runs = json.loads((source/'summary.json').read_text())
    if [(r['seed'], r['resolution'][1]) for r in runs] != ROUTES:
        raise ValueError(f'Incomplete route matrix in {source}')
    for run in runs:
        check(run, source)
    return runs


def identity(run):
    return (run['resolution'], run['habitat'], *(run['population'][k] for k in COUNTS))


def historical(old, output):
    if json.loads((old/'environment.json').read_text()) != json.loads((MEASUREMENTS/'environment.json').read_text()):
        raise ValueError('Reference used different equipment or settings')
    before, after = rows(old), rows(MEASUREMENTS)
    with (output/'routes.csv').open('w', newline='') as file:
        w = csv.writer(file, lineterminator='\n')
        w.writerow(['habitat','seed','height','patches','mode','counter','stat','before_ms','after_ms','change_ms'])
        for a,b in zip(before, after):
            if identity(a) != identity(b):
                raise ValueError(f'Population or camera settings differ on {a["file"]}')
            for mode in MODES:
                for key in KEYS:
                    for stat in ('median','p95'):
                        x,y = (record['variants'][mode]['pooled'][key][stat] for record in (a,b))
                        w.writerow([a['habitat'],a['seed'],a['resolution'][1],a['population']['grass'],
                                    mode,key,stat,x,y,round(y-x,4)])
    print('Verified both 19-route series, including counts, order, clocks and platform.')


def binary_id(directory):
    executable = directory/'Meadow.app/Contents/MacOS/Meadow'
    with executable.open('rb') as f:
        digest = hashlib.sha256()
        for chunk in iter(lambda: f.read(1024*1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def aggregate_runs(records):
    aggregate = []
    for seed, order in PAIRS.items():
        route = [r for r in records if r['seed']==seed]
        if [(r['order'],r['variant']) for r in route] != [(i,LABELS[v]) for i,v in enumerate(order,1)]:
            raise ValueError(f'Unexpected launch order for seed {seed}')
        for mode in MODES:
            for key in KEYS:
                groups = [[r[mode][key]['median'] for r in route if r['variant']==v] for v in LABELS.values()]
                a,b = map(statistics.median,groups)
                row = [seed,ZONES[seed],mode,key,round(a,4),round(b,4),round(b-a,4),round(100*(b/a-1),2)]
                for stat in (statistics.mean,min,max):
                    row.extend(round(stat(group),4) for group in groups)
                aggregate.append(row)
    return aggregate


def pairs(output, reference=None, resume=False):
    data = output/'paired'
    data.mkdir(exist_ok=True)
    if reference is not None:
        dist = {'A': reference.resolve(), 'B': (ROOT/'Dist').resolve()}
        versions = {k: binary_id(directory) for k, directory in dist.items()}
        if versions['A'] == versions['B']:
            raise ValueError('Expected two different game binaries')
    records, platforms = [], set()
    for seed, order in PAIRS.items():
        route = []
        for i, version in enumerate(order, 1):
            name = f'Compare-{seed}-{i}-{version}'
            directory = valley.ROOT/name
            identifier = directory/'binary.sha256'
            if reference is not None and resume and identifier.is_file():
                if identifier.read_text().strip()!=versions[version]:
                    raise ValueError(f'Cannot reuse {name} with a different binary')
            elif reference is not None:
                print(f'Launching {name}', flush=True)
                identifier.unlink(missing_ok=True)
                subprocess.run([sys.executable, SCRIPTS/'valley.py', 'bench', '--app', '--startup',
                                '--height', '900', '--seed', str(seed), '--label', name, '--distribution',
                                dist[version]], cwd=ROOT, check=True)
                identifier.write_text(versions[version]+'\n')
            run = json.loads((directory/'summary.json').read_text())
            if run['seed'] != seed or run['resolution'] != [1600,900]:
                raise ValueError(f'Unexpected camera in {directory}')
            census, = layouts(read_log(directory,'bench'))
            run.update(population=census, habitat=ZONES[seed], file=f'seed-{seed}-900.csv')
            platforms.add(environment(run, directory))
            target = data/name
            target.mkdir(exist_ok=True)
            shutil.copy2(directory/'frames.csv', target/run['file'])
            check(run, target)
            route.append(identity(run))
            records.append(dict(seed=seed, habitat=ZONES[seed], order=i, variant=LABELS[version],
                                binary=identifier.read_text().strip(),
                                file=str(Path(name)/run['file']), **{k:run['variants'][k]['pooled'] for k in MODES}))
        if any(s != route[0] for s in route):
            raise ValueError(f'Different populations for {seed}')
    if len(platforms) != 1 or len({r['binary'] for r in records}) != 2:
        raise ValueError('Expected one machine and two builds')
    for version in LABELS.values():
        if len({r['binary'] for r in records if r['variant']==version}) != 1:
            raise ValueError(f'Build changed within {version}')
    (data/'runs.json').write_text(json.dumps(records, indent=2)+'\n')
    aggregate = aggregate_runs(records)
    for row in aggregate:
        if row[2]=='valley':
            print(*row)
    with (data/'summary.csv').open('w',newline='') as file:
        w = csv.writer(file,lineterminator='\n')
        w.writerow(['seed','habitat','treatment','counter','before_ms','after_ms','change_ms','change_pct',
                    'before_mean','after_mean','before_min','after_min','before_max','after_max'])
        w.writerows(aggregate)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--prior-matrix',type=Path,help='Archived docs/valley/measurements folder for 0.3.0')
    group = cli.add_mutually_exclusive_group()
    group.add_argument('--capture',type=Path,help='Run paired routes with an archived 0.3.0 Dist folder')
    group.add_argument('--collect',action='store_true',help='Recheck paired routes in the native capture folders')
    cli.add_argument('--resume',action='store_true',help='Reuse finished captures with matching binaries, repeat their checks')
    args = cli.parse_args()
    if args.resume and not args.capture:
        cli.error('--resume requires --capture')
    if not args.prior_matrix and not args.capture and not args.collect:
        cli.error('Specify --prior-matrix, --capture or --collect')
    REPORT.mkdir(exist_ok=True,parents=True)
    if args.prior_matrix:
        historical(args.prior_matrix, REPORT)
    if args.capture or args.collect:
        pairs(REPORT, args.capture, args.resume)
