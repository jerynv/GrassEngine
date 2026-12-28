"""Camera approach and retreat through the Unreal grass LOD and cull distances."""
import argparse
import csv
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import numpy as np

from transition_evidence import ROOT, BANDS, meadow, verify
from measure_transitions import read_mask

LEGS, STEPS = 16, 171
ZOOM_LEGS = 12
STOP_LEGS, STOP_FRAME = 4, 90
RUNTIME = ROOT/'Unreal'
# Store only the center 640 pixels. Reject any captures with blades outside.
SIDE = 640
BOX = np.s_[130:770, 480:1120]


def build_fixture(project):
    """Compile the camera path into a temporary copy of the existing mask fixture."""
    project.mkdir()
    (project/'Content').mkdir()
    shutil.copy2(meadow.PROJECT, project)
    shutil.copytree(meadow.DEMO/'Config', project/'Config')
    plugin = project/'Plugins/GrassEngine'
    plugin.mkdir(parents=True)
    shutil.copy2(meadow.PLUGIN/'GrassEngine.uplugin', plugin)
    shutil.copytree(meadow.PLUGIN/'Source', plugin/'Source')
    source = plugin/'Source/GrassEngine/Private/GrassCapture.cpp'
    code = source.read_text()
    marker, call = '    void Continuity()', '{ Continuity(); return; }'
    if code.count(marker) != 1 or code.count(call) != 1:
        raise ValueError('Update the test hook for the current GrassCapture.cpp')
    rig = (ROOT/'tests/CameraTravel.inl').read_text().rstrip()
    source.write_text(code.replace(marker, rig+'\n\n'+marker).replace(call, '{ Travel(); return; }'))
    binaries = meadow.UE/'Binaries'
    subprocess.run([binaries/'ThirdParty/DotNet/10.0/mac-arm64/dotnet',
                    binaries/'DotNET/UnrealBuildTool/UnrealBuildTool.dll',
                    'UnrealEditor','Mac','Development','-Project='+str(project/meadow.PROJECT.name),
                    '-plugin='+str(plugin/'GrassEngine.uplugin'),'-nohotreload','-architecture=arm64'], check=True)


def capture(project, assets, mode):
    """Run with a separate set of baked assets. No changes are made to the sources."""
    plugin = project/'Plugins/GrassEngine'
    captures = project/'Saved/GrassCapture'
    captures.mkdir(exist_ok=True,parents=True)
    log = captures/'travel.log'
    for target, source in ((project, assets/'Meadow'), (plugin, assets/'GrassEngine')):
        # These directories exist only inside the temporary test project.
        if (target/'Content').exists():
            shutil.rmtree(target/'Content')
        shutil.copytree(source/'Content', target/'Content',
                        ignore=shutil.ignore_patterns('Collections','Developers'))
    command = [meadow.EDITOR,project/meadow.PROJECT.name,'/Game/Meadow','-game','-unattended','-NoSplash',
               '-NoSound','-NoSourceControl','-windowed','-RenderOffscreen','-ResX=1600','-ResY=900',
               '-ForceRes','-NoVSync','-NoScreenMessages','-GrassContinuity','-UseFixedTimeStep','-FPS=60',
               '-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,t.MaxFPS 0,r.VSync 0',
               '-abslog='+str(log)]
    if mode=='stop':
        command.append('-GrassTravelStop')
    elif mode=='zoom':
        command.append('-GrassTravelZoom')
    subprocess.run(command, check=True, timeout=900, env={**os.environ, 'LC_ALL':'C'})
    result = log.read_text(errors='replace')
    failures = ('LogTemp: Error:', 'Failed to compile Material', 'LogShaderCompilers: Error:',
                'Ensure condition failed:', 'LogMetal: Error:', 'Fatal error:')
    if 'Grass capture complete' not in result or any(s in result for s in failures):
        raise RuntimeError('Invalid moving-camera run\n'+result[-2000:])
    distances = re.findall(r'Grass travel leg (\d+) cm ([0-9.]+) clumps 1', result)
    count = {'travel':LEGS, 'stop':STOP_LEGS, 'zoom':ZOOM_LEGS}[mode]
    if [int(leg) for leg, _ in distances] != list(range(count)):
        raise ValueError('Unexpected number of camera legs')
    return captures, [float(x) for _, x in distances]


