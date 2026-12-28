"""Compare a 2 mm camera step across a grass tile edge with the same step on either side."""
import argparse
import csv
from pathlib import Path
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CAPTURE = ROOT / 'Unreal/Meadow/Saved/ValleyCapture'
# Site, axis, line crossed, perpendicular cell, tile width, eye height, yaw, pitch.
# Look towards the entering or departing tile in each case.
CAMERAS = [
    ('bank', 'x', 1, -3, 32, 21, 12, -16),
    ('pasture', 'x', 10, 7, 32, 14, 182, -24),
    ('moor', 'x', 12, 11, 32, 12, 184, -32),
    ('wall', 'x', 5, 3, 64, 23, 181, -22),
    ('track', 'x', 6, 7, 64, 16, 179, -26),
    ('crags', 'x', 9, 8, 64, 21, 181, -30),
    ('bank', 'y', -2, 1, 32, 13, 89, -16),
    ('pasture', 'y', 8, 9, 32, 13, -90, -14),
    ('moor', 'y', 12, 12, 32, 10, 88, -10),
    ('wall', 'y', 4, 5, 64, 21, 91, -12),
    ('track', 'y', 8, 6, 64, 19, -92, -15),
    ('crags', 'y', 9, 9, 64, 20, -90, -24),
]
OFFSETS = (-.003, -.001, .001, .003)


def location(camera, offset):
    _, axis, line, cell, width, eye, yaw, pitch = camera
    # SwardWindow staggers adjacent rows/columns by 2 m. The outer grid
    # doubles that distance and has a 1 m offset in both directions.
    scale = width // 32
    origin = scale - 1
    crossing = origin + width * line - scale * 2 * (cell % 5 - 2) + offset
    other = origin + width * cell + scale * 15.75
    x, y = (crossing, other) if axis == 'x' else (other, crossing)
    return x, y, eye, yaw, pitch, 66


def capture(index, offset):
    command = [
        sys.executable, ROOT / 'Unreal/Scripts/valley.py', 'look', '--app', '--startup',
        '--view', '16', '--seed', '1337', '--height', '810', '--cloud-time', '2',
        '--label', f'HighlandEdge{index}',
    ]
    for camera in CAMERAS:
        command.extend(['--camera', *map(str, location(camera, offset))])
    subprocess.run(command, check=True)


def compare(a, b):
    difference = np.abs(a - b).mean(axis=2)
    # Drop five rows at each edge to get full 16 x 16 blocks.
    blocks = difference[5:-5].reshape(50, 16, 90, 16).mean(axis=(1, 3))
    stats = difference.mean(), np.percentile(blocks, 99), blocks.max()
    return [round(float(v), 5) for v in stats]


def measure(output):
    results = []
    for j, camera in enumerate(CAMERAS):
        images = []
        for i in range(len(OFFSETS)):
            path = CAPTURE / f'HighlandEdge{i}' / f'view-{j:02d}.png'
            with Image.open(path) as image:
                if image.size != (1440, 810) or image.convert('L').getextrema()[1] == 0:
                    raise ValueError(f'Invalid capture at {path}')
                images.append(np.asarray(image.convert('RGB'), dtype=np.int16))
        x, y, *_ = location(camera, 0.)
        for i, step in enumerate(('before', 'across', 'after')):
            stats = compare(images[i], images[i + 1])
            results.append([camera[0], camera[1], camera[4], x, y, step, *stats])
    with output.open('w', newline='') as dest:
        writer = csv.writer(dest, lineterminator='\n')
        writer.writerow(['view', 'axis', 'tile_m', 'x_m', 'y_m', 'step', 'rgb_mae', 'block_p99', 'block_max'])
        writer.writerows(results)
    for left, edge, right in zip(results[::3], results[1::3], results[2::3]):
        baseline = (left[6] + right[6]) / 2
        print(f'{edge[0]} {edge[1]} | RGB change {edge[6]:.5f}, controls {baseline:.5f}, extra {edge[6]-baseline:+.5f}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reuse', action='store_true', help='Measure the existing set of captures')
    parser.add_argument('--output', type=Path, default=CAPTURE / 'edges.csv')
    args = parser.parse_args()
    if not args.reuse:
        for index, offset in enumerate(OFFSETS):
            capture(index, offset)
    measure(args.output)
