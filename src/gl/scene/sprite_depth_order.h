#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

// Only for batches in strictly increasing sprite index order. Equal depths
// retain that order (or its reverse for the legacy compatibility setting).
class SpriteDepthOrder
{
	struct Key
	{
		unsigned slot;
		uint32_t distance;
	};
	std::vector<Key> entries, scratch;
	uint32_t used = 0;

public:
	void Clear()
	{
		entries.clear();
		used = 0;
	}

	void Add(unsigned slot, int depth, int highest)
	{
		const uint32_t distance = uint32_t(highest) - uint32_t(depth);
		used |= distance;
		entries.push_back({slot, distance});
	}

	void Sort(bool ascendingIndex)
	{
		if (entries.size() < 2) return;
		if (!ascendingIndex) std::reverse(entries.begin(), entries.end());
		// Stable least-significant-byte passes, skipping unused high bytes.
		scratch.resize(entries.size());
		for (unsigned shift = 0; shift < 32 && (used >> shift); shift += 8)
		{
			unsigned offsets[256]{};
			auto digit = [shift](Key key) { return (key.distance >> shift) & 255u; };
			for (const auto key : entries) ++offsets[digit(key)];
			unsigned start = 0;
			for (auto &offset : offsets)
			{
				const unsigned count = offset;
				offset = start;
				start += count;
			}
			for (const auto key : entries) scratch[offsets[digit(key)]++] = key;
			entries.swap(scratch);
		}
	}

	template<class Depth>
	void RestoreAfter(unsigned model, unsigned count, bool ascendingIndex, int highest, Depth depth)
	{
		Clear();
		const int pivot = depth(model);
		for (unsigned slot = 0; slot < count; ++slot)
		{
			const int z = depth(slot);
			if (z < pivot || (z == pivot && (ascendingIndex ? slot > model : slot < model)))
				Add(slot, z, highest);
		}
		Sort(ascendingIndex);
	}

	size_t Size() const { return entries.size(); }
	unsigned operator[](size_t i) const { return entries[i].slot; }
};
