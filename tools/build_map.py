"""Build the browser version of ValleyModel.h with WASI SDK 35."""
import argparse
from pathlib import Path
import os
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--sdk', type=Path, default=Path(os.environ.get('WASI_SDK_PATH','/opt/wasi-sdk')))
    cli.add_argument('--out', type=Path, default=ROOT/'docs/valley/basin.wasm')
    args = cli.parse_args()
    args.out.parent.mkdir(exist_ok=True,parents=True)
    subprocess.run([args.sdk/'bin/clang++','-std=c++17','-O3','-fno-exceptions','-fno-rtti',
                    '-Wall','-Wextra','-Werror','-Wshadow','-mexec-model=reactor',
                    '-I',ROOT/'Unreal/GrassEngine/Source/GrassEngine/Public',
                    '-Wl,--strip-all','-Wl,--initial-memory=67108864','-Wl,--max-memory=134217728',
                    ROOT/'tools/valley_map.cpp','-o',args.out],check=True)
    args.out.chmod(0o644)
    print(args.out, args.out.stat().st_size, 'bytes')


if __name__=='__main__':
    main()
