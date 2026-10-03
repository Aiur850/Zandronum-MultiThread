"""Compare actual pre-index/current query bodies with deterministic channel data.

Renderer position calculation is mocked identically for both versions. This
checks seen masks, first-match behavior, compatibility flags and sound limits.
"""
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1]
old = subprocess.check_output(['git', 'show', '6809250:src/s_sound.cpp'], cwd=root, text=True)
new = (root / 'src/s_sound.cpp').read_text()
names = ['S_IsChannelUsed', 'S_IsActorPlayingSomething', 'S_CheckSingular', 'S_CheckSoundLimit']

def body(source, name):
    match = re.search(r'(?:static )?bool ' + name + r'\s*\([^;{]+\)\s*\{', source)
    assert match, name
    end = match.end()
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[match.start():end]

head = r'''
#include "../../src/sound/s_channelindex.h"
#include <vector>
#include <random>
#include <cstdio>
#include <cstdint>
struct AActor {};
struct FVector3 { float x; FVector3 operator-(FVector3 b)const{return{x-b.x};} float LengthSquared()const{return x*x;} };
struct sfxinfo_t { int unused; };
sfxinfo_t S_sfx[64];
enum {SOURCE_None, SOURCE_Actor, SOURCE_Sector, SOURCE_Unattached};
enum {CHAN_EVICTED=1, COMPATF_MAGICSILENCE=1};
int i_compatflags;
struct FSoundChan {
 FSoundChan *NextChan=nullptr,*ActorNext=nullptr,**ActorPrev=nullptr,*SoundNext=nullptr,**SoundPrev=nullptr,*OriginalNext=nullptr,**OriginalPrev=nullptr;
 uint64_t ChannelOrder=0;
 AActor *Actor=nullptr;
 int SoundID=0,OrgID=0,ChanFlags=0,SourceType=0,EntChannel=0;
 float pos=0;
};
FSoundChan *Channels;
TOrderedSoundChannels<const AActor*,FSoundChan,&FSoundChan::ActorNext,&FSoundChan::ActorPrev> actors;
TOrderedSoundChannels<int,FSoundChan,&FSoundChan::SoundNext,&FSoundChan::SoundPrev> sounds;
TOrderedSoundChannels<int,FSoundChan,&FSoundChan::OriginalNext,&FSoundChan::OriginalPrev> originals;
FSoundChan *S_ActorChannels(const AActor *a){return actors.First(a);}
FSoundChan *S_SoundChannels(int s,bool original=false){return original?originals.First(s):sounds.First(s);}
void CalcPosVel(FSoundChan*c,FVector3*p,void*){p->x=c->pos;}
'''
functions = '\n'.join(body(source, name).replace(name, prefix + name)
                      for prefix, source in [('Old', old), ('New', new)] for name in names)
main = r'''
int main(){
 std::mt19937 rng(927); AActor actor[32]; uint64_t checks=0;
 for(unsigned run=0;run<1000;++run){
  std::vector<FSoundChan> nodes(run%257); Channels=nullptr;
  for(unsigned i=0;i<nodes.size();++i){auto &c=nodes[i];c.ChannelOrder=i+1;c.NextChan=Channels;Channels=&c;
   unsigned key=rng()%33;c.Actor=key==32?nullptr:&actor[key];c.SourceType=rng()%4;c.SoundID=rng()%64;c.OrgID=rng()%64;c.EntChannel=rng()%8;c.ChanFlags=rng()%2;c.pos=float(rng()%1000);
   if(c.SourceType==SOURCE_Actor)actors.Add(c.Actor,&c);if(!(c.ChanFlags&CHAN_EVICTED))sounds.Add(c.SoundID,&c);originals.Add(c.OrgID,&c);
  }
  for(unsigned q=0;q<1000;++q){unsigned k=rng()%33;AActor*a=k==32?nullptr:&actor[k];int ch=rng()%8;int sound=int(rng()%66)-1;int seen=int(rng()%256),seen2=seen;i_compatflags=rng()%2;
   assert(OldS_IsChannelUsed(a,ch,&seen)==NewS_IsChannelUsed(a,ch,&seen2));assert(seen==seen2);
   assert(OldS_IsActorPlayingSomething(a,ch,sound)==NewS_IsActorPlayingSomething(a,ch,sound));
   assert(OldS_CheckSingular(sound)==NewS_CheckSingular(sound));
   auto*sfx=&S_sfx[rng()%64];FVector3 pos{float(rng()%1000)};int limit=int(rng()%8)-1;float range=float(rng()%20000);
   assert(OldS_CheckSoundLimit(sfx,pos,limit,range,a,ch)==NewS_CheckSoundLimit(sfx,pos,limit,range,a,ch));checks+=5;
  }
  for(auto &c:nodes){if(c.SourceType==SOURCE_Actor)actors.Remove(c.Actor,&c);sounds.Remove(c.SoundID,&c);originals.Remove(c.OrgID,&c);}
 }
 printf("PASS: %llu actual-function result/seen comparisons\n",(unsigned long long)checks);
}
'''
out = root / 'build/tests/sound-query-test.cpp'
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(head + functions + main)
print(out)
