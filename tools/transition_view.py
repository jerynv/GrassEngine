"""Build the side-by-side evidence viewer from the unscaled captures."""
import argparse
import base64
import csv
import math
import json
import os
import subprocess
from html import escape
from pathlib import Path
from transition_evidence import REPORT, ROOT, BANDS, STEPS


def clump_trace(folder, illuminated=False):
    # The movies show the center clump of the lower row. Match that clump in
    # the uncompressed measurements, one value at every replay position.
    output = {name: [] for name in BANDS}
    start = {}
    with (folder/('lit.csv' if illuminated else 'clumps.csv')).open(newline='') as file:
        for row in csv.DictReader(file):
            if row['clump'] != '4':
                continue
            band, step = row['band'], int(row['step'])
            if step != len(output[band]):
                raise ValueError(f'Missing or duplicated frame in {band}')
            if step == 0 and illuminated:
                start[band] = [int(row[key+'_sum_rgb']) for key in ('before', 'after')]
            values = []
            for i, key in enumerate(('before', 'after')):
                if illuminated:
                    values.append(round(100*int(row[key+'_delta_rgb'])/start[band][i], 3))
                else:
                    values.append(int(row[key+'_xor']))
            output[band].append(values)
    if any(len(trace) != STEPS or trace[0] != [0, 0] for trace in output.values()):
        raise ValueError('Missing trace or unexpected starting position')
    return output


def moving_trace(folder):
    """Two legs of the plain tuft clip, including the turn at the far end."""
    if not (folder/'travel.csv').exists():
        return None
    with (folder/'travel.csv').open(newline='') as file:
        rows = [r for r in csv.DictReader(file) if r['band']=='near' and r['clump']=='plain']
    expected = [(way, i) for way in ('out', 'in') for i in range(171)]
    if [(r['direction'], int(r['frame'])) for r in rows] != expected:
        raise ValueError('Unexpected camera path')
    curve = []
    previous = None
    for row in rows:
        area = [int(row[key+'_area']) for key in ('before', 'after')]
        if min(area) <= 0:
            raise ValueError('Missing clump in the moving shot')
        # The second leg begins after a stationary warmup. Neither the cut
        # nor the first frame is a single frame of continuous movement.
        if row['frame']=='0':
            previous = area
        curve.append([round(100*abs(x-y)/max(x,y),3) for x,y in zip(area,previous)])
        previous = area
    peak = max(range(len(curve)), key=lambda i:curve[i][0])
    return dict(curve=curve, peak=peak, distances=[round(float(r['distance_cm'])/100,2) for r in rows])


