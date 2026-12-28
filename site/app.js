(() => {
const $=s=>document.querySelector(s);
const views={
 video:{file:'video-dock',title:'Play and control video.',tag:'VIDEO SOURCE',caption:'Native video playback · controlled fixture · click to zoom.',desc:'See the current title, author, a generated still preview, actual decoded dimensions and known rendition codec. Play a supported public link or append it to the queue.',items:['Source picker and direct Play / Queue actions','Playback, pause, stop, next, retry and ±10 seconds','Native video through OBS and normal audio routing','Upcoming mixed-provider entries with metadata'],guide:'#first-video'},
 audio:{file:'audio-dock',title:'Audio without video frames.',tag:'AUDIO SOURCE',caption:'Actual audio-only playback · original calibration signal.',desc:'Select Streaming Audio in the same dock to play a supported dedicated audio rendition. The artwork and metadata replace the video preview.',items:['Dedicated audio formats, no silent video fallback','Normal OBS mixer routing','Independent audio queue','YouTube, SoundCloud and Bandcamp for audio'],guide:'#audio'},
 playlist:{file:'playlist-import',title:'Import into the queue.',tag:'COLLECTIONS',caption:'Actual completed fixture import · two entries appended.',desc:'Use the same URL field for a supported playlist, set or album. Queue appends without interrupting; Play begins the first accepted entry and enables Auto advance.',items:['Collection status and cancellation','Metadata and durations where available','Existing queue preserved','Bounded 100-entry and serialized-size limits'],guide:'#collections'},
 repeat:{file:'repeat-queue',title:'Choose what plays next.',tag:'QUEUE',caption:'Native Auto advance and Repeat Queue settings applied.',desc:'Reorder the queue, shuffle upcoming entries, or choose a repeat policy. Repeat Queue rotates completed finite items when Auto advance is enabled.',items:['Manual reorder, remove and Next','Repeat One or Repeat Queue','Live channels require manual advancement','Stop preserves upcoming entries'],guide:'#queues'},
 paused:{file:'paused',title:'Pause without losing your place.',tag:'TRANSPORT',caption:'Actual paused state · mixed queue preserved.',desc:'Pause, resume, stop or retry from the native dock. A VOD can restore saved position on normal OBS restart, while live streams reconnect.',items:['Native pause and resume','Saved play/pause or stopped state','Finite media time controls','Recovery without consuming the next queue item'],guide:'#resume'}
};
document.querySelectorAll('.tour-tab').forEach(b=>b.addEventListener('click',()=>{
 const v=views[b.dataset.view];document.querySelectorAll('.tour-tab').forEach(x=>x.setAttribute('aria-pressed',String(x===b)));
 $('#tour-shot').href='screenshots/'+v.file+'.png';$('#tour-shot').dataset.title=v.title;$('#tour-image').src='screenshots/'+v.file+'.png';$('#tour-image').alt='Native OBS '+v.title;$('#tour-caption').textContent=v.caption;$('#tour-title').textContent=v.title;$('#tour-tag').textContent=v.tag;$('#tour-desc').textContent=v.desc;$('#tour-checks').replaceChildren(...v.items.map(s=>{let li=document.createElement('li');li.textContent=s;return li;}));$('#tour-guide').href=v.guide;
}));
document.querySelectorAll('.provider-tab').forEach(b=>b.addEventListener('click',()=>{
 const audio=b.dataset.source==='audio';document.querySelectorAll('.provider-tab').forEach(x=>x.setAttribute('aria-pressed',String(x===b)));
 document.querySelectorAll('.provider').forEach(card=>{
  const detail=audio?card.dataset.audio:card.dataset.video, coll=audio?card.dataset.acollection:card.dataset.vcollection;
  card.classList.toggle('unavailable',!detail);card.querySelector('.provider-state').textContent=detail?'Supported':'Not supported on '+(audio?'audio':'video')+' source';
  card.querySelector('.provider-detail').textContent=detail||(audio?'Choose Streaming Media instead.':'Choose Streaming Audio instead.');
  card.querySelector('.provider-collection').textContent='Collections: '+(coll||'not supported');
 });
}));
const modal=$('#lightbox');let opener;
document.querySelectorAll('.shot').forEach(a=>a.addEventListener('click',e=>{
 if(e.ctrlKey||e.metaKey||e.shiftKey||e.altKey||!modal.showModal)return;
 e.preventDefault();opener=a;$('#lightbox-title').textContent=a.dataset.title;$('#lightbox-img').src=a.href;$('#lightbox-img').alt=a.querySelector('img').alt;$('#open-original').href=a.href;modal.showModal();$('#close').focus();
}));$('#close').addEventListener('click',()=>modal.close());modal.addEventListener('close',()=>opener?.focus());
})();
