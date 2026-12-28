"""Cook the Meadow sample as a locally signed Apple Silicon Development app."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import tempfile

from meadow import UE, DIST, DEMO, PLUGIN, PROJECT, files


def build(root, output=DIST):
    destination = output/'Meadow.app'
    if destination.exists():
        raise FileExistsError(f'Keep or move the previous build before replacing {destination}')
    project = root/'Meadow'
    plugin = project/'Plugins/GrassEngine'
    # Keep Unreal's generated targets, Xcode files and cook data in the staging
    # directory. A project-local copy avoids following plugin links while cooking.
    for src, rel in files(DEMO, ('Saved','Intermediate','Binaries','Plugins',
                                'DerivedDataCache','Developers','Collections')):
        (project/rel).parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(src,project/rel)
    for src, rel in files(PLUGIN, ('Intermediate','Saved','DerivedDataCache')):
        (plugin/rel).parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(src,plugin/rel)
    if not (plugin/'Binaries/Mac/UnrealEditor.modules').is_file():
        raise RuntimeError('Run meadow.py package to build the editor plugin before cooking.')
    archive = root/'Archive'
    # Xcode 27's scheme pre-action fails inside UBA on a clean build. Have
    # Unreal defer the bundle phase during compilation, then run that exact
    # phase separately before staging tries to copy the generated Info.plist.
    env = os.environ.copy()
    env.pop('UE_BUILD_FROM_XCODE', None)
    base = [UE/'Build/BatchFiles/RunUAT.sh','BuildCookRun',
            '-project='+str(project/PROJECT.name),'-installed','-nop4',
            '-platform=Mac','-clientarchitecture=arm64','-clientconfig=Development',
            '-map=/Game/Meadow+/Game/RiverValley','-unattended','-utf8output','-nodebuginfo']
    subprocess.run([*base,'-build','-cook'],check=True,env={**env,'UE_BUILD_FROM_XCODE':'1'})
    dotnet = UE/'Binaries/ThirdParty/DotNet/10.0/mac-arm64/dotnet'
    ubt = UE/'Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll'
    cache = project/'Intermediate/Build'
    sync = cache/'Mac/arm64/Meadow/Development/PostBuildSync_Meadow.json'
    subprocess.run([dotnet,ubt,'-Mode=ApplePostBuildSync','-Input='+str(sync),
                    '-XmlConfigCache='+str(cache/'XmlConfigCache.bin'),'-remoteini='+str(project)],
                   check=True,env=env,cwd=UE/'Source')
    subprocess.run([*base,'-skipcook','-stage','-pak','-iostore','-compressed','-package',
                    '-archive','-archivedirectory='+str(archive)],check=True,env=env)
    apps = list(archive.glob('*/Meadow.app'))
    if len(apps)!=1:
        raise RuntimeError(f'No unique Meadow app in {archive}')
    credit = PLUGIN/'CloudLab-LICENSE.txt'
    if not any(path.read_bytes()==credit.read_bytes() for path in apps[0].rglob(credit.name)):
        raise RuntimeError('The staged game is missing the Cloud Lab notice.')
    output.mkdir(exist_ok=True,parents=True)
    subprocess.run(['codesign','--verify','--deep','--strict',apps[0]],check=True)
    # UAT has already made a complete, signed copy in this build's
    # archive. Rename it on the same volume instead of copying it again.
    shutil.move(apps[0],destination)
    print(destination)


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--scratch', type=Path, help='Dedicated staging workspace for incremental local builds')
    cli.add_argument('--output',type=Path,default=DIST,help='Parent directory for the new Meadow.app')
    args = cli.parse_args()
    if args.scratch:
        directory = args.scratch.resolve()
        directory.mkdir(parents=True,exist_ok=True)
        marker = directory/'.meadow-stage'
        if not marker.is_file() and any(directory.iterdir()):
            raise RuntimeError('Select an empty staging directory')
        marker.touch()
        build(directory,args.output.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix='MeadowBuild-') as scratch:
            build(Path(scratch).resolve(),args.output.resolve())
