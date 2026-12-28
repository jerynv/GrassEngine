"""Regression checks for the metrics included with Meadow."""
import csv
import tempfile
import unittest
from pathlib import Path
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'Unreal/Scripts'))
sys.path.insert(0,str(ROOT/'Unity/Tests~/Metal'))
from analyze import summarize, summarize_hike
from measure_coverage import compare, read_mask
from paired import check


class Measurements(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix='GrassMeasurements-')
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name)

    def test_hike_counts_tile_changes_and_rejects_jumps(self):
        path = self.path/'hike.csv'
        rows = [[i,1440,810,21+774*i/1200,0,1+i*.25,43,int(i%10==0),
                 1 if i%10==0 else .05,10,2,8,9,133,400] for i in range(1201)]

        def run():
            with path.open('w',newline='') as f:
                writer = csv.writer(f)
                writer.writerow('frame width height x_m y_m ground_m patches tiles move_ms wall_ms game_ms render_ms gpu_ms draws primitives'.split())
                writer.writerows(rows)
            return summarize_hike(path,1440,810)

        report = run()
        self.assertEqual(report['rise_m'],300.)
        self.assertEqual(report['path_m'],round((300**2+774**2)**.5,2))
        self.assertEqual(report['crossing_frames'],121)
        self.assertEqual(report['steady']['median'],.05)
        self.assertEqual(report['crossing']['median'],1.)
        for col, bad in ((0,11),(1,17),(3,float('nan')),(5,120),(6,0),(8,-1)):
            original = rows[10][col]
            rows[10][col] = bad
            with self.assertRaises(ValueError):
                run()
            rows[10][col] = original

    def unreal_rows(self):
        # Use a known distribution so a maximum, p95 and median are distinct.
        return [[repeat,variant,i,1600,900,i+1,1,1,i+1,0,0]
                for repeat in range(1,4)
                for variant in ('ground','adaptive','full') for i in range(360)]

    def report(self,rows):
        path = self.path/'frames.csv'
        with path.open('w',newline='') as f:
            writer = csv.writer(f)
            writer.writerow('repeat variant frame width height wall_ms game_ms render_ms gpu_ms draws primitives'.split())
            writer.writerows(rows)
        return summarize(path)

    def test_unreal_quantiles_and_unavailable_counters(self):
        group = self.report(self.unreal_rows())['variants']['adaptive']
        for metric in [group['pooled'],*group['passes']]:
            self.assertEqual(metric['gpu_ms'],{'median':180.5,'p95':342})
            self.assertIsNone(metric['draws'])
            self.assertIsNone(metric['primitives'])

    def test_unreal_rejects_corrupt_passes(self):
        for column,value in [(2,1),(3,1280),(5,0),(6,float('nan')),(7,-1),(8,float('inf'))]:
            rows = self.unreal_rows()
            rows[0][column] = value
            with self.subTest(column=column),self.assertRaises(ValueError):
                self.report(rows)
        with self.assertRaises(ValueError):
            self.report(self.unreal_rows()[:-1])

    def test_coverage_detects_local_loss_even_when_totals_match(self):
        ideal=np.zeros((900,1600),dtype='uint8')
        ideal[:450]=255
        moved=ideal.copy()
        moved[100:150,160:240]=0
        moved[550:600,160:240]=255
        for i in range(6):
            Image.fromarray(moved if i==0 else ideal).save(self.path/f'coverage-{i}.png')
        result=compare(self.path)
        self.assertEqual(result['eye']['difference_pp'],0)
        self.assertEqual(result['eye']['largest_local_drop_pp'],100)
        self.assertLess(result['eye']['silhouette_iou'],1)
        self.assertEqual(result['overhead']['silhouette_iou'],1)

    def test_mask_rejects_uncompiled_and_empty_images(self):
        path=self.path/'bad.png'
        for v in (0,127,255):
            Image.new('RGB',(1600,900),(v,v,v)).save(path)
            with self.subTest(level=v),self.assertRaises(ValueError):
                read_mask(path)

    def test_metal_pairs_validate_order_counts_and_time(self):
        path=self.path/'trial.csv'
        header='pair first wind_s visible_tufts lod_triangles full_triangles lod_ms full_ms'.split()
        rows=[[i,'lod' if i%2==0 else 'full',3+i/60,46318,965492,3890712,1.0,2.0] for i in range(360)]
        def run():
            with path.open('w',newline='') as f:
                writer=csv.writer(f)
                writer.writerow(header)
                writer.writerows(rows)
            return check(path)[1]
        baseline=run()
        self.assertEqual(baseline['lod_faster'],360)
        self.assertEqual(baseline['median_ratio'],.5)
        for column,value in [(1,'full'),(2,1.1),(3,0),(5,1),(7,0)]:
            previous=rows[0][column]
            rows[0][column]=value
            with self.subTest(column=column),self.assertRaises(ValueError):
                run()
            rows[0][column]=previous


if __name__=='__main__':
    unittest.main()
