"""Verify archive content, load an extracted Meadow project, test its plugin in Unreal."""
from pathlib import Path
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

from pack_unity import ROOT, entries
sys.path.insert(0,str(ROOT/'Unreal/Scripts'))
from meadow import DEMO, DIST, EDITOR, OUTPUT, PLUGIN, PROJECT, files


def check_files():
    manifest=json.loads((ROOT/'Unity/package.json').read_text())
    name=f"{manifest['name']}-{manifest['version']}.tgz"
    with tarfile.open(DIST/name) as upm:
        sources = dict(entries())
        assert upm.getnames()==list(sources)
        for member in upm:
            assert member.isfile() and upm.extractfile(member).read()==sources[member.name]
        print(f'Unity archive verified against {len(sources)} source files.')

    with zipfile.ZipFile(DIST/'GrassEngine-UE5.8-Mac.zip') as plugin, \
            zipfile.ZipFile(DIST/'Meadow-UE5.8-Mac.zip') as demo:
        for archive in (plugin,demo):
            assert archive.testzip() is None
            assert all('..' not in Path(p).parts and not Path(p).is_absolute() for p in archive.namelist())
        metadata = json.loads(plugin.read('GrassEngine/GrassEngine.uplugin'))
        phases = {module['Name']: module['LoadingPhase'] for module in metadata['Modules']}
        assert metadata['CanContainContent'] and set(phases)=={'GrassEngine','GrassEngineEditor','GrassCloudShaders'}
        assert phases['GrassCloudShaders']=='PostConfigInit'
        assert metadata['VersionName']==manifest['version']
        assert (PLUGIN.parent/'INSTALL.md').read_bytes()==plugin.read('GrassEngine/INSTALL.md')
        assert 'GrassEngine/Content/Meadow/MF_GrassCover.uasset' in plugin.namelist()
        assert 'GrassEngine/Shaders/Private/CloudField.usf' in plugin.namelist()
        assert plugin.read('GrassEngine/CloudLab-LICENSE.txt')==(PLUGIN.parent/'Materials/CloudLab/LICENSE.txt').read_bytes()
        assert 'Meadow/Content/RiverValley.umap' in demo.namelist()
        assert len([p for p in plugin.namelist() if '/Content/Valley/SM_Specimen_' in p])==57
        for asset in ('M_River','M_Crown','M_Bark','M_Floodplain','M_Herb','M_Sedge','T_Shoots','T_Minerals','T_GrassBed',
                      'M_Mountain','M_Timberline','T_Crag','T_Pines','M_CloudLab','T_CloudCells',
                      'M_Tussock','SM_Tussock'):
            assert f'GrassEngine/Content/Valley/{asset}.uasset' in plugin.namelist()
        valley = 'GrassEngine/Content/Valley/'
        fell = {f'SM_Fell_{i:02}' for i in range(12)}
        fell.update('M_Fell'+name for name in ('Bark','Crown','Ground','Herb','Needles','Rock','Water'))
        fell.update('T_Fell'+name for name in ('Moor','Heath','HeathN','Scree','ScreeN',
                                                 'Shingle','ShingleN','Slate','SlateN','Strata','StrataN'))
        for asset in fell:
            assert valley+asset+'.uasset' in plugin.namelist(),asset
        for src,rel in files(PLUGIN.parent/'Materials'):
            assert src.read_bytes()==plugin.read('GrassEngine/Extras/Materials/'+str(rel)),rel
        for path in plugin.namelist():
            assert plugin.read(path)==demo.read('Meadow/Plugins/'+path),path
        for src,rel in files(PLUGIN,('Binaries','Saved','Intermediate','DerivedDataCache','Config')):
            if src.suffix!='.uplugin':
                assert src.read_bytes()==plugin.read('GrassEngine/'+str(rel)),rel
        for src,rel in files(DEMO,('Binaries','Saved','Intermediate','DerivedDataCache',
                                   'Plugins','Developers','Collections')):
            assert src.read_bytes()==demo.read('Meadow/'+str(rel)),rel
        print(f'Plugin and project archives match. Verified {len(demo.namelist())} entries.')


def run_in_editor():
    OUTPUT.mkdir(parents=True,exist_ok=True)
    log = OUTPUT/'zip-check.log'
    with tempfile.TemporaryDirectory(prefix='MeadowCheck-') as stage:
        root = Path(stage).resolve()
        subprocess.run(['ditto','-x','-k',DIST/'Meadow-UE5.8-Mac.zip',root],check=True)
        project = root/DEMO.name
        assert os.access(project/'Open Meadow.command',os.X_OK)
        standalone = project/'Plugins/GrassEngine'
        assert not standalone.is_symlink()
        for lib in ('GrassEngine','GrassEngineEditor','GrassCloudShaders'):
            filename = standalone/f'Binaries/Mac/libUnrealEditor-{lib}.dylib'
            arch = subprocess.check_output(['lipo','-archs',filename],text=True)
            assert {'arm64','x86_64'}<=set(arch.split()),arch
        (project/'.disposable-fixture').touch()
        fixture = ROOT/'tests/fixtures'
        shutil.copy2(fixture/'LegacyField.umap', project/'Content')
        shutil.copy2(fixture/'LegacyField.json', project)
        subprocess.run([EDITOR,project/PROJECT.name,'-ValleyRoundTrip','-unattended','-nosplash','-NoSound',
                        '-NoSourceControl','-NullRHI','-abslog='+str(log),
                        '-ExecutePythonScript='+str(ROOT/'Unreal/Scripts/check_meadow.py')],
                       check=True,timeout=480,env={**os.environ,'LC_ALL':'C'})
        report=log.read_text(errors='replace')
        if ('MEADOW_CHECK_PASS' not in report or 'VALLEY_CHECK_PASS' not in report or 'VALLEY_SAVE_PASS' not in report or
                'GRASS_UPGRADE_PASS' not in report or 'LogPython: Error:' in report or 'Ensure condition failed:' in report):
            raise RuntimeError(f'Unreal checks did not complete. See {log}')
        print('Extracted editor project passed the complete integration fixture.')


if __name__=='__main__':
    check_files()
    run_in_editor()
