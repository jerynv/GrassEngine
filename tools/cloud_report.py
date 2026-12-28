"""Collect stills, the tour and frame times from the packaged Unreal demo."""
from argparse import ArgumentParser
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
GALLERY = ROOT/'docs/clouds'
sys.path.insert(0, str(ROOT/'Unreal/Scripts'))
from analyze import summarize

# The keys name the stills. Each cut has a landscape seed and a separate
# shape seed, in playback order.
TOUR = {
    'cumulus': (1337, 18), 'cirrus': (206, -244), 'lenticular': (9000, 101),
    'stratocumulus': (206, -244), 'cumulonimbus': (1337, 18), 'mammatus': (206, -244),
    'supercell': (1337, 18), 'sea': (9000, 101),
}
LIGHTS = ('morning', 'day', 'silver', 'evening', 'afterglow', 'moon', 'mist', 'storm')
CHANGES = {'wind': ('CloudLater', 82, 18), 'seed': ('CloudReseed', 2, 114)}
# These valleys select the same summer and winter families in both demos.
SEASONAL = {
    1337: ('Cumulus', 'Cirrus'),
    1336: ('Lenticular', 'Sea of clouds'),
    1345: ('Cirrus', 'Stratocumulus'),
    12: ('Stratocumulus', 'Stratocumulus'),
    133: ('Sea of clouds', 'Sea of clouds'),
    7: ('Cumulonimbus', 'Sea of clouds'),
    4: ('Mammatus', 'Sea of clouds'),
    0: ('Supercell', 'Sea of clouds'),
}
CASES = {
    'balanced': ('CloudBalanced', 13, 'cumulus', 'balanced', 900),
    'bank': ('CloudBank', 10, 'cumulus', 'balanced', 900),
    'stratus': ('CloudStratus', 13, 'stratocumulus', 'balanced', 900),
    'fast': ('CloudFast', 13, 'cumulus', 'fast', 900),
    'cinema': ('CloudCinema', 13, 'cumulus', 'cinematic', 900),
    'balanced-4k': ('Cloud4KBalanced', 13, 'cumulus', 'balanced', 2160),
    'stratus-4k': ('Cloud4KStratus', 13, 'stratocumulus', 'balanced', 2160),
    'fast-4k': ('Cloud4KFast', 13, 'cumulus', 'fast', 2160),
    'cinema-4k': ('Cloud4KCinema', 13, 'cumulus', 'cinematic', 2160),
}
TREATMENTS = ('clear', 'original', 'clouds')
ORDER = ('bank', 'balanced', 'stratus', 'fast', 'cinema',
         'balanced-4k', 'stratus-4k', 'fast-4k', 'cinema-4k')


def run(action, name, *args):
    subprocess.run([sys.executable, ROOT/'Unreal/Scripts/valley.py', action, '--app',
                    '--startup', '--label', name, *args], check=True)


def seasons():
    for seed, families in SEASONAL.items():
        for season, family in zip(('summer', 'winter'), families):
            yield seed, season, family, f'valley-{seed}-{season}'


def record_seasons():
    for seed, season, _, name in seasons():
        run('look', name, '--seed', str(seed), '--season', season, '--view', '13', '--cloud-time', '2')


def record():
    # Each invocation uses the same sandboxed screenshot directory. Keep runs serial.
    for case in ORDER:
        name, view, family, quality, height = CASES[case]
        run('skybench', name, '--view', str(view), '--height', str(height), '--light', 'day',
            '--cloud', family, '--cloud-quality', quality)
    run('weather', 'CloudTour', '--height', '1080', '--cloud-quality', 'cinematic')
    run('look', 'CloudHeroDawn', '--view', '11', '--height', '1440', '--cloud', 'cumulus',
        '--cloud-time', '2', '--cloud-seed', '114', '--light', 'morning', '--cloud-quality', 'cinematic')
    for light in LIGHTS:
        run('look', 'CloudLight-'+light, '--view', '13', '--light', light, '--cloud-time', '2')
    for name, seconds, seed in CHANGES.values():
        run('look', name, '--view', '13', '--cloud', 'cumulus', '--light', 'day',
            '--cloud-time', str(seconds), '--cloud-seed', str(seed))
    record_seasons()
    return ROOT/'Unreal/Meadow/Saved/ValleyCapture'


def check_tour(log):
    landscape = None
    cuts = []
    for line in log.splitlines():
        seed = re.search(r'Valley seed (-?\d+) \|', line)
        if seed:
            landscape = int(seed[1])
        # Ignore the seasonal sky loaded before the first cut.
        cloud = re.search(r'Valley clouds ([A-Za-z]+)(?: of clouds)? seed (-?\d+) preset 2\b', line)
        if cloud:
            cuts.append((cloud[1].lower(), (landscape, int(cloud[2]))))
    if cuts != list(TOUR.items()):
        raise ValueError(f'The sky tour has changed. Check the gallery captions against {cuts}')


