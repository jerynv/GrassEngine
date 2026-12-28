"""Run the portable C++ generation fixtures without starting Unreal."""
import argparse
import csv
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--seeds', type=int, default=512, help='Extra drainage and habitat trials, 0 to skip')
    cli.add_argument('--sanitize', action='store_true', help='Use AddressSanitizer and UndefinedBehaviorSanitizer')
    cli.add_argument('--compiler', default=os.environ.get('CXX', 'clang++'))
    args = cli.parse_args()
    if args.seeds < 0:
        cli.error('Use a nonnegative seed count')
    include = ROOT/'Unreal/GrassEngine/Source/GrassEngine/Public'
    # Match UnrealBuildTool's precise Clang mode. Fusing the scatter or slope
    # calculation can move a few roots across placement thresholds.
    flags = [args.compiler, '-std=c++17', '-ffp-contract=off',
             '-Wall', '-Wextra', '-Wshadow', '-Werror', '-pedantic', '-I', include]
    if args.sanitize:
        flags.extend(['-g', '-O1', '-fno-omit-frame-pointer', '-fsanitize=address,undefined', '-fno-sanitize-recover=all'])
    else:
        flags.append('-O3')
    with tempfile.TemporaryDirectory(prefix='GrassFixtures-') as stage:
        for target in ('model', 'transition', 'cover', 'herbs', 'botany', 'valley', 'mountains', 'range_surface', 'ridge_detail', 'fell_rock', 'highlands', 'cloud_form'):
            path = Path(stage)/target
            subprocess.run([*flags, ROOT/'tests'/f'{target}.cpp', '-o', path], check=True)
            subprocess.run([path, str(args.seeds)] if target == 'mountains' else [path], check=True)
            if target == 'valley' and args.seeds:
                subprocess.run([path, str(args.seeds)], check=True)
            print('PASS', target, flush=True)

        cells = Path(stage)/'cloud_cells'
        authoring = ROOT/'Unreal/GrassEngine/Source/GrassEngineEditor/Private'
        subprocess.run([*flags, '-I', authoring, ROOT/'tests/cloud_cells.cpp', '-o', cells], check=True)
        subprocess.run([cells, ROOT/'Unity/Runtime/Resources/GrassEngine/CloudCells.bytes'], check=True)

        # These banks hid a second ridge when viewed from the valley centre.
        # The same ridge crossed the skyline at the edge of the walk.
        sky = Path(stage)/'skyline'
        subprocess.run([*flags, ROOT/'tools/compare_ranges.cpp', '-o', sky], check=True)
        for seed, heights in [('0', ['35', '40', '45']), ('9000', ['35'])]:
            output = subprocess.check_output([sky, seed, 'heights', *heights], text=True)
            rows = list(csv.reader(output.splitlines()))
            assert [r[1] for r in rows] == heights
            for row in rows:
                assert float(row[6]) < 1, (seed, row)
        print('PASS projected skyline at low mountain heights', flush=True)


if __name__ == '__main__':
    main()
