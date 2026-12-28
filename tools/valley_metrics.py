"""Validate frame order, native settings and raw timing files, then write the report."""
import csv
import json
import re
from valley_evidence import OUT, ROUTES, ZONES, label, layouts, read_log, valley, summarize

MODES = ('terrain','valley','lean')
ORDER = (('terrain','lean','valley'),('valley','terrain','lean'),('lean','valley','terrain'))
EXPECT = [(rep,name,i) for rep,order in enumerate(ORDER,1) for name in order for i in range(360)]
MEASUREMENTS = OUT/'measurements'


def check(run, folder=MEASUREMENTS):
    path = folder/run['file']
    with path.open(encoding='utf-8-sig') as source:
        seq = [(int(r['repeat']), r['variant'], int(r['frame'])) for r in csv.DictReader(source)]
    if seq!=EXPECT:
        raise ValueError(f'Incorrect treatment order in {path}')
    stats = summarize(path, MODES)
    if any(run[k]!=v for k,v in stats.items()):
        raise ValueError(f'Counter mismatch in {path}')
    if any(not d['pooled'][m] for d in stats['variants'].values() for m in ('wall_ms','gpu_ms')):
        raise ValueError(f'Unusable elapsed or GPU clock in {path}')
    seed,height = run['seed'],run['resolution'][1]
    if run['population']['seed']!=seed or run['habitat']!=ZONES[seed] or run['season']!='summer' or run['light']!='seeded':
        raise ValueError(f'Mismatched seed or scene in {path}')
    if path.name!=f'seed-{seed}-{height}.csv' or run['resolution'][0]*9!=height*16:
        raise ValueError(f'Mismatched resolution in {path}')


def environment(run, directory=None):
    seed,height = run['seed'],run['resolution'][1]
    text = read_log(directory or valley.ROOT/label(seed,height),'bench')
    if layouts(text)!=[run['population']]:
        raise ValueError(f'Population mismatch for {seed} at {height}')
    if re.findall(r'Valley performance pass (\d+) of 9', text)!=list('123456789'):
        raise ValueError('Missing or repeated performance pass')
    for setting,value in [('r.ScreenPercentage','100'),('r.DynamicRes.OperationMode','0'),
                          ('r.VSync','0'),('t.MaxFPS','0')]:
        values = re.findall(re.escape(setting)+r' = "([^"]+)"',text)
        if not values or values[-1]!=value:
            raise ValueError(f'Unexpected {setting} {values}')
    command = re.search('LogInit: Command Line: (.*)',text).group(1).split()
    for flag in (f'-ValleySeed={seed}','-ValleySeason=1','-ValleyLight=0','-ValleyView=1',
                 '-UseFixedTimeStep','-FPS=60','-RenderOffscreen','-ValleyBench'):
        if flag not in command:
            raise ValueError(f'Missing flag {flag}')
    if 'LogInit: Engine Version: 5.8.3-' not in text or 'Build Configuration: Development' not in text:
        raise ValueError('Unexpected Unreal version or configuration')
    platform = re.search(r'LogInit: OS: (.*?), CPU: (.*?), GPU: (.*)',text).groups()
    shader = re.search(r'shaderplatform="([^"]+)"',text).group(1)
    return (*platform,shader)


