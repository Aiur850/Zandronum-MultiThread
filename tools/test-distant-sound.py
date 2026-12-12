"""Exercise the actual distant sound decision with a fake listener, mixer and sequence list.

Run from a VS x64 environment with clang-cl on PATH. The test uses the same
approach as make-sound-query-test.py and leaves all generated files in build/.
"""
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
source = (root / 'src/s_sound.cpp').read_text(encoding='latin1')
start = source.index('static bool S_CanSkipDistantSound(')
body = source[start:source.index('\n}', start) + 2]
out = root / 'build/tests/distant-sound'
out.mkdir(parents=True, exist_ok=True)
fixture = r'''
#include <cassert>
#include <initializer_list>
#include <limits>

enum { CHAN_BODY = 4, CHAN_UI = 32, CHAN_NOPAUSE = 64, CHAN_AREA = 128, CHAN_LOOP = 256 };
enum { ROLLOFF_Doom, ROLLOFF_Linear, ROLLOFF_Log, ROLLOFF_Custom };
enum { COMPATF_MAGICSILENCE = 1 };
int i_compatflags, consoleplayer;
bool snd_playdistant;
struct AActor { bool player = false; };
struct Player { AActor *camera; } players[1];
struct sfxinfo_t { bool bSingular = false; unsigned data = 1000; };
struct SoundListener { bool valid = true; float position = 0; };
struct FVector3 {
    float x;
    FVector3 operator-(float v) const { return {x - v}; }
    float LengthSquared() const { return x * x; }
};
struct FRolloffInfo { int RolloffType; float MinDistance, MaxDistance; };
struct Mixer {
    unsigned calls = 0;
    unsigned GetMSLength(unsigned length) { ++calls; return length; }
} mixer, *GSnd = &mixer;
struct DSeqNode {
    AActor *actor;
    DSeqNode *next;
    static inline DSeqNode *head;
    static DSeqNode *FirstSequence() { return head; }
    DSeqNode *NextSequence() { return next; }
    void *Source() { return actor; }
};
'''
tests = r'''
int main()
{
    AActor actor, other;
    sfxinfo_t sound;
    SoundListener listener;
    FRolloffInfo rolloff {ROLLOFF_Doom, 100, 1000};
    auto skip = [&](float x = 1257, float scale = 1, int flags = 0, int seen = 0, int channel = CHAN_BODY) {
        return S_CanSkipDistantSound(&actor, &sound, listener, {x}, rolloff, scale, channel, flags, seen);
    };
    assert(!skip(1000) && !skip(1256) && !skip(756, 2));
    assert(!skip(2256, .5f) && !skip(std::numeric_limits<float>::quiet_NaN()));
    assert(!skip(1257, 1, 0, 1 << CHAN_BODY));
    for (auto flag : {CHAN_LOOP, CHAN_AREA, CHAN_UI, CHAN_NOPAUSE}) assert(!skip(1257, 1, flag));
    listener.valid = false; assert(!skip()); listener.valid = true;
    players[0].camera = &actor; assert(!skip()); players[0].camera = &other;
    actor.player = true; assert(!skip()); actor.player = false;
    sound.bSingular = true; assert(!skip()); sound.bSingular = false;
    snd_playdistant = true; assert(!skip()); snd_playdistant = false;
    rolloff.RolloffType = ROLLOFF_Log; assert(!skip());
    assert(mixer.calls == 0);
    for (auto type : {ROLLOFF_Linear, ROLLOFF_Doom, ROLLOFF_Custom}) {
        rolloff.RolloffType = type;
        assert(skip() && skip(757, 2) && skip(2257, .5f));
    }
    rolloff.MinDistance = 1000; assert(!skip()); rolloff.MinDistance = 100;
    sound.data = 1001; assert(!skip());
    sound.data = 0; assert(!skip());
    sound.data = 1; assert(skip());
    DSeqNode second{&actor, nullptr}, first{&other, &second};
    DSeqNode::head = &first;
    assert(!skip());
    i_compatflags = COMPATF_MAGICSILENCE;
    assert(!skip(1257, 1, 0, 0, 1));
    first.next = nullptr; assert(skip());
}
'''
cpp = out / 'test.cpp'
cpp.write_text(fixture + body + tests, encoding='ascii')
compiler = sys.argv[1] if len(sys.argv) > 1 else 'clang-cl'
subprocess.run([compiler, '/nologo', '/std:c++latest', '/O2', '/EHsc', cpp.name], cwd=out, check=True)
subprocess.run([out / 'test.exe'], cwd=out, check=True)
print('Distant sound checks passed')
