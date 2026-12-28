"""Validate the app captures and export the original media and measurements."""
from pathlib import Path
import argparse
import json
import re
import shutil
import subprocess
import sys
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'Unreal/Scripts'))
from meadow import OUTPUT, execute
from analyze import summarize
from measure_coverage import compare

APP = OUTPUT/'Packaged'
EVIDENCE = ROOT/'docs/evidence'
STILLS = ['meadow','blades','hills','overhead','full','still','contact','walk','controls','footstep']
# Capture directory, evidence prefix, height, scale, grass shadows, viewer label.
RUNS = [
    ('Packaged','',900,.64,1,'900p · Shadows on'),
    ('Lean','lean-',900,.64,0,'900p · Shadows off (V)'),
    ('Lean-0.42','coarse-',900,.42,0,'900p · Coarse test'),
    ('Packaged-1080p','1080p-',1080,.64,1,'1080p · Shadows on'),
    ('Packaged-1440p','1440p-',1440,.64,1,'1440p · Shadows on'),
    ('Packaged-2160p','2160p-',2160,.64,1,'2160p · Shadows on')
]

def capture(extended):
    """Collect new images first, then run timed passes with encoding finished."""
    for action in ('walk','stills','coverage','motion'):
        print(f'Capturing {action}',flush=True)
        execute(action,packaged=True)
    if extended:
        for action in ('stills','coverage'):
            execute(action,lean=True,detail_scale=.42,packaged=True)
    for directory,_,height,scale,shadow,label in (RUNS if extended else RUNS[:2]):
        print(f'Benchmarking {label} in {directory}',flush=True)
        execute('bench',lean=not shadow,detail_scale=None if scale==.64 else scale,
                packaged=True,height=height)


def check_stills():
    def read(name):
        with Image.open(APP/(name+'.png')) as im:
            assert im.size==(1600,900),name
            frame = np.asarray(im.convert('RGB'),dtype='int16')
        # Reject uncompiled gray placeholder material and empty captures.
        assert (frame[:,:,1]>frame[:,:,2]+15).mean()>.3, name
        return frame

    stills = {name:read(name) for name in STILLS}
    delta = np.mean(np.abs(stills['contact']-stills['still']),axis=2)
    y,x = np.ogrid[:900,:1600]
    radius = np.hypot(x-800,y-450)
    center = float(delta[radius<280].mean())
    border = float(delta[radius>610].mean())
    assert center>5 and center>5*border, (center,border)
    return {'contact_inside_mean_abs_rgb':round(center,4),
            'contact_outside_mean_abs_rgb':round(border,4)}


def check_movie():
    path = APP/'Meadow.mp4'
    metadata = json.loads(subprocess.check_output(
        ['ffprobe','-v','error','-select_streams','v:0','-show_entries',
         'stream=codec_name,width,height,duration,nb_frames,r_frame_rate','-of','json',path]))
    stream = metadata['streams'][0]
    assert stream['codec_name']=='h264' and stream['r_frame_rate']=='30/1'
    assert (stream['width'],stream['height'])==(1600,900)
    assert int(stream['nb_frames'])==360 and float(stream['duration'])==12
    # Decode every frame without changing the source. Spot-check a regular
    # grid in each frame for both foliage and movement between frames.
    minimum = 1.0
    previous = None
    changed = 0
    with subprocess.Popen(['ffmpeg','-v','error','-xerror','-i',path,'-pix_fmt','rgb24',
                           '-f','rawvideo','-'],stdout=subprocess.PIPE) as decoder:
        for i in range(360):
            data = decoder.stdout.read(900*1600*3)
            rgb = np.frombuffer(data,dtype=np.uint8).reshape(900,1600,3)[::8,::8].astype('int16')
            minimum = min(minimum,float((rgb[:,:,1]>rgb[:,:,2]+15).mean()))
            if previous is not None and np.mean(np.abs(rgb-previous))>.05:
                changed += 1
            previous = rgb
        assert not decoder.stdout.read(1)
        assert decoder.wait()==0
    assert minimum>.25 and changed>350, (minimum,changed)
    return dict(stream,minimum_foliage_color_fraction=round(minimum,4),changed_frame_pairs=changed)


