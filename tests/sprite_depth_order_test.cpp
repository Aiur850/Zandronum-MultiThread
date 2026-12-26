#include "../src/gl/scene/sprite_depth_order.h"

#include <cassert>
#include <climits>
#include <iostream>
#include <numeric>
#include <random>

int main()
{
	SpriteDepthOrder order;
	std::mt19937 random(5616);
	for (const unsigned count : {0u, 1u, 3u, 255u, 1024u, 15498u, 33396u})
	for (const unsigned mask : {0u, 1u, 255u, 65535u, 16777215u, 2147483647u})
	for (const bool ascending : {false, true})
	{
		std::vector<int> depth(count);
		int high = INT_MIN;
		for (auto &z : depth)
		{
			z = int(random() & mask) - int(mask / 2);
			high = std::max(high, z);
		}
		std::vector<unsigned> serial(count);
		std::iota(serial.begin(), serial.end(), 0);
		std::sort(serial.begin(), serial.end(), [&](unsigned a, unsigned b)
		{
			return depth[a] == depth[b] ? (ascending ? a < b : a > b) : depth[a] > depth[b];
		});

		// The model can be surrounded by culled entries with the same depth.
		std::vector<bool> visible(count);
		const unsigned model = count / 2;
		order.Clear();
		for (unsigned i = 0; i < count; ++i)
		{
			visible[i] = i == model || random() % 3 == 0;
			if (visible[i]) order.Add(i, depth[i], high);
		}
		order.Sort(ascending);
		size_t j = 0;
		for (auto i : serial)
			if (visible[i])
			{
				assert(j < order.Size() && order[j] == i);
				++j;
			}
		assert(j == order.Size());

		if (!count) continue;
		order.RestoreAfter(model, count, ascending, high, [&](unsigned i) { return depth[i]; });
		const auto next = std::find(serial.begin(), serial.end(), model) + 1;
		assert(order.Size() == serial.end() - next);
		for (size_t k = 0; k < order.Size(); ++k) assert(order[k] == next[k]);
	}
	std::cout << "Stable sprite ordering and projection recovery passed in both compatibility modes.\n";
}
