#!/usr/bin/env python3
"""Linux isolated libobs smoke: yt-dlp must actually reach local rejecting proxies."""
import os
import socketserver
import subprocess
import sys
import threading

class RejectProxy(socketserver.StreamRequestHandler):
    def handle(self):
        self.request.settimeout(4)
        request = self.rfile.readline(8192)
        if not request.startswith(b"CONNECT "):
            return
        self.server.connects += 1
        while self.rfile.readline(8192) not in (b"\r\n", b"\n", b""):
            pass
        self.wfile.write(b"HTTP/1.1 407 Proxy Authentication Required\r\n"
                         b'Proxy-Authenticate: Basic realm="fixture"\r\n'
                         b"Content-Length: 0\r\nConnection: close\r\n\r\n")

class RejectSocks5(socketserver.StreamRequestHandler):
    def handle(self):
        self.request.settimeout(4)
        greeting = self.rfile.read(2)
        if len(greeting) != 2 or greeting[0] != 5:
            return
        self.rfile.read(greeting[1])
        self.wfile.write(b"\x05\x00")
        request = self.rfile.read(4)
        if len(request) != 4 or request[:3] != b"\x05\x01\x00":
            return
        if request[3] == 3:
            size = self.rfile.read(1)
            if not size:
                return
            self.rfile.read(size[0])
        elif request[3] in (1, 4):
            self.rfile.read(4 if request[3] == 1 else 16)
        else:
            return
        self.rfile.read(2)
        self.server.connects += 1
        self.wfile.write(b"\x05\x05\x00\x01\x00\x00\x00\x00\x00\x00")

def exercise(smoke, module, scheme, handler, expected):
    with socketserver.ThreadingTCPServer(("127.0.0.1", 0), handler) as server:
        server.daemon_threads = True
        server.connects = 0
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            env = dict(os.environ, STREAMING_MEDIA_EXTRACTOR_PROXY=
                       f"{scheme}://127.0.0.1:{server.server_address[1]}",
                       no_proxy="*", NO_PROXY="*", SMOKE_NO_RECOVERY="1",
                       SMOKE_EXPECT_ERROR=expected)
            result = subprocess.run(["xvfb-run", "-a", smoke, module,
                                     "https://www.youtube.com/watch?v=aqz-KE-bpKQ"],
                                    env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, timeout=45)
            print("\n".join(result.stdout.splitlines()[-20:]))
            print(f"{scheme.upper()}_PROXY_CONNECTS={server.connects}")
            if result.returncode or not server.connects:
                raise SystemExit(1)
        finally:
            server.shutdown()
            worker.join()

if __name__ == "__main__":
    smoke, module = sys.argv[1:]
    exercise(smoke, module, "http", RejectProxy,
             "Media extractor proxy requires authentication (407)")
    exercise(smoke, module, "socks5h", RejectSocks5,
             "Media extractor failed; check provider availability or engine updates")
