"""Build a deterministic, standalone local Package Manager archive."""
from pathlib import Path
import gzip
import hashlib
import io
import json
import re
import tarfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'Unity'
SKIP = {'bin','obj','__pycache__','Library','Temp'}


def entries():
    guids = set()
    for path in sorted(SOURCE.rglob('*')):
        rel = path.relative_to(SOURCE)
        if any(part.startswith('.') or part in SKIP for part in rel.parts):
            continue
        if path.is_symlink():
            raise ValueError(f'No external dependencies allowed in package {rel}')
        if path.suffix == '.meta':
            match = re.search(r'^guid: ([0-9a-f]{32})$',path.read_text(),re.MULTILINE)
            if not match or match[1] in guids or not path.with_suffix('').exists():
                raise ValueError(f'Invalid or duplicate import metadata {rel}')
            guids.add(match[1])
        elif (rel.parts[0] == 'Runtime' or (rel.parts[0] == 'Samples~' and len(rel.parts)>1)):
            if not path.with_name(path.name+'.meta').is_file():
                raise ValueError(f'Missing import metadata {rel}')
        if path.is_file():
            yield 'package/'+rel.as_posix(),path.read_bytes()


def build():
    content = dict(entries())
    manifest = json.loads(content['package/package.json'])
    json.loads(content['package/Runtime/GrassEngine.asmdef'])
    assert manifest['name']=='com.grassengine.grass'
    paths = {sample['path'] for sample in manifest['samples']}
    assert paths=={'Samples~/Meadow','Samples~/RiverValley'}
    for folder in paths:
        assert 'package/'+folder+'/'+Path(folder).name+'Demo.cs' in content
    for filename in ['Grass.shader','GrassGeometry.hlsl','GrassCull.compute','Valley.shader','ValleyWater.shader','ValleySky.shader',
                     'ValleyRanges.shader','ValleyCloudBake.compute','ValleyCloudProjection.hlsl',
                     'ValleyCloudSky.shader','ValleyCloudTrace.hlsl','ValleyClouds.hlsl']:
        assert 'package/Runtime/Resources/GrassEngine/'+filename in content
    cells = content['package/Runtime/Resources/GrassEngine/CloudCells.bytes']
    assert len(cells)==96**3*4
    assert hashlib.sha256(cells).hexdigest()=='1f62e8a3113dd96e9e565e914339633fea536b6f9561971172fab699b1928daf'
    assert b'Copyright (c) 2026 Lovis Odin' in content['package/Third Party Notices.md']
    assert {'package/Runtime/ValleyCloudForm.cs','package/Runtime/ValleyCloudSky.cs'}<=content.keys()
    name = f"{manifest['name']}-{manifest['version']}.tgz"
    dest = ROOT / 'Dist' / name
    dest.parent.mkdir(exist_ok=True)
    with dest.open('wb') as stream, gzip.GzipFile(filename='',fileobj=stream,mode='wb',mtime=0) as zipped:
        with tarfile.open(mode='w',fileobj=zipped) as archive:
            for path,data in content.items():
                info = tarfile.TarInfo(path)
                info.size = len(data)
                info.mode = 0o644
                archive.addfile(info,io.BytesIO(data))
    with tarfile.open(dest) as archive:
        assert archive.getnames() == list(content)
        for member in archive:
            assert member.isfile() and archive.extractfile(member).read()==content[member.name]
    print(f'{dest.name} verified {len(content)} files, {dest.stat().st_size} bytes')


if __name__=='__main__':
    build()
