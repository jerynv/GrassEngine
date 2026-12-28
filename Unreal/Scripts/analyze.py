"""Verify a complete instrumented run, then summarize per-pass and pooled timing."""
import argparse
import csv
import json
import math
import statistics
from pathlib import Path


def summarize(source, variants=('ground', 'full', 'adaptive')):
    with source.open(encoding='utf-8-sig') as f:
        rows = list(csv.DictReader(f))
    sizes = {(int(r['width']), int(r['height'])) for r in rows}
    if len(sizes) != 1 or min(next(iter(sizes))) < 1:
        raise ValueError(f'Unexpected viewport dimensions {sizes}')
    if len(rows) != 3*3*360:
        raise ValueError(f'Incomplete capture with {len(rows)} rows')
    timings = ('wall_ms', 'game_ms', 'render_ms', 'gpu_ms', 'draws', 'primitives')

    def metrics(treatment):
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

    report = {'resolution': list(next(iter(sizes))), 'rows': len(rows), 'variants': {}}
    for name in variants:
        group = [r for r in rows if r['variant'] == name]
        passes = []
        for rep in range(1,4):
            frame_set = [r for r in group if int(r['repeat']) == rep]
            if [int(r['frame']) for r in frame_set] != list(range(360)):
                raise ValueError(f'Bad sample sequence in {name} pass {rep}')
            passes.append(metrics(frame_set))
        report['variants'][name] = {'pooled': metrics(group), 'passes': passes}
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
