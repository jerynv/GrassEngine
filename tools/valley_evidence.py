"""Capture, time and validate the signed Unreal sample. Run from the checkout."""
import argparse
import json
from pathlib import Path
import re
import shutil
import statistics
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = ROOT/'Unreal/Scripts'
sys.path.insert(0, str(SCRIPTS))
import valley
from analyze import summarize

OUT = ROOT/'docs/valley'
SOURCE = valley.ROOT/'Packaged'
ZONES = {
    1337:'Floodplain', 9000:'Alpine meadow', 0:'River gorge', 5:'Chalk downs',
    12:'Lowland fen', 2:'Fire regrowth', 1:'Boreal forest', 17:'Hardwood forest'
}
# The signed Mac sample opens in a 1440 × 810 window. Keep its matrix separate
# from the common 900p reference and the higher-resolution scaling experiment.
WINDOW = [(k,810) for k in ZONES]
ROUTES = [(k,900) for k in ZONES] + [(1337,h) for h in (1080,1440,2160)] + WINDOW
STAGES = ['Sapling','Mature','Veteran','Snag','Fallen']
STRESS_SEEDS = (1,17,1337,2)
CONTROLS = ['controls','entry','guide','reseeded']
JOURNEY = [
    (1337,'Riverbank'),(9000,'Lupine meadow'),(0,'Rapids'),(5,'Open downs'),
    (12,'Mist over the fen'),(1337,'River island'),(2,'Regenerating woodland'),
    (1,'Deep pool'),(17,'Point bar'),(17,'Golden hour'),(1337,'Winter ridge'),(1337,'Spring bank')
]


def invoke(mode, label='Packaged', seed=1337, height=900):
    subprocess.run([sys.executable, SCRIPTS/'valley.py', mode, '--app', '--startup', '--height',
                    str(height), '--label', label, '--seed', str(seed)], cwd=ROOT, check=True)


def label(seed, height):
    return f'Bench{height}' if seed==1337 else f'Bench{height}_s{seed}'


def read_log(directory, name):
    report = (directory/(name+'.log')).read_text(errors='replace')
    if ('Valley capture complete' not in report or 'LogTemp: Error:' in report or
            'Valley renderer setting r.Nanite=0' not in report or
            'Ensure condition failed:' in report or 'Failed to compile Material' in report):
        raise ValueError(f'Invalid {name} log in {directory}')
    return report


def layouts(report):
    pattern = (r'Valley seed (-?\d+) \| (\d+) trees \((\d+) deadwood\), (\d+) shrubs, '
               r'(\d+) herbs, (\d+) stones, (\d+) grass patches \| layout ([\d.]+) ms, total submit ([\d.]+) ms')
    fields = ['seed','trees','deadwood','shrubs','herbs','stones','grass','layoutMs','submitMs']
    records = []
    for hit in re.findall(pattern, report):
        values = [int(v) if i < 7 else float(v) for i,v in enumerate(hit)]
        records.append(dict(zip(fields, values)))
    if not records:
        raise ValueError('Missing valley count record')
    return records


def specimens(report, census):
    pattern = (r'Valley specimen (\S+) \| (\w+)\s*/\s*(\w+)\s*/\s*(\d+) in this valley \| '
               r'Vitality\s+(\d+)%\s+Root moisture\s+(\d+)%\s+Elevation\s+([+-]?[\d.]+) m')
    records = {}
    for name,family,stage,count,vitality,wet,height in re.findall(pattern,report):
        if name in records:
            raise ValueError(f'Duplicate {name}')
        records[name] = dict(family=family, stage=stage, count=int(count), vitality=int(vitality),
                             wetness=int(wet), height=float(height))
    plants = [records[f'plant-{i:02}'] for i in range(22)]
    if len(records)!=27 or len(set(p['family'] for p in plants))!=22:
        raise ValueError('Incomplete atlas')
    if sum(p['count'] for p in plants)!=sum(census[k] for k in ('trees','shrubs','herbs')):
        raise ValueError('Plant census disagrees with world')
    for i,stage in enumerate(STAGES):
        p = records[f'state-{i}']
        if p['stage']!=stage or p['family']!='Oak' or (i>=3 and p['vitality']):
            raise ValueError(f'Incorrect oak state {p}')
    return records


def check_image(path):
    with path.open('rb') as fp:
        header = fp.read(24)
    if (header[:8]!=b'\x89PNG\r\n\x1a\n' or struct.unpack('>II',header[16:24])!=(1600,900) or
            path.stat().st_size < 100000):
        raise ValueError(f'Bad 1600 × 900 image {path}')


def check_movie(path, frames):
    track = json.loads(subprocess.check_output([
        'ffprobe','-v','error','-select_streams','v','-show_entries',
        'stream=nb_frames,avg_frame_rate,width,height,codec_name','-of','json',path]))['streams']
    if (len(track)!=1 or track[0]['codec_name']!='h264' or int(track[0]['nb_frames'])!=frames or
            track[0]['avg_frame_rate']!='30/1' or (track[0]['width'],track[0]['height'])!=(1600,900)):
        raise ValueError(f'Invalid stream for {path}')
    subprocess.run(['ffmpeg','-hide_banner','-v','error','-xerror','-i',path,'-f','null','-'], check=True)


