#pragma once

#include "r_utility.h"
#include <vector>

// Each cell stores the deepest BSP child shared by every point in the
// cell. Children use the engine's existing low-bit tag for subsectors.
class FPointGrid
{
public:
	void Build(node_t *nodes, int count);
	subsector_t *Find(fixed_t x, fixed_t y, node_t *nodes, int count, subsector_t *single) const
	{
		if (count == 0)
			return single;

		node_t *node = nodes + count - 1;
		const unsigned col = (unsigned(x) - unsigned(originX)) >> Shift;
		const unsigned row = (unsigned(y) - unsigned(originY)) >> Shift;
		if (col < width && row < height)
			node = starts[row * width + col];

		while (!(size_t(node) & 1))
			node = static_cast<node_t *>(node->children[R_PointOnSide(x, y, node)]);
		return reinterpret_cast<subsector_t *>(reinterpret_cast<BYTE *>(node) - 1);
	}

private:
	static constexpr int Shift = FRACBITS + 6;
	fixed_t originX = 0, originY = 0;
	unsigned width = 0, height = 0;
	std::vector<node_t *> starts;
};

extern FPointGrid GamePointGrid, RenderPointGrid;
