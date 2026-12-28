"""Capture the three terrain modes with a matched camera in the packaged game."""
import argparse
import csv
import json
from pathlib import Path
import re
import subprocess
import sys

import numpy as np
from PIL import Image

from valley_evidence import SCRIPTS, layouts, read_log, valley
from mountain_report import ROOT

VIEWS = {
    'overlook': (11, 1337, 'seeded', 'summer'),
    'bank': (10, 1337, 'seeded', 'summer'),
    'alpine': (11, 9000, 'day', 'summer'),
    'face': (12, 9000, 'day', 'summer'),
    'gorge': (11, 206, 'day', 'summer'),
    'winter': (11, 1337, 'day', 'winter'),
}
MODES = {'valley': '', 'off': '-hills', 'full': '-full'}


def photograph(distribution, reuse, label, view, seed, light, season, mode, scale=1.0):
    folder = valley.ROOT / label
    if not reuse:
        subprocess.run([sys.executable, SCRIPTS/'valley.py', 'look', '--app', '--startup',
                        '--distribution', distribution, '--topology', mode, '--view', str(view),
                        '--height', '1080', '--seed', str(seed), '--light', light,
                        '--season', season, '--relief', str(scale), '--label', label], check=True)
    report = read_log(folder, 'look')
    pose, = re.findall(r'Valley image view (\(X=[^\r\n]+? pitch [-.\d]+ yaw [-.\d]+)', report)
    census, = layouts(report)
    if census['seed'] != seed:
        raise ValueError(f'Wrong seed in {label}')
    counts = {k: v for k, v in census.items() if not k.endswith('Ms')}
    mountains = re.findall(r'Valley mountains \| (\d+) rock, (\d+) timber triangles, ([\d.]+) m peak', report)
    if len(mountains) != int(mode != 'off'):
        raise ValueError(f'Wrong number of mountain builds in {label}')
    terrain = None
    if mountains:
        rock, timber, height = mountains[0]
        terrain = dict(rock=int(rock), timber=int(timber), peak_m=float(height))
    image = folder / 'view.png'
    with Image.open(image) as photo:
        if photo.size != (1920, 1080):
            raise ValueError(f'Wrong capture size in {label}')
    return pose, counts, terrain, image


def encode(image, name):
    subprocess.run(['cwebp', '-quiet', '-m', '6', '-q', '93', image, '-o', ROOT/(name+'.webp')], check=True)


def capture(name, distribution, reuse=False):
    view, seed, light, season = VIEWS[name]
    photos, cameras, counts, relief = {}, [], [], {}
    for mode in MODES:
        label = f'Mountains-{name}-{mode}'
        pose, census, terrain, photos[mode] = photograph(distribution, reuse, label, *VIEWS[name], mode)
        cameras.append(pose)
        counts.append(census)
        if terrain:
            relief[mode] = terrain

    if len(set(cameras)) != 1 or any(c != counts[0] for c in counts):
        raise ValueError(f'Camera or vegetation changed in {name}')
    if (relief['valley']['rock'] >= relief['full']['rock']
            or relief['full']['timber'] != relief['valley']['timber']):
        raise ValueError(f'Inconsistent terrain detail in {name}')

    def pixels(mode):
        with Image.open(photos[mode]) as photo:
            return np.asarray(photo, dtype=np.int16)[:, :, :3]

    # Compare the original frames before encoding anything for the guide.
    delta = np.abs(pixels('valley') - pixels('full'))
    for mode, image in photos.items():
        encode(image, name + MODES[mode])
    return dict(view=view, seed=seed, light=light, season=season, camera=cameras[0],
                population=counts[0], **relief, mean_abs_rgb=round(float(delta.mean()), 4),
                pixels_over_8_pct=round(100 * float((delta.max(axis=2) > 8).mean()), 4))


def heights(overlook, distribution, reuse):
    # The overlook tilts up as the player raises the peak.
    def location(camera):
        return re.sub(r' pitch [-.\d]+', '', camera)

    with (ROOT/'data/relief.csv').open() as f:
        trials = {float(row['scale']): row for row in csv.DictReader(f)}
    shots = {100: dict(camera=overlook['camera'], **overlook['valley'])}
    for scale, row in sorted(trials.items()):
        percent = round(scale * 100)
        label = f'Mountains-height-{percent}'
        pose, census, terrain, photo = photograph(distribution, reuse, label, *VIEWS['overlook'], 'valley', scale)
        if location(pose) != location(overlook['camera']) or census != overlook['population']:
            raise ValueError(f'Camera location, bearing or planting changed at {scale}')
        if (terrain['rock'] != int(row['rock']) or terrain['timber'] != int(row['timber'])
                or abs(terrain['peak_m'] - float(row['peak_m'])) > 0.051):
            raise ValueError(f'Packaged and editor meshes disagree at {scale}')
        encode(photo, f'height-{percent}')
        shots[percent] = dict(camera=pose, **terrain)
        print(label, pose, terrain['peak_m'], flush=True)
    (ROOT/'data/heights.json').write_text(json.dumps(shots, indent=2, sort_keys=True)+'\n')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--distribution', type=Path, default=valley.DIST)
    cli.add_argument('--reuse', action='store_true', help='Re-read existing shots instead of launching the app')
    args = cli.parse_args()
    result = {}
    for scene in VIEWS:
        result[scene] = capture(scene, args.distribution.resolve(), args.reuse)
        print(scene, result[scene]['camera'], result[scene]['mean_abs_rgb'], flush=True)
    (ROOT/'data/poses.json').write_text(json.dumps(result, indent=2) + '\n')
    heights(result['overlook'], args.distribution.resolve(), args.reuse)
