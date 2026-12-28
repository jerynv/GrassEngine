"""Build the offline valley guide from verified captures and frame-time data."""
import argparse
from base64 import b64encode
from html import escape
import json
import os
from pathlib import Path
import subprocess
from valley_evidence import OUT, ROOT, SOURCE, ZONES, ROUTES


def entry(photo, title, detail, seed=1337):
    return dict(photo=photo, title=title, detail=detail, seed=seed)


def sections(info):
    population = info['population']
    scenes = [entry('bank', 'Floodplain', f"{population['trees']:,} trees  ·  "
                    f"{population['shrubs']:,} shrubs  ·  {population['grass']:,} grass patches")]
    captions = {
        1:'Lupines at the snowline', 2:'Stepped rapids and exposed rock',
        3:'Rolling grassland and pockets of scrub', 4:'Willows, reeds and low mist',
        6:'Charred snags and returning pioneers', 7:'Conifers at a deep pool',
        9:'Autumn canopy in the evening light'
    }
    for i, caption in captions.items():
        scene = info['journey'][i]
        scenes.append(entry(scene['photo'],scene['habitat'],caption,scene['seed']))
    if {r['seed'] for r in scenes} != set(ZONES):
        raise ValueError('Habitat guide is incomplete')
    rivers = [entry('watershed','Watershed','Main river and both tributaries'),
              entry('confluence','Confluence','Two streams join on the floodplain'),
              entry('lower','Split channel','The river divides around an island')]
    for i, title in [(2,'Rapids'), (7,'Deep pool'), (8,'Point bar'), (5,'Island in spring')]:
        c = info['journey'][i]
        rivers.append(entry(c['photo'],title,c['habitat'],c['seed']))
    seasons = [entry(k,t,'The same bend of the river in four seasons')
               for k,t in [('spring','Spring'),('bank','Summer'),('autumn','Autumn'),('winter','Winter')]]
    seasons += [entry(k,t,'View from the ridge') for k,t in
                [('ridge','Summer ridge'),('ridge-autumn','Autumn ridge'),('ridge-winter','Winter ridge')]]
    light = [entry(k,t,'Floodplain  ·  Summer') for k,t in
             [('morning','Early morning'),('bank','Daylight'),('evening','Golden hour'),('mist','River mist')]]
    trees, shrubs, wild, stages = [], [], [], []
    for key,p in info['plants'].items():
        stage = p['stage']
        family = p['family']
        age = key.startswith('state-')
        target = (stages if age else wild if stage=='Herb' else shrubs if
                  family in ('Juniper','Elder','Dogwood','Hazel') else trees)
        title = ('Oak · '+stage if age else family if stage=='Herb' else family+' · '+stage)
        root = f"{p['wetness']}% root moisture"
        extra = f"{p['vitality']}% vitality" if stage!='Herb' else f"{p['height']:+g} m"
        count = f"Family total {p['count']:,}"
        target.append(entry(key,title,'  ·  '.join((extra,root,count))))
    if list(map(len, (trees, shrubs, wild, stages))) != [8,4,10,5]:
        raise ValueError('Unexpected plant grouping')
    probes = [
        ('summer','Summer bank',1337),('autumn','Autumn woodland',1337),
        ('winter','Winter river',1337),('spring','Spring flowers',1337),
        ('rapids','Pine highlands',1337),('island','River island',76081),
        ('wet-glen','Wet glen',76081),('bar','Sunny meadow',0),('pool','Mixed forest',-1),
        ('regrowth','Fire regrowth',9),('downs','Chalk downs',13),('gorge','Red gorge',10),
        ('fen','Lowland fen',6)
    ]
    unity = [entry('river-'+key,t,'Unity package  ·  Standalone Metal shader test',seed)
             for key,t,seed in probes]
    return {'Habitats':scenes,'Rivers':rivers,'Seasons':seasons,'Light':light,
            'Trees':trees,'Bushes':shrubs,'Groundcover':wild,'Oak ages':stages,'Unity':unity}


def measures(results):
    if [(r['seed'],r['resolution'][1]) for r in results] != ROUTES:
        raise ValueError('Expected all habitats and all five resolutions')
    def summarize(data):
        return {metric:[round(data[metric][k],2) for k in ('median','p95')]
                for metric in ('gpu_ms','wall_ms')}
    return [dict(name=r['habitat'],seed=r['seed'],pixels=' × '.join(map(str,r['resolution'])),
                 values={k:summarize(v['pooled']) for k,v in r['variants'].items()}) for r in results]


def encode(src, cache):
    out = cache/(src.stem+'.avif')
    if not out.is_file() or out.stat().st_mtime_ns < src.stat().st_mtime_ns:
        subprocess.run(['avifenc','-j','6','-s','8','-q','52','--ignore-exif',src,out],
                       check=True,stdout=subprocess.DEVNULL)
    return out


