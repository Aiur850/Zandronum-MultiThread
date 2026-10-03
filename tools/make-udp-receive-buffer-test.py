"""Windows localhost burst test using extracted production socket allocation.

Deliberately leaves the receiver unread during a 512 KiB burst, like a render
stall. This measures local socket queue loss, not Internet loss or game FPS.
Generates build/udp-receive-buffer-test.cpp; compile with clang-cl and ws2_32.lib.
"""
from pathlib import Path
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
old=subprocess.check_output(['git','show','d4cf8fa:src/network.cpp'],cwd=ROOT).decode()
new=(ROOT/'src/network.cpp').read_text()
parts=[r'''
#define __WIN32__
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <cstring>
#include <vector>
void network_Error(const char*s){std::printf("%s\n",s);}
void DPrintf(const char*,...){}
#define Printf std::printf
''']
for variant,source in [('baseline',old),('optimized',new)]:
    parts+=['namespace '+variant+' {',function(source,'static SOCKET network_AllocateSocket( void )'),'}']
parts += [r'''
namespace fallback {
#define socket fake_socket
#define getsockopt fake_getsockopt
#define setsockopt fake_setsockopt
static int initialSize, queryResult, setResult, queries, sets, errors, requested;
static SOCKET allocated;
SOCKET socket(int,int,int) { return allocated; }
void network_Error(const char*) { ++errors; }
int getsockopt(SOCKET s,int level,int option,char* value,int* length) {
 assert(s==allocated && level==SOL_SOCKET && option==SO_RCVBUF && *length==sizeof(int));
 ++queries; memcpy(value,&initialSize,sizeof(int)); return queryResult;
}
int setsockopt(SOCKET s,int level,int option,const char* value,int length) {
 assert(s==allocated && level==SOL_SOCKET && option==SO_RCVBUF && length==sizeof(int));
 ++sets; memcpy(&requested,value,sizeof(int)); return setResult;
}
''',function(new,'static SOCKET network_AllocateSocket( void )'),r'''
#undef socket
#undef getsockopt
#undef setsockopt
void check() {
 constexpr int target=4*1024*1024;
 for(int size : {65536,target,2*target}) for(int query : {0,-1}) for(int set : {0,-1}) {
  initialSize=size; queryResult=query; setResult=set;
  queries=sets=errors=requested=0; allocated=SOCKET(123);
  assert(network_AllocateSocket()==allocated);
  assert(queries==1 && sets==(query==0 && size<target) && errors==0);
  if(sets) assert(requested==target);
 }
 queries=sets=errors=0;allocated=INVALID_SOCKET;
 assert(network_AllocateSocket()==INVALID_SOCKET);
 assert(queries==0 && sets==0 && errors==1);
 puts("PASS: 12 buffer/query/set combinations and failed socket creation.");
}
}
''']
parts.append(r'''
int burst(SOCKET receiver,const char*label){
 assert(receiver!=INVALID_SOCKET);
 sockaddr_in addr={};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 assert(bind(receiver,(sockaddr*)&addr,sizeof(addr))==0);
 int len=sizeof(addr);assert(getsockname(receiver,(sockaddr*)&addr,&len)==0);
 int size=0;len=sizeof(size);assert(getsockopt(receiver,SOL_SOCKET,SO_RCVBUF,(char*)&size,&len)==0);
 SOCKET sender=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);assert(sender!=INVALID_SOCKET);
 constexpr unsigned count=512;char payload[1024];
 for(unsigned i=0;i<count;++i){
  memset(payload,int(i&255),sizeof(payload));memcpy(payload,&i,sizeof(i));
  assert(sendto(sender,payload,sizeof(payload),0,(sockaddr*)&addr,sizeof(addr))==sizeof(payload));
 }
 Sleep(20);unsigned long on=1;assert(ioctlsocket(receiver,FIONBIO,&on)==0);
 std::vector<bool>seen(count,false);unsigned received=0;
 for(;;){
  int n=recv(receiver,payload,sizeof(payload),0);
  if(n==SOCKET_ERROR){assert(WSAGetLastError()==WSAEWOULDBLOCK);break;}
  assert(n==sizeof(payload));unsigned seq;memcpy(&seq,payload,sizeof(seq));assert(seq<count&&!seen[seq]);
  for(unsigned j=sizeof(seq);j<sizeof(payload);++j)assert((unsigned char)payload[j]==(seq&255));
  seen[seq]=true;++received;
 }
 closesocket(sender);closesocket(receiver);
 std::printf("%s: receive_buffer=%d bytes sent=%u received=%u lost=%u\n",label,size,count,received,count-received);
 return int(count-received);
}
int main(){
 fallback::check();
 WSADATA w;assert(WSAStartup(MAKEWORD(2,2),&w)==0);
 for(int i=0;i<3;++i){int before=burst(baseline::network_AllocateSocket(),"Before");int after=burst(optimized::network_AllocateSocket(),"After");assert(after==0);assert(after<=before);}
 WSACleanup();
}
''')
(ROOT/'build/udp-receive-buffer-test.cpp').write_text('\n'.join(parts))
