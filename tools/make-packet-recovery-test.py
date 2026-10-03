"""Exercise extracted production packet receive/recovery code against wire fixtures.

The >256-packet gap regression fails on the original byte-sized ring index.
Generates build/packet-recovery-test.cpp; compile with clang-cl. No network required.
"""
from pathlib import Path
import re
import subprocess
def function(source, signature):
    start=source.index(signature)
    brace=source.index('{', start)
    depth=1
    end=brace+1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


ROOT=Path(__file__).resolve().parents[1]
old=subprocess.check_output(['git','show','d4cf8fa:src/cl_main.cpp'],cwd=ROOT).decode()
new=(ROOT/'src/cl_main.cpp').read_text()
parts=[r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <string>
#include <vector>
#include <random>
using BYTE=uint8_t; using LONG=int32_t; using ULONG=uint32_t;
constexpr int PACKET_BUFFER_SIZE=2048,MAX_UDP_PACKET=8192,TICRATE=35;
constexpr int SVC_HEADER=10,SVC_UNRELIABLEPACKET=11,CLC_MISSINGPACKET=12,CTS_ACTIVE=5,CR_GREEN=0;
#define MAKE_ID(a,b,c,d) 0
struct FString {
 std::string text;
 void Format(const char*fmt,...) { char b[512];va_list a;va_start(a,fmt);vsnprintf(b,sizeof(b),fmt,a);va_end(a);text=b; }
 const char* GetChars() const {return text.c_str();}
};
struct DHUDMessageFadeOut {
 std::string text;
 DHUDMessageFadeOut(void*,const FString&s,float,float,int,int,int,float,float):text(s.text){}
};
struct Status { unsigned count=0;std::string text;
 void AttachMessage(DHUDMessageFadeOut*m,int){++count;text=m->text;delete m;}
};
struct BYTESTREAM_s {
 BYTE *pbStream,*pbStreamEnd;
 int ReadByte(){return pbStream<pbStreamEnd?*pbStream++:-1;}
 int ReadLong(){uint32_t n=0;for(int i=0;i<4;++i)n|=uint32_t(ReadByte())<<(8*i);return int32_t(n);}
 void WriteByte(int n){*pbStream++=BYTE(n);}
 void WriteLong(int n){for(int i=0;i<4;++i)WriteByte(uint32_t(n)>>(8*i));}
};
struct NETBUFFER_s {
 BYTE data[MAX_UDP_PACKET]={};BYTE*pbData=data;ULONG ulCurrentSize=0;BYTESTREAM_s ByteStream;
 NETBUFFER_s(){ByteStream={data,data};}
 LONG CalcSize()const{return LONG(ByteStream.pbStreamEnd-ByteStream.pbStream);}
};
''']
fixture=r'''
static LONG g_lPacketBeginning[PACKET_BUFFER_SIZE],g_lPacketSequence[PACKET_BUFFER_SIZE],g_lPacketSize[PACKET_BUFFER_SIZE];
static INDEX_TYPE g_bPacketNum;
static LONG g_lCurrentPosition,g_lLastParsedSequence,g_lHighestReceivedSequence,g_lMissingPacketTicks;
static struct {BYTE abData[MAX_UDP_PACKET*PACKET_BUFFER_SIZE];LONG lMaxSize=sizeof(abData);} g_ReceivedPacketBuffer;
static NETBUFFER_s message,g_LocalBuffer;
static FILE*debugfile=nullptr;
static bool cl_showpacketloss=true,quit=false;
static Status status; static Status*StatusBar=&status;static void*SmallFont=nullptr;
static unsigned requested=0;
NETBUFFER_s* NETWORK_GetNetworkMessageBuffer(){return &message;}
void Printf(const char*,...){}
int CLIENT_GetConnectionState(){return CTS_ACTIVE;}
void CLIENT_QuitNetworkGame(const char*){quit=true;}
void CLIENTSTATISTICS_AddToMissingPacketsRequested(unsigned n){requested+=n;}
'''
helpers=r'''
void reset(){
 std::fill(g_lPacketSequence,g_lPacketSequence+PACKET_BUFFER_SIZE,-1);
 g_bPacketNum=g_lCurrentPosition=g_lMissingPacketTicks=0;
 g_lLastParsedSequence=g_lHighestReceivedSequence=-1;quit=false;requested=0;status=Status();
 g_LocalBuffer.ByteStream.pbStream=g_LocalBuffer.pbData;
}
bool receive(int seq,bool unreliable=false){
 auto&b=message.ByteStream;b.pbStream=message.pbData;
 b.WriteByte(unreliable?SVC_UNRELIABLEPACKET:SVC_HEADER);
 if(!unreliable)b.WriteLong(seq);
 b.WriteLong(seq^0x12345678);b.WriteByte(255);
 b.pbStreamEnd=b.pbStream;b.pbStream=message.pbData;
 return CLIENT_ReadPacketHeader(&b);
}
void drain(){
 while(CLIENT_GetNextPacket()){
  assert(message.ByteStream.ReadLong()==((g_lLastParsedSequence+1)^0x12345678));
  assert(message.ByteStream.ReadByte()==255);++g_lLastParsedSequence;
 }
}
std::vector<int> missing(){
 g_lMissingPacketTicks=0;g_LocalBuffer.ByteStream.pbStream=g_LocalBuffer.pbData;
 CLIENT_CheckForMissingPackets();std::vector<int> result;
 if(g_LocalBuffer.ByteStream.pbStream!=g_LocalBuffer.pbData){
  BYTESTREAM_s b={g_LocalBuffer.pbData,g_LocalBuffer.ByteStream.pbStream};assert(b.ReadByte()==CLC_MISSINGPACKET);
  int seq;while((seq=b.ReadLong())!=-1)result.push_back(seq);assert(b.pbStream==b.pbStreamEnd);
 }
 return result;
}
'''
for variant,source in [('baseline',old),('optimized',new)]:
    index_type=re.search(r'static\s+(BYTE|unsigned int)\s+g_bPacketNum\s*;',source).group(1)
    parts+=['namespace '+variant+' {',fixture.replace('INDEX_TYPE',index_type)]
    for signature in ('bool CLIENT_GetNextPacket(', 'bool CLIENT_ReadPacketHeader(', 'void CLIENT_CheckForMissingPackets('):
        parts.append(function(source,signature))
    parts += [helpers,'}']
parts.append(r'''
int main(){
 baseline::reset();optimized::reset();
 for(int i=1;i<=600;++i){baseline::receive(i);optimized::receive(i);}
 auto before=baseline::missing(),after=optimized::missing();
 assert(before.size()>1);
 if(after!=std::vector<int>{0}){std::printf("FAIL: gap needs %zu requests instead of 1 (byte index regression)\n",after.size());return 1;}
 baseline::receive(0);baseline::drain();optimized::receive(0);optimized::drain();
 assert(baseline::g_lLastParsedSequence==0);assert(optimized::g_lLastParsedSequence==600);
 assert(optimized::status.count==1 && optimized::status.text=="Client missed 1 packets.");
 // Many wraps with in-order data and duplicates; payloads must stay exact.
 optimized::reset();
 for(int i=0;i<10000;++i){optimized::receive(i);optimized::drain();optimized::receive(i);optimized::drain();assert(optimized::g_lLastParsedSequence==i);}
 assert(optimized::missing().empty());
 assert(optimized::receive(42,true));assert(optimized::message.ByteStream.ReadLong()==(42^0x12345678));
 // Small-loss/reordering cases retain identical request bytes, stats and cadence.
 std::mt19937 rng(874);
 for(int test=0;test<1000;++test){
  baseline::reset();optimized::reset();std::vector<int> seq;
  for(int i=0;i<150;++i)if(rng()%4)seq.push_back(i);
  std::shuffle(seq.begin(),seq.end(),rng);
  for(int n:seq){baseline::receive(n);optimized::receive(n);baseline::drain();optimized::drain();}
  assert(baseline::missing()==optimized::missing());
  assert(baseline::requested==optimized::requested);
  assert(baseline::g_lMissingPacketTicks==optimized::g_lMissingPacketTicks);
  assert(optimized::status.count==(optimized::requested?1u:0u));
 }
 // A filled recovery window still retains its original disconnect boundary.
 optimized::reset();optimized::g_lHighestReceivedSequence=PACKET_BUFFER_SIZE-1;
 optimized::missing();assert(optimized::quit);
 std::printf("PASS: 600-packet gap, 10000 ordered/duplicate packets, 1000 recovery traces, unreliable framing, and window boundary.\n");
 std::printf("Gap regression: original requested %zu packets; corrected requested %zu.\n",before.size(),after.size());
}
''')
(ROOT/'build/packet-recovery-test.cpp').write_text('\n'.join(parts))
