"""Export matched, native-resolution Unreal crops and fixed-view transition checks."""
import argparse
import csv
import json
from pathlib import Path
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'Unreal/Scripts'))
import meadow
import valley
from measure_transitions import BANDS, STEPS, pack_masks, run as measure

REPORT = ROOT/'docs/valley/continuity'
SHOT = 10
FRAMES = 108
MATCH = 95
RATE = 30
CROP = (356, 266, 956, 440)
CLUMP = (372, 344, 614, 484)


def encode(dest, *args):
    subprocess.run(['ffmpeg', '-nostdin', '-hide_banner', '-loglevel', 'error',
                    '-xerror', '-y', *args, dest], check=True)


def verify(path, size, frames, rate):
    stream = json.loads(subprocess.check_output([
        'ffprobe', '-v', 'error', '-select_streams', 'v:0', '-count_frames',
        '-show_entries', 'stream=width,height,nb_read_frames,avg_frame_rate', '-of', 'json', path]))['streams'][0]
    if ((stream['width'], stream['height']) != size or int(stream['nb_read_frames']) != frames
            or stream['avg_frame_rate'] != f'{rate}/1'):
        raise ValueError(f'Unexpected movie in {path} with {stream}')


def extract(source, dest, frame):
    encode(dest, '-i', source, '-vf', f'select=eq(n\\,{frame})', '-frames:v', '1')


def paired(dest, inputs, crop, frames, rate, crf=10):
    w, h, x, y = crop
    trim = f'crop={w}:{h}:{x}:{y},setpts=PTS-STARTPTS'
    encode(dest, *inputs, '-filter_complex',
           f'[0:v]{trim}[old];[1:v]{trim}[new];[old][new]hstack=inputs=2:shortest=1',
           '-an', '-frames:v', str(frames), '-c:v', 'libx264', '-pix_fmt', 'yuv420p',
           '-crf', str(crf), '-g', str(rate), '-movflags', '+faststart')
    verify(dest, (2*w, h), frames, rate)


