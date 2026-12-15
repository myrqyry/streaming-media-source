# Experimental decoder chroma reconstruction

[Back to overview](../README.md)

Streaming Media's normal OBS FFmpeg decoder remains the default. The
optional local companion reconstructs 8-bit planar I420 or NV12
chroma to I444 before OBS converts to RGB. Luma stays at its original
resolution and is not modified. The original algorithm uses bilinear
spatial weights modulated by luma similarity, not the mpv CfL shader.
It cannot recover chroma information absent from the decoded samples.

## Local Linux build

The companion is a separate module and source type, not a replacement
for obs-ffmpeg. It is not part of the standard package. Build it against
matching libobs and FFmpeg development packages, using the inspected
OBS Git commit 523ddeec9c88e721130ee573f1a37b25e19f239e:

    python3 tools/chroma-decoder/build-local.py OBS_GIT_CHECKOUT NEW_OUTPUT_DIRECTORY

The tool extracts committed source into a new directory, applies
narrow callback changes, and builds sm-chroma-decoder.so. It does not
modify the upstream checkout or install anything. Keep the generated
source, upstream notices and this repository's exact helper source
with the local binary. No redistribution or exact hosted SDK
provenance is established by this local build.

With the companion loaded, enable **Experimental decoder chroma
reconstruction (reload source)** in Streaming Media properties and
recreate the source or reload the collection to apply. No hot decoder
swap occurs; the selected decoder stays fixed for that source lifetime.
The audio-only source always uses the stock decoder. Missing or
incompatible companion falls back to stock with a visible status.
Hardware decoding preferences are not changed.

The read-only streaming_media_chroma_v1 proc reports requested,
available (source type registered), selected (companion accepted)
and frames (cumulative reconstructed frame preparations for this
child, not displayed frames). Changing the setting on an existing
source changes requested, not selected, until recreation.

## Supported frame contract

Only progressive SDR frames with positive strides, even dimensions
up to 1920x1080, native I420/NV12 and explicit left/center chroma
siting are processed. Other formats, unspecified siting/transfer,
HDR, full-decode cache and swscale conversion bypass. The decoder
worker reuses bounded scratch (2.25 bytes per luma pixel, up to
about 4.45 MiB per active instance), then presents a temporary I444
frame view to the existing output/preload/seek callback. OBS copies
the frame before the callback returns. No replacement of libobs
cached frames, per-frame GPU readback or change to audio/transport.
Chroma range, matrix, transfer, timestamp and luma are retained.

## Tests and cost

    ctest --test-dir build -R chroma-test --output-on-failure
    bash tools/chroma-decoder/verify-local.sh LOCAL_COMPANION_SO
    cc -std=c11 -O3 -Itools/chroma-decoder tools/chroma-decoder/benchmark.c -o /tmp/chroma-bench
    /tmp/chroma-bench

Native verification generates lossless H.264 with known center-sited
4:2:0 planes. It compares actual stock and companion decoded frames:
I420 -> I444, unchanged luma/color metadata, expected edge reconstruction
and flat chroma, positive reconstruction receipt. The separate
SMOKE_CHROMA_MODULE environment variable in obs-youtube-smoke loads
the companion and requires actual decoded video, source/mixed audio,
selected companion and advancing reconstruction count.

Local Ryzen 7 7700 median interpolation-only timings: 854x480
2.257 ms, 1280x720 5.265 ms, 1920x1080 10.851 ms (12 measured
iterations, 3 warmups). These are not full pipeline or sustained
streaming throughput measurements. The companion is CPU-based and
opt-in. Hardware decoding, HDR, other platforms, subjective quality
and actual hosted builds remain unqualified.

The same lossless decoded-plane test also passes at 1920x1080:

    SM_CHROMA_WIDTH=1920 SM_CHROMA_HEIGHT=1080 bash tools/chroma-decoder/verify-local.sh LOCAL_COMPANION_SO

The 480p public VOD integration passed; a separate 1080p public VOD
attempt produced no audio or video and no reconstructed frames.
Its raw log was not retained, so the cause is unlocalized. The local
1080p test qualifies decoded-plane correctness, not online playback.
