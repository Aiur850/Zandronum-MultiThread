// Replay identical draws through both player-search completion algorithms.
#include <array>
#include <cstdint>
#include <cstdio>
#include <chrono>
#include <vector>
#include <cstdlib>
struct Result { unsigned draws, visits, found; uint64_t order; bool operator==(const Result&) const = default; };
template<bool Counter> Result run(const std::vector<unsigned>& draws, uint64_t eligible) {
 bool searched[64]{}; bool done=false;unsigned remaining=64;Result r{};
 for(unsigned n:draws) {
  if(Counter ? remaining==0 : done)break;
  ++r.draws;if(searched[n])continue;searched[n]=true;
  if constexpr(Counter)--remaining;
  else {done=true;for(unsigned i=0;i<64;++i)if(!searched[i]){done=false;break;}}
  ++r.visits;r.order=(r.order^n)*1099511628211ULL;
  if(eligible&(uint64_t(1)<<n)){r.found=n+1;break;}
 }
 return r;
}
int main(){
 uint64_t seed=42;auto rand=[&](){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;};
 std::vector<std::vector<unsigned>> sequences(10000);
 for(auto& v:sequences){for(int i=0;i<1200;++i)v.push_back(rand()%64);for(unsigned i=0;i<64;++i)v.push_back(i);}
 unsigned checks=0;for(auto&v:sequences)for(unsigned n=0;n<67;++n){uint64_t mask=n<64?uint64_t(1)<<n:n==64?0:n==65?~uint64_t(0):rand();if(!(run<true>(v,mask)==run<false>(v,mask)))return 1;++checks;}
 uint64_t sum=0;for(unsigned mode=0;mode<2;++mode){auto start=std::chrono::steady_clock::now();for(int repeat=0;repeat<20;++repeat)for(auto&v:sequences){auto r=mode?run<true>(v,0):run<false>(v,0);sum+=r.order;}printf("%s ms=%.3f\n",mode?"counter":"scan",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
 printf("equivalence_checks=%u checksum=%llu\n",checks,(unsigned long long)sum);
}