def ground_walk(folder, old, current):
    # Both tours open with the same 4.3 m camera move. This close-up keeps
    # live wind, lighting, shadows and AA, unlike the instrumented mask test.
    crop = (464, 346, 0, 386)
    paired(folder/'walk.mp4', ['-i',old,'-i',current],crop,FRAMES,RATE,crf=16)
    extract(folder/'walk.mp4',folder/'walk.png',FRAMES//2)
    w,h,x,y=crop
    with Image.open(folder/'walk.png') as poster:
        p=np.asarray(poster.convert('RGB'),dtype=np.float32)
    for index, path in enumerate([old,current]):
        # Match the poster back to a separate decode of the original frame.
        raw = subprocess.check_output(['ffmpeg','-nostdin','-v','error','-ss',str(FRAMES/2/RATE),
                                       '-i',path,'-frames:v','1','-pix_fmt','rgb24','-f','rawvideo','pipe:1'])
        source=np.frombuffer(raw,dtype=np.uint8).reshape(900,1600,3)[y:y+h,x:x+w]
        error=np.abs(p[:,index*w:(index+1)*w]-source).mean()
        if error>3:
            raise ValueError(f'Misaligned walking panel {index} ({error:.2f})')


def bank_stats(path):
    # Fixed area on the right bank between the water, shrubs and pine.
    # Ten lines on each side, with a short search along the old edge.
    with Image.open(path) as image:
        if image.size != (1600, 900):
            raise ValueError('Expected the original 900p journey')
        bank = np.asarray(image.convert('L'), dtype=np.float64)[:, 1096:1264]
    step, y = max((abs(bank[n-10:n].mean() - bank[n:n+10].mean()), n) for n in range(556, 578))
    detail = np.abs(np.diff(bank[546:562], axis=1)).mean()
    return dict(max_step=round(float(step), 4), row=y, detail_above=round(float(detail), 4))


def bank_motion(movie):
    # Use a fixed search area for both films, including the full path of the
    # old boundary in the last two seconds. Count other edges in that window
    # too. The earlier part of the shot passes behind a foreground tree.
    start = (SHOT+1)*FRAMES-2*RATE
    w, h, x, y = 168, 78, 1096, 524
    pixels = subprocess.check_output([
        'ffmpeg', '-nostdin', '-v', 'error', '-xerror', '-ss', str(start/RATE), '-i', movie,
        '-frames:v', str(2*RATE), '-vf', f'crop={w}:{h}:{x}:{y}', '-pix_fmt', 'rgb24',
        '-f', 'rawvideo', '-'])
    strip = Image.frombytes('RGB', (w, h*2*RATE), pixels).convert('L')
    means = np.asarray(strip, dtype=np.float64).reshape(2*RATE, h, w).mean(axis=2)
    # The same ten-line contrast as bank_stats, over a wider interval.
    contrasts = np.stack([np.abs(means[:, j-10:j].mean(axis=1) - means[:, j:j+10].mean(axis=1))
                          for j in range(10, h-10)], axis=1)
    rows = y+10+contrasts.argmax(axis=1)
    peaks = contrasts.max(axis=1)
    return [(start+i, int(row), round(float(peak), 4)) for i, (row, peak) in enumerate(zip(rows, peaks))]


def export(args):
    folder = args.output
    folder.mkdir(exist_ok=True, parents=True)
    baseline = measure(args.masks, folder, args.old_masks)
    archive_a, archive_b = folder/'before.npz', folder/'after.npz'
    pack_masks(args.old_masks, archive_a)
    pack_masks(args.masks, archive_b)
    if measure(archive_b, folder, archive_a) != baseline:
        raise ValueError('Packed captures must give identical transition statistics')
    options = []
    stats = {}
    motion = {}
    for key, source in [('before', args.old_scenes), ('after', args.scenes)]:
        movie = source/'EightHabitats.mp4'
        verify(movie, (1600, 900), 12*FRAMES, RATE)
        frame = folder/f'winter-{key}.png'
        extract(movie, frame, SHOT*FRAMES+MATCH)
        stats[key] = bank_stats(frame)
        motion[key] = bank_motion(movie)
        peaks = [record[2] for record in motion[key]]
        stats[key]['moving_median'] = round(float(np.median(peaks)), 4)
        stats[key]['moving_p95'] = round(float(np.percentile(peaks, 95)), 4)
        options.extend(['-ss', str(SHOT*FRAMES/RATE), '-i', movie])
        for name, source_name in [('ridge', 'ridge-winter'), ('summer', 'ridge')]:
            src = source/f'{source_name}.png'
            with Image.open(src) as image:
                if image.size != (1600, 900):
                    raise ValueError(f'Unexpected size for {src}')
                image.verify()
            shutil.copy2(src, folder/f'{name}-{key}.png')
    if (stats['after']['max_step'] >= .55*stats['before']['max_step']
            or stats['after']['detail_above'] <= stats['before']['detail_above']):
        raise ValueError(f'The original edge is still visible or the far bank lost texture {stats}')
    paired(folder/'bank.mp4', options, CROP, FRAMES, RATE)
    extract(folder/'bank.mp4', folder/'bank.png', MATCH)
    ground_walk(folder,args.old_scenes/'EightHabitats.mp4',args.scenes/'EightHabitats.mp4')
    # Confirm the two video panels stayed aligned with the extracted full frames.
    w, h, x, y = CROP
    with Image.open(folder/'bank.png') as image:
        pixels = np.asarray(image.convert('RGB'), dtype=np.float32)
    for side, key in enumerate(('before', 'after')):
        with Image.open(folder/f'winter-{key}.png') as image:
            raw = np.asarray(image.convert('RGB'), dtype=np.float32)
        error = np.abs(raw[y:y+h, x:x+w] - pixels[:, side*w:(side+1)*w]).mean()
        if error > 2:
            raise ValueError(f'Misaligned comparison panel {key} ({error:.2f})')
    data = dict(frame=SHOT*FRAMES+MATCH, rate=RATE, crop_width_height_left_top=CROP,
                columns=[1096, 1263], split_rows=[556,577], strip_height=10,
                detail_rows=[546,561], **stats)
    data.update(moving_split_rows=[534, 591], moving_frames=[motion['before'][0][0], motion['before'][-1][0]])
    data['moving_improved_frames'] = sum(a[2] > b[2] for a, b in zip(motion['before'], motion['after']))
    with (folder/'bank.csv').open('w', newline='') as file:
        writer = csv.writer(file, lineterminator='\n')
        writer.writerow(['frame', 'before_row', 'before_step', 'after_row', 'after_step'])
        for before, after in zip(motion['before'], motion['after']):
            if before[0] != after[0]:
                raise ValueError('Shot frames differ')
            writer.writerow([*before, *after[1:]])
    (folder/'bank.json').write_text(json.dumps(data, indent=2)+'\n')
    for k, name in enumerate(BANDS):
        options = []
        for location in (args.old_masks, args.masks):
            options.extend(['-framerate', '20', '-i', location/f'sweep-{k}-%03d.png'])
        paired(folder/f'{name}.mp4', options, CLUMP, STEPS, 20)
        extract(folder/f'{name}.mp4', folder/f'{name}.png', 31)
    print(f'Confirmed frame {data["frame"]}, both panels and all {STEPS*4} switch frames')
    print(stats)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--old-scenes', required=True, type=Path, help='Archived 0.3.0 ValleyCapture/Packaged')
    cli.add_argument('--old-masks', required=True, type=Path, help='Hard-switch control on the same calibration rig')
    cli.add_argument('--masks', type=Path, default=meadow.OUTPUT/'Packaged')
    cli.add_argument('--scenes', type=Path, default=valley.ROOT/'Packaged')
    cli.add_argument('--output', type=Path, default=REPORT)
    export(cli.parse_args())
