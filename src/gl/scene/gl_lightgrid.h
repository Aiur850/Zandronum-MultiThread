#ifndef GL_LIGHTGRID_H
#define GL_LIGHTGRID_H

#include <cstdint>
#include <vector>
#include <unordered_map>
#include <cmath>

// Conservative broad phase. The caller evaluates the original light equation.
// Preserve insertion order, including oversized lights, for identical sums.
template<class T> class FOrderedLightGrid
{
public:
	struct Entry { unsigned order; T value; };
	typedef std::vector<Entry> List;
	std::unordered_map<unsigned, List> cells;
	List large;
	unsigned count = 0;

	static unsigned Cell(int32_t x, int32_t y)
	{
		return (uint32_t(x) >> 24) | ((uint32_t(y) >> 24) << 8);
	}

	void Add(T value, int32_t x, int32_t y, float radius)
	{
		Entry entry = { count++, value };
		if (!(radius > 0 && radius <= 512))
		{
			large.push_back(entry);
			return;
		}
		// Pad for conversion/length rounding. Unsigned arithmetic preserves
		// fixed-point wrap at the engine's coordinate limits.
		const uint32_t reach = uint32_t(std::ceil(double(radius) * 65536.0)) + 64;
		const unsigned x0 = (uint32_t(x) - reach) >> 24;
		const unsigned y0 = (uint32_t(y) - reach) >> 24;
		const unsigned nx = (((uint32_t(x) + reach) >> 24) - x0) & 255;
		const unsigned ny = (((uint32_t(y) + reach) >> 24) - y0) & 255;
		for (unsigned iy = 0; iy <= ny; ++iy)
			for (unsigned ix = 0; ix <= nx; ++ix)
				cells[((x0 + ix) & 255) | (((y0 + iy) & 255) << 8)].push_back(entry);
	}

	const List *Find(int32_t x, int32_t y) const
	{
		auto found = cells.find(Cell(x, y));
		return found == cells.end() ? nullptr : &found->second;
	}
};

// Cached pointers live for one synchronous view, including its portals.
// Camera textures, save pictures and subsequent frames get fresh caches.
class FScopedSpriteLightCache
{
	bool previous;
public:
	FScopedSpriteLightCache();
	~FScopedSpriteLightCache();
	FScopedSpriteLightCache(const FScopedSpriteLightCache &) = delete;
	FScopedSpriteLightCache &operator=(const FScopedSpriteLightCache &) = delete;
};

#endif
