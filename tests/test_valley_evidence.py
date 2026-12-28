"""Acceptance checks for the evidence shared by the app and offline field guide."""
import copy
import csv
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import valley_evidence as captures
import valley_gallery as gallery
import valley_metrics as timing
import transition_timings as paired


class ValleyMeasurements(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix='ValleyTests-')
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name)
        self.data = json.loads((captures.OUT/'field-guide.json').read_text())

    def test_native_counts_and_guide(self):
        census, plants = self.data['population'], self.data['plants']
        self.assertEqual(census['seed'],1337)
        self.assertEqual(sum(v['count'] for k,v in plants.items() if k.startswith('plant-')),
                         census['trees']+census['shrubs']+census['herbs'])
        self.assertEqual([plants[f'state-{i}']['stage'] for i in range(5)],captures.STAGES)
        for i in (3,4):
            self.assertEqual(plants[f'state-{i}']['vitality'],0)
        groups = gallery.sections(self.data)
        self.assertEqual(len(groups['Unity']),13)
        self.assertEqual(sorted(item['seed'] for item in groups['Habitats']), sorted(captures.ZONES))
        for group in groups.values():
            for item in group:
                name = item['photo']
                path = (ROOT/'Unity/Documentation~'/(name+'.png') if name.startswith('river-')
                        else captures.OUT/'photos'/(name+'.webp'))
                self.assertTrue(path.is_file(),path)
        altered=copy.deepcopy(self.data)
        altered['journey'][3]=altered['journey'][4]
        with self.assertRaises(ValueError):
            gallery.sections(altered)

    def test_alternating_builds_reproduce_the_gpu_chart(self):
        directory = paired.REPORT/'paired'
        records = json.loads((directory/'runs.json').read_text())
        self.assertEqual(len(records),24)
        self.assertEqual(len({row['binary'] for row in records}),2)
        for version in paired.LABELS.values():
            ids = {row['binary'] for row in records if row['variant']==version}
            self.assertEqual(len(ids),1)
            self.assertRegex(ids.pop(),r'^[a-f0-9]{64}$')
        for row in records:
            stats = captures.summarize(directory/row['file'], timing.MODES)
            self.assertEqual(stats['resolution'],[1600,900])
            for mode in timing.MODES:
                self.assertEqual(stats['variants'][mode]['pooled'],row[mode])
        with (directory/'summary.csv').open(newline='') as source:
            reader = csv.reader(source)
            next(reader)
            self.assertEqual(list(reader),[[str(value) for value in row]
                                           for row in paired.aggregate_runs(records)])
        with self.assertRaisesRegex(ValueError,'launch order'):
            paired.aggregate_runs(records[1:])

    def test_repeated_seed_and_corrupt_guide_log(self):
        rows=self.data['walk']
        values=[tuple(d[key] for key in ('trees','shrubs','herbs','stones','grass','deadwood'))
                for d in rows if d['seed']==1337]
        self.assertEqual(len(values),3)
        self.assertEqual(len(set(values)),1)
        self.assertGreater(len(set(d['seed'] for d in rows)),8)
        with self.assertRaises(ValueError):
            captures.layouts('LogTemp: Display: Valley seed 1337 | 22 trees')
        ref='Valley specimen plant-00 | Oak / Mature / 691 in this valley | Vitality 74% Root moisture 99% Elevation -0.2 m\n'
        with self.assertRaisesRegex(ValueError,'Duplicate'):
            captures.specimens(ref+ref,self.data['population'])
        log=self.path/'bench.log'
        baseline='Valley renderer setting r.Nanite=0\nValley capture complete'
        log.write_text(baseline)
        self.assertEqual(captures.read_log(self.path,'bench'),baseline)
        for wrong in (baseline.replace('Nanite=0','Nanite=1'),
                      'Ensure condition failed: error\n'+baseline,
                      baseline.replace('capture complete','capture stopped')):
            log.write_text(wrong)
            with self.assertRaises(ValueError):
                captures.read_log(self.path,'bench')

    def test_comparison_requires_matching_camera_poses(self):
        shots=[f'Valley image {name} (X=10 Y=20 Z=30) pitch -3.80 yaw 122.13'
               for name in captures.valley.STILLS]
        report='\n'.join(shots)
        self.assertEqual(len(captures.compare_poses(report)), len(shots))
        for name in ('winter','ridge-winter','mist'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError,'Camera moved'):
                captures.compare_poses(report.replace(f'{name} (X=10',f'{name} (X=9',1))
        with self.assertRaisesRegex(ValueError,'Missing or repeated'):
            captures.compare_poses(report+'\n'+shots[0])

    def test_reject_reordered_treatments_and_stale_gpu_summary(self):
        name='seed-1337-900.csv'
        path=self.path/name
        rows=[(r,m,n,1600,900,4.2,1,2,4.1,0,0) for r,m,n in timing.EXPECT]
        def save():
            with path.open('w',newline='') as f:
                csv.writer(f).writerow('repeat variant frame width height wall_ms game_ms render_ms gpu_ms draws primitives'.split())
                csv.writer(f).writerows(rows)
        save()
        sample=timing.summarize(path,timing.MODES)
        sample.update(seed=1337,season='summer',light='seeded',file=name,
                      habitat=captures.ZONES[1337],population=self.data['population'])
        timing.check(sample,self.path)
        stale=copy.deepcopy(sample)
        stale['variants']['valley']['pooled']['gpu_ms']['median']+=.5
        with self.assertRaisesRegex(ValueError,'Counter mismatch'):
            timing.check(stale,self.path)
        # Per-mode distributions still agree if entire passes are swapped.
        rows[:720]=rows[360:720]+rows[:360]
        save()
        with self.assertRaisesRegex(ValueError,'treatment order'):
            timing.check(sample,self.path)


if __name__=='__main__':
    unittest.main()
