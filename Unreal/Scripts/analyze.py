"""Verify a complete instrumented run, then summarize per-pass and pooled timing."""
import argparse
import csv
import json
import math
import statistics
from pathlib import Path


def metrics(treatment, timings):
    result = {}
    for key in timings:
        samples = sorted(float(row[key]) for row in treatment)
        if any(not math.isfinite(value) or value < 0 for value in samples):
            raise ValueError(f'Invalid counter {key}')
        if not samples[0] and key == 'wall_ms':
            raise ValueError('Invalid frame clock')
        if statistics.median(samples) <= 0:
            result[key] = None
            continue
        result[key] = {
            'median': round(statistics.median(samples), 4),
            'p95': round(samples[math.ceil(len(samples)*.95)-1], 4)
        }
    return result


def summarize_hike(source, width, height):
    with source.open(encoding='utf-8-sig') as f:
        rows = list(csv.DictReader(f))
    if [int(r['frame']) for r in rows] != list(range(1201)):
        raise ValueError('Incomplete hike')
    if any((int(r['width']), int(r['height'])) != (width, height) for r in rows):
        raise ValueError('Hike resolution changed')
    points = [tuple(float(r[k]) for k in ('x_m','y_m','ground_m')) for r in rows]
    for i, (x, y, z) in enumerate(points):
        if not all(map(math.isfinite, (x,y,z))) or z <= 0 or abs(x - (21 + 774*i/1200)) > .001:
            raise ValueError(f'Unexpected position at frame {i}')
        if i and abs(z-points[i-1][2]) > 3:
            raise ValueError(f'Height discontinuity at frame {i}')
        if int(rows[i]['patches']) < 1 or int(rows[i]['tiles']) < 0:
            raise ValueError(f'Invalid ground cover at frame {i}')
    entering = [r for r in rows if int(r['tiles'])]
    steady = [r for r in rows if not int(r['tiles'])]
    if not entering or not steady:
        raise ValueError('Missing movement samples')
    timings = ('wall_ms','game_ms','render_ms','gpu_ms','move_ms','draws','primitives')
    return {
        'resolution': [width,height], 'rows': len(rows),
        'path_m': round(sum(math.dist(a,b) for a,b in zip(points,points[1:])), 2),
        'rise_m': round(points[-1][2]-points[0][2], 2),
        'peak_patches': max(int(r['patches']) for r in rows),
        'crossing_frames': len(entering), 'all': metrics(rows,timings),
        'crossing': metrics(entering,('move_ms',))['move_ms'],
        'steady': metrics(steady,('move_ms',))['move_ms']
    }


def summarize(source, variants=('ground', 'full', 'adaptive')):
    with source.open(encoding='utf-8-sig') as f:
        rows = list(csv.DictReader(f))
    sizes = {(int(r['width']), int(r['height'])) for r in rows}
    if len(sizes) != 1 or min(next(iter(sizes))) < 1:
        raise ValueError(f'Unexpected viewport dimensions {sizes}')
    if len(rows) != 3*3*360:
        raise ValueError(f'Incomplete capture with {len(rows)} rows')
    timings = ('wall_ms', 'game_ms', 'render_ms', 'gpu_ms', 'draws', 'primitives')

    report = {'resolution': list(next(iter(sizes))), 'rows': len(rows), 'variants': {}}
    for name in variants:
        group = [r for r in rows if r['variant'] == name]
        passes = []
        for rep in range(1,4):
            frame_set = [r for r in group if int(r['repeat']) == rep]
            if [int(r['frame']) for r in frame_set] != list(range(360)):
                raise ValueError(f'Bad sample sequence in {name} pass {rep}')
            passes.append(metrics(frame_set,timings))
        report['variants'][name] = {'pooled': metrics(group,timings), 'passes': passes}
    return report


if __name__ == '__main__':
    cli = argparse.ArgumentParser()
    cli.add_argument('csv', type=Path)
    cli.add_argument('-o', '--output', type=Path, required=True)
    args = cli.parse_args()
    result = summarize(args.csv)
    args.output.write_text(json.dumps(result, indent=2)+'\n')
    print(result['resolution'], result['rows'], 'verified frames')
    for variant, stats in result['variants'].items():
        print(variant, stats['pooled'])
