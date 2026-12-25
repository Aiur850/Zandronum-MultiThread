"""Differential checks for ACS counts and texture lookup against de550ff.

Run with Python from an x64 Visual Studio shell with clang-cl on PATH.
Pass --asan to check actor lifetimes and table bounds with AddressSanitizer.
"""
import argparse
from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build/tests/script-lookups"


def source(path, reference=False):
    if reference:
        return subprocess.check_output(["git", "show", "de550ff:src/" + path],
                                       cwd=ROOT).decode("latin1")
    return (ROOT / "src" / path).read_text(encoding="latin1")


def function(text, start):
    i = text.index(start)
    return text[i:text.index("\n}", i) + 2] + "\n"


def actors():
    thinkers = source("dthinker.cpp")
    start = thinkers.index("struct FActorMatches")
    end = thinkers.index("// The normal thinker lists", start)
    # A freshly restored regular thinker can bypass Remove().
    restore = function(thinkers, "void DThinker::SerializeAll(")
    assert "Thinkers[stat].AddTail(thinker);\n\t\t\t\t\t\tif (HaveActorMatches) ClearActorMatches();" in restore
    for method in ("DestroyAllThinkers", "DestroyMostThinkers"):
        assert "ClearActorMatches();" in function(thinkers, "void DThinker::" + method)
    count = "int DLevelScript::ThingCount ("
    return (COMMON + ACTORS + thinkers[start:end] +
            function(thinkers, "void DThinker::Remove()") +
            function(source("p_acs.cpp", True), count).replace("::ThingCount", "::Reference") +
            function(source("p_acs.cpp"), count) + EXERCISE)


COMMON = r"""
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

template<class T> struct TArray : std::vector<T> {
    int Push(T item) { this->push_back(item); return int(this->size()) - 1; }
    unsigned Size() const { return unsigned(this->size()); }
};
"""


ACTORS = r"""
#define countof(a) (sizeof(a)/sizeof(a[0]))
#define RUNTIME_CLASS(x) (&x##Class)
constexpr int STAT_FIRST_THINKING=2, MAX_STATNUM=5, OF_Sentinel=1;
constexpr int STFL_HIDDEN_INSTEAD_OF_DESTROYED=4;
struct PClass {
    struct Name { int n; int GetIndex() const {return n;} } TypeName;
    PClass *replacement=nullptr;
    bool item=false;
    void *ActorInfo=this;
    bool IsDescendantOf(const PClass *) const {return true;}
    PClass *GetReplacement() const {return replacement ? replacement : const_cast<PClass *>(this);}
    static PClass *FindClass(const char *s);
} AActorClass, AInventoryClass, types[5];
PClass *PClass::FindClass(const char *s){return &types[*s-'0'];}
const PClass *P_GetSpawnableType(int id){return &types[id-1];}
struct FBehavior {static const char *StaticLookupString(int id){return &"01234"[id];}};
struct AActor;
struct DThinker {
    DThinker *NextThinker=nullptr,*PrevThinker=nullptr;
    unsigned ObjectFlags=0;
    PClass *type=&AActorClass;
    const PClass *PeekClass() const {return type;}
    bool IsA(const PClass *t) const {return type==t;}
    bool IsKindOf(const PClass *t) const {return t==&AInventoryClass && type->item;}
    static void CollectExactActors(const PClass *, TArray<AActor *> &);
    void Remove();
};
static DThinker *NextToThink,*NextToPrefetch;
static const PClass *TeleportDestType;
namespace GC {void WriteBarrier(DThinker *, DThinker *) {}}
struct Player {bool bSpectating=false, bDeadSpectator=false;};
struct AActor : DThinker {
    int health=1, STFlags=0, Sector=0, tid=0;
    Player status, *player=nullptr;
};
struct AInventory : AActor {AActor *Owner=nullptr;};
struct List {
    DThinker head,*Sentinel=&head;
    List(){head.ObjectFlags=OF_Sentinel;head.NextThinker=head.PrevThinker=&head;}
    DThinker *GetHead(){return head.NextThinker==Sentinel ? nullptr : head.NextThinker;}
    void append(DThinker *p){
        p->PrevThinker=head.PrevThinker;
        p->NextThinker=Sentinel;
        head.PrevThinker->NextThinker=p;
        head.PrevThinker=p;
    }
} Thinkers[MAX_STATNUM+1],FreshThinkers[MAX_STATNUM+1];
struct Tags {
    bool SectorHasTags(int s){return s!=0;}
    bool SectorHasTag(int s,int tag){return s==tag && tag>0;}
} tagManager;
template<class T> struct TThinkerIterator {
    std::vector<T *> all;
    size_t i=0;
    TThinkerIterator(){
        for(int n=STAT_FIRST_THINKING;n<=MAX_STATNUM;n++)
            for(auto list:{&Thinkers[n], &FreshThinkers[n]})
                for(auto p=list->GetHead();p && p!=list->Sentinel;p=p->NextThinker)
                    all.push_back(static_cast<T *>(p));
    }
    T *Next(){return i<all.size() ? all[i++] : nullptr;}
};
struct FActorIterator : TThinkerIterator<AActor> {
    int tid;
    FActorIterator(int id):tid(id){}
    AActor *Next(){while(auto a=TThinkerIterator::Next()) if(a->tid==tid)return a;return nullptr;}
};
struct DLevelScript {
    int Reference(int,int,int,int);
    int ThingCount(int,int,int,int);
};
"""