def embedded_movie(src, cache, budget):
    """Keep the full frame size while fitting the in-chat viewer's attachment budget."""
    bits = min(1880, int(budget*8/43.2/1000*.92))
    if bits<740:
        raise ValueError('Still frames leave insufficient space for the inline film')
    out = cache/f'EightHabitats-{bits}.mp4'
    if not out.is_file() or out.stat().st_mtime_ns < src.stat().st_mtime_ns:
        subprocess.run(['ffmpeg','-hide_banner','-v','error','-y','-i',src,'-an','-c:v','libsvtav1',
                        '-preset','7','-b:v',str(bits)+'k','-pix_fmt','yuv420p',
                        '-movflags','+faststart',out],check=True)
    meta = json.loads(subprocess.check_output(['ffprobe','-v','error','-of','json','-show_entries',
                      'stream=nb_frames,width,height,codec_name',out]))['streams']
    if len(meta)!=1 or (meta[0]['width'], meta[0]['height'], meta[0]['nb_frames'])!=(1600,900,'1296'):
        raise ValueError('Incomplete inline tour')
    return 'data:video/mp4;base64,'+b64encode(out.read_bytes()).decode('ascii')


def build(target, inline=False, portable=None):
    data = json.loads((OUT/'field-guide.json').read_text())
    stats = measures(json.loads((OUT/'measurements/summary.json').read_text()))
    groups = sections(data)
    images = {item['photo']:item['title'] for group in groups.values() for item in group}
    cached = target.parent/'gallery'
    if inline:
        cached.mkdir(parents=True,exist_ok=True)
    tags = []
    portable_files = {}
    total = 0
    for i,(name,label) in enumerate(images.items()):
        if name.startswith('river-'):
            path = ROOT/'Unity/Documentation~'/(name+'.png')
        else:
            path = SOURCE/(name+'.png') if inline else OUT/'photos'/(name+'.webp')
        if not path.is_file():
            raise FileNotFoundError(path)
        if inline:
            path = encode(path, cached)
            total += path.stat().st_size
        src = str(path) if inline else os.path.relpath(path, target.parent)
        if portable:
            portable_files[src] = path
        options = 'hidden loading="lazy"' if i else 'fetchpriority="high"'
        tags.append(f'<img id="img-{name}" src="{escape(src)}" alt="{escape(label)}" {options}>')
    film = OUT/'EightHabitats.mp4'
    video = (embedded_movie(film,cached,18_600_000-total) if inline else os.path.relpath(film,target.parent))
    payload = json.dumps(dict(groups=groups,stops=data['journey'],timings=stats),separators=(',',':'))
    template = Path(__file__).with_name('valley_view.html').read_text()
    html = template.replace('@@DATA@@',payload).replace('@@IMAGES@@','\n'.join(tags)).replace('@@MOVIE@@',video)
    code = Path(__file__).with_name('valley_map.js').read_text()
    binary = b64encode((OUT/'basin.wasm').read_bytes()).decode('ascii')
    html = html.replace('@@MAP@@',code.replace('@@WASM@@',binary))
    if inline:
        estimate = len(html.encode())+total*4//3+len(tags)*80
        if estimate>=25*1024*1024:
            raise ValueError(f'Inline gallery too large at {estimate:,} bytes')
        print(f'Inline payload with media {estimate:,} bytes')
    notices = sorted((OUT/'licenses').glob('*.txt'))
    if not notices:
        raise FileNotFoundError('WASI library notices')
    notice = '\n\n'.join(p.name+'\n'+p.read_text() for p in notices)
    html = html.replace('</body>','<template id="library-notices">'+escape(notice)+'</template>\n</body>')
    target.write_text(html)
    if portable:
        for src,path in portable_files.items():
            data = 'data:image/avif;base64,'+b64encode(path.read_bytes()).decode('ascii')
            html = html.replace('src="'+escape(src)+'"','src="'+data+'"')
        portable.parent.mkdir(parents=True,exist_ok=True)
        portable.write_text(html)
        print(portable, portable.stat().st_size, 'bytes')
    print(target, len(tags), 'unique photos,',len(stats),'runs')


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--inline', type=Path, help='Build an HTML file for an inline viewer in a scratch directory')
    cli.add_argument('--portable',type=Path,help='Also embed every photo in a self-contained copy of --inline')
    args = cli.parse_args()
    if args.portable and not args.inline:
        cli.error('Use --portable with --inline to select a scratch directory for AVIFs')
    build(args.inline.resolve() if args.inline else OUT/'index.html',bool(args.inline),args.portable)