def extract_tests(runs):
    lines = []
    logs = [(OUTPUT/'zip-check.log',r'(?:MEADOW_(?:CHECK|SUBMIT)|VALLEY_(?:CHECK|SAVE_PASS)|GRASS_UPGRADE_PASS).*'),
            (APP/'walk.log',r'Grass walk complete.*')]
    for folder in (APP,APP/'Sizes'):
        if (folder/'continuity.log').is_file():
            logs.append((folder/'continuity.log',r'Grass detail SM_.*'))
    if (OUTPUT/'bake.log').exists():
        logs.insert(0,(OUTPUT/'bake.log',r'GRASS_(?:GEOMETRY|BAKE).*'))
    for directory,_,_,scale,shadow,_ in runs:
        log = OUTPUT/directory/'bench.log'
        expected = f'54000 patches, LOD scale {scale:.2f}, shadow {shadow}, fixed 1 at 60.00 Hz'
        assert expected in log.read_text(errors='replace'), log
        logs.append((log,r'Grass (?:capture:|treatment|pass).*'))
    for log,regex in logs:
        report = log.read_text(errors='replace')
        matches = re.findall(regex,report)
        assert matches,log
        if log.name=='continuity.log':
            assert len(matches)==8
            assert {(mesh,int(level)) for mesh,level in re.findall(
                r'Grass detail SM_(Sward|Fescue) band (\d) path (?:GPU|HISM) factor ',report)}=={
                    (mesh,i) for mesh in ('Sward','Fescue') for i in range(4)}
        if log.name=='bench.log':
            assert 'Grass pass 9/9 complete' in report
            assert 'r.ScreenPercentage = "100"' in report and 'r.DynamicRes.OperationMode = "0"' in report
            assert re.findall(r'Grass treatment (\d), forced LOD (-?\d)',report)==[
                (str(v),'0' if v==1 else '-1') for v in (0,2,1,1,0,2,2,1,0)]
        lines += [log.relative_to(OUTPUT).as_posix(),*matches,'']
    if (OUTPUT/'bake.log').exists():
        assert 'GRASS_BAKE_PASS' in lines
    assert all(label in lines for label in ('MEADOW_CHECK_PASS','VALLEY_CHECK_PASS','VALLEY_SAVE_PASS'))
    assert any(line.startswith('GRASS_UPGRADE_PASS') for line in lines)
    return '\n'.join(lines)


def collect(extended=False):
    checks = check_stills()
    checks['movie'] = check_movie()
    masks = compare(APP)
    assert all(abs(m['difference_pp'])<.5 and m['largest_local_drop_pp']<7 for m in masks.values())
    runs = RUNS if extended else RUNS[:2]
    tests = extract_tests(runs)
    documents = {'coverage.json':masks,'media.json':checks}
    copies = {name+'.png':APP/(name+'.png') for name in STILLS}
    copies.update({f'coverage-{i}.png':APP/f'coverage-{i}.png' for i in range(6)})
    copies['Meadow.mp4'] = APP/'Meadow.mp4'
    if extended:
        folder = OUTPUT/'Lean-0.42'
        documents['coarse-coverage.json'] = compare(folder)
        for name in ['meadow','still','hills']+[f'coverage-{i}' for i in range(6)]:
            copies[f'coarse-{name}.png'] = folder/(name+'.png')
    gallery = []
    for directory,prefix,height,_,_,label in runs:
        folder = OUTPUT/directory
        summary = summarize(folder/'frames.csv')
        assert summary['resolution']==[height*16//9,height],directory
        documents[prefix+'summary.json'] = summary
        copies[prefix+'frames.csv'] = folder/'frames.csv'
        series = {'label':label, 'size':summary['resolution']}
        for variant,record in summary['variants'].items():
            stats = record['pooled']['gpu_ms']
            if not stats:
                raise ValueError('A platform GPU counter is required for the chart')
            series[variant] = [stats['median'],stats['p95']]
        gallery.append(series)
    EVIDENCE.mkdir(parents=True,exist_ok=True)
    for name,path in copies.items():
        shutil.copy2(path,EVIDENCE/name)
    for name,data in documents.items():
        (EVIDENCE/name).write_text(json.dumps(data,indent=2)+'\n')
    (EVIDENCE/'verification.txt').write_text(tests)
    if extended:
        path = ROOT/'docs/preview.html'
        data = 'const data='+json.dumps(gallery,separators=(',',':'),ensure_ascii=False)+';'
        html,count = re.subn(r'^const data=.*;$',lambda m:data,path.read_text(),flags=re.M)
        assert count==1
        path.write_text(html)
    print(json.dumps(checks,indent=2))
    print(f'Verified {len(runs)} timing series, coverage, saved assets, input test and movie.')


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--extended',action='store_true',help='Verify all presets and resolutions and refresh the chart')
    cli.add_argument('--capture',action='store_true',help='Run the packaged app first and replace previous captures')
    options = cli.parse_args()
    if options.capture:
        capture(options.extended)
    collect(options.extended)
