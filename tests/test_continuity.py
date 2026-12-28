"""Exercise the six-clump capture checks without requiring Unreal."""
import csv
import json
import sys
import tempfile
from pathlib import Path
import unittest
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'Unreal/Scripts'))
from measure_transitions import BANDS, STEPS, clump_counts, compare, measure, run
sys.path.insert(0, str(ROOT/'tools'))
from transition_evidence import bank_stats


EVIDENCE = ROOT/'docs/valley/continuity'


class Transitions(unittest.TestCase):
    def test_clumps_are_measured_separately(self):
        image = np.zeros((900, 1600), dtype=bool)
        for i, (x, y) in enumerate([(365, 310), (800, 310), (1235, 310),
                                     (310, 655), (800, 655), (1290, 655)]):
            image[y, x:x+i+1] = True
        self.assertEqual(clump_counts(image), [1, 2, 3, 4, 5, 6])
        image[450, 800] = True
        with self.assertRaises(ValueError):
            clump_counts(image)

    def test_a_mesh_switch_is_counted_even_with_constant_coverage(self):
        hard = [(50000, 16000 if i == 40 else 0) for i in range(STEPS)]
        soft = [(50000, 2000 if 5 <= i < 35 else 0) for i in range(STEPS)]
        result = compare('near', soft, hard)
        self.assertEqual(result['control_jumps'], [40])
        self.assertEqual(result['peak_reduction_pct'], 87.5)
        self.assertEqual(result['after_peak_at_control_jumps'], 0)
        with self.assertRaises(ValueError):
            compare('near', hard, hard)
        with self.assertRaises(ValueError):
            compare('near', soft, soft)

    def test_shipped_masks_reproduce_every_count(self):
        with tempfile.TemporaryDirectory(prefix='GrassMasks-') as tmp:
            folder = Path(tmp)
            report = run(EVIDENCE/'after.npz', folder, EVIDENCE/'before.npz')
            self.assertEqual(tuple(report), BANDS)
            for filename in ('sweeps.json', 'sweeps.csv', 'clumps.csv'):
                self.assertEqual((folder/filename).read_bytes(), (EVIDENCE/filename).read_bytes())
            for key, row in report.items():
                self.assertEqual(len(row['per_clump_switches']), 6, key)
                self.assertLess(row['after']['peak_xor_pixels'], .4*row['before']['peak_xor_pixels'])

    def test_nonuniform_tuft_bounds(self):
        source = EVIDENCE/'sizes'
        with tempfile.TemporaryDirectory(prefix='GrassSizes-') as temp:
            folder = Path(temp)
            run(source/'after.npz', folder, sizes=True)
            for name in ('sweeps.json', 'sweeps.csv', 'clumps.csv'):
                self.assertEqual((source/name).read_bytes(), (folder/name).read_bytes())
            with (folder/'clumps.csv').open(newline='') as file:
                samples = list(csv.DictReader(file))
            for band in BANDS:
                for index in range(6):
                    rows = [r for r in samples if r['band']==band and int(r['clump'])==index]
                    self.assertEqual(len(rows), STEPS)
                    # The narrowest clump must pass individually even when a
                    # much larger neighbour could hide it in an aggregate.
                    peak = max(int(r['after_xor']) for r in rows)
                    self.assertLess(peak, int(rows[0]['after_area'])*.10, (band,index))
                    self.assertEqual(int(rows[-1]['after_area'])==0, band=='cull')

    def test_hierarchical_fallback(self):
        source = EVIDENCE/'hierarchical'
        trace = (source/'path.txt').read_text().splitlines()
        self.assertEqual(trace, [f'Grass detail SM_{mesh} band {band} path HISM factor 0.000000'
                                 for band in range(4) for mesh in ('Sward','Fescue')])
        with tempfile.TemporaryDirectory(prefix='GrassFallback-') as tmp:
            folder = Path(tmp)
            report = run(source/'after.npz',folder,EVIDENCE/'before.npz')
            for name in ('sweeps.json','sweeps.csv','clumps.csv'):
                self.assertEqual((folder/name).read_bytes(), (source/name).read_bytes())
            for stats in report.values():
                self.assertEqual([row['after_xor'] for row in stats['per_clump_switches']],[0]*6)

    def test_shaded_switches_match_silhouette_steps(self):
        # A changed vertex normal can flash without changing the white mask.
        switches = json.loads((EVIDENCE/'sweeps.json').read_text())
        shading = json.loads((EVIDENCE/'lit.json').read_text())
        with (EVIDENCE/'lit.csv').open(newline='') as file:
            rows = list(csv.DictReader(file))
        self.assertEqual([(row['band'], int(row['step']), int(row['clump'])) for row in rows],
                         [(band, i, j) for band in BANDS for i in range(STEPS) for j in range(6)])
        for band in BANDS:
            subset = [row for row in rows if row['band'] == band]
            changes = switches[band]['per_clump_switches']
            for side in ('before', 'after'):
                initial = [int(r[f'{side}_sum_rgb']) for r in subset[:6]]
                delta = [int(r[f'{side}_delta_rgb']) for r in subset]
                self.assertEqual(delta[:6], [0]*6)
                self.assertGreater(min(initial), 10000)
                peak = max(sum(delta[i:i+6]) for i in range(0, len(delta), 6))
                worst = max(delta[6*s['step'] + j]/initial[j] for j, s in enumerate(changes))
                self.assertEqual(round(100*peak/sum(initial), 4), shading[band][f'peak_{side}_pct'])
                self.assertEqual(round(100*worst, 4), shading[band][f'worst_switch_{side}_pct'])
            self.assertLess(shading[band]['peak_after_pct'], .45*shading[band]['peak_before_pct'], band)
            self.assertLess(shading[band]['worst_switch_after_pct'], 1, band)

    def test_curve_tracks_the_clump_on_screen(self):
        from transition_view import clump_trace
        switches = json.loads((EVIDENCE/'sweeps.json').read_text())
        masks = clump_trace(EVIDENCE)
        color = clump_trace(EVIDENCE, True)
        for name in BANDS:
            event = switches[name]['per_clump_switches'][4]
            at = event['step']
            self.assertEqual(masks[name][at], [event['before_xor'], event['after_xor']])
            self.assertLess(color[name][at][1], 1)
            self.assertGreater(color[name][at][0], 10)

    def test_moving_camera_and_fast_stop(self):
        from moving_transitions import compare as compare_motion, stops
        from transition_view import moving_trace
        with tempfile.TemporaryDirectory(prefix='GrassTravelReplay-') as tmp:
            folder = Path(tmp)
            legs = compare_motion(EVIDENCE, folder)
            fast = stops(EVIDENCE, folder)
            for name in ('travel.json','travel.csv','stop.json'):
                self.assertEqual((folder/name).read_bytes(), (EVIDENCE/name).read_bytes())
            self.assertEqual(len(legs),16)
            for leg in legs:
                a,b = leg['before'],leg['after']
                self.assertEqual(b['max_reverse_xor'],0)
                if leg['band']=='near':
                    self.assertGreater(a['max_area_change_pct'],20)
                    self.assertLess(b['max_area_change_pct'],5)
                elif leg['band']=='cull':
                    self.assertIsNone(b['max_area_change_pct'])
                self.assertLess(b['area_peak'],a['area_peak'])
            self.assertEqual(len(fast),4)
            self.assertGreater(max(r['before']['max_hold_xor'] for r in fast),1000)
            for row in fast:
                self.assertEqual(row['after'],dict(max_hold_xor=0, frames_changed=0,
                                                   max_reverse_xor=0,hold_frames=80))
            trace=moving_trace(folder)
            self.assertEqual(len(trace['curve']),342)
            self.assertEqual(trace['distances'], trace['distances'][::-1])
            self.assertGreater(trace['curve'][trace['peak']][0],25)
            self.assertLess(max(v for _,v in trace['curve']),5)

    def test_changing_lens(self):
        from moving_transitions import compare
        with tempfile.TemporaryDirectory(prefix='GrassZoomReplay-') as tmp:
            folder = Path(tmp)
            legs = compare(EVIDENCE, folder, zoom=True)
            for name in ('zoom.json','zoom.csv'):
                self.assertEqual((folder/name).read_bytes(), (EVIDENCE/name).read_bytes())
            self.assertEqual(len(legs),12)
            with (folder/'zoom.csv').open(newline='') as file:
                poses = [float(row['fov_degrees']) for row in csv.DictReader(file)]
            sweep = [48+i/5 for i in range(171)]
            self.assertEqual(poses, (sweep+sweep[::-1])*6)
            for leg in legs:
                a,b = leg['before'],leg['after']
                self.assertEqual(b['max_reverse_xor'],0)
                # Blades can move sideways while area remains nearly unchanged.
                self.assertLess(b['switch_peak'],a['switch_peak'])
                self.assertLess(b['max_area_change_pct'],10)

    def test_bank_windows_match_the_packaged_movies(self):
        report = json.loads((EVIDENCE/'bank.json').read_text())
        with (EVIDENCE/'bank.csv').open(newline='') as file:
            rows = list(csv.DictReader(file))
        self.assertEqual([int(row['frame']) for row in rows], list(range(1128,1188)))
        for name in ('before', 'after'):
            measured = bank_stats(EVIDENCE/f'winter-{name}.png')
            for key, value in measured.items():
                self.assertEqual(report[name][key], value)
            changes = [float(row[f'{name}_step']) for row in rows]
            self.assertEqual(round(float(np.median(changes)), 4), report[name]['moving_median'])
            self.assertLessEqual(measured['max_step'], changes[report['frame']-1128])
        before, after = report['before'], report['after']
        self.assertLess(after['max_step'], .55*before['max_step'])
        self.assertLess(after['moving_median'], before['moving_median'])
        self.assertGreater(after['detail_above'], before['detail_above'])
        improved = sum(float(row['before_step']) > float(row['after_step']) for row in rows)
        self.assertEqual(report['moving_improved_frames'], improved)

    def test_vanishing_or_frozen_grass_cannot_pass(self):
        for series in ([(50000, 0)]*STEPS, [(50000, 1000)]*(STEPS-1)+[(0, 3000)]):
            with self.assertRaises(ValueError):
                measure('middle', series)
        with self.assertRaises(ValueError):
            measure('cull', [(50000, 1300)]*STEPS)
        cull = [(50000-1000*min(i,50), 1000 if 0 < i <= 50 else 0) for i in range(STEPS)]
        self.assertEqual(measure('cull', cull)['end_pixels'], 0)


if __name__ == '__main__':
    unittest.main()
