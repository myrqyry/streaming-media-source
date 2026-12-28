#!/usr/bin/python3
"""Local TLS range server, run exclusively in isolated network namespace."""
import http.server,json,os,re,ssl,sys,urllib.parse
from pathlib import Path
ROOT=Path('/mnt');items=json.loads((ROOT/'items.json').read_text())
HOSTS={'fixture.googlevideo.com','www.youtube.com','i.ytimg.com','static-cdn.jtvnw.net','clips.kick.com','p16-common-sign.tiktokcdn-us.com','cf-media.sndcdn.com','i1.sndcdn.com','t4.bcbits.com','f4.bcbits.com'}
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_HEAD(self):self.respond(False)
    def do_GET(self):self.respond(True)
    def respond(self,body):
        host=self.headers.get('Host','').split(':')[0]
        if host not in HOSTS:self.send_error(403);return
        u=urllib.parse.urlsplit(self.path)
        if host=='www.youtube.com' and u.path=='/oembed':
            q=urllib.parse.parse_qs(u.query);ident=urllib.parse.parse_qs(urllib.parse.urlsplit(q.get('url',[''])[0]).query).get('v',[''])[0]
            if ident not in items:self.send_error(404);return
            data=json.dumps(dict(title=items[ident]['title'],author_name='Fixture Studio')).encode();mime='application/json'
        else:
            if host=='i.ytimg.com' and u.path.startswith('/vi/'):
                ident=u.path.split('/')[2];name=ident+'.jpg'
            else:name=u.path.removeprefix('/')
            if name not in {'video.mp4','audio.mp3','audio.m4a'}|{i+'.jpg' for i in items}:self.send_error(404);return
            p=ROOT/name
            if not p.is_file():self.send_error(404);return
            data=p.read_bytes();mime={'.mp4':'video/mp4','.m4a':'audio/mp4','.mp3':'audio/mpeg','.jpg':'image/jpeg'}[p.suffix]
        lo,hi=0,len(data)-1
        range_=self.headers.get('Range')
        if range_:
            m=re.fullmatch(r'bytes=(\d+)-(\d*)',range_)
            if not m:self.send_error(416);return
            lo=int(m.group(1));hi=min(hi,int(m.group(2))) if m.group(2) else hi
            if lo>hi:self.send_error(416);return
        self.send_response(206 if range_ else 200);self.send_header('Content-Type',mime);self.send_header('Content-Length',str(hi-lo+1));self.send_header('Accept-Ranges','bytes')
        if range_:self.send_header('Content-Range',f'bytes {lo}-{hi}/{len(data)}')
        self.end_headers()
        if body:
            try:self.wfile.write(data[lo:hi+1])
            except (BrokenPipeError,ConnectionResetError,ssl.SSLError):pass
        print(f'FIXTURE {host} {u.path} {hi-lo+1}',flush=True)
server=http.server.ThreadingHTTPServer(('127.0.0.1',443),Handler);server.daemon_threads=True
ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain('/mnt/tls.crt','/mnt/tls.key')
server.socket=ctx.wrap_socket(server.socket,server_side=True)
print('READY',flush=True);server.serve_forever()
