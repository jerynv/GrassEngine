"""Visit or capture a procedural River Valley with the editor or packaged Meadow app."""
import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import time
import tempfile

from meadow import DEMO, PROJECT, EDITOR, DIST
from analyze import summarize, summarize_hike

ROOT = DEMO/'Saved/ValleyCapture'
STILLS = ('bank','confluence','ridge','watershed','oak','willow','fir','hazel','snag',
          'spring','autumn','winter','ridge-autumn','ridge-winter','lower','morning','evening','mist')
LIGHTS = ('seeded','day','morning','evening','mist','silver','afterglow','storm','moon')
CLOUDS = ('auto','cumulus','cumulonimbus','cirrus','lenticular','mammatus',
          'stratocumulus','supercell','sea','clear','original')
QUALITY = ('fast','balanced','cinematic')
MOVIES={'film': (7*108,'RiverValley.mp4'), 'journey': (12*108,'EightHabitats.mp4'),
        'highlands': (5*108,'Highlands.mp4'), 'summits': (5*108,'Mountains.mp4'), 'weather': (8*108,'Clouds.mp4')}
SEASONS = ('spring','summer','autumn','winter')


def verify_movie(path,frames,height):
    stream = json.loads(subprocess.check_output([
        'ffprobe','-v','error','-of','json','-select_streams','v:0',
        '-show_entries','stream=nb_frames,avg_frame_rate,width,height',path]))['streams'][0]
    if (int(stream['nb_frames'])!=frames or stream['avg_frame_rate']!='30/1' or
            (stream['width'],stream['height'])!=(height*16//9,height)):
        raise RuntimeError(f'Invalid encoded movie {stream}')


def stream_movie(command,action,directory,dest,height,env):
    """Keep only the middle frame of each cut while Unreal is recording."""
    frames,filename = MOVIES[action]
    deadline = time.monotonic()+630
    png_end = bytes.fromhex('00000000 49454e44 ae426082')
    with tempfile.TemporaryDirectory(dir=directory,prefix='take-') as scratch:
        take = Path(scratch)
        output = take/filename
        encode = ['ffmpeg','-hide_banner','-loglevel','error','-f','image2pipe','-framerate','30',
                  '-c:v','png','-i','-','-c:v','libx264','-threads','3','-pix_fmt','yuv420p',
                  '-crf','16','-movflags','+faststart',output]
        game = subprocess.Popen([*command,'-ValleyTake='+take.name],env=env)
        try:
            with subprocess.Popen(encode,stdin=subprocess.PIPE) as movie:
                for i in range(frames):
                    path = take/f'{action}-{i:04d}.png'
                    while True:
                        # Images can arrive out of order. The final PNG chunk
                        # distinguishes a complete file from a partial write.
                        data = path.read_bytes() if path.exists() else b''
                        if data.endswith(png_end):
                            break
                        if game.poll() is not None:
                            raise RuntimeError(f'Unreal exited before writing {path.name}')
                        if time.monotonic()>deadline:
                            raise TimeoutError(f'Waiting for {path.name}')
                        time.sleep(.025)
                    movie.stdin.write(data)
                    if i%108!=54:
                        path.unlink()
                movie.stdin.close()
                if movie.wait(timeout=90):
                    raise RuntimeError(f'Could not encode {filename}')
            result = game.wait(timeout=90)
            if result:
                raise subprocess.CalledProcessError(result,command)
            verify_movie(output,frames,height)
            for cut in range(frames//108):
                shutil.copy2(take/f'{action}-{cut*108+54:04d}.png',dest/f'{action}-{cut:02}.png')
            output.replace(dest/filename)
        finally:
            if game.poll() is None:
                game.terminate()
                try:
                    game.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    game.kill()
                    game.wait()


def execute(args):
    action = args.action
    directory = ROOT
    launch = [EDITOR,PROJECT]
    if args.app:
        user = Path.home()/'Library/Containers/local.grassengine.Meadow/Data/ValleyValidation'
        launch = [args.distribution/'Meadow.app/Contents/MacOS/Meadow']
        if action!='play':
            launch.append('-UserDir='+str(user)+'/')
            directory = user/'Saved/ValleyCapture'
    dest = ROOT/(args.label or ('Packaged' if args.app else 'Editor'))
    opts = ['/Game/RiverValley','-game','-windowed','-NoSplash','-NoSound','-NoSourceControl',
            '-ValleySeed='+str(args.seed),'-ValleySeason='+str(SEASONS.index(args.season)),
            '-ValleyLight='+str(LIGHTS.index(args.light)),'-ValleyView='+str(args.view),f'-ResX={args.height*16//9}',f'-ResY={args.height}']
    if args.no_tufts:
        opts.append('-ValleyNoTufts')
    if args.no_stone_contacts:
        opts.append('-ValleyNoStoneContacts')
    if args.topology is not None:
        opts.append('-ValleyRange='+str(('off','valley','full','traverse').index(args.topology)))
    opts.extend([f'-ValleyCloud={CLOUDS.index(args.cloud)-1}',f'-ValleyCloudQuality={QUALITY.index(args.cloud_quality)}'])
    if args.cloud_seed is not None:
        opts.append(f'-ValleyCloudSeed={args.cloud_seed}')
    if args.cloud_speed is not None or args.cloud_time is not None:
        opts.append(f'-ValleyCloudRate={args.cloud_speed or 0}')
    if args.cloud_time is not None:
        opts.append(f'-ValleyCloudTime={args.cloud_time}')
    if args.relief is not None:
        opts.append('-ValleyRelief='+str(args.relief))
    if args.startup:
        opts.pop(0)  # exercise the actual default map
    if args.camera:
        opts.append('-ValleyPoses='+'_'.join(':'.join(f'{v:.6f}' for v in pose) for pose in args.camera))
    if args.motion is not None:
        opts.append(f'-ValleyMotion={args.motion:.9f}')
    if args.species is not None:
        opts.extend([f'-ValleySpecies={args.species}',f'-ValleyStage={args.stage}'])
    if action=='play':
        subprocess.run([*launch,*opts],check=True)
        return
    directory.mkdir(parents=True,exist_ok=True)
    dest.mkdir(parents=True,exist_ok=True)
    log = directory/(action+'.log')
    command = [*launch, *opts, '-unattended','-RenderOffscreen','-ForceRes','-NoVSync',
               '-NoScreenMessages','-abslog='+str(log),
               '-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,t.MaxFPS 0,r.VSync 0',
               '-UseFixedTimeStep','-FPS=30' if action in MOVIES else '-FPS=60',
               '-Valley'+action.capitalize()]
    start = time.time_ns()
    env = {**os.environ,'LC_ALL':'C'}
    if args.stream:
        stream_movie(command,action,directory,dest,args.height,env)
    else:
        subprocess.run(command,check=True,env=env,timeout=630)
    report = log.read_text(errors='replace')
    errors = ['Failed to compile Material','LogTemp: Error:', 'LogShaderCompilers: Error:',
              'Ensure condition failed:', 'Fatal error:', 'LogMetal: Error:']
    if log.stat().st_mtime_ns<start or 'Valley capture complete' not in report or any(e in report for e in errors):
        raise RuntimeError(f'Capture did not finish cleanly, inspect {log}')
    if 'Valley renderer setting r.Nanite=0' not in report:
        raise RuntimeError(f'Unexpected rendering configuration for the Meadow sample in {log}')
    if action=='stress' and 'Valley stress complete: 96 shadow inputs and 192 batch switches' not in report:
        raise RuntimeError(f'Incomplete shadow and visibility stress run in {log}')
    artifacts = dict(hike=["hike.csv","ascending.png","foothills.png","shoulder.png","summit.png"],
                     stops=['fell-'+name+'.png' for name in ('shore','fields','heather','ridge','path')],stress=[],look=['view.png'],bench=['frames.csv'],ranges=['frames.csv'],
                     skybench=['frames.csv','clear.png','original.png','clouds.png'],
                     skies=[f'sky-{i}.png' for i in range(8)],walk=[name+'.png' for name in
                     ('controls','guide','entry','reseeded','previous-sky','restored-sky')],stills=[name+'.png' for name in STILLS],
                     atlas=[f'plant-{i:02}.png' for i in range(22)]+[f'state-{i}.png' for i in range(5)],
                     **{mode:[f'{mode}-{i:04d}.png' for i in range(frames)] for mode,(frames,_) in MOVIES.items()})
    if args.camera:
        artifacts['look']=[f'view-{i:02}.png' for i in range(len(args.camera))]
    shutil.copy2(log,dest/log.name)
    if args.stream:
        print(dest)
        return
    for name in artifacts[action]:
        src = directory/name
        assert src.is_file() and src.stat().st_mtime_ns>=start and src.stat().st_size, src
        if action not in MOVIES:
            shutil.copy2(src,dest/name)
    if action in MOVIES:
        frames,filename = MOVIES[action]
        subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-y','-framerate','30','-i',
                        str(directory/(action+'-%04d.png')),'-frames:v',str(frames),'-c:v','libx264','-pix_fmt','yuv420p',
                        '-crf','16','-movflags','+faststart',str(dest/filename)],check=True)
        # Drop the multi-gigabyte scratch sequence only after validating the
        # exact number of coded frames, frame rate and requested dimensions.
        verify_movie(dest/filename,frames,args.height)
        # Preserve a full-resolution photograph from each cut for the field
        # guide so the viewer can compare time, seed, season and habitat.
        for cut in range(frames//108):
            shutil.copy2(directory/f'{action}-{cut*108+54:04d}.png',dest/f'{action}-{cut:02}.png')
        if not args.keep_frames:
            for name in artifacts[action]:
                (directory/name).unlink()
    if action=='hike':
        stats = summarize_hike(dest/'hike.csv',args.height*16//9,args.height)
        stats.update(seed=args.seed,season=args.season,light=args.light,distant_tufts=not args.no_tufts,
                     stone_contacts=not args.no_stone_contacts)
        (dest/'summary.json').write_text(json.dumps(stats,indent=2)+'\n')
        print(stats)
    if action in ('bench','ranges','skybench'):
        variants = {'bench':('terrain','valley','lean'),'ranges':('original','valley','full'),
                    'skybench':('clear','original','clouds')}[action]
        stats = summarize(dest/'frames.csv', variants)
        assert stats['resolution']==[args.height*16//9,args.height]
        stats.update(seed=args.seed,season=args.season,light=args.light)
        if action in ('ranges','skybench'):
            stats.update(view=args.view,relief=args.relief or 1.0)
        if action=='skybench':
            stats.update(cloud=args.cloud,cloud_seed=args.cloud_seed,cloud_quality=args.cloud_quality,
                         cloud_time=args.cloud_time,cloud_speed=args.cloud_speed)
        (dest/'summary.json').write_text(json.dumps(stats,indent=2)+'\n')
        for name,value in stats['variants'].items():
            print(name,value['pooled'])
    print(dest)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('action',choices=('play','stops','highlands','hike','stills','bench','walk','film','look','atlas','journey','stress',
                                       'ranges','summits','skies','skybench','weather'),nargs='?',default='play')
    cli.add_argument('--app',action='store_true',help='Use the signed macOS app')
    cli.add_argument('--startup',action='store_true',help='Use the configured startup map')
    cli.add_argument('--distribution',type=Path,default=DIST)
    cli.add_argument('--height',type=int,default=900,choices=(540,720,810,900,1080,1440,2160))
    cli.add_argument('--seed',type=int,default=1337)
    cli.add_argument('--view',type=int,choices=range(23),help='10–12 mountains, 13–14 sky, 15–19 Highlands, 20–22 climb to summit')
    cli.add_argument('--camera',nargs=6,action='append',type=float,
                     metavar=('X','Y','ABOVE_GROUND','YAW','PITCH','FOV'),
                     help='Repeat to photograph local coordinates in one look run. Use metres and degrees.')
    cli.add_argument('--motion',type=float,help='Position along a single camera move in look mode, from 0 to 1')
    cli.add_argument('--light',choices=LIGHTS,default='seeded')
    cli.add_argument('--cloud',choices=CLOUDS,default='auto',help='Weather family. Auto follows habitat, seed and season')
    cli.add_argument('--cloud-seed',type=int,help='Override the cloud shape without changing the valley')
    cli.add_argument('--cloud-quality',choices=QUALITY,default='balanced')
    cli.add_argument('--cloud-speed',type=float,help='Wind clock multiplier, from -40 to 40')
    cli.add_argument('--cloud-time',type=float,help='Weather time in seconds. Freezes wind unless --cloud-speed is set')
    cli.add_argument('--season',choices=SEASONS,default='summer')
    cli.add_argument('--no-tufts',action='store_true',help='Compare the Highland approach without mid-distance tufts')
    cli.add_argument('--no-stone-contacts',action='store_true',help='Skip the contact texture under loose stones')
    cli.add_argument('--topology', choices=('off','valley','full','traverse'), help='Mountain detail, off uses the old horizon')
    cli.add_argument('--relief', type=float, help='Mountain height multiplier, 0.35 to 1.55')
    cli.add_argument('--species',type=int,choices=range(22),help='Focus a family by its index in ValleyModel.h')
    cli.add_argument('--stage',type=int,choices=range(-1,5),default=-1,help='Select a woody growth state')
    cli.add_argument('--keep-frames',action='store_true',help='Keep all original movie PNGs after encoding')
    cli.add_argument('--label',help='Subdirectory name under Saved/ValleyCapture')
    cli.add_argument('--stream',action='store_true',help='Encode movie frames while the game is running')
    args=cli.parse_args()
    if args.stream and (args.action not in MOVIES or args.keep_frames):
        cli.error('--stream requires a movie action without --keep-frames')
    if args.view is None:
        args.view = (15 if args.action in ('stops','highlands','hike') else 13 if args.action in ('skies','skybench') else
                     11 if args.action=='ranges' else 10 if args.action=='play' else 1)
    if args.action in ('stops','highlands','hike') and args.view not in range(15,20):
        cli.error('The five stops use the Highland landscape, views 15 to 19')
    if args.action=='hike' and (args.topology not in (None, 'traverse') or args.relief not in (None, 1.0)):
        cli.error('The hiking fixture needs traverse detail and default relief')
    if args.action=='skybench' and (args.cloud in ('clear','original') or args.view not in (10,11,12,13,14)):
        cli.error('skybench compares the selected family, original clouds and clear skies at views 10 through 14')
    if args.action=='skies' and (args.cloud!='auto' or args.view not in (10,11,12,13,14)):
        cli.error('skies cycles through all eight cloud families at views 10 through 14')
    if args.action=='ranges' and (args.view not in (10,11,12) or args.topology is not None):
        cli.error('ranges cycles through all three topologies at view 10, 11 or 12')
    if args.relief is not None and not .35<=args.relief<=1.55:
        cli.error('Mountain height must be between 0.35 and 1.55')
    if not -2147483648<=args.seed<=2147483647:
        cli.error('Seed must be a signed 32-bit integer')
    if args.cloud_seed is not None and not -2147483648<=args.cloud_seed<=2147483647:
        cli.error('Cloud seed must be a signed 32-bit integer')
    if args.cloud_speed is not None and not -40<=args.cloud_speed<=40:
        cli.error('Cloud speed must be between -40 and 40')
    if args.cloud_time is not None and not math.isfinite(args.cloud_time):
        cli.error('Cloud time must be finite')
    if args.label and (Path(args.label).name!=args.label or args.label in ('.','..')):
        cli.error('Use a simple folder name for --label')
    if args.camera:
        if args.action!='look' or args.species is not None or args.motion is not None:
            cli.error('Use --camera with look, without --species or --motion')
        for pose in args.camera:
            x,y,height,yaw,pitch,lens=pose
            if not all(map(math.isfinite,pose)) or max(abs(x),abs(y))>16384 or not .2<=height<=3000 or not -90<=pitch<=90 or not 5<=lens<=135:
                cli.error('A camera needs valid terrain coordinates, height 0.2–3000, pitch ±90 and FOV 5–135')
    if args.motion is not None and (args.action!='look' or args.species is not None
            or args.view not in (0,1,2,3,*range(9,23)) or not 0<=args.motion<=1):
        cli.error('Use --motion 0..1 for a single look at views 0–3 or 9–22')
    if args.action=='atlas' and args.season!='summer':
        cli.error('The complete plant atlas requires summer flowering')
    if args.action=='walk' and (args.seed!=1337 or args.season!='summer' or args.view!=1 or args.light!='seeded'
            or args.topology not in (None,'valley') or args.relief not in (None,1.0)
            or args.cloud!='auto' or args.cloud_seed is not None):
        cli.error('The control fixture starts on the summer riverbank of seed 1337')
    if args.action in ('journey','summits','weather') and (args.seed!=1337 or args.season!='summer' or args.view!=1 or args.light!='seeded'):
        cli.error('These tours supply their own seeds, seasons, viewpoints and lights')
    if args.action=='weather' and (args.cloud!='auto' or args.cloud_seed is not None
            or args.cloud_speed is not None or args.cloud_time is not None):
        cli.error('The sky tour supplies its own weather, phase and wind speed')
    if args.action!='look' and args.action!='play' and args.species is not None:
        cli.error('Use look or play to select a single specimen')
    if args.stage!=-1 and args.species is None:
        cli.error('Choose a species with --species when selecting a growth stage')
    execute(args)
