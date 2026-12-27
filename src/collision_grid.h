// Conservative line bounds for the common, small blockmap query. The
// original iterator remains authoritative for any possible intersection.
#pragma once

#include <cstdint>
#include <vector>
#include "m_bbox.h"
#include "p_local.h"

bool P_MoveFastRun(AActor *a, fixed_t dx, fixed_t dy, fixed_t dz, int steps);
bool P_MoveOpenMissile(AActor *a, fixed_t dx, fixed_t dy, int steps);
bool P_MoveUnblockedMissile(AActor *a, fixed_t x, fixed_t y);
bool P_MoveNonInteractive(AActor *a);
void P_PrepareMoves();
void P_ClearMoves();
void P_BuildSightGrid();
void P_ClearSightGrid();

namespace CollisionCandidates
{
	// A read-only rejection pass can visit the block in any order. Keep
	// live pointers only, since flags and radii can change without a relink.
	struct Candidate
	{
		AActor *actor;
		FBlockNode *node;
	};
	using Bucket = std::vector<Candidate>;
	extern Bucket *actors;

	inline void Link(FBlockNode *node)
	{
		auto &bucket = actors[node->BlockIndex];
		node->candidateIndex = unsigned(bucket.size());
		bucket.push_back({node->Me, node});
	}

	inline void Unlink(FBlockNode *node)
	{
		auto &bucket = actors[node->BlockIndex];
		auto &last = bucket.back();
		last.node->candidateIndex = node->candidateIndex;
		bucket[node->candidateIndex] = last;
		bucket.pop_back();
	}
}

namespace CollisionGrid
{
	using Mask = std::uint64_t;
	extern Mask *cells;

	void Build();
	void Clear();

	inline Mask Rectangle(unsigned left, unsigned bottom, unsigned right, unsigned top)
	{
		const Mask columns = Mask(0x0101010101010101ULL) * ((2u << right) - (1u << left));
		return columns & (~Mask(0) << (8 * bottom)) & (~Mask(0) >> (8 * (7 - top)));
	}

	inline bool MayCross(const FBoundingBox &box)
	{
		if (!cells) return true;
		const unsigned left = unsigned(box.Left()) - unsigned(bmaporgx);
		const unsigned bottom = unsigned(box.Bottom()) - unsigned(bmaporgy);
		const unsigned right = unsigned(box.Right()) - unsigned(bmaporgx);
		const unsigned top = unsigned(box.Top()) - unsigned(bmaporgy);
		const unsigned x0 = left >> MAPBLOCKSHIFT, x1 = right >> MAPBLOCKSHIFT;
		const unsigned y0 = bottom >> MAPBLOCKSHIFT, y1 = top >> MAPBLOCKSHIFT;
		if (x1 >= unsigned(bmapwidth) || y1 >= unsigned(bmapheight) ||
			x1 - x0 > 1 || y1 - y0 > 1 || box.Left() > box.Right() || box.Bottom() > box.Top())
			return true;

		constexpr int shift = MAPBLOCKSHIFT - 3;
		for (unsigned y = y0; y <= y1; ++y)
		{
			for (unsigned x = x0; x <= x1; ++x)
			{
				const Mask occupied = cells[y*bmapwidth+x];
				if (occupied && (occupied & Rectangle(x == x0 ? (left >> shift) & 7 : 0,
					y == y0 ? (bottom >> shift) & 7 : 0, x == x1 ? (right >> shift) & 7 : 7,
					y == y1 ? (top >> shift) & 7 : 7)))
					return true;
			}
		}
		return false;
	}
}
