#!/usr/bin/env python3
"""Generate original graphic media and calibration audio; no external content."""
import argparse,json,math,random,subprocess
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
FONT='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
MONO='/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf'
ITEMS=[
('smDemo00001','Studio session / 01','YouTube','#83e0d4'),
('studio-clip','Quick studio tour','Twitch','#c0a0ed'),
('studio-live','Live workshop','Kick','#aadf91'),
('studio-short','Vertical studio teaser','TikTok','#f9a69e'),
('smDemo00002','Lighting breakdown','YouTube','#e6b990'),
('smDemo00003','Camera setup','YouTube','#94b8ef'),
('calibration','Calibration signal','SoundCloud','#ffa57d'),
('audio-plate','Audio test plate','Bandcamp','#9bcadd'),
('smDemo00004','Voice check','YouTube','#dbc5bb'),
]
def create(out):
    out.mkdir(parents=True,exist_ok=True)
    for n,(ident,title,provider,accent) in enumerate(ITEMS):
        w,h=(720,720) if n>=6 else (1280,720)
        im=Image.new('RGB',(w,h),'#13222c');d=ImageDraw.Draw(im)
        d.rounded_rectangle((28,28,w-28,h-28),radius=28,outline=accent,width=3)
        for j in range(9):
            x=int(w*.72)+j*42
            d.arc((x-300,-70+j*9,x+290,h+140-j*12),30,300,fill='#304753',width=3)
        d.rectangle((67,70,120,76),fill=accent)
        d.text((65,96),'STREAMING MEDIA LAB',font=ImageFont.truetype(MONO,23),fill=accent)
        words=title.upper().split();lines=[];line=''
        font=ImageFont.truetype(FONT,50 if n>=6 else 64)
        for word in words:
            candidate=(line+' '+word).strip()
            if d.textlength(candidate,font=font)>w-140 and line:lines.append(line);line=word
            else:line=candidate
        lines.append(line)
        for k,line in enumerate(lines):d.text((65,230+k*70),line,font=font,fill='#e8f0ee')
        d.text((67,h-118),f'ORIGINAL FIXTURE  /  {provider.upper()}',font=ImageFont.truetype(MONO,18),fill=accent)
        d.text((67,h-82),'LOCAL TEST CONTENT · NO EXTERNAL MEDIA',font=ImageFont.truetype(MONO,15),fill='#aebcc6')
        im.save(out/f'{ident}.png');im.thumbnail((320,180));im.save(out/f'{ident}.jpg',quality=90)
    cmd=['ffmpeg','-nostdin','-v','error','-threads','2','-loop','1','-i',str(out/'smDemo00001.png'),'-f','lavfi','-i','sine=frequency=330:sample_rate=48000','-t','90','-vf','scale=1280:720','-af','volume=0.35','-c:v','libx264','-preset','ultrafast','-tune','stillimage','-pix_fmt','yuv420p','-c:a','aac','-b:a','64k','-movflags','+faststart',str(out/'video.mp4')]
    subprocess.run(cmd,check=True)
    for ext,codec in [('mp3','libmp3lame'),('m4a','aac')]:
        subprocess.run(['ffmpeg','-nostdin','-v','error','-f','lavfi','-i','sine=frequency=440:sample_rate=48000','-t','90','-af','volume=0.35','-c:a',codec,'-b:a','96k',str(out/f'audio.{ext}')],check=True)
    (out/'items.json').write_text(json.dumps({i:dict(title=t,provider=p,accent=c) for i,t,p,c in ITEMS}))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('output',type=Path);create(p.parse_args().output)
