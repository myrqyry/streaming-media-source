# User-facing showcase

The [Streaming Media Source user guide](https://myrqyry.github.io/streaming-media-source/)
uses ten newly captured native OBS 32.2 screenshots with Colorway Osaka Jade Neumorphic (Perceptual) and Bricolage Grotesque. It illustrates actual video
and audio decode, pause/resume, queue import, repeat controls, source properties
and the manual engine setup checklist. Video and audio are original synthetic
graphic media and calibration tones, served by a controlled loopback HTTPS
fixture with metadata-only extractor responses. No external provider media is
fetched or replayed, and no account credentials, live OBS profiles or private
logs are published. The fixture shows actual plugin behavior without renewed
network-provider qualification. The preliminary paused-seek observation was
inconclusive with the static sparse-keyframe clip; the capture verifies pause
and resume, not frame-exact paused seeking.

On Linux with the matching OBS SDK, existing configured build, Qt Widgets/Test,
FFmpeg/ffprobe, Pillow, Bubblewrap, OpenSSL and Xvfb, run in new directories:

```sh
python3 tools/pages/make-fixtures.py /tmp/sm-demo-fixtures-new
tools/pages/capture.sh /tmp/sm-showcase-new /tmp/sm-demo-fixtures-new
python3 tools/pages/promote.py /tmp/sm-showcase-new
python3 tools/pages/verify.py
```

Capture creates a disposable, network-isolated OBS instance and a localhost
TLS range server. The fixture certificate, hosts mapping, original generated
files and fake extractor are confined to the private namespace; the real
plugin source, user trust store and normal OBS profile are untouched.
The capture copies only the installed Colorway base, variant, icons, patterns and the guide’s bundled Bricolage font into its disposable profile. Native Qt palette and font checks must pass before promotion; absent assets fail rather than falling back silently. Set SHOWCASE_THEME_DIR to an alternate Colorway installation; SHOWCASE_THEME_ID=com.obsproject.Yami.Original is an explicit stock-theme test option only, not eligible for showcase promotion.
The renderer opens real synthetic media through the source's ordinary
resolver, provider validation and private FFmpeg child. The fake extractor
never contacts the network. Temporary cert/key and server logs are not site
assets. Verify the manifest and review all screenshots before promotion.

Browser verification under the project Pages path:

```sh
python -m pip install playwright pillow
python -m playwright install chromium
python tools/pages/verify.py --browser
```

The Pages workflow verifies hashes and the browser experience on relevant
commits. Publishing requires a main default-branch (master) workflow dispatch
with `publish=true`; only the static site is uploaded.
