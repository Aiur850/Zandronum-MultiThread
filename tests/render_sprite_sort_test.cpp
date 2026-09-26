#include "../src/render_sprite_sort.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <random>

bool ascending;
int Compare(const void *a, const void *b)
{
    const auto &x = *static_cast<const RenderSpriteKey *>(a);
    const auto &y = *static_cast<const RenderSpriteKey *>(b);
    int res = x.depth - y.depth;
    if (res != 0) return -res;
    return ascending ? x.index - y.index : y.index - x.index;
}
int main()
{
    std::mt19937 random(91823);
    for (bool direction : {false, true})
        for (size_t size : {0u, 1u, 2u, 3u, 5u, 1024u, 4097u, 32768u})
            for (unsigned repeat = 0; repeat < 10; ++repeat)
            {
                ascending = direction;
                std::vector<RenderSpriteKey> keys;
                for (size_t i = 0; i < size; ++i)
                    keys.push_back({int(random()%65536)-32768, int(i), nullptr});
                std::shuffle(keys.begin(), keys.end(), random);
                auto serial = keys;
                if (size) qsort(serial.data(), size, sizeof(RenderSpriteKey), Compare);
                assert(SortRenderSprites(keys, direction));
                for (size_t i = 0; i < size; ++i)
                    assert(keys[i].depth == serial[i].depth && keys[i].index == serial[i].index);
            }
    std::vector<RenderSpriteKey> duplicates{{3,1,nullptr},{3,1,nullptr}};
    assert(!SortRenderSprites(duplicates, true));
    std::vector<RenderSpriteKey> overflow{{INT32_MIN,0,nullptr},{INT32_MAX,1,nullptr}};
    assert(!SortRenderSprites(overflow, false));
    std::cout << "sprite sorting equals original qsort in both compatibility modes; duplicate/overflow fallback passed\n";
}
