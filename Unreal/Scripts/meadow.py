"""Run one Grass Engine demo operation with Unreal Engine 5.8 on macOS."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import tempfile
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / 'GrassEngine'
DEMO = ROOT / 'Meadow'
PROJECT = DEMO / 'Meadow.uproject'
OUTPUT = DEMO / 'Saved/GrassCapture'
DIST = ROOT.parent / 'Dist'
UE = Path(os.environ.get('GRASS_UE_ROOT', '/Users/Shared/Epic Games/UE_5.8/Engine'))
EDITOR = UE / 'Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor'


def files(directory, excluded=()):
    for path in sorted(directory.rglob('*')):
        if path.is_file() and not set(path.relative_to(directory).parts).intersection(excluded) and not path.name.startswith('.'):
            yield path, path.relative_to(directory)


def package():
    # BuildPlugin cleans its destination. Give it a new directory on each invocation.
    DIST.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='GrassPackage-') as scratch:
        built = Path(scratch).resolve() / 'GrassEngine'
        subprocess.run([UE/'Build/BatchFiles/RunUAT.sh','BuildPlugin',
                        '-Plugin='+str(PLUGIN/'GrassEngine.uplugin'), '-Package='+str(built),
                        '-TargetPlatforms=Mac'], check=True)
        shutil.copytree(built/'Binaries', PLUGIN/'Binaries', dirs_exist_ok=True)
        shutil.copytree(ROOT/'Materials',built/'Extras/Materials')
        shutil.copyfile(ROOT/'INSTALL.md',built/'INSTALL.md')
        for name, prefix in [('GrassEngine-UE5.8-Mac', 'GrassEngine'),
                             ('Meadow-UE5.8-Mac', 'Meadow/Plugins/GrassEngine')]:
            output = DIST / (name+'.zip')
            with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
                for src, rel in files(built):
                    archive.write(src, str(Path(prefix)/rel))
                if name.startswith('Meadow'):
                    for src, rel in files(DEMO, ('Saved','Intermediate','Binaries','Plugins',
                                                 'DerivedDataCache','Developers','Collections')):
                        archive.write(src, str(Path('Meadow')/rel))
            with zipfile.ZipFile(output) as archive:
                assert archive.testzip() is None
                for asset in ('M_Blade','SM_Fescue','SM_Sward','MF_GrassCover'):
                    assert f'{prefix}/Content/Meadow/{asset}.uasset' in archive.namelist()
            print(output)


def bake(mountains_only=False, clouds_only=False, highlands_only=False, tiles=None):
    # Loading the original plugin roots its default materials in the class default
    # object. Generate fresh packages elsewhere, then copy only verified outputs.
    OUTPUT.mkdir(parents=True, exist_ok=True)
    log = OUTPUT / 'bake.log'
    with tempfile.TemporaryDirectory(prefix='GrassAssets-') as scratch:
        stage = Path(scratch).resolve()/'Meadow'
        plugin = stage/'Plugins/GrassEngine'
        plugin.mkdir(parents=True)
        (stage/'Content').mkdir()
        shutil.copy2(PROJECT,stage/PROJECT.name)
        shutil.copy2(PLUGIN/'GrassEngine.uplugin',plugin)
        for folder in ('Binaries','Source','Shaders'):
            shutil.copytree(PLUGIN/folder,plugin/folder)
        if mountains_only or highlands_only:
            materials = plugin/'Content/Valley'
            materials.mkdir(parents=True)
            for source in ('T_Minerals.uasset','T_GrassBed.uasset','T_Shoots.uasset','T_Crag.uasset','T_Pines.uasset'):
                shutil.copy2(PLUGIN/'Content/Valley'/source,materials)
        if tiles:
            from fell_sources import sources
            sources(tiles)
        elif not clouds_only:
            for src in (PLUGIN/'Content/Valley').glob('T_Fell*.uasset'):
                (plugin/'Content/Valley').mkdir(exist_ok=True,parents=True)
                shutil.copy2(src,plugin/'Content/Valley')
        command = [UE/'Binaries/Mac/UnrealEditor-Cmd',stage/PROJECT.name,
                   '-unattended','-NullRHI','-nosplash','-NoSound','-NoSourceControl','-GrassAssetBake',
                   '-run=pythonscript','-script='+str(ROOT/'Scripts/bake_meadow.py'),'-abslog='+str(log)]
        if mountains_only:
            command.append('-MountainBake')
        if clouds_only:
            command.append('-CloudBake')
        if highlands_only:
            command.append('-HighlandsBake')
        env = {**os.environ,'LC_ALL':'C','GRASS_FELL_TILES':str(tiles.resolve()) if tiles else ''}
        subprocess.run(command,check=True,env=env)
        if highlands_only:
            assert 'HIGHLANDS_BAKE_PASS' in log.read_text(errors='replace'), log
            output = [src for src in materials.glob('*.uasset') if src.stem.startswith(
                ('M_Fell','SM_Fell_','T_Fell')) or src.stem in ('M_Mountain','M_Timberline','M_Tussock','SM_Tussock','M_Floodplain')]
            assert sum(src.name.startswith('T_Fell') for src in output)==11
            assert sum(src.name.startswith('SM_Fell_') for src in output)==12
            assert all(src.stat().st_size for src in output) and len(output)==35
            for src in output:
                if tiles or not src.name.startswith('T_Fell'):
                    shutil.copy2(src,PLUGIN/'Content/Valley')
            print(log)
            return
        if clouds_only:
            assert 'CLOUD_BAKE_PASS' in log.read_text(errors='replace'),log
            for name in ('M_CloudLab.uasset','T_CloudCells.uasset'):
                shutil.copy2(plugin/'Content/Valley'/name,PLUGIN/'Content/Valley'/name)
            print(log)
            return
        if mountains_only:
            assert 'MOUNTAIN_BAKE_PASS' in log.read_text(errors='replace'), log
            for asset in ('M_Mountain.uasset','T_Crag.uasset','M_Floodplain.uasset','M_Timberline.uasset','T_Pines.uasset'):
                shutil.copy2(materials/asset,PLUGIN/'Content/Valley'/asset)
            print(log)
            return
        if 'GRASS_BAKE_PASS' not in log.read_text(errors='replace'):
            raise RuntimeError(f'Asset bake did not finish. See {log}')
        outputs = [(stage/'Content'/name,DEMO/'Content'/name) for name in
                   ('Meadow.umap','RiverValley.umap','M_Soil.uasset','SM_Hills.uasset','M_White.uasset','M_Black.uasset')]
        outputs.extend((plugin/'Content/Meadow'/name,PLUGIN/'Content/Meadow'/name)
                       for name in ('M_Blade.uasset','SM_Sward.uasset','SM_Fescue.uasset','MF_GrassCover.uasset'))
        valley = sorted((plugin/'Content/Valley').glob('*.uasset'))
        assert len([f for f in valley if not f.stem.startswith(('M_Fell','T_Fell','SM_Fell_','M_Tussock','SM_Tussock'))])==73 and len(valley)==105, [path.name for path in valley]
        outputs.extend((src,PLUGIN/'Content/Valley'/src.name) for src in valley)
        assert all(src.stat().st_size>0 for src,_ in outputs)
        for src, dst in outputs:
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src,dst)
    print(log)


def execute(action, lean=False, detail_scale=None, packaged=False, height=900, sizes=False):
    destination = OUTPUT
    output = OUTPUT
    launch = [EDITOR, str(PROJECT)]
    if packaged:
        # A signed macOS game writes only inside its app container. Copy its
        # verified artifacts back to the project after the game has exited.
        launch = [DIST/'Meadow.app/Contents/MacOS/Meadow']
        user = Path.home()/'Library/Containers/local.grassengine.Meadow/Data/GrassValidation'
        output = user/'Saved/GrassCapture'
        name = 'Lean' if lean else 'Packaged'
        if detail_scale is not None:
            name += f'-{detail_scale:g}'
        if height != 900:
            name += f'-{height}p'
        destination = OUTPUT/name
        if action!='play':
            if user.parent.is_dir():
                output.mkdir(parents=True, exist_ok=True)
            launch.append('-UserDir='+str(user)+'/')
    if sizes:
        output = output/'Sizes'
        destination = destination/'Sizes'
        output.mkdir(parents=True, exist_ok=True)
    destination.mkdir(parents=True, exist_ok=True)
    log = output / (action+'.log')
    common = ['-unattended','-nosplash','-NoSound','-NoSourceControl','-abslog='+str(log)]
    expected = None
    if action == 'check':
        # The editor initializes the physics scene needed for terrain traces.
        command = [*launch,*common,'-NullRHI','-ExecutePythonScript='+str(ROOT/'Scripts/check_meadow.py')]
        expected = 'MEADOW_CHECK_PASS'
    elif action == 'play':
        command = [*launch, '/Game/Meadow','-game','-windowed','-ResX=1440','-ResY=810',
                   '-NoSplash','-NoSound']
    else:
        command = [*launch,'/Game/Meadow',*common,'-game','-windowed','-RenderOffscreen',
                   f'-ResX={height*16//9}',f'-ResY={height}','-ForceRes','-NoVSync','-NoScreenMessages',
                   '-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,t.MaxFPS 0,r.VSync 0',
                   '-Grass'+action.capitalize()]
        expected = 'Grass walk complete' if action=='walk' else 'Grass capture complete'
        if sizes:
            command.append('-GrassSizes')
        if lean:
            command.append('-GrassLean')
        if detail_scale is not None:
            command.append('-GrassScale='+str(detail_scale))
        command.extend(['-UseFixedTimeStep','-FPS=30' if action == 'motion' else '-FPS=60'])
    start_ns = time.time_ns()
    subprocess.run(command,check=True,env={**os.environ,'LC_ALL':'C'},
                   timeout=None if action=='play' else 900)
    if expected:
        report = log.read_text(errors='replace')
        errors = ('LogPython: Error:', 'Failed to compile Material', 'LogTemp: Error:',
                  'LogShaderCompilers: Error:', 'Ensure condition failed:', 'LogMetal: Error:', 'Fatal error:')
        if log.stat().st_mtime_ns < start_ns or expected not in report or any(msg in report for msg in errors):
            raise RuntimeError(f'Unreal did not complete {action}. See {log}')
        if packaged:
            shutil.copy2(log,destination/log.name)
        print(destination/log.name)
    artifacts = {
        'bench': ['frames.csv'],
        'walk': ['walk.png','controls.png','footstep.png'],
        'motion': [f'frame-{i:04d}.png' for i in range(360)],
        'stills': [f'{name}.png' for name in ('meadow','blades','hills','overhead','full','still','contact')],
        'coverage': [f'coverage-{i}.png' for i in range(6)],
        'continuity': [f'sweep-{level}-{i:03d}.png' for level in range(4) for i in range(65)],
    }
    for name in artifacts.get(action, []):
        path = output/name
        if not path.is_file() or path.stat().st_mtime_ns < start_ns or not path.stat().st_size:
            raise RuntimeError(f'Missing or stale output {path}')
        if packaged and action!='motion':
            shutil.copy2(path,destination/name)
    if action=='bench':
        from analyze import summarize
        stats = summarize(destination/'frames.csv')
        if stats['resolution'] != [height*16//9,height]:
            raise RuntimeError(f'Unexpected render size {stats["resolution"]}')
    if action == 'motion':
        subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-y','-framerate','30',
                        '-i', str(output/'frame-%04d.png'),'-frames:v','360','-c:v','libx264',
                        '-pix_fmt','yuv420p','-crf','16','-movflags','+faststart', str(destination/'Meadow.mp4')],check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['play','package','bake','check','walk','stills','coverage','motion','bench','continuity'])
    parser.add_argument('--lean', action='store_true', help='Disable grass shadows for this capture')
    parser.add_argument('--app', action='store_true', help='Run the standalone Mac Development app')
    parser.add_argument('--detail-scale', type=float, help='Override the distance scale for this capture')
    parser.add_argument('--sizes', action='store_true', help='Vary clump proportions in the continuity sweep')
    parser.add_argument('--height',type=int,choices=[900,1080,1440,2160],default=900,
                        help='16:9 render height for standalone benchmarks')
    subset = parser.add_mutually_exclusive_group()
    subset.add_argument('--mountains-only',action='store_true',help='Rebuild the two mountain textures and three materials')
    subset.add_argument('--clouds-only',action='store_true',help='Rebuild the cloud field texture and volume material')
    subset.add_argument('--highlands-only',action='store_true',help='Rebuild highland materials and stone meshes')
    parser.add_argument('--tiles',type=Path,help='Original Poly Haven maps from fell_sources.py')
    args = parser.parse_args()
    action = args.action
    if args.tiles and (args.mountains_only or args.clouds_only or action!='bake'):
        parser.error('Use --tiles with a full or highlands bake')
    if (args.mountains_only or args.clouds_only or args.highlands_only) and action!='bake':
        parser.error('Asset subsets require bake')
    if args.sizes and action!='continuity':
        parser.error('Use --sizes with continuity')
    if args.app and action in ('check','package','bake'):
        parser.error('This action requires the Unreal editor')
    if (args.lean or args.detail_scale is not None) and action in ('check','play','package','bake','walk'):
        parser.error('Capture overrides apply only to stills, motion, coverage and bench')
    if args.detail_scale is not None and not .25 <= args.detail_scale <= 3:
        parser.error('Detail scale must be between 0.25 and 3.0')
    if args.height!=900 and (action!='bench' or not args.app):
        parser.error('Alternate resolutions require bench --app')
    if action == 'package':
        package()
    elif action == 'bake':
        bake(args.mountains_only, args.clouds_only, args.highlands_only, args.tiles)
    else:
        execute(action,args.lean,args.detail_scale,args.app,args.height,args.sizes)