def compare_poses(text):
    """Only allow split views if both images have matching captured camera poses."""
    poses = re.findall(r'Valley image ([\w-]+) (\(X=[^\r\n]+? pitch [-.\d]+ yaw [-.\d]+)', text)
    by_name = dict(poses)
    if len(poses)!=len(valley.STILLS) or set(by_name)!=set(valley.STILLS):
        raise ValueError('Missing or repeated camera pose')
    for names in (('bank','spring','autumn','winter','morning','evening','mist'),
                  ('ridge','ridge-autumn','ridge-winter')):
        if len({by_name[key] for key in names})!=1:
            raise ValueError(f'Camera moved between comparisons of {names[0]}')
    return by_name


def collect_media():
    OUT.mkdir(parents=True, exist_ok=True)
    photos = OUT/'photos'
    photos.mkdir(exist_ok=True)
    stills = read_log(SOURCE,'stills')
    compare_poses(stills)
    reference = layouts(stills)[0]
    walk = layouts(read_log(SOURCE,'walk'))
    home = [{k:p[k] for k in list(reference)[:7]} for p in walk if p['seed']==1337]
    if len(walk)!=13 or len(home)!=3 or not all(p==home[0] for p in home):
        raise ValueError('World did not reproduce after changing habitats')
    plants = specimens(read_log(SOURCE,'atlas'), reference)
    names = list(valley.STILLS) + list(plants) + CONTROLS
    for mode,(frames,file) in valley.MOVIES.items():
        report = read_log(SOURCE,mode)
        if mode=='journey':
            seeds = [r['seed'] for r in layouts(report)]
            if seeds!=[s for i,(s,_) in enumerate(JOURNEY) if not i or JOURNEY[i-1][0]!=s]:
                raise ValueError(f'Incorrect journey seeds {seeds}')
        check_movie(SOURCE/file,frames)
        shutil.copy2(SOURCE/file,OUT/file)
        names.extend(f'{mode}-{i:02}' for i in range(frames//108))
    for name in names:
        src = SOURCE/(name+'.png')
        check_image(src)
        subprocess.run(['cwebp','-quiet','-mt','-q','93',src,'-o',photos/(name+'.webp')],check=True)
    shutil.copy2(SOURCE/'bank.png',OUT/'bank.png')
    data = dict(population=reference,plants=plants,walk=walk,journey=[
        dict(name=title,seed=seed,habitat=ZONES[seed],photo=f'journey-{i:02}',start=round(3.6*i,1))
        for i,(seed,title) in enumerate(JOURNEY)])
    (OUT/'field-guide.json').write_text(json.dumps(data,indent=2)+'\n')
    print('Verified two complete videos and',len(names),'stills. Median warm submit',
          statistics.median(p['submitMs'] for p in walk[1:]), 'ms.')


def collect_stress():
    checks = []
    for seed in STRESS_SEEDS:
        report = read_log(valley.ROOT/f'Stress-{seed}', 'stress')
        records = layouts(report)
        if len(records)!=1 or records[0]['seed']!=seed or records[0]['grass']<1000:
            raise ValueError(f'Invalid initial state in stress run {seed}')
        results = re.findall(r'Valley stress complete: (\d+) shadow inputs and (\d+) batch switches',report)
        if results!=[('96','192')]:
            raise ValueError(f'Unfinished stress run {seed}')
        checks.append(dict(seed=seed,habitat=ZONES[seed],shadowInputs=96,batchSwitches=192,
                           grass=records[0]['grass']))
    OUT.mkdir(parents=True,exist_ok=True)
    (OUT/'stress.json').write_text(json.dumps(dict(nanite=False,checks=checks),indent=2)+'\n')
    print('Validated',len(checks),'shadow and visibility stress runs.')


def collect_timings():
    directory = OUT/'measurements'
    directory.mkdir(parents=True,exist_ok=True)
    results = []
    for seed,height in ROUTES:
        folder = valley.ROOT/label(seed,height)
        summary = json.loads((folder/'summary.json').read_text())
        result = summarize(folder/'frames.csv',('terrain','valley','lean'))
        record = layouts(read_log(folder,'bench'))[0]
        if record['seed']!=seed or result['resolution']!=[height*16//9,height]:
            raise ValueError(f'Mismatched run {folder}')
        result.update(seed=seed,season='summer',light='seeded')
        if result!=summary:
            raise ValueError(f'Timing summary mismatch {folder}')
        file = f'seed-{seed}-{height}.csv'
        shutil.copy2(folder/'frames.csv',directory/file)
        result.update(file=file,habitat=ZONES[seed],population=record)
        results.append(result)
        print(seed,height,result['variants']['valley']['pooled']['gpu_ms'])
    (directory/'summary.json').write_text(json.dumps(results,indent=2)+'\n')
    print('Verified',sum(r['rows'] for r in results),'measured frames.')


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('action',choices=('capture','stress','profile','window','collect','media','timings'))
    action = cli.parse_args().action
    if action=='stress':
        for seed in STRESS_SEEDS:
            invoke('stress',f'Stress-{seed}',seed,810)
    if action in ('stress','collect'):
        collect_stress()
    if action=='capture':
        for phase in ('walk','stills','atlas','journey','film'):
            invoke(phase)
    if action in ('profile','window'):
        for seed,height in (WINDOW if action=='window' else ROUTES):
            invoke('bench',label(seed,height),seed,height)
    if action in ('capture','media','collect'):
        collect_media()
    if action in ('profile','window','timings','collect'):
        collect_timings()
