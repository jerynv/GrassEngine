"""Summarize the matched mountain passes and refresh the offline comparison."""
from argparse import ArgumentParser
from base64 import b64encode
import csv
import json
import math
from pathlib import Path
import re
from statistics import mean, median

ROOT = Path(__file__).resolve().parents[1] / 'docs/mountains'
SEEDS = (1337, 9000, 17, 1, 0, 2, 5, 12, 206)
METHODS = {
    'valley': 'Valley',
    'rings-200': 'Rings 200',
    'rings-256': 'Rings 256',
    'martini-25m': 'MARTINI 25 m',
    'martini-3px': 'MARTINI 3 px',
    'martini-2px': 'MARTINI 2 px',
    'martini-1px': 'MARTINI 1 px',
    'dense': 'Full mesh',
}
VIEWS = [('bank', 'Bank', 'BankFrames'), ('overlook', 'Overlook', 'RangeFrames'),
         ('face', 'Summit', 'FaceFrames')]


def read_rows(path):
    with path.open(newline='') as f:
        for row in csv.DictReader(f):
            if not all(math.isfinite(float(v)) and float(v) >= 0
                       for k, v in row.items() if k != 'method'):
                raise ValueError(f'Invalid measurement in {path}')
            yield (row['method'], int(row['seed'])), row


def measurements(folder=ROOT/'data'):
    sky = {}
    for key, row in read_rows(folder/'skyline.csv'):
        errors = [float(row[k]) for k in ('p50_px', 'p95_px', 'p99_px', 'max_px')]
        if key in sky or sorted(errors) != errors or float(row['fraction_above_1px']) > 1:
            raise ValueError(f'Invalid skyline series for {key}')
        sky[key] = row

    blocks = {(m, s): [] for m in METHODS for s in SEEDS}
    for key, row in read_rows(folder/'geometry.csv'):
        samples = blocks[key]
        if (int(row['block']) != len(samples) or row['triangles'] != sky[key]['triangles']
                or float(row['gpu_ms']) <= 0 or int(row['overlap_pixels']) <= 0):
            raise ValueError(f'Invalid depth pass for {key}')
        samples.append(row)

    series = []
    for method, label in METHODS.items():
        groups = [blocks[method, s] for s in SEEDS]
        if any(len(group) != 80 for group in groups):
            raise ValueError(f'Incomplete GPU blocks for {label}')
        # Give each landscape one vote, including those where the variant is slow.
        times = [median(float(r['gpu_ms']) for r in group) for group in groups]
        series.append(dict(
            name=label,
            count=round(mean(int(group[0]['triangles']) for group in groups)),
            gpu=round(median(times), 7),
            depth=median(float(group[0]['depth_p95_pct']) for group in groups),
            sky=max(float(sky[method, s]['max_px']) for s in SEEDS)))
    return series


def import_frames():
    from valley_evidence import layouts, read_log, summarize, valley
    order = ('original', 'full', 'valley', 'valley', 'original', 'full', 'full', 'valley', 'original')
    builds = []
    for view, _, folder in VIEWS:
        capture = valley.ROOT / folder
        frames = capture/'frames.csv'
        stats = json.loads((capture/'summary.json').read_text())
        calculated = summarize(frames, ('original', 'valley', 'full'))
        if any(stats[k] != v for k, v in calculated.items()):
            raise ValueError(f'Inconsistent frame statistics for {view}')
        log = read_log(capture, 'ranges')
        # The app generates the starting scene once before the nine passes.
        records = layouts(log)
        ranges = re.findall(r'Valley mountains \| (\d+) rock, (\d+) timber triangles, '
                            r'([\d.]+) m peak, \d+ m half-width \| sample ([\d.]+) ms, '
                            r'mesh ([\d.]+) ms, submit ([\d.]+) ms', log)
        if len(records) != 10 or len(ranges) != 7:
            raise ValueError(f'Incomplete scene generation log for {view}')
        series = iter(ranges[1:])
        for i, (mode, record) in enumerate(zip(order, records[1:]), 1):
            values = next(series) if mode != 'original' else [0]*6
            if (int(values[0]) >= 1048576) != (mode == 'full') or record['seed'] != stats['seed']:
                raise ValueError(f'Unexpected terrain in {view} pass {i}')
            # In the sample, Off releases the cached field. Only consecutive
            # mountain passes share the unscaled rock samples.
            reused = i > 1 and mode != 'original' and order[i-2] != 'original'
            builds.append([view, i, mode, record['seed'], record['layoutMs'],
                           record['submitMs'], int(reused), *values])
        (ROOT/'data'/f'{view}.csv').write_bytes(frames.read_bytes())
        (ROOT/'data'/f'{view}.json').write_text(json.dumps(stats, indent=2)+'\n')
    with (ROOT/'data/build.csv').open('w', newline='') as out:
        writer = csv.writer(out, lineterminator='\n')
        writer.writerow('view pass mode seed layout_ms total_ms reused rock timber peak_m sample_ms mesh_ms submit_ms'.split())
        writer.writerows(builds)


