#!/usr/bin/env python3
"""Bounded localhost HTTP fixtures; never connects to Lichess."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import threading, time, subprocess, sys, os
move_seen=threading.Event()
resigned=threading.Event()
stream_count=0
class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *args): pass
    def answer(self, status, body, headers=None):
        body=body.encode()
        self.send_response(status)
        self.send_header('Content-Length',str(len(body)))
        for k,v in (headers or {}).items(): self.send_header(k,v)
        self.end_headers()
        try: self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError): pass
    def begin_stream(self):
        self.send_response(200);self.send_header('Transfer-Encoding','chunked');self.end_headers()
    def chunk(self,s):
        try:
            body=s.encode();self.wfile.write(('%x\r\n'%len(body)).encode()+body+b'\r\n');self.wfile.flush()
        except (BrokenPipeError,ConnectionResetError): pass
    def end_stream(self):
        try: self.wfile.write(b'0\r\n\r\n');self.wfile.flush()
        except (BrokenPipeError,ConnectionResetError): pass
    def do_POST(self):
        body=self.rfile.read(int(self.headers.get('Content-Length',0))).decode()
        if '/move/e2e4' in self.path: move_seen.set(); self.answer(200,'{"ok":true}')
        elif '/move/g1f3' in self.path: self.answer(400,'{"error":"Rejected fixture move"}')
        elif self.path=='/api/challenge/Other':
            expected='rated=false&clock.limit=900&clock.increment=10&variant=standard&color=random'
            self.answer(200 if body==expected else 400,'{"challenge":{"id":"xyz12345"}}')
        elif self.path=='/api/board/game/abc12345/resign': resigned.set();self.answer(200,'{"ok":true}')
        else: self.answer(200,body if self.path=='/echo' else '{"ok":true}')
    def do_GET(self):
        global stream_count
        if self.path=='/api/account': self.answer(200,'{"id":"me","username":"Me"}'); return
        if self.path=='/api/account/playing': self.answer(200,'{"nowPlaying":[{"gameId":"abc12345","color":"white","opponent":{"username":"Other"}}]}'); return
        if self.path=='/api/stream/event':
            self.begin_stream();self.chunk('{"type":"gameStart","game":{"id":"abc12345","color":"white"}}\n')
            for _ in range(30): time.sleep(.2);self.chunk('\n')
            self.end_stream();return
        if self.path=='/api/board/game/stream/abc12345':
            stream_count+=1
            self.begin_stream()
            moves='' if stream_count==1 else 'e2e4 e7e5'
            import json
            self.chunk(json.dumps({'type':'gameFull','id':'abc12345','variant':{'key':'standard'},'initialFen':'startpos','white':{'id':'me','name':'Me'},'black':{'id':'other','name':'Other'},'state':{'moves':moves,'status':'started','wtime':900000,'btime':900000}})+'\n')
            if stream_count==1:
                move_seen.wait(4)
                self.chunk('{"type":"gameState","moves":"e2e4","status":"started","wtime":899000,"btime":900000}\n')
            else:
                for _ in range(25):
                    if resigned.wait(.2):
                        self.chunk('{"type":"gameState","moves":"e2e4 e7e5","status":"resign","winner":"black","wtime":899000,"btime":899000}\n');break
                    self.chunk('\n')
            self.end_stream();return
        if self.path=='/large':
            self.send_response(200);self.send_header('Content-Length','5000000');self.end_headers()
            try:
                for _ in range(50): self.wfile.write(b'x'*100000);self.wfile.flush();time.sleep(.005)
            except (BrokenPipeError, ConnectionResetError): pass
        elif self.path=='/slow': time.sleep(1); self.answer(200,'{}')
        elif self.path=='/rate': self.answer(429,'{}',{'Retry-After':'65'})
        elif self.path=='/stream':
            body='\n{"type":"gameStart"}\r\n\n{"type":"gameFinish"}\n'.encode()
            self.send_response(200);self.send_header('Content-Length',str(len(body)));self.end_headers()
            try:
                for i in range(0,len(body),3): self.wfile.write(body[i:i+3]);self.wfile.flush();time.sleep(.005)
            except (BrokenPipeError, ConnectionResetError): pass
        else: self.answer(404,'{}')
server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
threading.Thread(target=server.serve_forever,daemon=True).start()
try: sys.exit(subprocess.call([sys.argv[1], 'http://127.0.0.1:'+str(server.server_port)]))
finally: server.shutdown();server.server_close()