def capture(folder):
    def image(source, dest):
        subprocess.run(['cwebp', '-quiet', '-q', '94', source, '-o', GALLERY/f'{dest}.webp'], check=True)

    folder = folder.resolve()
    check_tour((folder/'CloudTour/weather.log').read_text(errors='replace'))
    # Reseeding should change the clouds without panning the camera or
    # regenerating the valley. Check the actual poses in the player logs.
    def pose(name):
        log = (folder/name/'look.log').read_text(errors='replace')
        camera = re.search(r'Valley image view (.+)', log)
        population = re.search(r'Valley seed 1337 \| (.+?) \| layout ', log)
        if not camera or not population:
            raise ValueError(f'Missing camera or landscape in {name}')
        return camera.group(1), population.group(1)

    base = pose('CloudLight-day')
    for name in [*('CloudLight-'+key for key in LIGHTS), *(row[0] for row in CHANGES.values())]:
        if pose(name) != base:
            raise ValueError(f'{name} changed the camera or landscape')

    for case, (name, view, family, quality, height) in CASES.items():
        run = folder/name
        meta = json.loads((run/'summary.json').read_text())
        expected = dict(seed=1337, season='summer', light='day', cloud=family, cloud_quality=quality,
                        cloud_seed=None, cloud_speed=None, cloud_time=None, view=view, relief=1,
                        resolution=[height*16//9, height])
        for key, value in expected.items():
            if key not in meta or meta[key] != value:
                raise ValueError(f'{name} has {key}={meta.get(key)}, expected {value}')
        frames = run/'frames.csv'
        if meta['variants'] != summarize(frames, TREATMENTS)['variants']:
            raise ValueError(f'{name} does not match its capture')
        shutil.copyfile(frames, GALLERY/'data'/f'{case}.csv')
        for kind in TREATMENTS:
            image(run/f'{kind}.png', f'{case}-{kind}')
    for i, family in enumerate(TOUR):
        image(folder/'CloudTour'/f'weather-{i:02d}.png', family)
    image(folder/'CloudHeroDawn/view.png', 'valley')
    for light in LIGHTS:
        image(folder/f'CloudLight-{light}'/'view.png', 'light-'+light)
    for change, (name, _, _) in CHANGES.items():
        image(folder/name/'view.png', change)
    for seed, season, family, name in seasons():
        log = (folder/name/'look.log').read_text(errors='replace')
        expected = f'Valley clouds {family}  /  Seasonal seed {seed-1319} preset 1'
        season_id = 1 if season == 'summer' else 3
        if expected not in log or f'Valley seed {seed} |' not in log or f'-ValleySeason={season_id} ' not in log:
            raise ValueError(f'Unexpected automatic weather for {name}')
        image(folder/name/'view.png', name)
    shutil.copyfile(folder/'CloudTour/Clouds.mp4', GALLERY/'Clouds.mp4')


def measurements():
    data = {}
    for case in CASES:
        stats = summarize(GALLERY/'data'/f'{case}.csv', TREATMENTS)
        height = CASES[case][-1]
        if stats['resolution'] != [height*16//9, height]:
            raise ValueError(f'Unexpected viewport for {case}')
        data[case] = [[stats['variants'][v]['pooled']['gpu_ms'][p] for p in ('median', 'p95')]
                      for v in TREATMENTS]
    return data


def update_table(guide, data):
    rows = []
    for key in ORDER:
        _, view, family, quality, height = CASES[key]
        name = 'Riverbank' if view == 10 else family.title()
        if height == 2160:
            name += ' 4K'
        cells = [f'[{name}, {quality.title()}](data/{key}.csv)']
        cells.extend(f'[{mid:.2f} / {p95:.2f}]({key}-{name}.webp)'
                     for name, (mid, p95) in zip(TREATMENTS, data[key]))
        rows.append('| ' + ' | '.join(cells) + ' |')
    result, count = re.subn(r'(?<=\| --- \| ---: \| ---: \| ---: \|\n)(?:\| .*\|\n)+',
                            '\n'.join(rows)+'\n', guide)
    if count != 1:
        raise ValueError('Missing frame time table')
    return result


if __name__ == '__main__':
    cli = ArgumentParser(description=__doc__)
    source = cli.add_mutually_exclusive_group()
    source.add_argument('--capture', type=Path, help='ValleyCapture folder containing the named runs')
    source.add_argument('--record', action='store_true', help='Run the packaged demo and replace the gallery captures')
    args = cli.parse_args()
    if args.record or args.capture:
        capture(record() if args.record else args.capture)
    results = measurements()
    guide = GALLERY/'README.md'
    guide.write_text(update_table(guide.read_text(), results))
    for key, series in results.items():
        print(key, *[f'{median:.2f} / {p95:.2f}' for median, p95 in series])
