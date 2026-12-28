"""Benchmark an already prepared MetalProbe. Run from the fixture directory."""
import csv
import json
import math
from pathlib import Path
from statistics import median
import subprocess
import tempfile


def check(path):
    with path.open(newline='') as data:
        rows = list(csv.DictReader(data))
    if len(rows) != 360:
        raise ValueError('Expected 360 pairs after 120 warmup frames')
    lod, full, ratios = [], [], []
    for index,row in enumerate(rows):
        if int(row['pair']) != index or row['first'] != ('full' if index%2 else 'lod'):
            raise ValueError(f'Broken alternating order at pair {index}')
        if not math.isclose(float(row['wind_s']),3+index/60,abs_tol=2e-6):
            raise ValueError(f'Wind timestamp mismatch at pair {index}')
        if tuple(int(row[key]) for key in ('visible_tufts','lod_triangles','full_triangles')) != (46318,965492,3890712):
            raise ValueError(f'Unexpected work counts at pair {index}')
        a,b = float(row['lod_ms']), float(row['full_ms'])
        if not (math.isfinite(a) and math.isfinite(b) and a>0 and b>0):
            raise ValueError(f'Bad GPU timer at pair {index}')
        lod.append(a)
        full.append(b)
        ratios.append(a/b)
    def stats(samples):
        p95 = sorted(samples)[math.ceil(len(samples)*.95)-1]
        return {'median':round(median(samples),4),'p95':round(p95,4)}
    return rows, {'pairs':len(ratios),'lod_faster':sum(r<1 for r in ratios),
                  'median_ratio':round(median(ratios),5),'lod_ms':stats(lod),'full_ms':stats(full)}


def run():
    executable = Path('MetalProbe').resolve()
    if not executable.is_file() or not Path('fixture').is_dir():
        raise RuntimeError('Run prepare.py and export the fixture in this working directory first')
    results,raw = [], []
    with tempfile.TemporaryDirectory(prefix='GrassPairs-') as folder:
        png = Path(folder)/'timed.png'
        csv_path = Path(folder)/'timed.csv'
        for trial in range(1,4):
            subprocess.run([executable,'1','840','4','2',png,csv_path],check=True)
            rows,summary = check(csv_path)
            raw.extend({'trial':trial,**row} for row in rows)
            results.append(summary)
    with Path('paired.csv').open('w',newline='') as out:
        writer = csv.DictWriter(out,fieldnames=list(raw[0]),lineterminator='\n')
        writer.writeheader()
        writer.writerows(raw)
    report = {'trials':results,'pairs':len(raw),'lod_faster':sum(s['lod_faster'] for s in results)}
    Path('paired-summary.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))


if __name__=='__main__':
    run()
