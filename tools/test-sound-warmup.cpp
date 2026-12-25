// Compile with assertions enabled. The fixture loads the real warmup queue
// against a deliberately slow sound renderer and a private scratch directory.
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using BYTE = unsigned char;
const auto owner = std::this_thread::get_id();
bool snd_asyncprecache = true, nosfx = false, nosound = false;
enum { GS_LEVEL = 1, NETSTATE_SERVER = 2 };
int gamestate = GS_LEVEL, network = 0, sfx_empty = 0;
int NETWORK_GetState() { return network; }
struct { const char *mapname = "MAP01"; } level;

struct FString : std::string
{
	using std::string::operator=;
	const char *GetChars() const { return c_str(); }
	void Format(const char *format, const char *dir, unsigned slot)
	{
		char buffer[1024];
		int length = snprintf(buffer, sizeof(buffer), format, dir, slot);
		assert(length > 0 && size_t(length) < sizeof(buffer));
		assign(buffer);
	}
};
fs::path scratch;
std::string M_GetCachePath(bool) { return scratch.string(); }
void CreatePath(const FString &dir) { fs::create_directories(dir.GetChars()); }

struct SoundHandle
{
	void *data;
	bool isValid() const { return data != nullptr; }
};
struct sfxinfo_t
{
	static constexpr int NO_LINK = -1;
	int lumpnum = 0, link = NO_LINK;
	bool bLoadRAW = false, bRandomHeader = false, bPlayerReserve = false, bUsed = false;
	SoundHandle data{};
};
struct Table : std::array<sfxinfo_t, 19>
{
	unsigned Size() const { return unsigned(size()); }
} S_sfx;
struct FWadLump
{
	unsigned id;
	int Read(BYTE *out, unsigned size)
	{
		assert(std::this_thread::get_id() == owner && size == 80);
		memset(out, 0, size);
		memcpy(out, "OggS", 4);
		out[26] = 1;
		memcpy(out + 28, "\1vorbis", 7);
		out[35] = BYTE(id);
		if (id == 5) out[0] = 'X'; // Content changed in the same slot.
		return id == 6 ? 0 : 80;
	}
};
struct Archive
{
	unsigned reads = 0;
	int GetNumLumps() const { return int(S_sfx.Size()); }
	int GetNumWads() const { return 1; }
	const char *GetWadName(int) const { return "fixture.pk3"; }
	int LumpLength(int) const { return 80; }
	FWadLump OpenLumpNum(unsigned id) { ++reads; return { id }; }
} Wads;
struct FakeRenderer
{
	struct Sample { const BYTE *source; unsigned id; };
	int outstanding = 0;
	bool busy = true;
	bool IsNull() const { return false; }
	unsigned GetMSLength(SoundHandle h) const { return h.data == &S_sfx[18] ? 15001 : 10637; }
	SoundHandle BeginSample(BYTE *data, unsigned bytes)
	{
		assert(std::this_thread::get_id() == owner && bytes == 80);
		if (data[35] == 7) return {};
		++outstanding;
		return { new Sample{data, data[35]} };
	}
	bool FinishSample(SoundHandle h, unsigned &bytes)
	{
		assert(std::this_thread::get_id() == owner);
		auto *s = static_cast<Sample *>(h.data);
		assert(s->source[35] == s->id);
		if (busy) return false;
		bytes = s->id == 8 ? 0 : s->id == 9 ? 64 * 1024 * 1024 + 1 : 4096;
		s->source = nullptr;
		return true;
	}
	void UnloadSound(SoundHandle h)
	{
		assert(std::this_thread::get_id() == owner);
		auto *s = static_cast<Sample *>(h.data);
		assert(!s->source || s->source[35] == s->id);
		delete s;
		assert(--outstanding >= 0);
	}
} renderer, *GSnd = &renderer;

template<class T> struct TArray : std::vector<T>
{
	unsigned Size() const { return unsigned(this->size()); }
};
unsigned scans = 0;
void S_CollectMonsterSounds(TArray<unsigned> &ids, unsigned limit)
{
	assert(std::this_thread::get_id() == owner && limit >= 3);
	++scans;
	ids.insert(ids.end(), {1, 4, 5});
}

