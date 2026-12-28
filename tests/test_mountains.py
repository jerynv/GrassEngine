"""Cross-check the mountain comparison against the raw render and mesh captures."""
import csv
import json
from pathlib import Path
import re
import sys
import unittest

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'Unreal/Scripts'))
sys.path.insert(0, str(ROOT/'tools'))
from analyze import summarize
from mountain_report import SEEDS, measurements, read_rows, update_chart

GALLERY = ROOT/'docs/mountains'
DATA = GALLERY/'data'


class MountainEvidence(unittest.TestCase):
    def test_reference_images(self):
        page = (GALLERY/'index.html').read_text()
        scenes = re.findall(r'<div class="scene"[^>]*>(.*?)</div>', page, re.S)
        self.assertEqual(len(scenes), 7)
        for scene in scenes:
            paths = [GALLERY/path for path in re.findall(r'src="([^"]+)"', scene)]
            self.assertEqual(len(paths), 2 if 'Unity/' in scene else 3)
            dimensions = set()
            for photo in paths:
                with Image.open(photo) as image:
                    image.load()
                    dimensions.add(image.size)
            self.assertEqual(dimensions, {(1600, 900)} if 'Unity/' in scene else {(1920, 1080)})

    def test_matching_summits(self):
        poses = json.loads((DATA/'poses.json').read_text())
        for shot in poses.values():
            self.assertEqual(shot['seed'], shot['population']['seed'])
            self.assertEqual(shot['valley']['peak_m'], shot['full']['peak_m'])
            self.assertEqual(shot['valley']['timber'], shot['full']['timber'])
            self.assertLess(shot['valley']['rock'], shot['full']['rock'])
            self.assertGreaterEqual(shot['mean_abs_rgb'], 0)
            self.assertTrue(0 <= shot['pixels_over_8_pct'] <= 100)
        for a, b in [('bank', 'overlook'), ('alpine', 'face')]:
            self.assertEqual(poses[a]['population'], poses[b]['population'])
            self.assertEqual(poses[a]['valley'], poses[b]['valley'])
            self.assertNotEqual(poses[a]['camera'], poses[b]['camera'])
        self.assertEqual(poses['winter']['season'], 'winter')
        for field in ('camera', 'population', 'valley', 'full'):
            self.assertEqual(poses['winter'][field], poses['overlook'][field])

    def test_relief_replay(self):
        with (DATA/'relief.csv').open() as source:
            rows = list(csv.DictReader(source))
        self.assertEqual([int(r['pair']) for r in rows], list(range(16)))
        for first, last in zip(rows[:8], reversed(rows[8:])):
            self.assertNotEqual(first['cached_first'], last['cached_first'])
            for field in ('scale', 'rock', 'timber', 'peak_m'):
                self.assertEqual(first[field], last[field])
            for row in first, last:
                self.assertGreater(float(row['fresh_ms']), 0)
                self.assertGreater(float(row['cached_ms']), 0)
                self.assertAlmostEqual(float(row['peak_m']) / float(row['scale']), 3840.3, delta=0.1)

    def test_packaged_height_control(self):
        page = (GALLERY/'index.html').read_text()
        photos = re.findall(r'src="([^"]+)" data-scale="(\d+)" data-peak="(\d+)"', page)
        states = json.loads((DATA/'heights.json').read_text())
        reference = json.loads((DATA/'poses.json').read_text())['overlook']
        with (DATA/'relief.csv').open() as f:
            edits = {round(100 * float(r['scale'])): r for r in csv.DictReader(f)}
        self.assertEqual([int(scale) for _, scale, _ in photos], sorted([*edits, 100]))
        self.assertEqual(len(states), len(photos))
        self.assertEqual(len(set(src for src, _, _ in photos)), len(photos))
        angles = []
        for src, scale, height in photos:
            shot = states[scale]
            sample = reference['valley'] if scale == '100' else edits[int(scale)]
            self.assertEqual(shot['rock'], int(sample['rock']))
            self.assertEqual(shot['timber'], int(sample['timber']))
            self.assertAlmostEqual(shot['peak_m'], float(sample['peak_m']), delta=.051)
            self.assertEqual(round(shot['peak_m']), int(height))
            angles.append(float(shot['camera'].split(' pitch ')[1].split()[0]))
            self.assertEqual(re.sub(r' pitch [-.\d]+', '', shot['camera']),
                             re.sub(r' pitch [-.\d]+', '', reference['camera']))
            with Image.open(GALLERY/src) as photo:
                photo.load()
                self.assertEqual(photo.size, (1920, 1080))
        self.assertEqual(angles, sorted(angles))
        self.assertGreater(angles[-1], angles[0])

    def test_measured_chart(self):
        rows = measurements()
        page = (GALLERY/'index.html').read_text()
        self.assertEqual(page, update_chart(page, rows))
        full = next(row for row in rows if row['name'] == 'Full mesh')
        valley = next(row for row in rows if row['name'] == 'Valley')
        self.assertEqual(full['count'], 2048 * 256 * 2)
        self.assertEqual(full['depth'], 0)
        self.assertEqual(full['sky'], 0)
        self.assertLess(valley['count'], full['count'] / 3)
        self.assertLess(valley['sky'], 1)

    def test_skyline_sweep(self):
        keys = []
        for (method, seed), row in read_rows(DATA/'sweep.csv'):
            keys.append(seed)
            self.assertEqual(method, 'valley')
            self.assertLess(float(row['max_px']), 1, seed)
            self.assertEqual(float(row['fraction_above_1px']), 0)
        self.assertEqual(keys, [*range(24000, 24128), *range(42000, 42256), *range(50000, 50512)])

    def test_projection_at_each_height(self):
        cases = [(s, p) for s in SEEDS for p in range(35, 156, 5)]
        lower = [(s, p) for s in range(80000, 80096) for p in (35, 40, 50, 60, 75)]
        lower.extend((s, p) for s in range(81100, 81356) for p in (35, 45, 60))
        for name, expected in [('scales', cases), ('low', lower)]:
            with (DATA/(name+'.csv')).open() as f:
                rows = list(csv.DictReader(f))
            self.assertEqual([(int(r['seed']), int(r['percent'])) for r in rows], expected)
            for row in rows:
                self.assertTrue(0 <= float(row['max_px']) < 1, row)
                self.assertEqual(float(row['fraction_above_1px']), 0)
                self.assertTrue(0 < int(row['triangles']) < 1048576)
        with (DATA/'scales.csv').open() as f:
            triangles = {(r['seed'], r['percent']): int(r['triangles']) for r in csv.DictReader(f)}
        states = json.loads((DATA/'heights.json').read_text())
        for percent, shot in states.items():
            # The comparison omits the shared join to the walkable floor.
            self.assertEqual(shot['rock'], triangles['1337', percent] + 3640)
        for (method, seed), row in read_rows(DATA/'skyline.csv'):
            if method == 'valley':
                self.assertEqual(int(row['triangles']), triangles[str(seed), '100'])

    def test_camera_passes(self):
        with (DATA/'build.csv').open() as f:
            builds = list(csv.DictReader(f))
        self.assertEqual(len(builds), 27)
        for name, camera, seed in [('bank', 10, 1337), ('overlook', 11, 1337), ('face', 12, 9000)]:
            passes = [b for b in builds if b['view'] == name]
            self.assertEqual([int(b['pass']) for b in passes], list(range(1, 10)))
            previous = 'original'
            for record in passes:
                self.assertEqual(int(record['seed']), seed)
                self.assertEqual(int(record['reused']), 'original' not in (previous, record['mode']))
                self.assertEqual(int(record['rock']) == 0, record['mode'] == 'original')
                previous = record['mode']
            for trial in DATA, DATA/'first':
                stored = json.loads((trial/(name+'.json')).read_text())
                computed = summarize(trial/(name+'.csv'), ('original', 'valley', 'full'))
                self.assertEqual((stored['seed'], stored['view'], stored['relief']), (seed, camera, 1))
                self.assertEqual(computed['resolution'], [1600, 900])
                self.assertEqual(computed['rows'], 3240)
                for key, value in computed.items():
                    self.assertEqual(stored[key], value)
                for run in computed['variants'].values():
                    self.assertGreater(run['pooled']['gpu_ms']['median'], 0)
