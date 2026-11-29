#!/usr/bin/env python3
"""Assemble only a fully matching three-target release; publication always stays draft."""
import hashlib
import json
import pathlib
import subprocess
import sys
import release_contract as contract

def prepare(directory, tag):
    contract.check_tag(tag)
    packages=sorted(directory.rglob('*.deb'))
    if any(p.is_symlink() for p in packages): raise ValueError('symlink package')
    manifest=contract.manifest(packages)
    targets={(a['platform'],a['architecture']) for a in manifest['assets']}
    if targets != contract.TARGETS: raise ValueError('release requires the full tested target matrix')
    path=directory/'machess-update.json'
    path.write_text(json.dumps(manifest,indent=2,sort_keys=True)+'\n')
    files=packages+[path]
    checksums=directory/'SHA256SUMS'
    checksums.write_text(''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n' for p in files))
    return files+[checksums]

def create_args(tag, assets, notes):
    contract.check_tag(tag)
    return ['gh','release','create',tag,'--repo','p0lymatic/Machess','--draft','--verify-tag',
            '--latest=false','--title','Machess '+contract.version(),'--notes-file',str(notes)]+list(map(str,assets))

if __name__=='__main__':
    directory=pathlib.Path(sys.argv[1]).resolve()
    tag=sys.argv[2]
    assets=prepare(directory,tag)
    notes=directory/'draft-notes.md'
    notes.write_text('Machess '+contract.version()+'\n\nDraft: review target packages and CI logs before separately authorizing publication.\nNo Maemo device installation is implied by hosted build tests.\n')
    if sys.argv[3:] != ['--create-draft']: raise ValueError('explicit --create-draft required')
    subprocess.run(create_args(tag,assets,notes),check=True)
