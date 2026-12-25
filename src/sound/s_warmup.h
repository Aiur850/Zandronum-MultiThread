// Map-local sound warmup. Only the game thread accesses Wads, the sound
// table, and this queue. The renderer owns asynchronous decoding.
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace
{
class SoundWarmup
{
	// At most 32 small hint files, even when cycling through many mod sets.
	static constexpr unsigned MaxHints = 768;
	static constexpr unsigned MaxPending = 12;
	static constexpr unsigned MaxEncoded = 256 * 1024;
	static constexpr unsigned MaxDecoded = 64 * 1024 * 1024;

	struct Hint
	{
		unsigned id, lump, size;
	};
	struct Pending
	{
		Hint hint{};
		std::unique_ptr<BYTE[]> bytes;
		SoundHandle sound{};
	};
	struct Ready
	{
		Hint hint;
		SoundHandle sound;
		unsigned bytes;
	};

	std::array<Pending, MaxPending> pending;
	std::vector<Ready> ready;
	std::vector<Hint> hints;
	std::vector<Hint> predicted;
	bool scanned = false;
	unsigned cursor = 0, queued = 0, decoding = 0, decoded = 0;
	uint64_t key = 0;
	FString directory, path;
	bool active = false, dirty = false;

	static uint64_t Hash(uint64_t seed, const char *str)
	{
		if (str)
			while (*str)
				seed = (seed ^ static_cast<unsigned char>(*str++)) * 1099511628211ULL;
		return (seed ^ 255) * 1099511628211ULL;
	}

	static bool Valid(const Hint &h)
	{
		if (h.id == 0 || h.id >= S_sfx.Size() || h.lump >= unsigned(Wads.GetNumLumps()) ||
			h.size < 35 || h.size > MaxEncoded)
			return false;
		const auto &s = S_sfx[h.id];
		return s.link == sfxinfo_t::NO_LINK && !s.bLoadRAW && !s.bRandomHeader &&
			!s.bPlayerReserve && s.lumpnum == int(h.lump) && s.lumpnum != sfx_empty &&
			Wads.LumpLength(s.lumpnum) == int(h.size);
	}

	bool Contains(unsigned id) const
	{
		for (const auto &h : hints)
			if (h.id == id) return true;
		return false;
	}

	void Save()
	{
		if (!dirty || !snd_asyncprecache || hints.empty()) return;
		CreatePath(directory);
		if (FILE *file = fopen(path.GetChars(), "wb"))
		{
			fwrite(&key, sizeof(key), 1, file);
			fwrite(hints.data(), sizeof(Hint), hints.size(), file);
			fclose(file);
		}
	}

public:
	static bool Vorbis(const BYTE *data, unsigned size)
	{
		return size >= 35 && !memcmp(data, "OggS", 4) && data[4] == 0 &&
			data[26] == 1 && !memcmp(data + 28, "\1vorbis", 7);
	}

	void Begin()
	{
		if (active || !snd_asyncprecache || !GSnd || GSnd->IsNull() || nosfx || nosound ||
			NETWORK_GetState() == NETSTATE_SERVER || !level.mapname[0])
			return;
		key = Hash(14695981039346656037ULL, level.mapname);
		for (int i = 0; i < Wads.GetNumWads(); ++i)
			key = Hash(key, Wads.GetWadName(i));
		key ^= uint64_t(S_sfx.Size()) << 32 | unsigned(Wads.GetNumLumps());
		directory = M_GetCachePath(false) + "/zandronum-sfx";
		path.Format("%s/map-%02u.bin", directory.GetChars(), unsigned(key % 32));
		active = true;
		if (FILE *file = fopen(path.GetChars(), "rb"))
		{
			uint64_t stored;
			Hint h;
			if (fread(&stored, sizeof(stored), 1, file) == 1 && stored == key)
			{
				for (unsigned i = 0; i < MaxHints && fread(&h, sizeof(h), 1, file) == 1; ++i)
					if (Valid(h) && !Contains(h.id)) hints.push_back(h);
			}
			fclose(file);
		}
		queued = unsigned(hints.size());
	}

	void End()
	{
		if (!active) return;
		// Release before freeing the OPENMEMORY buffers or closing the device.
		for (auto &p : pending)
		{
			if (p.sound.isValid()) GSnd->UnloadSound(p.sound);
			p = {};
		}
		for (auto &r : ready) GSnd->UnloadSound(r.sound);
		Save();
		hints.clear();
		predicted.clear();
		scanned = false;
		ready.clear();
		cursor = queued = decoding = decoded = 0;
		active = dirty = false;
	}

	void Learn(const sfxinfo_t *sfx, unsigned size)
	{
		if (!active || !snd_asyncprecache || hints.size() >= MaxHints ||
			!sfx->data.isValid() || sfx->bUsed || size > MaxEncoded)
			return;
		Hint h{ unsigned(sfx - &S_sfx[0]), unsigned(sfx->lumpnum), size };
		if (!Valid(h) || Contains(h.id)) return;
		const unsigned duration = GSnd->GetMSLength(sfx->data);
		if (!duration || duration > 15000) return;
		hints.push_back(h);
		dirty = true;
	}

	// Transfer ownership only when normal link resolution has selected this
	// exact entry. Never install an unrequested alias into the sound table.
	SoundHandle Take(const sfxinfo_t *sfx)
	{
		if (!active || !snd_asyncprecache || ready.empty()) return {};
		const unsigned id = unsigned(sfx - &S_sfx[0]);
		for (auto &r : ready)
		{
			if (r.hint.id == id && Valid(r.hint))
			{
				SoundHandle result = r.sound;
				decoded -= r.bytes;
				r = ready.back();
				ready.pop_back();
				return result;
			}
		}
		return {};
	}

	// Look ahead only once the map has a listener and its actors are present.
	// Only a normal load can promote a prediction into playback history.
	void PrepareMonsters()
	{
		if (!active || scanned || !snd_asyncprecache) return;
		scanned = true;
		if (queued == MaxHints) return;
		TArray<unsigned> ids;
		S_CollectMonsterSounds(ids, MaxHints - queued);
		for (unsigned i = 0; i < ids.Size(); ++i)
		{
			const unsigned id = ids[i];
			const auto &s = S_sfx[id];
			if (s.data.isValid() || Contains(id) || unsigned(s.lumpnum) >= unsigned(Wads.GetNumLumps())) continue;
			Hint h{id, unsigned(s.lumpnum), unsigned(Wads.LumpLength(s.lumpnum))};
			if (Valid(h)) predicted.push_back(h);
		}
	}

	void Pump()
	{
		if (!snd_asyncprecache)
		{
			End();
			return;
		}
		// A device reset discards all handles, including the speculative ones.
		if (!active && gamestate == GS_LEVEL) Begin();
		const auto total = queued + predicted.size();
		if (cursor == total && !decoding) return;
		unsigned started = 0;
		for (auto &p : pending)
		{
			if (p.sound.isValid())
			{
				unsigned bytes = 0;
				if (!GSnd->FinishSample(p.sound, bytes)) continue;
				--decoding;
				if (bytes && bytes <= MaxDecoded - decoded && Valid(p.hint) &&
					!S_sfx[p.hint.id].data.isValid())
				{
					ready.push_back({p.hint, p.sound, bytes});
					decoded += bytes;
				}
				else GSnd->UnloadSound(p.sound);
				p = {};
			}
			// Limit archive reads per update. Never wait for a worker in a tic.
			if (started >= 4 || decoded >= MaxDecoded) continue;
			while (cursor < total)
			{
				const auto h = cursor < queued ? hints[cursor] : predicted[cursor - queued];
				++cursor;
				if (!Valid(h) || S_sfx[h.id].data.isValid()) continue;
				++started;
				auto data = std::make_unique_for_overwrite<BYTE[]>(h.size);
				FWadLump lump = Wads.OpenLumpNum(h.lump);
				if (lump.Read(data.get(), h.size) == int(h.size) && Vorbis(data.get(), h.size))
				{
					p.sound = GSnd->BeginSample(data.get(), h.size);
					if (p.sound.isValid())
					{
						++decoding;
						p.hint = h;
						p.bytes = std::move(data);
					}
				}
				break;
			}
		}
	}
};
SoundWarmup Warmup;
}
