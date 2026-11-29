#!/usr/bin/env python3
"""Strict stable release contract shared by packaging and draft publishing."""
import hashlib
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
TARGETS = {('desktop', 'amd64'), ('leste', 'amd64'), ('leste', 'armhf')}

def stable(v):
    if not re.fullmatch(r'(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})', v):
        raise ValueError('invalid stable version')
    return v

def version():
    return stable((ROOT/'VERSION').read_text().removesuffix('\n'))

def check_tag(tag):
    if tag != 'v'+version():
        raise ValueError('tag must exactly match VERSION')

def basename(v, platform, arch):
    stable(v)
    if (platform, arch) not in TARGETS:
        raise ValueError('unsupported target')
    return f'machess_{v}_{platform}_{arch}.deb'

def metadata(path):
    keys = ['Package', 'Version', 'Architecture', 'X-Machess-Platform']
    return [subprocess.check_output(['dpkg-deb', '--field', str(path), k], text=True).strip() for k in keys]

def manifest(paths):
    assets, seen = [], set()
    for path in sorted(map(pathlib.Path, paths)):
        pkg, v, arch, platform = metadata(path)
        if pkg != 'machess' or v != version() or path.name != basename(v, platform, arch) or (platform, arch) in seen:
            raise ValueError('duplicate or mismatched package metadata/name')
        seen.add((platform, arch))
        size = path.stat().st_size
        if not 0 < size <= 32*1024*1024:
            raise ValueError('package size')
        assets.append(dict(platform=platform, architecture=arch, name=path.name, size=size,
                           sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    if not assets:
        raise ValueError('no packages')
    return dict(schema=1, version=version(), assets=assets)

if __name__ == '__main__':
    if sys.argv[1] == 'version': print(version())
    elif sys.argv[1] == 'tag': check_tag(sys.argv[2])
    elif sys.argv[1] == 'manifest': print(json.dumps(manifest(sys.argv[2:]), indent=2, sort_keys=True))
    else: raise ValueError('unknown command')
