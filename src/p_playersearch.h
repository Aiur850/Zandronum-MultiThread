#pragma once
#include <cstdint>
#if defined(_M_X64) || defined(__x86_64__)
#include <emmintrin.h>
#endif

// Snapshot the 64 real slots, excluding the dummy at index 64. Refresh
// after each candidate so a callback can change who is in the game.
static inline std::uint64_t PlayerSearchMask(const bool *inGame)
{
#if defined(_M_X64) || defined(__x86_64__)
	static_assert(sizeof(bool) == 1);
	const auto empty = [inGame](int start) -> std::uint64_t {
		const auto bytes = _mm_loadu_si128(reinterpret_cast<const __m128i *>(inGame + start));
		return _mm_movemask_epi8(_mm_cmpeq_epi8(bytes, _mm_setzero_si128()));
	};
	return ~(empty(0) | (empty(16) << 16) | (empty(32) << 32) | (empty(48) << 48));
#else
	std::uint64_t occupied = 0;
	for (unsigned i = 0; i < 64; ++i)
		if (inGame[i]) occupied |= std::uint64_t{1} << i;
	return occupied;
#endif
}