def write_report(results, machine):
    os_name, _, gpu, shader = machine
    habitat = [r for r in results if r['resolution'][1]==900]
    window = [r for r in results if r['resolution'][1]==810]
    sizes = sorted((r for r in results if r['seed']==1337), key=lambda r:r['resolution'][1])
    count = sum(r['rows'] for r in results)
    body = [
        '# River Valley frame times', '',
        f'Unreal Engine 5.8.3 Development game on {gpu} with {os_name} and {shader}. '
        f'The {len(results)} runs recorded {count:,} timed frames. '
        'Each value below is in milliseconds. Each scene has three passes of 360 measured frames after 80 warm-up frames per pass.',
        '',
        '[Interactive chart](../index.html) · [Capture method](../../VALLEY.md#performance-method) · [Per-pass and pooled statistics](summary.json)', '',
        '## Habitats at 1600 × 900', '',
        'The seed link opens its raw CSV. The terrain pass includes the sky and river. The lean pass keeps the vegetation and disables grass shadow casting. The full pass uses the sample defaults. Both full columns on the right measure elapsed frame time on the host.', '',
        '| Habitat | Seed | Terrain GPU median | Lean GPU median | Full GPU median | Full GPU P95 | Full wall median | Full wall P95 |',
        '| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |'
    ]

    def table(r, first):
        counters = {k:v['pooled'] for k,v in r['variants'].items()}
        row = [counters[k]['gpu_ms']['median'] for k in ('terrain','lean','valley')]
        row.extend([counters['valley']['gpu_ms']['p95'],counters['valley']['wall_ms']['median'],
                    counters['valley']['wall_ms']['p95']])
        body.append('| '+first+f" | [{r['seed']}]({r['file']}) | "+' | '.join(f'{v:.2f}' for v in row)+' |')

    for r in habitat:
        table(r,r['habitat'])
    body.extend(['','## Default window at 1440 × 810','',
                 'These offscreen measurements use the dimensions configured for the Mac game’s default window. Desktop compositing, active applications and the display refresh rate can affect interactive play.', '',
                 '| Habitat | Seed | Terrain GPU median | Lean GPU median | Full GPU median | Full GPU P95 | Full wall median | Full wall P95 |',
                 '| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |'])
    for r in window:
        table(r,r['habitat'])
    body.extend(['','## Floodplain by resolution','',
                 '| Viewport | Seed | Terrain GPU median | Lean GPU median | Full GPU median | Full GPU P95 | Full wall median | Full wall P95 |',
                 '| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |'])
    for r in sizes:
        table(r,' × '.join(map(str,r['resolution'])))
    body.extend(['','## Population by habitat','',
                 'Counts describe each entire generated world. The renderer culls individual clusters and selects mesh detail by distance. Deadwood is included in the tree count. Herbs include flowers, ferns and bulrushes. A grass patch contains multiple blade roots.', '',
                 '| Habitat | Seed | Trees | Deadwood | Shrubs | Herbs | Stones | Grass patches |',
                 '| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |'])
    for r in habitat:
        p = r['population']
        body.append('| '+r['habitat']+' | '+' | '.join(f"{p[k]:,}" for k in
                    ('seed','trees','deadwood','shrubs','herbs','stones','grass'))+' |')
    body.extend(['','## Variation between passes','',
                 'GPU medians in the full scene, in milliseconds. The treatment order rotates each pass. '
                 'The three passes cover the same moving camera path in one process. They are correlated measurements.', '',
                 '| Seed | Height | Pass 1 | Pass 2 | Pass 3 |','| ---: | ---: | ---: | ---: | ---: |'])
    for r in results:
        passes = r['variants']['valley']['passes']
        body.append(f"| {r['seed']} | {r['resolution'][1]} | "+' | '.join(f"{p['gpu_ms']['median']:.2f}" for p in passes)+' |')
    (MEASUREMENTS/'README.md').write_text('\n'.join(body)+'\n')
    metadata = dict(os=os_name,gpu=gpu,shaderPlatform=shader,build='UE 5.8.3 Development',frames=count,
                    screenPercentage=100,dynamicResolution=False,vSync=False,nanite=False,simulationHz=60,
                    warmPerPass=80,measuredPerPass=360,order=ORDER)
    (MEASUREMENTS/'environment.json').write_text(json.dumps(metadata, indent=2)+'\n')
    print(f'Verified {count:,} frame records on {gpu} / {shader}.')


if __name__=='__main__':
    runs = json.loads((MEASUREMENTS/'summary.json').read_text())
    if [(r['seed'],r['resolution'][1]) for r in runs]!=ROUTES:
        raise ValueError('Incomplete test matrix')
    for r in runs:
        check(r)
    machines = {environment(r) for r in runs}
    for key in ZONES:
        populations = {tuple(r['population'][k] for k in ('trees','shrubs','herbs','stones','deadwood','grass'))
                       for r in runs if r['seed']==key}
        if len(populations)!=1:
            raise ValueError(f'Population changed at another resolution for seed {key}')
    if len(machines)!=1:
        raise ValueError('Inconsistent test platforms')
    write_report(runs,machines.pop())
