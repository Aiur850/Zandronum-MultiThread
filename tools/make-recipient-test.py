"""Extract both production iterators for differential tests and a focused benchmark."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
old = subprocess.check_output(['git', 'show', '209cda6:src/network/netcommand.cpp'], cwd=root).decode()
new = (root / 'src/network/netcommand.cpp').read_text()
header = (root / 'src/network/netcommand.h').read_text()
declaration = header[header.index('class ClientIterator {'):header.index('/**', header.index('class ClientIterator {'))]

def implementation(text, name):
    begin = text.index('ClientIterator::ClientIterator')
    end = text.index('NetCommand::NetCommand', begin)
    return 'namespace ' + name + ' {\n' + declaration + text[begin:end] + '\n}\n'

code = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>
using ULONG = unsigned long;
using ServerCommandFlags = unsigned int;
constexpr ULONG MAXPLAYERS = 64;
constexpr unsigned SVCF_SKIPTHISCLIENT=1, SVCF_ONLYTHISCLIENT=2,
    SVCF_ONLY_CONNECTIONTYPE_0=4, SVCF_ONLY_CONNECTIONTYPE_1=8,
    SVCF_SKIP_CLIENTS_WITHOUT_FULLUPDATE=16;
constexpr int CLS_SPAWNED_BUT_NEEDS_AUTHENTICATION=3, GS_LEVEL=1;
bool playeringame[MAXPLAYERS];
struct UserInfo { int type; int GetConnectionType() const { return type; } };
struct Player { UserInfo userinfo; bool pSkullBot; } players[MAXPLAYERS];
struct Client { int State; } clients[MAXPLAYERS];
int gamestate;
uint64_t validityChecks;
#ifdef _MSC_VER
#define NOINLINE __declspec(noinline)
#else
#define NOINLINE __attribute__((noinline))
#endif
NOINLINE bool SERVER_IsValidClient(ULONG i) {
    ++validityChecks;
    return i<MAXPLAYERS && playeringame[i] && !players[i].pSkullBot;
}
Client* SERVER_GetClient(ULONG i) { assert(i<MAXPLAYERS); return &clients[i]; }
'''
code += implementation(old, 'Baseline') + implementation(new, 'Candidate')
code += r'''
void change(std::mt19937& rng, unsigned i) {
    playeringame[i] = rng()%2;
    players[i] = {{int(rng()%3)}, bool(rng()%4==0)};
    clients[i].State = int(rng()%5);
}
template<class Iterator>
std::vector<ULONG> trace(unsigned seed, ULONG extra, unsigned flags, bool mutate) {
    std::mt19937 rng(seed);
    gamestate = rng()%3;
    for(unsigned i=0;i<MAXPLAYERS;++i) change(rng,i);
    std::vector<ULONG> recipients;
    for(Iterator it(extra,flags);it.notAtEnd();++it) {
        recipients.push_back(*it);
        assert(recipients.size()<5000);
        if(mutate) {
            for(unsigned j=0;j<4;++j) change(rng,rng()%MAXPLAYERS);
            gamestate = rng()%3;
            // Nested sends must not alter the outer iterator's position.
            for(Iterator nested(*it,SVCF_ONLYTHISCLIENT);nested.notAtEnd();++nested)
                recipients.push_back(1000+*nested);
            for(Iterator nested(MAXPLAYERS,0);nested.notAtEnd();++nested)
                recipients.push_back(2000+*nested);
        }
    }
    return recipients;
}
template<class Iterator>
void bench(const char* name, unsigned count, bool targeted) {
    std::fill_n(playeringame,MAXPLAYERS,false);
    for(unsigned i=0;i<count;++i) playeringame[i*MAXPLAYERS/count]=true;
    for(unsigned i=0;i<MAXPLAYERS;++i) { players[i]={{0},false};clients[i].State=0; }
    gamestate=GS_LEVEL;
    validityChecks=0;
    uint64_t checksum=0;
    auto begin=std::chrono::steady_clock::now();
    for(unsigned repeat=0;repeat<500000;++repeat)
        for(Iterator it(targeted?0:MAXPLAYERS,targeted?SVCF_ONLYTHISCLIENT:0);it.notAtEnd();++it)
            checksum+=*it+1;
    auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();
    printf("%s clients=%u targeted=%u ns_per_command=%.2f validity_checks=%llu checksum=%llu\n",
        name,count,targeted,ns/500000.0,(unsigned long long)validityChecks,(unsigned long long)checksum);
}
int main() {
    unsigned cases=0;
    for(unsigned flags=0;flags<32;++flags)
        for(ULONG extra=0;extra<=MAXPLAYERS+1;++extra)
            for(unsigned seed=0;seed<32;++seed)
                for(bool mutate:{false,true}) {
                    assert(trace<Baseline::ClientIterator>(seed,extra,flags,mutate)==
                           trace<Candidate::ClientIterator>(seed,extra,flags,mutate));
                    ++cases;
                }
    assert(trace<Baseline::ClientIterator>(1,ULONG(-1),2,true)==
           trace<Candidate::ClientIterator>(1,ULONG(-1),2,true));
    // Exhaust empty/full occupancy, bots, types, auth states and invalid targets.
    for(bool occupied:{false,true}) for(bool bot:{false,true})
    for(int type=0;type<3;++type) for(int state:{0,3}) for(int game:{0,1})
    for(unsigned flags=0;flags<32;++flags) for(ULONG extra:{0UL,63UL,64UL,65UL,ULONG(-1)}) {
        std::fill_n(playeringame,MAXPLAYERS,occupied);
        for(unsigned i=0;i<MAXPLAYERS;++i) { players[i]={{type},bot}; clients[i].State=state; }
        gamestate=game;
        std::vector<ULONG> a,b;
        for(Baseline::ClientIterator it(extra,flags);it.notAtEnd();++it) a.push_back(*it);
        for(Candidate::ClientIterator it(extra,flags);it.notAtEnd();++it) b.push_back(*it);
        assert(a==b); ++cases;
    }
    printf("PASS %u recipient-order scenarios plus maximum target\n",cases);
    for(unsigned trial=0;trial<3;++trial)
        for(unsigned count:{0,1,8,32,64}) for(bool targeted:{false,true}) {
            bench<Baseline::ClientIterator>("baseline",count,targeted);
            bench<Candidate::ClientIterator>("candidate",count,targeted);
        }
}
'''
destination = root / 'build/tests/recipient-test.cpp'
destination.parent.mkdir(parents=True, exist_ok=True)
destination.write_text(code)
print(destination)
