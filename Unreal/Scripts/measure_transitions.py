"""Measure coverage and step-to-step changes from the six-clump Unreal capture."""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from PIL import Image

BANDS = ('near', 'middle', 'far', 'cull')
STEPS = 65


def read_mask(path):
    with Image.open(path) as image:
        if image.size != (1600, 900):
            raise ValueError(f'Unexpected size {image.size} in {path}')
        gray = np.asarray(image.convert('L'))
        if np.any((gray > 20) & (gray < 235)):
            raise ValueError(f'Expected a high-contrast silhouette in {path}')
        return gray >= 128


def clump_counts(pixels, sizes=False):
    # Two rows and three columns with clear vertical and horizontal gaps.
    # Reject moved or intersecting subjects rather than double-count edges.
    row, left, right = (490, 617, 1038) if sizes else (450, 562, 1038)
    if np.any(pixels[row-1:row+1]) or any(np.any(pixels[:,x-1:x+1]) for x in (left,right)):
        raise ValueError('The six-clump calibration grid has moved')
    return [int(np.count_nonzero(pixels[top:bottom, x:end])) for top,bottom in ((0,row),(row,900))
            for x, end in ((0,left),(left,right),(right,1600))]


def mask_frames(source, band):
    if source.is_dir():
        level = BANDS.index(band)
        for step in range(STEPS):
            yield read_mask(source / f'sweep-{level}-{step:03}.png')
        return
    with np.load(source, allow_pickle=False) as archive:
        if set(archive.files) != set(BANDS):
            raise ValueError('Archive must contain the four transitions')
        delta = archive[band]
    if delta.shape != (STEPS, 900, 200) or delta.dtype != np.uint8:
        raise ValueError('Invalid packed mask sequence')
    mask = np.zeros((900, 200), dtype=np.uint8)
    for change in delta:
        mask ^= change
        yield np.unpackbits(mask, axis=1).view(bool)


def pack_masks(source, path):
    # Preserve exact binary masks without shipping the old editor or a folder
    # of 260 PNGs. Successive XORs are sparse, including zero on static frames.
    packed = {}
    for band in BANDS:
        previous = np.zeros((900, 200), dtype=np.uint8)
        delta = np.empty((STEPS, *previous.shape), dtype=np.uint8)
        for step, mask in enumerate(mask_frames(source, band)):
            current = np.packbits(mask, axis=1)
            delta[step] = current ^ previous
            previous = current
        packed[band] = delta
    with path.open('wb') as file:
        np.savez_compressed(file, **packed)


def sweep(folder, band, sizes=False):
    previous = None
    series, clumps = [], []
    for mask in mask_frames(folder, band):
        area = clump_counts(mask, sizes)
        change = [0]*6 if previous is None else clump_counts(mask ^ previous, sizes)
        if previous is None and not min(area):
            raise ValueError(f'Missing calibration clump in {band}')
        series.append((sum(area), sum(change)))
        clumps.append(list(zip(area, change)))
        previous = mask
    return series, clumps


def measure(band, series, control=False):
    first = series[0][0]
    coverage, changes = zip(*series)
    if len(series) != STEPS or not 0.01 < first / (1600*900) < 0.10 or not max(changes):
        raise ValueError(f'Empty, static or misframed sweep in {band}')
    if band == 'cull':
        if any(coverage[-4:]) or max(coverage) > 1.01*first:
            raise ValueError('The sweep must reach empty space after the final cull')
    elif min(coverage) < 0.78*first or max(coverage) > 1.22*first:
        raise ValueError(f'Coverage discontinuity in {band}')
    moving = sum(c > .001*first for c in changes)
    if not control and (max(changes) > .09*first or moving < 16):
        raise ValueError(f'Abrupt silhouette change in {band}')
    return {
        'start_pixels': first, 'end_pixels': coverage[-1],
        'peak_xor_pixels': max(changes), 'peak_step': changes.index(max(changes)),
        'peak_pct_of_initial': round(100*max(changes)/first, 3),
        'steps_above_one_thousandth': moving,
    }


