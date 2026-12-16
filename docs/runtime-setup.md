# Set up the media engine

Streaming Media Source uses two separate official executables: yt-dlp for
supported provider resolution and Deno for JavaScript execution. The module-only
plugin does not redistribute either executable. No Python installation,
administrator privileges, or PATH editing is needed for this setup.

## 1. Download the files

Choose your operating system and CPU architecture. These links point
directly to the pinned upstream releases used for the initial setup guide.
Newer stable versions can be obtained from the official release pages.

| Platform | yt-dlp | Deno |
| --- | --- | --- |
| Linux x86_64 (verified) | [yt-dlp_linux](https://github.com/yt-dlp/yt-dlp/releases/download/2026.11.23/yt-dlp_linux) | [Linux x64 ZIP](https://github.com/denoland/deno/releases/download/v2.9.9/deno-x86_64-unknown-linux-gnu.zip) |
| Windows x64 (playback unqualified) | [yt-dlp.exe](https://github.com/yt-dlp/yt-dlp/releases/download/2026.11.23/yt-dlp.exe) | [Windows x64 ZIP](https://github.com/denoland/deno/releases/download/v2.9.9/deno-x86_64-pc-windows-msvc.zip) |
| macOS Apple Silicon (playback unqualified) | [yt-dlp_macos](https://github.com/yt-dlp/yt-dlp/releases/download/2026.11.23/yt-dlp_macos) | [macOS ARM64 ZIP](https://github.com/denoland/deno/releases/download/v2.9.9/deno-aarch64-apple-darwin.zip) |
| macOS Intel (playback unqualified) | [yt-dlp_macos](https://github.com/yt-dlp/yt-dlp/releases/download/2026.11.23/yt-dlp_macos) | [macOS x64 ZIP](https://github.com/denoland/deno/releases/download/v2.9.9/deno-x86_64-apple-darwin.zip) |

All eight OBS 32/33 native build/test/package jobs passed at source checkpoint `0431678` in the [verified hosted run](https://github.com/myrqyry/streaming-media-source/actions/runs/48935652892), including TikTok support. Actual OBS 33/Windows/macOS playback and runtime updater execution remain unqualified. Download links are not a production support claim.

Official release pages:
[yt-dlp](https://github.com/yt-dlp/yt-dlp/releases) ·
[Deno](https://github.com/denoland/deno/releases).

Check the downloaded files against the SHA-256 values published on the
upstream releases before running them. For the exact versions above:

| File | SHA-256 |
| --- | --- |
| yt-dlp_linux | `249ddb058234276bc449b9cd9492aad9f133bda5923c61a9e39983ae114ef17d` |
| yt-dlp.exe | `622ed48023cac1daa52a3bf3a6ac38f03514de214b5f0fa069389fd0f6d17e5c` |
| yt-dlp_macos | `57654854886d0398a798895aadf5173e2749fbb5e249b9f3728022ab376e11fb` |
| Deno Linux x64 ZIP | `96d071a7efe3104f3aab665ea4cfd7be8268a9b0e1ecdb4648b0108da91dd909` |
| Deno Windows x64 ZIP | `efdeb5d780faba02b4af2dddaaae6b360c188f97f0e43774df56e0240b7aeade` |
| Deno macOS ARM64 ZIP | `09a92f9c78ae8f6215631156dd5585f038aa81f9e20d185d6f8a7dcfe925e17f` |
| Deno macOS x64 ZIP | `a9b39ef1fb1839eb3a5c37573f3967ce43be4ea0cc0592cacec7a924b2f9e6cb` |

On Linux use `sha256sum FILE`, on macOS use `shasum -a 256 FILE`,
and on Windows PowerShell use `Get-FileHash FILE -Algorithm SHA256`,
replacing FILE with the downloaded filename. Compare the whole digest.
The manual installer does not automatically verify the files on your behalf.

## 2. Put both executables in the runtime folder

1. Install the plugin for your platform, start OBS, and open **Docks →
   Streaming Media**.
2. In the media engine menu, choose **Open runtime folder**. The plugin
   creates and opens its own writable configuration subdirectory.
3. Extract the Deno ZIP and move the executable (not the ZIP itself)
   into that folder. Put the downloaded yt-dlp executable beside it.
4. On Linux or macOS rename the downloaded extractor to `yt-dlp` and
   ensure both files are executable. From the opened folder:

       chmod u+x yt-dlp deno

   On Windows keep the names `yt-dlp.exe` and `deno.exe`. Do not append
   another .exe extension. Use only the official files; respect normal
   operating-system security warnings and verification requirements.

## 3. Refresh and play

When no complete engine is detected, the dock displays an inline setup
checklist with the manual yt-dlp and Deno executable status, direct
**Setup guide** and **Open folder** actions, and **Recheck files**.
You can also open **Manual engine setup…** from the engine menu even
when an existing system engine is usable. Found indicates an executable
file, not verified provenance or successful execution.

Choose **Recheck files** in the checklist (or **Refresh engine status**
in the engine menu). **User-installed engine** means that both
executable files were found; actual playback
confirms they run correctly. Paste a video or playlist link and choose Play.
No OBS restart is needed after placing the files in the runtime folder.

The complete bundled runtime, if installed, takes precedence. Otherwise
the plugin uses the complete user-installed pair, then falls back to
discovering existing system tools. It never mixes an incomplete manual
pair with system executables.

## Optional managed extractor updates

With a complete bundled or manually installed pair, choose **Check for
extractor updates** in the media engine menu. The updater selects the
official stable yt-dlp asset for Linux x86_64, Windows x64 or macOS
(Intel/Apple Silicon). It checks the exact upstream release URL, size,
SHA-256 digest and candidate version launch before atomically activating
a versioned executable. The original extractor and Deno are unchanged.
Managed updates for manual pairs use a separate `manual-updates`
directory; system-discovered executables are not managed. Runtime selection
compares absolute executable paths, so relative or non-normalized runtime
directories alone do not indicate an active update.

**Use original extractor** removes the activation marker without deleting
an executable that might still be running. Subsequent resolutions use
the original pair. If you manually replace a base extractor while an
override is active, use this rollback option first; an explicit update
check also compares the real base version. Deno itself remains a manual
update. Observe normal OS security requirements; the updater does not
bypass code-signing or quarantine policies.

Linux: the isolated dock test downloaded and launched the official
2026.12.06 extractor, selected the override, confirmed a second check was
a no-op, and rolled back to the manual base. Windows/macOS asset-selection
fixtures passed on Linux, but actual download, execution and activation
on those hosts are not yet qualified.

If the engine is missing, verify filenames, permissions, architecture and
that both files are directly inside the opened folder. If playback fails,
check the current official yt-dlp release and try again.

## Optional extractor-only proxy

Set `STREAMING_MEDIA_EXTRACTOR_PROXY` in the environment of the OBS (or
embedded libobs host) process before launch, for example
`http://127.0.0.1:8080` or `socks5h://127.0.0.1:1080`. An explicit port
is required; supported schemes are HTTP, SOCKS5 and SOCKS5H.
Unset or empty preserves the normal inherited environment.

This setting applies to yt-dlp subprocesses for source resolution,
playlist import, provider metadata and bounded TikTok downloads.
It overrides inherited HTTP/HTTPS proxy and bypass variables for those
children only. It does not change OBS's environment, store credentials
in scenes, or put proxy addresses in extractor command-line arguments.
Invalid values stop the affected extractor operation. A 407 response
is reported as a fixed proxy authentication error.

**This is not a whole-playback proxy.** Qt rendition probes, direct
thumbnail/API requests, runtime updates and FFmpeg playback retain their
existing network routes. Do not use this setting as a network isolation
or privacy boundary. No proxy daemon is bundled or started.

Linux isolated smoke with installed yt-dlp and a matching OBS runtime:
```sh
python3 tests/extractor-proxy-smoke.py build/obs-youtube-smoke build/obs-streaming-media.so
```
The fixtures reject connections locally to prove actual HTTP CONNECT
and SOCKS5H routing and a terminal, sanitized source error.

## Optional HTTP playback proxy (experimental)

Set `STREAMING_MEDIA_HTTP_PROXY=http://127.0.0.1:8080` before launching
the host. This uses the same HTTP endpoint for the extractor, Qt rendition
probes, and FFmpeg media connections. Use a trusted, credential-free HTTP
CONNECT endpoint. Authentication and SOCKS are not supported by the stock
decoder route; the extractor-only setting remains available for those.

With both bypass variables unset, the mode selects direct MP4/M4A,
WebM or MP3 renditions compatible with the existing provider rules, or
the existing bounded TikTok download route. It pins the direct demuxer.

To also enable finite YouTube HLS (including separate adaptive audio
and video tracks), launch with exactly the IPv4 loopback exception:

```sh
STREAMING_MEDIA_HTTP_PROXY=http://127.0.0.1:8080 no_proxy=127.0.0.1 NO_PROXY=127.0.0.1 obs
```

The plugin starts a private, ephemeral IPv4 loopback listener on a
dedicated thread. It serves only validated in-memory playlist snapshots
under unguessable, generation-scoped paths; it does not serve files or
relay media bytes. FFmpeg opens the master and rendition playlists over
loopback HTTP, inherits the CONNECT route for remote HTTPS segments, and
does the native decoding. Stock FFmpeg 6.1 loses per-input proxy options
when opening nested segments from a local file, which is why the HTTP
metadata endpoint is necessary. A wildcard or remote-host bypass, a
conflicting extractor-only setting or unsupported proxy URL is rejected.

The HLS route is currently limited to validated finite YouTube video
playlists. HLS-only live streams and other HLS providers remain
unqualified. If a compatible rendition is unavailable, resolution fails
rather than intentionally falling back to an unqualified HLS route.
Default playback with the proxy variable unset is unchanged.

This is not a host-wide traffic isolation feature. Thumbnails, other
Qt API requests, runtime updates and other OBS sources keep their
existing routes. No global proxy or daemon is configured.

Linux verification: actual public YouTube dedicated audio and 1080p
adaptive video through a temporary loopback CONNECT relay, decoded
audio/video, pause/seek/resume, source teardown and nonzero FFmpeg
tunnel bytes. The relay counts connections and bytes without logging
signed URLs.

```sh
python3 tests/playback-proxy-smoke.py build/obs-youtube-smoke build/obs-streaming-media.so
python3 tests/playback-proxy-smoke.py build/obs-youtube-smoke build/obs-streaming-media.so --video
```
