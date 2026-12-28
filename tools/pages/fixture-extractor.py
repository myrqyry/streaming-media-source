#!/usr/bin/python3
"""Offline extractor double: only exact synthetic inputs, never fetches URLs."""
import json,sys,urllib.parse
from pathlib import Path
ROOT=Path('/mnt')
items=json.loads((ROOT/'items.json').read_text())
arg=sys.argv[-1]
if '--version' in sys.argv:
    print('2026.12.28');sys.exit(0)
url=urllib.parse.urlsplit(arg);q=urllib.parse.parse_qs(url.query)
def metadata(ident):
    data=items[ident];provider=data['provider']
    key={'YouTube':'Youtube','Twitch':'TwitchClips','Kick':'Kick','TikTok':'TikTok','SoundCloud':'Soundcloud','Bandcamp':'Bandcamp'}[provider]
    thumb={'YouTube':'i.ytimg.com','Twitch':'static-cdn.jtvnw.net','Kick':'clips.kick.com','TikTok':'p16-common-sign.tiktokcdn-us.com','SoundCloud':'i1.sndcdn.com','Bandcamp':'f4.bcbits.com'}[provider]
    return dict(title=data['title'],channel='Fixture Studio',uploader='Fixture Studio',artist='Fixture Studio' if provider in ('SoundCloud','Bandcamp') else '',
        extractor_key=key,duration=90,is_live=provider=='Kick',availability='public',thumbnail=f'https://{thumb}/{ident}.jpg')
if '--flat-playlist' in sys.argv:
    if q.get('list')!=['PLFixtureStudioDemo']:sys.exit(1)
    print(json.dumps(dict(_type='playlist',extractor_key='YoutubeTab',availability='public',playlist_count=2,entries=[
        dict(id=i,ie_key='Youtube',availability='public',title=items[i]['title'],channel='Fixture Studio',duration=90) for i in ('smDemo00002','smDemo00003')])))
    sys.exit(0)
if url.hostname=='www.youtube.com' and q.get('v',[None])[0] in items:ident=q['v'][0]
elif arg=='https://clips.twitch.tv/FixtureStudioClip':ident='studio-clip'
elif arg=='https://kick.com/fixture-studio':ident='studio-live'
elif arg=='https://www.tiktok.com/@fixture/video/1234567890123456789':ident='studio-short'
elif arg=='https://soundcloud.com/fixture-studio/calibration':ident='calibration'
elif arg=='https://fixture-studio.bandcamp.com/track/audio-plate':ident='audio-plate'
else:sys.exit(1)
meta=metadata(ident)
video=dict(format_id='18',url='https://fixture.googlevideo.com/video.mp4',protocol='https',ext='mp4',vcodec='avc1.42001e',acodec='mp4a.40.2',width=1280,height=720,fps=30,tbr=700)
audio=dict(format_id='140',url='https://fixture.googlevideo.com/audio.m4a',protocol='https',ext='m4a',vcodec='none',acodec='mp4a.40.2',abr=96)
if meta['extractor_key']=='Youtube':meta['formats']=[video,audio]
elif meta['extractor_key']=='Soundcloud':meta['formats']=[dict(audio,format_id='mp3',url='https://cf-media.sndcdn.com/audio.mp3',ext='mp3',acodec='mp3')]
elif meta['extractor_key']=='Bandcamp':meta['formats']=[dict(audio,format_id='mp3-128',url='https://t4.bcbits.com/audio.mp3',ext='mp3',acodec='mp3')]
else:meta['formats']=[] # metadata only: don't pretend actual external playback
print(json.dumps(meta))
