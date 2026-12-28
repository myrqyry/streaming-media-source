#!/usr/bin/env python3
"""Promote only checked, isolated real OBS screenshots; no logs/keys/fixture media."""
import argparse,hashlib,json,re,shutil,subprocess
from pathlib import Path
from datetime import date
from PIL import Image
ROOT=Path(__file__).resolve().parents[2]
SHOTS=('studio','video-dock','paused','playlist-import','repeat-queue','video-properties','audio-dock','audio-mixer','audio-properties','engine-setup')
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main(run):
    assert (run/'receipt.txt').read_text().strip()=='PASS'
    log=(run/'obs.log').read_text()
    assert not re.search(r'SM_PAGES .*=[0]$',log,re.M)
    theme=re.search(r'SM_PAGES_THEME theme=(\S+) window=(#[0-9a-f]{6}) font=(.+)',log)
    assert theme and theme.groups()==('com.myrqyry.Colorway.Neumorphic.Osaka-jade.Perceptual','#111c18','Bricolage Grotesque')
    keys=('colorway-palette','colorway-font','real-video-decoder','mixed-queue','paused','resumed','collection-import','auto-advance','repeat-control','real-audio-only','audio-queue','audio-artwork','no-live-output','shot-count')
    for k in keys:assert f'SM_PAGES {k}=1' in log,k
    assert 'FIXTURE fixture.googlevideo.com /video.mp4' in (run/'server.log').read_text()
    assert 'FIXTURE cf-media.sndcdn.com /audio.mp3' in (run/'server.log').read_text()
    p=(run/'provenance.txt').read_text().splitlines();rev=p[0].split(': ',1)[1]
    assert p[-1]=='OBS_EXIT=0' and p[-2].startswith('OBS Studio - ')
    assert p[2].split(': ',1)[1]==sha(ROOT/'tools/pages/capture-probe.cpp')
    assert re.fullmatch(r'[a-f0-9]{40}',rev)
    subprocess.run(['git','diff','--quiet',rev,'--','src','CMakeLists.txt'],cwd=ROOT,check=True)
    rows=[];dest=ROOT/'site/screenshots';dest.mkdir(parents=True,exist_ok=True)
    for slug in SHOTS:
        assert f'SM_PAGES shot-{slug}=1' in log
        src=run/f'{slug}.png'
        with Image.open(src) as im:
            w,h=im.size;assert w>250 and h>150 and im.format=='PNG';im.load()
        shutil.copyfile(src,dest/src.name)
        rows.append(dict(file=src.name,sha256=sha(src),width=w,height=h,kind='native-obs-capture'))
    assert len({r['sha256'] for r in rows})==len(SHOTS)
    tools={str(x.relative_to(ROOT)):sha(x) for x in sorted((ROOT/'tools/pages').glob('*')) if x.name in ('capture.sh','capture-probe.cpp','fixture-server.py','fixture-extractor.py','make-fixtures.py')}
    manifest=dict(source_revision=rev,module_sha256=p[1].split(': ',1)[1],video_sha256=p[3].split(': ',1)[1],
        audio_sha256=p[4].split(': ',1)[1],obs_version=p[-2],capture_date=date.today().isoformat(),
        capture_kind='isolated offline HTTPS fixture, real OBS and native plugin; metadata double; original synthetic video and calibration audio; no external provider traffic',
        verified_checks=list(keys),theme=dict(id=theme[1],window=theme[2],font=theme[3]),capture_tools=tools,images=rows)
    (dest/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    print('PASS: promoted ten checked native OBS captures')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('run',type=Path);main(p.parse_args().run)
