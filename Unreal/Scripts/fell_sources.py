"""Fetch the CC0 authoring maps used by the optional Highlands texture bake."""
import argparse
import hashlib
import json
from pathlib import Path
from urllib.request import Request, urlopen

MANIFEST = Path(__file__).resolve().parents[1]/'Materials/HighlandTiles.json'


def sources(directory, download=False):
    directory = directory.resolve()
    if download:
        directory.mkdir(parents=True, exist_ok=True)
    for group in json.loads(MANIFEST.read_text()).values():
        for entry in group.values():
            path = directory/entry['file']
            if path.parent.resolve()!=directory or not entry['url'].startswith('https://dl.polyhaven.org/file/ph-assets/Textures/'):
                raise ValueError(entry)
            if download and not path.exists():
                req = Request(entry['url'], headers={'User-Agent':
                    'GrassEngine/0.6 (https://github.com/jerynv/GrassEngine; native terrain authoring)'})
                with urlopen(req, timeout=90) as response:
                    data = response.read()
                if hashlib.sha256(data).hexdigest()!=entry['sha256']:
                    raise ValueError(f'Unexpected bytes from {entry["url"]}')
                path.write_bytes(data)
            if hashlib.sha256(path.read_bytes()).hexdigest()!=entry['sha256']:
                raise ValueError(f'Unexpected texture source {path}')
            print('Verified', path.name)


if __name__=='__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('destination', type=Path)
    sources(cli.parse_args().destination, download=True)
