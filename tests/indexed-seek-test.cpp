#include "indexed-seek.hpp"
#include <QCoreApplication>
#include <cstdio>
#include <cstdlib>
static void check(bool ok,const char *msg){if(!ok){std::fprintf(stderr,"%s\n",msg);std::exit(1);}}
int main(int argc,char **argv){
  QCoreApplication app(argc,argv);
  QProcessEnvironment env;
  auto route=indexedSeekRoute(env);
  check(route.has_value(),"direct route");
  const QString url="https://www.twitch.tv/videos/123";
  const auto normalized=normalizeFinitePlaylist(
    "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:10\n#EXT-X-MAP:URI=\"init.mp4\"\n#EXTINF:5,\n0.mp4\n#EXTINF:6,\n1.mp4\n#EXTINF:4,\n2.mp4\n#EXT-X-ENDLIST\n",
    "https://d2nvs31859zcd8.cloudfront.net/v/index.m3u8",MediaProvider::Twitch);
  Media media;media.segmentVod=true;media.hlsDirect=true;media.title="Recording";
  media.info["durationMs"]=15000;
  auto cache=makeIndexedManifest(media,normalized,url,1080,false,false,*route,1000);
  check(bool(cache),"cache valid");
  int probes=0;
  auto probe=[&](const QString &address){++probes;return address.endsWith("/init.mp4")||address.endsWith("/1.mp4")||address.endsWith("/0.mp4");};
  auto hit=reuseIndexedManifest(cache,url,1080,false,*route,2000,7000,probe);
  check(hit&&hit->segmentStartMs==5000&&hit->segmentDurationMs==15000&&hit->title=="Recording"&&hit->indexedManifest==cache&&hit->cachedSeek,"same session seek");
  check(probes==2,"probe map and containing segment");
  check(!hit->manifest.contains("/0.mp4")&&hit->manifest.contains("/1.mp4"),"proper sliced tail");
  auto back=reuseIndexedManifest(cache,url,1080,false,*route,3000,0,probe);
  check(back&&back->segmentStartMs==0&&back->manifest.contains("/0.mp4"),"backward seek retains unsliced original");
  int count=probes;
  check(!reuseIndexedManifest(cache,url,720,false,*route,2000,7000,probe),"quality changed");
  check(!reuseIndexedManifest(cache,url+"4",1080,false,*route,2000,7000,probe),"item changed");
  check(!reuseIndexedManifest(cache,url,1080,true,*route,2000,7000,probe),"source kind changed");
  check(!reuseIndexedManifest(cache,url,1080,false,*route,61000,7000,probe),"expired");
  check(!reuseIndexedManifest(cache,url,1080,false,*route,999,7000,probe),"clock regression");
  env.insert("HTTPS_PROXY","http://localhost:8080");
  auto other=indexedSeekRoute(env);
  check(other&&*other!=*route&&!reuseIndexedManifest(cache,url,1080,false,*other,2000,7000,probe),"route changed");
  check(probes==count,"ineligible cache never probes");
  check(!reuseIndexedManifest(cache,url,1080,false,*route,2000,7000,[](const QString&){return false;}),"unreachable falls back");
  env.insert("STREAMING_MEDIA_HTTP_PROXY","http://localhost:8080");
  check(!indexedSeekRoute(env),"explicit playback proxy excluded");
  const QString kickUrl="https://kick.com/example/videos/12345678-1234-1234-1234-123456789abc";
  const auto ts=normalizeFinitePlaylist(
      "#EXTM3U\n#EXTINF:10,\n0.ts\n#EXTINF:10,\n1.ts\n#EXT-X-ENDLIST\n",
      "https://stream.kick.com/v/index.m3u8",MediaProvider::Kick);
  const auto kick=makeIndexedManifest(media,ts,kickUrl,1080,false,true,*route,1000);
  int tsProbes=0;
  auto tsHit=reuseIndexedManifest(kick,kickUrl,1080,false,*route,2000,11000,
      [&](const QString &address){++tsProbes;return address.endsWith("/1.ts");});
  check(tsHit&&tsHit->segmentStartMs==10000&&tsHit->segmentDurationMs==20000&&tsProbes==1,
        "Kick TS uses one media probe and retains total duration");
  const QString soundUrl="https://soundcloud.com/artist/song";
  const auto sound=normalizeFinitePlaylist(
      "#EXTM3U\n#EXT-X-MAP:URI=\"init.mp4\"\n#EXTINF:5,\n0.m4s\n#EXTINF:6,\n1.m4s\n#EXT-X-ENDLIST\n",
      "https://cf-media.sndcdn.com/v/index.m3u8",MediaProvider::SoundCloud);
  auto audio=makeIndexedManifest(media,sound,soundUrl,1080,true,false,*route,1000);
  auto audioHit=reuseIndexedManifest(audio,soundUrl,1080,true,*route,2000,7000,
      [](const QString &address){return address.endsWith("/init.mp4")||address.endsWith("/1.m4s");});
  check(audioHit&&audioHit->segmentStartMs==5000&&audioHit->segmentDurationMs==11000,
        "SoundCloud audio indexed seek");
  media.live=true;
  check(!makeIndexedManifest(media,normalized,url,1080,false,false,*route,1000),"live excluded");
  std::puts("INDEXED_SEEK_PASS");
}