def camera_times():
    results = []
    for view, label, _ in VIEWS:
        frames = json.loads((ROOT/'data'/f'{view}.json').read_text())
        for mode, surface in [('original', 'Hills'), ('valley', 'Valley'), ('full', 'Full')]:
            times = frames['variants'][mode]['pooled']['gpu_ms']
            results.append(dict(name=f'{label} · {surface}', frame=times['median'], tail=times['p95']))
    return results


def unity_times():
    with (ROOT.parents[1]/'Unity/Documentation~/mountains-gpu.csv').open(newline='') as source:
        samples = list(csv.DictReader(source))
    results = []
    for view, label in [(0, 'Bank'), (5, 'Overlook'), (6, 'North face'), (7, 'Pass')]:
        group = [r for r in samples if int(r['camera']) == view]
        if [int(row['round']) for row in group] != list(range(90)):
            raise ValueError(f'Incomplete Unity timing series for {label}')
        for mode, surface in [('previous', 'Hills'), ('current', 'Ranges'), ('dense', 'Full')]:
            value = median(float(row[mode+'_ms']) for row in group)
            results.append(dict(name=f'{label} · {surface}', unity=round(value, 7)))
    return results


def update_chart(page, data):
    pattern = r'const measurements = .*?;'
    lifts = json.loads((ROOT/'data/heights.json').read_text())
    heights = [dict(name=f"{int(p)/100:.2f}× · {row['peak_m']:,.0f} m", height=row['rock'], percent=p)
               for p, row in sorted(lifts.items(), key=lambda item: int(item[0]))]
    series = dict(mesh=data, cameras=camera_times(), unity=unity_times(), heights=heights)
    script = 'const measurements = ' + json.dumps(series, ensure_ascii=False, separators=(',', ':')) + ';'
    result, n = re.subn(pattern, lambda _: script, page)
    if n != 1:
        raise ValueError('Expected one set of chart values')
    return result


def portable(page):
    def embed(match):
        photo = ROOT / match[1]
        mime = {'.png': 'png', '.webp': 'webp'}[photo.suffix]
        return 'src="data:image/' + mime + ';base64,' + b64encode(photo.read_bytes()).decode() + '"'
    return re.sub(r'src="([^"]+)"', embed, page)


if __name__ == '__main__':
    cli = ArgumentParser(description=__doc__)
    cli.add_argument('--frames', action='store_true', help='Import the bank, overlook and summit app captures')
    cli.add_argument('--refresh', action='store_true', help='Update the chart in docs/mountains')
    cli.add_argument('--portable', type=Path, help='Write a copy with all photos embedded')
    args = cli.parse_args()
    if args.frames:
        import_frames()
    rows = measurements()
    print('Method             Triangles    GPU ms  p95 depth %   Worst px')
    for item in rows:
        print('{name:17s} {count:>10,}  {gpu:8.5f}  {depth:11.5f}  {sky:9.5f}'.format(**item))
    index = ROOT / 'index.html'
    output = update_chart(index.read_text(), rows)
    if args.refresh:
        index.write_text(output)
    if args.portable:
        if args.portable.resolve() == index:
            cli.error('Choose another file for the portable copy')
        args.portable.parent.mkdir(parents=True, exist_ok=True)
        args.portable.write_text(portable(output))
