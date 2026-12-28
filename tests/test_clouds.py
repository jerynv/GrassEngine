"""Check the Cloud Lab port against the recorded shape, film and timing runs."""
import csv
from hashlib import sha256
import json
import math
from pathlib import Path
import shutil
from statistics import median
import subprocess
import sys
import unittest

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from cloud_report import CASES, CHANGES, GALLERY, LIGHTS, TOUR, TREATMENTS, measurements, seasons, update_table
from analyze import summarize


class CloudEvidence(unittest.TestCase):
    def test_shape_sweep(self):
        with (GALLERY/'data/forms.csv').open() as f:
            rows = list(csv.DictReader(f))
        expected = {(i*2654435769 & 0xffffffff, kind) for i in range(256) for kind in TOUR}
        self.assertEqual(len(rows), len(expected))
        self.assertEqual({(int(r['seed']), r['cloud']) for r in rows}, expected)
        self.assertTrue(all(int(r['voxels']) == 112*80*112 for r in rows))
        self.assertEqual(sum(int(r['voxels']) for r in rows), 2055208960)

    def test_noise_and_license(self):
        tile = (ROOT/'Unity/Runtime/Resources/GrassEngine/CloudCells.bytes').read_bytes()
        self.assertEqual(len(tile), 96**3*4)
        self.assertEqual(sha256(tile).hexdigest(), '1f62e8a3113dd96e9e565e914339633fea536b6f9561971172fab699b1928daf')
        license_text = (ROOT/'Unreal/GrassEngine/CloudLab-LICENSE.txt').read_text().strip()
        self.assertEqual(license_text, (ROOT/'Unreal/Materials/CloudLab/LICENSE.txt').read_text().strip())
        self.assertIn(license_text, (ROOT/'Unity/Third Party Notices.md').read_text())

    def test_volume_material_matches_source(self):
        material = (ROOT/'Unreal/GrassEngine/Content/Valley/M_CloudLab.uasset').read_bytes()
        for source in ('CloudAir.hlsl', 'CloudLight.hlsl'):
            code = (ROOT/'Unreal/Materials'/source).read_text().encode()
            self.assertTrue(code in material, f'Rebake {source} with meadow.py bake --clouds-only')

    def test_gallery(self):
        widths = {'valley': 2560, **dict.fromkeys(TOUR, 1920), **dict.fromkeys(CHANGES, 1600)}
        widths.update({'light-'+key: 1600 for key in LIGHTS})
        guide = (GALLERY/'README.md').read_text()
        for _, _, family, name in seasons():
            widths[name] = 1600
            self.assertIn(f'[{family}]({name}.webp)', guide)
        for case, (_, _, _, _, height) in CASES.items():
            widths.update({case+'-'+v: height*16//9 for v in TREATMENTS})
        for shot, width in widths.items():
            with Image.open(GALLERY/f'{shot}.webp') as image:
                image.load()
                self.assertEqual(image.size, (width, width*9//16))
        # A lost volume texture or missing cooked material can leave both
        # treatments with the same empty sky even when frame timing succeeds.
        for key in CASES:
            skies = []
            for variant in TREATMENTS:
                with Image.open(GALLERY/f'{key}-{variant}.webp') as image:
                    skies.append(np.array(image.crop((0, 0, image.width, image.width//4)), dtype=np.int16))
            for i, sky in enumerate(skies):
                for other in skies[:i]:
                    self.assertGreater(np.abs(sky-other).mean(), 1, key)

    def test_weather_controls(self):
        def rgb(name):
            with Image.open(GALLERY/f'{name}.webp') as image:
                return np.asarray(image.convert('RGB'), dtype=np.int16)

        start = rgb('light-day')
        for name in CHANGES:
            difference = np.abs(rgb(name)-start)
            # The upper strip should change much more than the stationary ridge.
            self.assertGreater(difference[:430].mean(), 1, name)
            self.assertGreater(difference[:430].mean(), difference[-100:].mean(), name)

    def test_sky_passes(self):
        data = measurements()
        guide = (GALLERY/'README.md').read_text()
        self.assertEqual(guide, update_table(guide, data))
        for case in CASES:
            self.assertTrue(all(0 < mid <= p95 for mid, p95 in data[case]))
            with (GALLERY/'data'/f'{case}.csv').open() as f:
                order = [r['variant'] for r in csv.DictReader(f) if r['frame'] == '0']
            # Each treatment gets one early, middle and late slot.
            for start in range(3):
                self.assertCountEqual(order[start::3], TREATMENTS)

    def test_unity_sky_passes(self):
        docs = ROOT/'Unity/Documentation~'
        with (docs/'cloud-gpu.csv').open() as f:
            rows = list(csv.DictReader(f))
        self.assertEqual({r['family'] for r in rows}, set(TOUR))
        columns = ('bake_ms', 'projection_ms', 'classic_ms', 'direct_ms', 'cached_ms', 'animated_ms')
        guide = (docs/'Clouds.md').read_text()
        for family in TOUR:
            samples = [r for r in rows if r['family'] == family]
            self.assertEqual([int(r['round']) for r in samples], list(range(96)))
            numbers = [median(float(r[key]) for r in samples) for key in columns]
            ordered = sorted(float(r['animated_ms']) for r in samples)
            numbers.append(ordered[math.ceil(len(ordered)*.95)-1])
            self.assertTrue(all(math.isfinite(t) and t > 0 for t in numbers))
            name = 'Sea of Clouds' if family == 'sea' else family.title()
            self.assertIn('| ' + name + ' | ' + ' | '.join(f'{t:.3f}' for t in numbers) + ' |', guide)

    def test_first_4k_runs(self):
        for case in ('stratus', 'cinema'):
            raw = GALLERY/'data'/f'{case}-4k-load.csv'
            stats = summarize(raw, TREATMENTS)
            self.assertEqual(stats['resolution'], [3840, 2160])
            self.assertNotEqual(raw.read_bytes(), (GALLERY/'data'/f'{case}-4k.csv').read_bytes())
            if case == 'stratus':
                guide = (GALLERY/'README.md').read_text()
                for treatment in ('original', 'clouds'):
                    times = stats['variants'][treatment]['pooled']
                    for kind in ('wall_ms', 'gpu_ms'):
                        self.assertIn(f"{times[kind]['p95']:.2f}", guide)

    @unittest.skipUnless(shutil.which('ffprobe'), 'ffprobe is required to inspect the sky tour')
    def test_movie(self):
        result = subprocess.check_output(['ffprobe', '-v', 'error', '-select_streams', 'v:0',
                '-show_entries', 'stream=nb_frames,avg_frame_rate,width,height', '-of', 'json', GALLERY/'Clouds.mp4'])
        video, = json.loads(result)['streams']
        self.assertEqual(int(video['nb_frames']), len(TOUR)*108)
        self.assertEqual(video['avg_frame_rate'], '30/1')
        self.assertEqual([video['width'], video['height']], [1920, 1080])

    @unittest.skipUnless(shutil.which('ffmpeg'), 'ffmpeg is required to decode the sky tour')
    def test_movie_cuts_and_motion(self):
        luma = subprocess.check_output(['ffmpeg', '-v', 'error', '-xerror', '-i', GALLERY/'Clouds.mp4',
                '-vf', 'scale=160:90:flags=area', '-f', 'rawvideo', '-pix_fmt', 'gray', '-'])
        shots = np.frombuffer(luma, np.uint8).reshape((len(TOUR), 108, 90, 160)).astype(np.int16)
        for i, family in enumerate(TOUR):
            with Image.open(GALLERY/f'{family}.webp') as still:
                reference = np.asarray(still.convert('L').resize((160, 90), Image.Resampling.BOX))
            self.assertLess(np.abs(shots[i, 54]-reference).mean(), 6, family)
            changes = np.abs(np.diff(shots[i], axis=0)).mean(axis=(1,2))
            self.assertGreater(changes.min(), 0, family)
            if i:
                cut = np.abs(shots[i, 0]-shots[i-1, -1]).mean()
                self.assertGreater(cut, changes.max(), family)


if __name__ == '__main__':
    unittest.main()
