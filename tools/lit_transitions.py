"""Verify changes in shaded grass as well as binary coverage at the same steps."""
import argparse
import csv
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

from transition_evidence import ROOT, REPORT, CLUMP, BANDS, STEPS, extract, paired, meadow
from measure_transitions import mask_frames

RUNTIME = ROOT/'Unreal'


def capture(source, output):
    # Load the supplied assets with the same instrumented runtime in each run.
    # The material normally assigned to the white silhouettes lives only here.
    with tempfile.TemporaryDirectory(prefix='GrassShading-') as tmp:
        stage = Path(tmp).resolve()
        project = stage/'Meadow'
        plugin = project/'Plugins/GrassEngine'
        plugin.mkdir(parents=True)
        (project/'.lit-probe').touch()
        shutil.copy2(meadow.PROJECT, project/'Meadow.uproject')
        shutil.copytree(meadow.DEMO/'Config', project/'Config')
        shutil.copytree(source/'Meadow/Content', project/'Content',
                        ignore=shutil.ignore_patterns('M_White.uasset', 'Developers', 'Collections'))
        shutil.copy2(meadow.PLUGIN/'GrassEngine.uplugin', plugin)
        for folder in ('Binaries', 'Source'):
            shutil.copytree(meadow.PLUGIN/folder, plugin/folder)
        shutil.copytree(source/'GrassEngine/Content', plugin/'Content')
        (stage/'Scripts').mkdir()
        driver = stage/'Scripts/meadow.py'
        shutil.copy2(RUNTIME/'Scripts/meadow.py', driver)
        log = stage/'material.log'
        subprocess.run([meadow.UE/'Binaries/Mac/UnrealEditor-Cmd', project/'Meadow.uproject',
                        '-unattended', '-NullRHI', '-nosplash', '-NoSound', '-NoSourceControl',
                        '-GrassLitProbe', '-run=pythonscript', '-script='+str(RUNTIME/'Scripts/lit_probe.py'),
                        '-abslog='+str(log)], check=True, timeout=270, env={**os.environ, 'LC_ALL':'C'})
        if 'LIT_PROBE summer M_Sedge' not in log.read_text(errors='replace'):
            raise ValueError('The lit material was not prepared')
        subprocess.run([sys.executable, driver,'continuity'], check=True)
        output.mkdir(parents=True, exist_ok=True)
        directory = project/'Saved/GrassCapture'
        for path in [directory/'continuity.log', *directory.glob('sweep-*.png')]:
            shutil.copy2(path, output/path.name)


def color_steps(folder, archive, band):
    # Ignore background noise. Measure RGB on every foreground pixel, including
    # pixels present on only one side of a switch. The exact masks come from
    # the corresponding control or updated coverage sequence.
    previous, old_pixels = None, None
    result = []
    level = BANDS.index(band)
    for i, mask in enumerate(mask_frames(archive, band)):
        with Image.open(folder/f'sweep-{level}-{i:03}.png') as image:
            if image.size != (1600,900):
                raise ValueError('Expected 1600 x 900 calibration frame')
            pixels = np.asarray(image.convert('RGB'))
        if i == 0:
            rgb = pixels[mask]
            if rgb.shape[0] < 25000 or np.mean(rgb[:,1].astype(float)-rgb[:,2]) < 5:
                raise ValueError(f'Missing green foreground in {band} for {folder}')
            if pixels[~mask].mean() > 8:
                raise ValueError(f'Background or mask mismatch for {folder}')
        region = mask if previous is None else previous | mask
        rows, cols = np.nonzero(region)
        clump = (rows >= 450)*3+(cols >= 562).astype(int)+(cols >= 1038)
        rgb = pixels[rows,cols].astype(np.int16)
        light = np.bincount(clump, rgb.sum(axis=1), minlength=6)
        if old_pixels is None:
            change = np.zeros(6)
        else:
            diff = np.abs(rgb-old_pixels[rows,cols]).sum(axis=1)
            change = np.bincount(clump, diff, minlength=6)
        result.append((light,change))
        previous, old_pixels = mask, pixels
    light, change = (np.asarray(x) for x in zip(*result))
    if np.any(light[0] < 10000) or (band=='cull' and light[-1].sum()):
        raise ValueError('Invalid lighting or incomplete fade')
    return light, change


def analyze(before, after, dest):
    summary = json.loads((dest/'sweeps.json').read_text())
    rows, report = [], {}
    for k, band in enumerate(BANDS):
        results = [color_steps(folder, dest/(key+'.npz'), band)
                   for folder, key in ((before,'before'),(after,'after'))]
        for i in range(STEPS):
            for j in range(6):
                rows.append([band,i,j,*(int(a[i,j]) for side in results for a in side)])
        peaks, residual = [], []
        for light, change in results:
            peak = 100*change.sum(axis=1).max()/light[0].sum()
            switches = [change[s['step'],j]/light[0,j] for j,s in enumerate(summary[band]['per_clump_switches'])]
            peaks.append(round(float(peak),4))
            residual.append(round(float(100*max(switches)),4))
        entry = dict(peak_before_pct=peaks[0],peak_after_pct=peaks[1],
                     worst_switch_before_pct=residual[0],worst_switch_after_pct=residual[1])
        print(band, entry, flush=True)
        if peaks[0] < 10 or peaks[1] > peaks[0]*.45 or residual[1] >= residual[0]*.05:
            raise ValueError(f'Unexpected change in lighting at {band}')
        report[band] = entry
        options = []
        for source in (before,after):
            options.extend(['-framerate','20','-i',source/f'sweep-{k}-%03d.png'])
        clip = dest/f'lit-{band}.mp4'
        paired(clip, options, CLUMP, STEPS, 20)
        extract(clip, clip.with_suffix('.png'), 31)
    with (dest/'lit.csv').open('w', newline='') as file:
        w = csv.writer(file, lineterminator='\n')
        w.writerow(['band','step','clump','before_sum_rgb','before_delta_rgb','after_sum_rgb','after_delta_rgb'])
        w.writerows(rows)
    (dest/'lit.json').write_text(json.dumps(report, indent=2)+'\n')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    tasks = cli.add_subparsers(dest='action',required=True)
    render = tasks.add_parser('capture')
    render.add_argument('--source',type=Path,default=RUNTIME,help='Unreal directory containing the reference assets')
    render.add_argument('--output',type=Path,required=True)
    check = tasks.add_parser('compare')
    check.add_argument('--before',type=Path,required=True)
    check.add_argument('--after',type=Path,required=True)
    check.add_argument('--output',type=Path,default=REPORT)
    args = cli.parse_args()
    if args.action=='capture':
        capture(args.source,args.output)
    else:
        analyze(args.before,args.after,args.output)
