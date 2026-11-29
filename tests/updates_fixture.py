#!/usr/bin/env python3
"""Local HTTP fixture only. Builds inert debs; never installs them or uses credentials."""
import copy
from unittest.mock import patch
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
import release_contract as contract

with tempfile.TemporaryDirectory(prefix='machess-release-fixture-') as directory:
    d = Path(directory)
    gui='--gui' in sys.argv
    platform=os.environ.get('MACHESS_FIXTURE_PLATFORM','desktop') if gui else 'desktop'
    arch=os.environ.get('MACHESS_FIXTURE_ARCH','amd64') if gui else 'amd64'
    def package(v, path):
        stage = d / ('stage-'+v)
        (stage/'DEBIAN').mkdir(parents=True)
        (stage/'DEBIAN/control').write_text(f'Package: machess\nVersion: {v}\nArchitecture: {arch}\nX-Machess-Platform: {platform}\nMaintainer: Fixture\nDescription: inert updater test\n')
        subprocess.run(['dpkg-deb', '--root-owner-group', '--build', str(stage), str(path)], check=True, stdout=subprocess.DEVNULL)
        return path.read_bytes()
    good = package('0.3.0', d/'good.deb')
    wrong = package('0.2.9', d/'wrong.deb')
    name = f'machess_0.3.0_{platform}_{arch}.deb'
    canonical=d/name;canonical.write_bytes(good)
    with patch.object(contract,'version',return_value='0.3.0'):
        produced_manifest=contract.manifest([canonical])
    url = 'https://github.com/p0lymatic/Machess/releases/download/v0.3.0/'
    def data(scenario):
        deb = wrong if scenario == 'badmetadata' else good
        entry = dict(platform=platform, architecture=arch, name=name, size=len(deb), sha256=hashlib.sha256(deb).hexdigest())
        if scenario == 'badhash': entry['sha256'] = '0'*64
        manifest = copy.deepcopy(produced_manifest)
        if scenario in ('badmetadata','badhash'): manifest['assets']=[entry]
        else: entry=manifest['assets'][0]
        if scenario == 'badmanifest': manifest['assets'].append(copy.deepcopy(entry))
        if scenario == 'wrongarch':
            entry.update(platform='leste', architecture='amd64', name='machess_0.3.0_leste_amd64.deb')
        m = json.dumps(manifest).encode()
        release = dict(tag_name='v0.3.0', draft=scenario == 'draft', prerelease=scenario == 'pre', assets=[
            dict(name='machess-update.json', size=len(m), browser_download_url=url+'machess-update.json'),
            dict(name=entry['name'], size=len(deb), browser_download_url=url+entry['name'])])
        if scenario == 'old': release['tag_name'] = 'v0.1.0'
        if scenario == 'duplicate': release['assets'].append(copy.deepcopy(release['assets'][0]))
        if scenario == 'badurl': release['assets'][0]['browser_download_url'] = 'https://evil.example/x'
        return json.dumps(release).encode(), m, deb
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args): pass
        def do_GET(self):
            assert not self.headers.get('Authorization'), 'GitHub updater leaked auth'
            parts = self.path.strip('/').split('/')
            scenario, resource = ('good', parts[0]) if len(parts)==1 else parts
            release, manifest, deb = data(scenario)
            body, status, headers = b'', 200, {}
            if resource == 'latest':
                body = release
                if scenario == 'none': status=404
                if scenario == 'rate': status=429; headers['Retry-After']='60'
                if scenario == 'tls': status=302; headers['Location']='http://github.com/insecure'
                if scenario == 'malformed': body=release[:-1]+b', "tag_name": "v0.3.0"}'
                if scenario == 'slow': time.sleep(.3)
            elif resource == 'manifest': body=manifest
            elif resource == 'package':
                body=deb[:-1] if scenario == 'badlength' else deb
                if scenario == 'redirect': status=302;headers['Location']='https://evil.example/package.deb'
            else: status=404
            self.send_response(status)
            self.send_header('Content-Length', str(len(body)))
            for k,v in headers.items():self.send_header(k,v)
            self.end_headers()
            try:
                if scenario=='partial' and resource=='package':
                    self.wfile.write(body[:100]);self.wfile.flush();time.sleep(.4);self.wfile.write(body[100:])
                else:self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):pass
    server=ThreadingHTTPServer(('127.0.0.1', 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    endpoint=f'http://127.0.0.1:{server.server_port}'
    try:
        env=os.environ.copy()
        env['MACHESS_UPDATES_FIXTURE']=endpoint
        # Test executable takes endpoint; GUI uses smoke-only env injection with isolated state.
        args=sys.argv[1:]
        if '--gui' in args: args.remove('--gui')
        else: args.append(endpoint)
        result=subprocess.run(args, env=env, timeout=90)
    finally: server.shutdown();server.server_close()
    sys.exit(result.returncode)