#include "../src/sound/s_warmup.h"

int main(int argc, char **argv)
{
	assert(argc == 2);
	scratch = argv[1];
	assert(!fs::exists(scratch));
	for (unsigned i = 1; i < S_sfx.Size(); ++i) S_sfx[i].lumpnum = i;
	// A cold map can prepare sounds without learning unplayed predictions.
	level.mapname = "COLD";
	Warmup.Begin();
	Warmup.PrepareMonsters();
	Warmup.PrepareMonsters();
	Warmup.Pump();
	assert(scans == 1 && Wads.reads == 3 && renderer.outstanding == 2);
	assert(!Warmup.Take(&S_sfx[4]).isValid());
	renderer.busy = false;
	Warmup.Pump();
	auto prepared = Warmup.Take(&S_sfx[4]);
	assert(prepared.isValid() && !Warmup.Take(&S_sfx[4]).isValid());
	renderer.UnloadSound(prepared);
	Warmup.End();
	assert(!renderer.outstanding && !fs::exists(scratch));
	Wads.reads = 0;
	renderer.busy = true;
	level.mapname = "MAP01";
	Warmup.Begin();
	for (unsigned i = 1; i < S_sfx.Size(); ++i)
	{
		auto &s = S_sfx[i];
		s.data = { &s };
		Warmup.Learn(&s, 80);
		Warmup.Learn(&s, 80);
		s.data = {};
	}
	Warmup.Pump();
	assert(Wads.reads == 0);
	Warmup.End();
	auto hints = fs::directory_iterator(scratch / "zandronum-sfx")->path();
	assert(fs::file_size(hints) == 8 + 17 * 12);
	// Simulate a duplicate, a corrupt ID and an interrupted final record.
	FILE *file = fopen(hints.string().c_str(), "ab");
	assert(file);
	unsigned bad[] = { 1, 1, 80, ~0u, 1, 80, 123 };
	assert(fwrite(bad, sizeof(bad), 1, file) == 1);
	fclose(file);
	network = NETSTATE_SERVER;
	Warmup.Begin();
	Warmup.PrepareMonsters();
	assert(scans == 1);
	Warmup.Pump();
	Warmup.End();
	network = 0;
	level.mapname = "MAP02";
	Warmup.Begin();
	Warmup.Pump();
	Warmup.End();
	assert(!Wads.reads);
	level.mapname = "MAP01";
	Warmup.Begin();
	Warmup.PrepareMonsters(); // All predictions are already in the learned queue.
	assert(scans == 2);
	Warmup.Pump();
	assert(Wads.reads == 4 && renderer.outstanding == 4);
	assert(!Warmup.Take(&S_sfx[1]).isValid());
	S_sfx[1].data = { &S_sfx[1] }; // Synchronous request won the race.
	S_sfx[2].link = 1;
	for (int i = 0; i < 6; ++i) Warmup.Pump();
	assert(renderer.outstanding == 12);
	renderer.busy = false;
	for (int i = 0; i < 4; ++i) Warmup.Pump();
	assert(Wads.reads == 17);
	for (unsigned i : {1, 2, 5, 6, 7, 8, 9, 18}) assert(!Warmup.Take(&S_sfx[i]).isValid());
	S_sfx[3].bLoadRAW = true;
	assert(!Warmup.Take(&S_sfx[3]).isValid());
	auto used = Warmup.Take(&S_sfx[4]);
	assert(used.isValid() && !Warmup.Take(&S_sfx[4]).isValid());
	Warmup.End();
	assert(renderer.outstanding == 1);
	renderer.UnloadSound(used);
	renderer.busy = true;
	Warmup.Begin();
	Warmup.Pump();
	assert(renderer.outstanding > 0);
	snd_asyncprecache = false;
	Warmup.Pump();
	assert(!renderer.outstanding);
	snd_asyncprecache = true;
	Warmup.Pump();
	assert(renderer.outstanding > 0);
	Warmup.End();
	Warmup.End();
	assert(!renderer.outstanding);
	puts("Sound warmup checks passed");
}