def compare(band, series, control):
    result = dict(after=measure(band, series))
    if control is None:
        return result
    result['before'] = measure(band, control, True)
    if abs(series[0][0]-control[0][0]) > control[0][0] * .04:
        raise ValueError(f'Inconsistent starting silhouettes for {band}')
    peaks = [entry['peak_xor_pixels'] for entry in (result['before'], result['after'])]
    # Control uses the previous materials and explicit HISM switches.
    # These steps mark the original jumps. The peak above includes the
    # entire new trajectory, including movement ahead of each switch.
    old_jumps = [i for i, (_, delta) in enumerate(control) if delta > .01*control[0][0]]
    if not old_jumps or len(old_jumps) > 8 or peaks[1] >= .40*peaks[0]:
        raise ValueError(f'Invalid reference sweep or insufficient smoothing in {band}')
    result.update(peak_reduction_pct=round(100*(1-peaks[1]/peaks[0]), 2),
                  control_jumps=old_jumps,
                  after_peak_at_control_jumps=max(series[i][1] for i in old_jumps))
    return result


def run(folder, output, reference=None, sizes=False):
    data = {}
    rows, subjects = [], []
    for band in BANDS:
        series, clumps = sweep(folder, band, sizes)
        control, baseline = sweep(reference, band, sizes) if reference else (None, None)
        data[band] = compare(band, series, control)
        if reference:
            # A switch per clump, at the largest single-step change in its
            # control run. Other clumps can still be morphing on this step.
            switches = []
            for k in range(6):
                peak = max(range(STEPS), key=lambda j: baseline[j][k][1])
                old = baseline[peak][k][1]
                new = clumps[peak][k][1]
                if old < .20*baseline[0][k][0] or new > .02*old:
                    raise ValueError(f'Unexpected switch for clump {k} in {band}')
                switches.append(dict(clump=k, step=peak, before_xor=old, after_xor=new))
            data[band]['per_clump_switches'] = switches
        for i, (count, delta) in enumerate(series):
            ratio = .34+.84*i/(STEPS-1) if band == 'cull' else .51+.64*i/(STEPS-1)
            rows.append([band, i, f'{ratio:.6f}', *(control[i] if reference else []), count, delta])
            for k, stats in enumerate(clumps[i]):
                subjects.append([band, i, k, *(baseline[i][k] if reference else []), *stats])
    output.mkdir(exist_ok=True, parents=True)
    for name, key, samples in (('sweeps', 'nominal_distance_ratio', rows), ('clumps', 'clump', subjects)):
        with (output/f'{name}.csv').open('w', newline='') as file:
            writer = csv.writer(file, lineterminator='\n')
            writer.writerow(['band', 'step', key, *(['before_area', 'before_xor'] if reference else []),
                             'after_area', 'after_xor'])
            writer.writerows(samples)
    (output/'sweeps.json').write_text(json.dumps(data, indent=2) + '\n')
    return data


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('folder', type=Path, help='Output from meadow.py continuity or a packed .npz sequence')
    cli.add_argument('--reference', type=Path, help='Directory or .npz with the control sweep')
    cli.add_argument('--sizes', action='store_true', help='Use the capture grid for meadow.py continuity --sizes')
    cli.add_argument('--output', type=Path, help='Destination for sweeps.csv, clumps.csv and sweeps.json')
    args = cli.parse_args()
    if not args.folder.is_dir() and args.output is None:
        cli.error('Provide an output directory for a packed sequence')
    for name, stats in run(args.folder, args.output or args.folder, args.reference, args.sizes).items():
        print(name, stats['after'], stats.get('peak_reduction_pct', ''))
    if args.sizes and args.folder.is_dir():
        pack_masks(args.folder, (args.output or args.folder)/'after.npz')