EXERCISE = r"""
int main(){
    std::mt19937 rng(1124);
    DLevelScript script;
    for(int i=0;i<5;++i) types[i].TypeName.n=i ? i : 65; // 0 and 1 collide.
    types[2].replacement=&types[3];
    types[4].item=true;
    AInventory *pool[120]={};
    unsigned comparisons=0;
    for(int i=0;i<10000;++i){
        auto &a=pool[rng()%120];
        if(!a){
            a=new AInventory;
            FreshThinkers[2+rng()%4].append(a);
            a->type=&types[rng()%5];
        } else if(i%5==0){
            a->Remove();
            delete a;
            a=nullptr;
        } else if(i%3==0){
            a->Remove();
            Thinkers[rng()%6].append(a); // promotion, travel or stat change
        } else {
            a->health=int(rng()%3)-1;
            a->STFlags=rng()%8;
            a->status={bool(rng()%2), bool(rng()%2)};
            a->player=rng()%2 ? &a->status : nullptr;
            a->Owner=rng()%2 ? a : nullptr;
            a->Sector=rng()%4;
            a->tid=rng()%3;
        }
        if(i%97==0) ClearActorMatches();
        for(int k:{4,4,0,1,2,3,-1}){
            int tag=int(rng()%5)-1,tid=(i%8==0)?1:0;
            int number=i%2 ? k+1 : -1, name=i%2 ? -1 : k;
            assert(script.Reference(number,name,tid,tag)==script.ThingCount(number,name,tid,tag));
            ++comparisons;
        }
    }
    for(auto a:pool) if(a){a->Remove();delete a;}
    for(int i=0;i<5;++i) assert(script.ThingCount(-1,i,0,-1)==0);
    printf("%u actor counts matched\n",comparisons);
}
"""

def textures():
    header = source("textures/textures.h")
    bucket = header[header.index("struct TextureHash\n"):header.index("FTextureID DefaultTexture;")]
    code = COMMON + TEXTURES + bucket + "};\n"
    for name in ("FTextureID FTextureManager::AddTexture", "void FTextureManager::ReplaceTexture",
                 "FTextureID FTextureManager::CheckForTexture", "int FTextureManager::ListTextures"):
        code += function(source("textures/texturemanager.cpp"), name)
        if "::CheckForTexture" in name or "::ListTextures" in name:
            code += function(source("textures/texturemanager.cpp", True), name).replace(
                "FTextureManager::", "FTextureManager::Reference")
    return code + TEXTURE_TEST


TEXTURES = r"""
#include <cctype>
#include <string>
#ifdef _WIN32
#define stricmp _stricmp
#else
#include <strings.h>
#define stricmp strcasecmp
#endif
using BITFIELD=unsigned;
enum {TEXMAN_TryAny=1,TEXMAN_ReturnFirst=2,TEXMAN_AllowSkins=4,TEXMAN_Overridable=8};
// Force both bucket and full-key collisions, including distinct same-prefix names.
unsigned MakeKey(const char *s){return 1+1027*tolower((unsigned char)*s);}
struct FTextureID {
    int n;
    FTextureID(int i=-1):n(i){}
    int GetIndex() const {return n;}
    void SetInvalid(){n=-1;}
    bool operator==(const FTextureID &o)const{return n==o.n;}
};
struct FTexture {
    enum {TEX_Any,TEX_Null,TEX_FirstDefined,TEX_SkinGraphic,TEX_Override,TEX_Wall,TEX_MiscPatch,TEX_Flat};
    char Name[9]{};
    int UseType=0;
    bool bKeepAround=false;
    FTextureID id;
};
struct FTextureManager {
    FTextureManager(){memset(HashFirst,-1,sizeof(HashFirst));}
    FTextureID AddTexture(FTexture *);
    void ReplaceTexture(FTextureID,FTexture *,bool);
    FTextureID CheckForTexture(const char *,int,BITFIELD);
    FTextureID ReferenceCheckForTexture(const char *,int,BITFIELD);
    int ListTextures(const char *,TArray<FTextureID> &);
    int ReferenceListTextures(const char *,TArray<FTextureID> &);
"""

TEXTURE_TEST = r"""
int main(){
    FTextureManager mgr;
    FTexture entries[48],replacements[48];
    const char *names[]={"","-","ASH","ash","ASH1","Ash2","Ash34567","wood","wOod","X","Y","missing",nullptr};
    unsigned n=0;
    for(int i=0;i<48;i++){
        strcpy(entries[i].Name,names[i%11]);
        entries[i].UseType=1+i%7;
        auto id=mgr.AddTexture(&entries[i]);
        if(i%3==0) mgr.ReplaceTexture(id,&replacements[i],false);
        for(auto name:names){
            TArray<FTextureID> a,b;
            assert(mgr.ReferenceListTextures(name,a)==mgr.ListTextures(name,b));
            assert(a==b);
            for(int type=0;type<8;++type)
                for(int flags=0;flags<16;++flags){
                    assert(mgr.ReferenceCheckForTexture(name,type,flags)==mgr.CheckForTexture(name,type,flags));
                    ++n;
                }
        }
    }
    printf("%u texture results and ordered lists matched\n",n);
}
"""


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--asan", action="store_true")
    args = parser.parse_args()
    OUT.mkdir(exist_ok=True, parents=True)
    for test in (actors, textures):
        filename = test.__name__ + ".cpp"
        (OUT / filename).write_text(test(), encoding="latin1")
        command = ["clang-cl", "/nologo", "/std:c++latest", "/EHsc", "/O2", "/D_CRT_SECURE_NO_WARNINGS"]
        if args.asan:
            command += ["/fsanitize=address", "/Zi"]
        subprocess.run([*command, filename], cwd=OUT, check=True)
        subprocess.run([OUT / (test.__name__ + ".exe")], cwd=OUT, check=True)