def build(folder, output, mode='relative'):
    def source(path, photo=False):
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f'Missing media {path}')
        if mode != 'relative' and photo:
            # Keep the full camera resolution. Large inspection photos need
            # compression to fit all seasons and both engines into one page.
            encoded = subprocess.check_output(['cwebp', '-quiet', '-q', '96', '-sharp_yuv', path, '-o', '-'])
            if mode == 'inline':
                local = output.parent/'grass-viewer-media'/path.with_suffix('.webp').name
                local.parent.mkdir(exist_ok=True, parents=True)
                local.write_bytes(encoded)
                return escape(str(local.resolve()))
            return 'data:image/webp;base64,'+base64.b64encode(encoded).decode()
        if mode == 'portable' or (mode == 'inline' and path.suffix == '.mp4'):
            mime = 'video/mp4' if path.suffix == '.mp4' else 'image/png'
            return f'data:{mime};base64,'+base64.b64encode(path.read_bytes()).decode()
        if mode == 'inline':
            return escape(str(path.resolve()))
        return escape(os.path.relpath(path, output.parent))

    assets = []
    lit = (folder/'lit.json').is_file()
    clips = ['bank', *BANDS]
    walk = (folder/'walk.mp4').exists()
    if walk:
        clips.append('walk')
    travel = moving_trace(folder)
    if travel:
        clips.append('travel')
    if lit:
        clips.extend('lit-'+name for name in BANDS)
    for clip in clips:
        video = source(folder/(clip+'.mp4'))
        still = source(folder/(clip+'.png'))
        assets.append(f'<img id="img-{clip}" src="{still}" alt="">')
        assets.append(f'<video id="vid-{clip}" src="{video}" muted playsinline preload="none"></video>')
    wide = ['winter', 'ridge', 'summer']
    for key in wide+['unity']:
        for v in ('before', 'after'):
            path = folder/f'{key}-{v}.png'
            if key == 'unity':
                variant = 'hard' if v == 'before' else 'smooth'
                path = ROOT/'Unity/Documentation~'/f'winter-ridge-{variant}.png'
            assets.append(f'<img id="img-{key}-{v}" src="{source(path, photo=True)}" alt="">')
    sweeps = json.loads((folder/'sweeps.json').read_text())
    bank = json.loads((folder/'bank.json').read_text())
    if list(sweeps) != list(BANDS) or bank['frame'] != 1175:
        raise ValueError('Unrecognised sweep or bank frame')
    results = []
    masks = clump_trace(folder)
    color = clump_trace(folder, True) if lit else None
    for level, name in enumerate(BANDS):
        stats = sweeps[name]
        row = stats['per_clump_switches'][4]
        if row['clump'] != 4 or masks[name][row['step']] != [row['before_xor'], row['after_xor']]:
            raise ValueError(f'Unexpected replay clump in {name}')
        results.append(dict(name=name, masks=masks[name], color=color[name] if lit else None,
                            label=f'LOD {level} → {level+1}' if level < 3 else 'Final cull',
                            before=stats['before']['peak_xor_pixels'], after=stats['after']['peak_xor_pixels'],
                            reduction=stats['peak_reduction_pct'], switch=row['step']))
    delta = round((1-bank['after']['moving_median']/bank['before']['moving_median'])*100)
    timings = {'valley': [], 'lean': []}
    costs = folder/'paired/summary.csv'
    if costs.is_file():
        with costs.open(newline='') as file:
            for row in csv.DictReader(file):
                if row['treatment'] not in timings or row['counter'] != 'gpu_ms':
                    continue
                before, after = float(row['before_ms']), float(row['after_ms'])
                if not all(math.isfinite(x) and x > 0 for x in (before, after)):
                    raise ValueError('Invalid GPU timing')
                limits = [[float(row[f'{k}_{stat}']) for stat in ('min','max')] for k in ('before','after')]
                if not all(0 < lo <= value <= hi < math.inf for value,(lo,hi) in zip((before,after),limits)):
                    raise ValueError('Invalid GPU timing range')
                timings[row['treatment']].append(dict(seed=int(row['seed']), label=row['habitat'],
                                                      before=before, after=after, limits=limits))
        if any([r['seed'] for r in rows] != [1337,5,17] for rows in timings.values()):
            raise ValueError('Expected all three paired GPU measurements with shadows on and off')
    info = dict(results=results, wide=wide, contrastDrop=delta, timing=timings['valley'],
                lean=timings['lean'], lit=lit, travel=travel, walk=walk)
    page = Path(__file__).with_name('continuity_view.html').read_text()
    page = page.replace('<!--ASSETS-->', '\n'.join(assets)).replace('/*MEASUREMENTS*/{}', json.dumps(info))
    if mode != 'inline':
        page = page.replace('<!--LOCAL-->', """<style>
:root{font-family:system-ui,sans-serif;--radius:12px;--font-mono:ui-monospace,monospace;
--foreground:#1c2c2c;--muted-foreground:#5e696c;--border:#d0dbdc;--secondary:#edf2f0;
--accent:#e1eee7;--chart-1:#b2643b;--chart-2:#127565;--ring:#147f8d;color-scheme:light dark}
body{margin:3.2% auto;padding:0 14px;max-width:870px;background:#fcfdfa}
@media(prefers-color-scheme:dark){:root{--foreground:#eef5f3;--muted-foreground:#abbdb9;
--border:#334644;--secondary:#1d302f;--accent:#243e39;--chart-1:#dba074;--chart-2:#73d7b1;
--ring:#7ad5e2}body{background:#111d1c}}
</style>""")
    output.parent.mkdir(exist_ok=True, parents=True)
    output.write_text(page)
    print(output, output.stat().st_size, 'bytes')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--folder', type=Path, default=REPORT)
    cli.add_argument('--inline', type=Path, help='Embed the clips and use absolute local photo paths')
    cli.add_argument('--portable', type=Path, help='Also export a single offline copy with all media embedded')
    args = cli.parse_args()
    build(args.folder, args.folder/'index.html')
    for mode in ('inline', 'portable'):
        if getattr(args, mode):
            build(args.folder, getattr(args, mode), mode)
