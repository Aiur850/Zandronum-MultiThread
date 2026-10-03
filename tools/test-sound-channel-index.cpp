// Native tests of the production index; run with assertions enabled.
#include "../src/sound/s_channelindex.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <random>
#include <vector>

struct Channel
{
	Channel *Next = nullptr, **Prev = nullptr;
	Channel *SoundNext = nullptr, **SoundPrev = nullptr;
	uint64_t ChannelOrder = 0;
	unsigned key = 0, sound = 0, entity = 0;
	bool active = false, evicted = false;
};
using Index = TOrderedSoundChannels<unsigned, Channel, &Channel::Next, &Channel::Prev>;
using SoundIndex = TOrderedSoundChannels<unsigned, Channel, &Channel::SoundNext, &Channel::SoundPrev>;

int main()
{
	Index actors;
	SoundIndex sounds;
	std::vector<Channel> nodes(2048);
	std::mt19937 rng(12345);
	uint64_t order = 0, checks = 0;
	for (unsigned step = 0; step < 100000; ++step)
	{
		auto &c = nodes[rng() % nodes.size()];
		if (c.active)
		{
			actors.Remove(c.key, &c);
			sounds.Remove(c.sound, &c);
			// Half the removals rekey a live channel: preserve global order.
			c.active = (rng() & 1) != 0;
		}
		else { c.active = true; c.ChannelOrder = ++order; }
		if (c.active)
		{
			c.key = rng() % 513; // forces rehashing, empty buckets and key zero
			c.sound = rng() % 31;
			c.entity = rng() % 8;
			c.evicted = (rng() & 1) != 0;
			actors.Add(c.key, &c);
			sounds.Add(c.sound, &c);
		}
		if (step % 100 == 0)
		{
			std::vector<Channel *> global;
			for (auto &n : nodes) if (n.active) global.push_back(&n);
			std::sort(global.begin(), global.end(), [](auto a, auto b) { return a->ChannelOrder > b->ChannelOrder; });
			for (unsigned key = 0; key < 514; ++key)
			{
				auto found = actors.First(key);
				for (auto g : global) if (g->key == key)
				{
					assert(found == g);
					assert(*found->Prev == found);
					found = found->Next;
					++checks;
				}
				assert(found == nullptr);
			}
			for (unsigned sound = 0; sound < 32; ++sound)
			{
				auto found = sounds.First(sound);
				for (auto g : global) if (g->sound == sound)
				{
					assert(found == g && *found->SoundPrev == found);
					found = found->SoundNext;
					++checks;
				}
				assert(found == nullptr);
			}
		}
	}
	for (auto &c : nodes) if (c.active) { actors.Remove(c.key, &c); sounds.Remove(c.sound, &c); }
	for (unsigned key = 0; key < 514; ++key) assert(actors.First(key) == nullptr);
	// Large newest-first insertion and removal must not recurse.
	std::vector<Channel> large(200000);
	for (auto &c : large) { c.ChannelOrder = ++order; actors.Add(0, &c); }
	for (size_t i = large.size(); i-- != 0;) { assert(actors.First(0) == &large[i]); actors.Remove(0, &large[i]); }
	assert(actors.First(0) == nullptr);
	printf("PASS: 100000 lifecycle operations, %llu ordered comparisons, 200000-channel list\n", (unsigned long long)checks);
	// Isolated same-result lookup comparison; not an in-game FPS prediction.
	std::vector<Channel> bench(20000);
	for (unsigned i = 0; i < bench.size(); ++i) { auto &c = bench[i]; c.key = i % 10000; c.ChannelOrder = ++order; actors.Add(c.key, &c); }
	uint64_t sums[2] = {};
	double times[2];
	for (unsigned mode = 0; mode < 2; ++mode)
	{
		auto start = std::chrono::steady_clock::now();
		for (unsigned query = 0; query < 100000; ++query)
		{
			unsigned key = query % 12000;
			Channel *found = nullptr;
			if (mode) found = actors.First(key);
			else for (size_t i = bench.size(); i-- != 0;) if (bench[i].key == key) { found = &bench[i]; break; }
			if (found) sums[mode] += found->ChannelOrder;
		}
		times[mode] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	}
	assert(sums[0] == sums[1]);
	printf("LOOKUP reference_ms=%.3f indexed_ms=%.3f checksum=%llu\n", times[0], times[1], (unsigned long long)sums[0]);
}