def pack(source, distances, dest):
    # Check each full binary frame before packing its lossless central crop.
    archive = {}
    for leg in range(len(distances)):
        masks = np.empty((STEPS, SIDE, SIDE//8), dtype=np.uint8)
        for step in range(STEPS):
            filename = source/f'travel-{leg:02d}-{step:03d}.png'
            pixels = read_mask(filename)
            if np.count_nonzero(pixels) != np.count_nonzero(pixels[BOX]):
                raise ValueError(f'Off-center image at {filename}')
            masks[step] = np.packbits(pixels[BOX], axis=1)
        archive[str(leg)] = masks
    np.savez_compressed(dest, distances=distances, **archive)


def timeseries(archive, leg):
    masks = archive[str(leg)]
    if masks.shape != (STEPS, SIDE, SIDE//8) or masks.dtype != np.uint8:
        raise ValueError(f'Invalid travel mask array for leg {leg}')
    pixels = np.unpackbits(masks,axis=2)
    # Signed for frame differences when the tuft shrinks.
    area = pixels.sum(axis=(1,2), dtype=np.int64)
    delta = np.r_[0, np.count_nonzero(pixels[1:] ^ pixels[:-1],axis=(1,2))]
    if not max(delta):
        raise ValueError(f'Frozen mask for leg {leg}')
    outward = area[::-1] if leg%2 else area
    if not outward[0] or (leg < 12 and not min(area)) or (leg >= 12 and max(outward[-4:])):
        raise ValueError(f'Invalid endpoints for leg {leg}')
    return area, delta


def stops(folder, output):
    """Measure the fast pass, the hold and both visits to each position."""
    results = []
    with np.load(folder/'stop-before.npz',allow_pickle=False) as old, \
            np.load(folder/'stop-after.npz',allow_pickle=False) as new:
        distances=old['distances']
        if (distances.shape != (STOP_LEGS,) or not np.array_equal(distances,new['distances'])
                or not np.isfinite(distances).all() or distances.min() <= 0):
            raise ValueError('Stop paths differ or lack distance data')
        for leg, distance in enumerate(distances):
            if distance != distances[leg^1]:
                raise ValueError('Path is not reversible')
            entry=dict(clump='flowering' if leg&2 else 'plain', direction='in' if leg%2 else 'out',
                       distance_cm=distance,speed_mps=round(.015*distance*.6,4))
            for key, archive in [('before',old), ('after',new)]:
                _, delta = timeseries(archive,leg)
                frames = archive[str(leg)]
                pair = archive[str(leg^1)]
                through = STOP_FRAME+1
                # Compare the same physical positions in reverse order.
                mismatch = np.unpackbits(frames[:through]^pair[STOP_FRAME::-1],axis=2)
                held = delta[through:]
                entry[key]=dict(max_hold_xor=int(held.max()), frames_changed=int(np.count_nonzero(held)),
                                max_reverse_xor=int(mismatch.sum(axis=(1,2)).max()),
                                hold_frames=len(held))
            results.append(entry)
    (output/'stop.json').write_text(json.dumps(results,indent=2)+'\n')
    return results


def movie(before, after, folder):
    # First two legs show the plain tuft through LOD 0/1 in both directions.
    # Play the 60 Hz simulation at half speed.
    path = folder/'travel.mp4'
    with subprocess.Popen(['ffmpeg','-v','error','-xerror','-y','-f','rawvideo','-pix_fmt','gray',
                           '-s',f'{SIDE*2}x{SIDE}','-r','30','-i','pipe:0','-pix_fmt','yuv420p',
                           '-c:v','libx264','-crf','10','-g','30','-movflags','+faststart',path],
                          stdin=subprocess.PIPE) as encoder:
        for leg in ('0','1'):
            pairs = np.concatenate([before[leg],after[leg]], axis=2)
            for frame in pairs:
                encoder.stdin.write((np.unpackbits(frame,axis=1)*255).tobytes())
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError('Failed to encode the moving-camera comparison')
    verify(path,(2*SIDE,SIDE),2*STEPS,30)
    # The viewer opens on the first frame. Keep the poster lossless.
    start = np.concatenate([before['0'][0],after['0'][0]], axis=1)
    subprocess.run(['ffmpeg','-v','error','-xerror','-y','-f','rawvideo','-pix_fmt','gray',
                    '-s',f'{SIDE*2}x{SIDE}','-i','pipe:0','-frames:v','1',folder/'travel.png'],
                   input=(np.unpackbits(start,axis=1)*255).tobytes(),check=True)


def compare(folder, output, encode=False, zoom=False):
    rows, results = [], []
    mode, count = ('zoom', ZOOM_LEGS) if zoom else ('travel', LEGS)
    with np.load(folder/f'{mode}-before.npz',allow_pickle=False) as old, \
            np.load(folder/f'{mode}-after.npz',allow_pickle=False) as new:
        distances = old['distances']
        if (distances.shape != (count,) or not np.array_equal(distances,new['distances'])
                or not np.isfinite(distances).all() or distances.min() <= 0):
            raise ValueError('Camera paths differ or lack distance data')
        for leg, distance in enumerate(distances):
            if distances[leg^1] != distance:
                raise ValueError('Path is not reversible')
            band = BANDS[leg//4]
            direction = 'in' if leg%2 else 'out'
            clump = 'flowering' if leg&2 else 'plain'
            series = [timeseries(src,leg) for src in (old,new)]
            steps = np.arange(STEPS)
            position = steps[::-1] if leg%2 else steps
            for i,j in enumerate(position):
                position_value = round(48+.2*j,1) if zoom else round(distance*(.5+.005*j),4)
                rows.append([band,clump,direction,i,position_value,
                             *(int(sample[i]) for pair in series for sample in pair)])
            # Count the camera motion too. Report the entire leg and the fixed
            # interval around the nominal crossing. Both endpoints of a pair
            # must be within 10% of that distance or 4 degrees of the reference lens.
            inside = np.abs(position-(85 if zoom else 100)) <= 20
            window = np.flatnonzero(inside & np.r_[False,inside[:-1]])
            assert len(window) == 40
            entry = dict(band=band, clump=clump, direction=direction, distance_cm=distance)
            if zoom:
                entry['degrees_per_second']=12
            else:
                entry['speed_mps']=round(.005*distance*.6,4)
            for key, archive, (area, change) in zip(('before','after'), (old,new), series):
                peak = int(window[change[window].argmax()])
                area_change = np.abs(np.diff(area))
                # Normalize by the larger image of each pair so reversing the
                # same path gives the same result. A final one-pixel tip would
                # score 100% here, so report only raw counts in the cull band.
                relative = area_change / np.maximum(1, np.maximum(area[1:], area[:-1]))
                reverse = archive[str(leg)] ^ archive[str(leg^1)][::-1]
                mismatch = np.unpackbits(reverse,axis=2).sum(axis=(1,2))
                entry[key]=dict(max_reverse_xor=int(mismatch.max()),
                                switch_peak=int(change[peak]),switch_step=peak,
                                entire_peak=int(change.max()),entire_step=int(change.argmax()),
                                area_peak=int(area_change.max()),area_step=int(area_change.argmax()+1),
                                max_area_change_pct=None if band == 'cull' else round(100*relative.max(), 4))
            results.append(entry)
        if encode:
            movie(old, new, output)
    with (output/f'{mode}.csv').open('w',newline='') as f:
        w=csv.writer(f,lineterminator='\n')
        w.writerow(['band','clump','direction','frame','fov_degrees' if zoom else 'distance_cm',
                    'before_area','before_xor','after_area','after_xor'])
        w.writerows(rows)
    (output/f'{mode}.json').write_text(json.dumps(results,indent=2)+'\n')
    return results


def record(reference, current, folder, modes):
    with tempfile.TemporaryDirectory(prefix='GrassTravel-') as stage:
        project = Path(stage).resolve()/'Meadow'
        build_fixture(project)
        for label,src in [('before',reference),('after',current)]:
            for mode in modes:
                target = folder/f'{mode}-{label}.npz'
                if label=='before' and reference.is_file():
                    # Reuse a recorded control for identical camera paths.
                    control = src if mode=='travel' else src.with_name(f'{mode}-before.npz')
                    if control.resolve() != target.resolve():
                        shutil.copy2(control, target)
                    continue
                print(f'Moving camera {mode} {label}',flush=True)
                captures, distances = capture(project, src, mode)
                pack(captures,distances,target)
                shutil.rmtree(captures)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    source=cli.add_mutually_exclusive_group(required=True)
    source.add_argument('--capture',type=Path,help='Unreal directory with prior assets, or a travel-before.npz file')
    cli.add_argument('--current',type=Path,default=RUNTIME,help='Unreal directory with the assets under test')
    source.add_argument('--replay',type=Path,help='Path to the two travel .npz archives')
    cli.add_argument('--output',type=Path,required=True)
    cli.add_argument('--movie',action='store_true')
    cli.add_argument('--include-stop',action='store_true',help='Also run a faster pass with a sudden stop')
    cli.add_argument('--include-zoom',action='store_true',help='Also vary the lens from 48 to 82 degrees at fixed distance')
    args=cli.parse_args()
    args.output.mkdir(exist_ok=True,parents=True)
    if args.capture:
        modes = ['travel']
        if args.include_stop:
            modes.append('stop')
        if args.include_zoom:
            modes.append('zoom')
        record(args.capture,args.current,args.output,modes)
    if args.include_zoom:
        for r in compare(args.replay or args.output,args.output,zoom=True):
            print('zoom',r['band'],r['clump'],r['direction'],
                  *[r[key]['area_peak'] for key in ('before','after')],r['after']['max_reverse_xor'])
    if args.include_stop:
        for r in stops(args.replay or args.output,args.output):
            print('post-stop',r['clump'],r['direction'],r['speed_mps'],r['before'],r['after'])
    for r in compare(args.replay or args.output,args.output,args.movie):
        print(r['band'],r['clump'],r['direction'],r['speed_mps'],
              *[r[key]['switch_peak'] for key in ('before','after')],
              *[r[key]['entire_peak'] for key in ('before','after')])
