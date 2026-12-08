#!/usr/bin/env python3
"""Opt-in Linux direct YouTube audio or adaptive video via a loopback CONNECT relay."""
import os
import select
import socket
import socketserver
import subprocess
import sys
import threading

ALLOWED = ("youtube.com", "googlevideo.com", "youtubei.googleapis.com",
           "ytimg.com", "gstatic.com")

class ConnectRelay(socketserver.StreamRequestHandler):
    def handle(self):
        self.request.settimeout(8)
        parts = self.rfile.readline(8192).split()
        if len(parts) != 3 or parts[0] != b"CONNECT":
            return
        host, _, port = parts[1].decode("ascii").rpartition(":")
        if port != "443" or not any(host == s or host.endswith("." + s) for s in ALLOWED):
            self.wfile.write(b"HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n")
            return
        headers = {}
        for _ in range(50):
            line = self.rfile.readline(8192)
            if not line.strip():
                break
            key, _, value = line.partition(b":")
            headers[key.lower()] = value.strip().lower()
        else:
            return
        # FFmpeg 6.1 httpproxy sends the proxy endpoint as Host and
        # Connection: close. Record aggregate bytes, never request URLs.
        endpoint = f"127.0.0.1:{self.server.server_address[1]}".encode()
        decoder = headers.get(b"host") == endpoint and headers.get(b"connection") == b"close"
        rendition = host.endswith(".googlevideo.com")
        received = 0
        try:
            with socket.create_connection((host, 443), timeout=8) as upstream:
                self.wfile.write(b"HTTP/1.1 200 Connection Established\r\n\r\n")
                sockets = [self.request, upstream]
                while True:
                    readable, _, _ = select.select(sockets, [], [], 12)
                    if not readable:
                        break
                    for source in readable:
                        data = source.recv(65536)
                        if not data:
                            return
                        if source is upstream:
                            received += len(data)
                        (upstream if source is self.request else self.request).sendall(data)
        except (OSError, TimeoutError):
            pass
        finally:
            with self.server.lock:
                self.server.connections += 1
                if rendition and decoder:
                    self.server.decoder_connections += 1
                    self.server.decoder_bytes += received
                elif rendition:
                    self.server.other_renditions += 1

def main():
    smoke, module = sys.argv[1:3]
    audio_only = "--video" not in sys.argv[3:]
    with socketserver.ThreadingTCPServer(("127.0.0.1", 0), ConnectRelay) as server:
        server.daemon_threads = True
        server.lock = threading.Lock()
        server.connections = server.decoder_connections = server.decoder_bytes = server.other_renditions = 0
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            env = dict(os.environ, STREAMING_MEDIA_HTTP_PROXY=
                       f"http://127.0.0.1:{server.server_address[1]}",
                       SMOKE_NO_RECOVERY="1", SMOKE_RESUME_ONLY="1",
                       SMOKE_AUDIO="1" if audio_only else "0")
            for key in ("no_proxy", "NO_PROXY", "STREAMING_MEDIA_EXTRACTOR_PROXY"):
                env.pop(key, None)
            if not audio_only:
                env["no_proxy"] = "127.0.0.1"
                env["NO_PROXY"] = "127.0.0.1"
            result = subprocess.run(["xvfb-run", "-a", smoke, module,
                                     "https://www.youtube.com/watch?v=aqz-KE-bpKQ"],
                                    env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    text=True, timeout=100)
            for line in result.stdout.splitlines():
                if line.startswith(("PLAY ", "CONTROL ", "PLAIN_RESUME ", "RESUME_", "warning: [streaming-media]")):
                    print(line, flush=True)
            print(f"CONNECTS={server.connections} DECODER_CONNECTS={server.decoder_connections} "
                  f"DECODER_BYTES={server.decoder_bytes} OTHER_RENDITIONS={server.other_renditions}", flush=True)
            expected_video = audio_only or "PLAY width=1920 height=1080" in result.stdout
            if (result.returncode or not expected_video or not server.decoder_connections
                    or server.decoder_bytes < 100000 or not server.other_renditions):
                raise SystemExit(1)
        finally:
            server.shutdown()
            worker.join()

if __name__ == "__main__":
    main()
