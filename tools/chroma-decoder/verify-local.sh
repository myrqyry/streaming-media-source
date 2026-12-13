#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
decoder="$(realpath "${1:?local decoder module}")"
work="$(mktemp -d "${SM_CHROMA_TMPDIR:-/tmp}/sm-chroma-test.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
width="${SM_CHROMA_WIDTH:-128}"; height="${SM_CHROMA_HEIGHT:-96}"
case "$width:$height" in 128:96|1920:1080) ;; *) echo "Unsupported fixture extent" >&2; exit 2;; esac
python3 - "$work/input.yuv" "$width" "$height" <<'PY'
import pathlib,sys
w,h=map(int,sys.argv[2:])
y=bytes(32 if x<w//2 else 220 for j in range(h) for x in range(w))
u=bytes(40 if x<w//4 else 200 for j in range(h//2) for x in range(w//2))
v=bytes(200 if x<w//4 else 40 for j in range(h//2) for x in range(w//2))
pathlib.Path(sys.argv[1]).write_bytes((y+u+v)*30)
PY
ffmpeg -nostdin -loglevel error -f rawvideo -pixel_format yuv420p -video_size "${width}x${height}" -framerate 30 -i "$work/input.yuv" -c:v libx264 -qp 0 -color_range tv -colorspace bt709 -color_primaries bt709 -color_trc bt709 -chroma_sample_location center "$work/fixture.mp4"
c++ -std=c++17 -O2 -DSM_CHROMA_WIDTH="$width" -DSM_CHROMA_HEIGHT="$height" -I"$(pkg-config --variable=includedir libobs)/obs" "$here/verify-local.cpp" -o "$work/probe" $(pkg-config --libs libobs)
mkdir "$work/home"
(cd "$work" && HOME="$work/home" XDG_CONFIG_HOME="$work/home" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 20 "$work/probe" /usr/lib/x86_64-linux-gnu/obs-plugins/obs-ffmpeg.so /usr/share/obs/obs-plugins/obs-ffmpeg "$decoder" "$work/fixture.mp4") >"$work/log" 2>&1 || { tail -50 "$work/log"; exit 1; }
grep '^CHROMA_DECODE' "$work/log"
