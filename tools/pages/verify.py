#!/usr/bin/env python3
"""Verify native evidence, local URLs and actual desktop/mobile Pages UX."""
import argparse,hashlib,http.server,json,re,subprocess,threading
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urlsplit,unquote
from PIL import Image
ROOT=Path(__file__).resolve().parents[2];SITE=ROOT/'site'
SHOTS={'studio','video-dock','paused','playlist-import','repeat-queue','video-properties','audio-dock','audio-mixer','audio-properties','engine-setup'}
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
class Parser(HTMLParser):
    def __init__(self):super().__init__();self.ids=set();self.refs=[];self.providers=[]
    def handle_starttag(self,tag,attrs):
        a=dict(attrs)
        if 'id' in a:assert a['id'] not in self.ids;self.ids.add(a['id'])
        for k in ('src','href'):
            if a.get(k):self.refs.append(a[k])
        if tag=='img' and a.get('src'):assert a.get('alt')
        if tag=='article' and 'provider' in a.get('class','').split():self.providers.append(a)
def verify():
    html=(SITE/'index.html').read_text();p=Parser();p.feed(html)
    assert not re.search(r'/home/|/Users/|/tmp/|http://localhost',html)
    assert len(p.providers)==6 and sum(bool(x['data-video']) for x in p.providers)==4 and sum(bool(x['data-audio']) for x in p.providers)==3
    for ref in p.refs:
        u=urlsplit(ref)
        if u.scheme:assert u.scheme=='https';continue
        assert not u.path.startswith('/'),ref
        if not u.path and u.fragment:assert u.fragment in p.ids,ref
        elif u.path:
            path=(SITE/unquote(u.path)).resolve();assert path.is_relative_to(SITE) and path.is_file(),ref
    m=json.loads((SITE/'screenshots/manifest.json').read_text());rows=m['images']
    assert len(rows)==10 and {r['file'] for r in rows}=={s+'.png' for s in SHOTS}
    assert {f.name for f in (SITE/'screenshots').glob('*.png')}=={r['file'] for r in rows}
    assert len({r['sha256'] for r in rows})==10
    assert re.fullmatch(r'[a-f0-9]{40}',m['source_revision'])
    subprocess.run(['git','diff','--quiet',m['source_revision'],'--','src','CMakeLists.txt'],cwd=ROOT,check=True)
    for file,digest in m['capture_tools'].items():assert sha(ROOT/file)==digest,file
    for r in rows:
        path=SITE/'screenshots'/r['file'];assert sha(path)==r['sha256'],path
        with Image.open(path) as im:
            assert list(im.size)==[r['width'],r['height']] and im.format=='PNG';im.load()
    assert (SITE/'fonts/OFL.txt').is_file() and (SITE/'.nojekyll').is_file()
    assert 'isolated offline HTTPS fixture' in m['capture_kind']
    assert m['theme']==dict(id='com.myrqyry.Colorway.Neumorphic.Osaka-jade.Perceptual',window='#111c18',font='Bricolage Grotesque')
    assert {'colorway-palette','colorway-font'}.issubset(m['verified_checks'])
    print('PASS: 10 actual native screenshot hashes, source revision, provider matrix, links and font license')
def browser(exe,evidence):
    from playwright.sync_api import sync_playwright,expect
    from functools import partial
    mount='/streaming-media-source/'
    class Handler(http.server.SimpleHTTPRequestHandler):
        def translate_path(self,path):
            x=urlsplit(path).path
            if not x.startswith(mount):return str(SITE/'__outside__')
            return super().translate_path('/'+x[len(mount):])
        def log_message(self,*args):pass
    with http.server.ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=str(SITE))) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        with sync_playwright() as p:
            b=p.chromium.launch(headless=True,executable_path=exe)
            for w,h in ((1440,900),(390,844),(320,740)):
                page=b.new_page(viewport={'width':w,'height':h});errors=[]
                page.on('pageerror',lambda e:errors.append(str(e)))
                page.on('response',lambda r:errors.append(f'{r.status} {r.url}') if r.status>=400 else None)
                page.on('requestfailed',lambda r:errors.append(r.url))
                page.goto(f'http://127.0.0.1:{server.server_port}{mount}')
                page.evaluate("""async()=>{await document.fonts.ready;for(const i of document.querySelectorAll('main img')){i.loading='eager';await i.decode();}}""")
                assert page.evaluate("document.fonts.check('700 24px Bricolage')")
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth'),f'Overflow {w}'
                assert page.locator('.lessons article').count()==9
                if evidence:
                    evidence.mkdir(parents=True,exist_ok=True);page.screenshot(path=str(evidence/f'top-{w}.png'))
                for v,f in [('video','video-dock'),('audio','audio-dock'),('playlist','playlist-import'),('repeat','repeat-queue'),('paused','paused')]:
                    page.locator(f'.tour-tab[data-view="{v}"]').click()
                    expect(page.locator(f'.tour-tab[data-view="{v}"]')).to_have_attribute('aria-pressed','true')
                    expect(page.locator('#tour-image')).to_have_attribute('src',f'screenshots/{f}.png')
                    page.locator('#tour-image').evaluate('(i)=>i.decode()')
                for v,n in [('audio',3),('video',4)]:
                    page.locator(f'.provider-tab[data-source="{v}"]').click()
                    expect(page.locator('.provider:not(.unavailable)')).to_have_count(n)
                first=page.locator('#tour-shot');first.focus();first.press('Enter')
                expect(page.locator('#lightbox')).to_be_visible();page.locator('#lightbox-img').evaluate('(i)=>i.decode()')
                assert page.locator('#lightbox').evaluate('(d)=>d.scrollWidth<=d.clientWidth+1')
                page.keyboard.press('Escape');expect(page.locator('#lightbox')).not_to_be_visible();expect(first).to_be_focused()
                # Explicitly fetch every screenshot, including the dynamic tour.
                for s in SHOTS:
                    assert page.request.get(f'http://127.0.0.1:{server.server_port}{mount}screenshots/{s}.png').ok
                assert not errors,errors
                print(f'PASS Chromium {w}x{h}: 5 tour views, both provider source modes, all screenshots and keyboard viewer')
                page.close()
            b.close()
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--browser',action='store_true');p.add_argument('--executable');p.add_argument('--evidence',type=Path)
    a=p.parse_args();verify()
    if a.browser:browser(a.executable,a.evidence)
