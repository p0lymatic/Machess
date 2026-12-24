#!/usr/bin/env python3
"""Loopback HTTP fixtures for EngineStore. Serves manifests and inert shell-script engines."""
import hashlib
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
import subprocess
import sys
import threading
import time

VERSIONS = [('17.1', 'amd64'), ('16.1', 'amd64'), ('9.0', 'amd64'),
            ('17.1', 'armv7'), ('15.1', 'armv7')]
SCENARIOS = ['good', 'badsha', 'badsize', 'toobig', 'badurl', 'badjson', 'duplicatekey',
             'badtype', 'traversalversion', 'traversalname', 'redirect', 'missing',
             'missingasset', 'partial', 'wrongarch']


def payload(version, arch):
    return f'#!/bin/sh\necho stockfish {version} {arch}\n'.encode()


PAYLOAD_BY_NAME = {f'stockfish-{v}-{a}': payload(v, a) for v, a in VERSIONS}


def manifest(base, scenario):
    assets = []
    for version, arch in VERSIONS:
        name = f'stockfish-{version}-{arch}'
        data = PAYLOAD_BY_NAME[name]
        entry = dict(version=version, architecture=arch, name=name, size=len(data),
                     sha256=hashlib.sha256(data).hexdigest(), url=f'{base}/asset/{name}')
        if version == '17.1' and arch == 'amd64':
            if scenario == 'badsha':
                entry['sha256'] = '0' * 64
            elif scenario == 'badsize':
                entry['size'] = len(data) + 10
            elif scenario == 'toobig':
                entry['size'] = 16 * 1024 * 1024 + 1
            elif scenario == 'badurl':
                entry['url'] = 'https://evil.example/stockfish-17.1-amd64'
            elif scenario == 'traversalversion':
                entry['version'] = '../17.1'
            elif scenario == 'traversalname':
                entry['name'] = 'stockfish-17.1-../../evil'
            elif scenario == 'badtype':
                entry['size'] = str(entry['size'])
        assets.append(entry)
    if scenario == 'wrongarch':
        assets = [a for a in assets if a['architecture'] == 'armv7']
    text = json.dumps({'schema': 1, 'assets': assets})
    if scenario == 'badjson':
        text = text[:-1]
    elif scenario == 'duplicatekey':
        text = text.replace('"schema": 1', '"schema": 1, "schema": 1', 1)
    return text.encode()


def handler(scenario):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            assert not self.headers.get('Authorization'), 'engine fixture received auth'
            base = f'http://127.0.0.1:{self.server.server_port}'
            if self.path == '/manifest':
                if scenario == 'missing':
                    self.send_response(404)
                    self.send_header('Content-Length', '0')
                    self.end_headers()
                    return
                body = manifest(base, scenario)
                self.send_response(200)
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            if self.path.startswith('/asset/'):
                name = self.path[len('/asset/'):]
                if scenario == 'redirect':
                    self.send_response(302)
                    self.send_header('Location', 'https://evil.example/' + name)
                    self.send_header('Content-Length', '0')
                    self.end_headers()
                    return
                if scenario == 'missingasset' or name not in PAYLOAD_BY_NAME:
                    self.send_response(404)
                    self.send_header('Content-Length', '0')
                    self.end_headers()
                    return
                body = PAYLOAD_BY_NAME[name]
                self.send_response(200)
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                try:
                    if scenario == 'partial':
                        self.wfile.write(body[:10])
                        self.wfile.flush()
                        time.sleep(0.6)
                        self.wfile.write(body[10:])
                    else:
                        self.wfile.write(body)
                except (BrokenPipeError, ConnectionResetError):
                    pass
                return
            self.send_response(404)
            self.send_header('Content-Length', '0')
            self.end_headers()
    return Handler


def main():
    servers = []
    env = os.environ.copy()
    args = sys.argv[1:]
    gui = '--gui' in args
    args = [a for a in args if a != '--gui']
    try:
        for scenario in SCENARIOS:
            server = ThreadingHTTPServer(('127.0.0.1', 0), handler(scenario))
            threading.Thread(target=server.serve_forever, daemon=True).start()
            servers.append(server)
            env['MACHESS_ENGINES_FIXTURE_' + scenario.upper()] = f'http://127.0.0.1:{server.server_port}'
        if gui:
            env['MACHESS_ENGINES_FIXTURE'] = env['MACHESS_ENGINES_FIXTURE_GOOD']
        result = subprocess.run(args, env=env, timeout=90)
    finally:
        for server in servers:
            server.shutdown()
            server.server_close()
    sys.exit(result.returncode)


if __name__ == '__main__':
    main()
