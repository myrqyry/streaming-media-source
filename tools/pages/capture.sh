#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
output=$(realpath -m "${1:?Specify a new evidence directory}")
fixture=$(realpath "${2:?Specify generated fixture directory}")
[[ ! -e "$output" && -f "$fixture/video.mp4" && -f "$fixture/audio.mp3" ]]
git diff --quiet HEAD -- src CMakeLists.txt
mkdir -p "$output"
work=$(mktemp -d /tmp/sm-pages-ui.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/modules" "$work/resources/obs-streaming-media/runtime" "$work/resources/showcase-probe" "$work/bundled" "$work/empty" "$work/assets" "$work/certs" "$work/home/runtime" "$work/home/config/obs-studio" "$work/shots"
chmod 700 "$work/home/runtime"
cmake --build build --target obs-streaming-media -j2 >"$output/build.log" 2>&1
cp build/obs-streaming-media.so "$work/modules/"
cp tools/pages/fixture-extractor.py "$work/resources/obs-streaming-media/runtime/yt-dlp"
printf '#!/bin/sh\nexit 0\n' >"$work/resources/obs-streaming-media/runtime/deno"
chmod +x "$work/resources/obs-streaming-media/runtime/"*
g++ -std=c++17 -fPIC -shared -I/usr/include/obs tools/pages/capture-probe.cpp $(pkg-config --cflags --libs Qt6Widgets Qt6Test) -lobs -lobs-frontend-api -o "$work/modules/showcase-probe.so"
cp -a "$fixture/." "$work/assets/"
cp tools/pages/fixture-server.py "$work/assets/server.py"
hosts=(fixture.googlevideo.com www.youtube.com i.ytimg.com static-cdn.jtvnw.net clips.kick.com p16-common-sign.tiktokcdn-us.com cf-media.sndcdn.com i1.sndcdn.com t4.bcbits.com f4.bcbits.com)
printf '127.0.0.1 localhost %s\n' "${hosts[*]}" >"$work/hosts"
san=$(printf 'DNS:%s,' "${hosts[@]}");san=${san%,}
openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj '/CN=Streaming Media Showcase Temporary CA' -addext "subjectAltName=$san" -addext 'basicConstraints=critical,CA:TRUE' -keyout "$work/assets/tls.key" -out "$work/assets/tls.crt" >"$output/tls.log" 2>&1
cp "$work/assets/tls.crt" "$work/certs/fixture.pem"
cp "$work/assets/tls.crt" "$work/certs/ca-certificates.crt"
openssl rehash "$work/certs" >/dev/null 2>&1
bundled=/usr/lib/x86_64-linux-gnu/obs-plugins
for m in obs-ffmpeg obs-x264 obs-outputs rtmp-services obs-transitions image-source obs-filters text-freetype2; do cp "$bundled/$m.so" "$work/bundled/"; done
# The showcase intentionally uses the user's published Colorway palette, not
# their live OBS profile. Stock Yami is an explicit portability option.
theme_id=${SHOWCASE_THEME_ID:-com.myrqyry.Colorway.Neumorphic.Osaka-jade.Perceptual}
theme_src=${SHOWCASE_THEME_DIR:-${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/themes}
expected_color=
if [[ "$theme_id" == com.myrqyry.Colorway.Neumorphic.Osaka-jade.Perceptual ]]; then
  theme_dest="$work/home/config/obs-studio/themes"
  mkdir -p "$theme_dest" "$work/home/data/fonts"
  for f in Colorway.obt Colorway-Neumorphic.obt Colorway-Neumorphic-OsakaJade-Perceptual.ovt; do
    cp "$theme_src/$f" "$theme_dest/"
  done
  cp -a "$theme_src/icons" "$theme_dest/"
  cp -a "$theme_src/patterns" "$theme_dest/"
  cp site/fonts/BricolageGrotesqueVariable.ttf "$work/home/data/fonts/"
  expected_color='#111c18'
elif [[ "$theme_id" != com.obsproject.Yami.Original ]]; then
  echo "Unsupported showcase theme: $theme_id" >&2; exit 2
fi
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n[Appearance]\nTheme=%s\n' "$theme_id" > "$work/home/config/obs-studio/user.ini"
printf 'Source revision: %s\nModule SHA256: %s\nProbe SHA256: %s\nVideo SHA256: %s\nAudio SHA256: %s\n' "$(git rev-parse HEAD)" "$(sha256sum "$work/modules/obs-streaming-media.so"|cut -d' ' -f1)" "$(sha256sum tools/pages/capture-probe.cpp|cut -d' ' -f1)" "$(sha256sum "$work/assets/video.mp4"|cut -d' ' -f1)" "$(sha256sum "$work/assets/audio.mp3"|cut -d' ' -f1)" >"$output/provenance.txt"
obs --version >>"$output/provenance.txt"
set +e
env -i PATH=/usr/bin:/bin LANG=C.UTF-8 TMPDIR="$work" HOME="$work/home" XDG_CONFIG_HOME="$work/home/config" XDG_DATA_HOME="$work/home/data" XDG_CACHE_HOME="$work/home/cache" XDG_RUNTIME_DIR="$work/home/runtime" OBS_PLUGINS_PATH="$work/modules" OBS_PLUGINS_DATA_PATH="$work/resources" SM_PAGE_SHOTS="$work/shots" SM_PAGE_THEME="$theme_id" SM_PAGE_WINDOW_COLOR="$expected_color" QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true LP_NUM_THREADS=2 DBUS_SESSION_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" DBUS_SYSTEM_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" PULSE_SERVER="unix:$work/home/runtime/nonexistent-pulse" CUDA_VISIBLE_DEVICES="" SSL_CERT_FILE=/etc/ssl/certs/ca-certificates.crt SSL_CERT_DIR=/etc/ssl/certs xvfb-run -a -s '-screen 0 1600x1000x24' timeout --kill-after=5 100 bwrap --unshare-user --uid 0 --gid 0 --unshare-net --cap-add CAP_NET_BIND_SERVICE --die-with-parent --ro-bind / / --bind "$work" "$work" --tmpfs /home --tmpfs /run/user --dev /dev --proc /proc --ro-bind "$work/bundled" "$bundled" --ro-bind "$work/empty" /usr/local/lib/obs-plugins --ro-bind "$work/assets" /mnt --ro-bind "$work/hosts" /etc/hosts --ro-bind "$work/certs" /etc/ssl/certs --chdir "$work" /bin/bash -c 'python3 /mnt/server.py > "$SM_PAGE_SHOTS/server.log" 2>&1 & srv=$!; trap "kill $srv 2>/dev/null || true" EXIT; for i in $(seq 1 30); do grep -q READY "$SM_PAGE_SHOTS/server.log" && break; sleep .1; done; grep -q READY "$SM_PAGE_SHOTS/server.log" || exit 3; /usr/bin/obs --multi --disable-shutdown-check --disable-missing-files-check' >"$output/obs.log" 2>&1
rc=$?
set -e
cp -a "$work/shots/." "$output/"
grep SM_PAGES "$output/obs.log" || true
printf 'OBS_EXIT=%s\n' "$rc" >>"$output/provenance.txt"
[[ "$rc" == 0 ]] && grep -qx PASS "$output/receipt.txt"
! grep -Eq 'SM_PAGES .*=[0]$' "$output/obs.log"
