#include "lookahead.hpp"
#include <QCoreApplication>
#include <cstdio>
#include <cstdlib>
static void check(bool ok,const char *msg){if(!ok){std::fprintf(stderr,"%s\n",msg);std::exit(1);}}
int main(int argc,char **argv){
  QCoreApplication app(argc,argv);
  const QString next="https://www.twitch.tv/videos/123";
  const QString current="https://www.twitch.tv/videos/456";
  check(lookaheadEligible(true,true,RepeatMode::Off,false,true,60000,41000,current,next,false),"near end eligible");
  check(!lookaheadEligible(false,true,RepeatMode::Off,false,true,60000,41000,current,next,false),"default off");
  check(!lookaheadEligible(true,true,RepeatMode::One,false,true,60000,41000,current,next,false),"repeat one excludes upcoming");
  check(!lookaheadEligible(true,false,RepeatMode::Queue,false,true,60000,41000,current,next,false),"auto advance required");
  check(!lookaheadEligible(true,true,RepeatMode::Off,true,true,60000,41000,current,next,false),"live excluded");
  check(!lookaheadEligible(true,true,RepeatMode::Off,false,false,60000,41000,current,next,false),"paused or opening excluded");
  check(!lookaheadEligible(true,true,RepeatMode::Off,false,true,60000,39000,current,next,false),"too early");
  check(!lookaheadEligible(true,true,RepeatMode::Off,false,true,30000,20000,current,next,false),"short clip excluded");
  check(!lookaheadEligible(true,true,RepeatMode::Off,false,true,60000,60000,current,next,false),"end excluded");
  check(!lookaheadEligible(true,true,RepeatMode::Off,false,true,60000,41000,current,current,false),"same item excluded");
  check(!lookaheadEligible(true,true,RepeatMode::Off,false,true,60000,41000,current,"https://www.twitch.tv/lofigirl",false),"channel excluded");
  check(!lookaheadEligible(true,true,RepeatMode::Off,false,true,60000,41000,current,"https://www.tiktok.com/@example/video/1234567890",false),"TikTok excluded");
  check(lookaheadEligible(true,true,RepeatMode::Off,false,true,60000,41000,current,"https://clips.twitch.tv/Example",false),"Twitch clip eligible");
  LookaheadKey key{next,1080,true,100,8,false,"route","engine",9};
  Media m;m.direct="https://example.invalid/file.mp4";
  check(lookaheadResultUsable(m,key,key,1000,2000),"matching fresh resolved item");
  auto changed=key;changed.height=720;
  check(!lookaheadResultUsable(m,key,changed,1000,2000),"quality changed");
  changed=key;changed.generation++;
  check(!lookaheadResultUsable(m,key,changed,1000,2000),"generation changed");
  changed=key;changed.route="other";
  check(!lookaheadResultUsable(m,key,changed,1000,2000),"route changed");
  changed=key;changed.engine="other";
  check(!lookaheadResultUsable(m,key,changed,1000,2000),"engine changed");
  check(!lookaheadResultUsable(m,key,key,1000,61000),"expired");
  m.error="unavailable";check(!lookaheadResultUsable(m,key,key,1000,2000),"failure never reused");
  m.error.clear();m.live=true;check(!lookaheadResultUsable(m,key,key,1000,2000),"resolved live excluded");
  std::puts("LOOKAHEAD_PASS");
}
