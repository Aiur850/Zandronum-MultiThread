#pragma once
#include "render_workers.h"
#include <cstdint>
#include <limits>

struct RenderSpriteKey
{
    int depth, index;
    void *node;
};

// Nodes are opaque identities here: workers never touch renderer/actor data.
// Return false for duplicate keys or ranges where the legacy subtraction can
// overflow. The owner then applies the untouched original qsort to its list.
inline bool SortRenderSprites(std::vector<RenderSpriteKey> &keys, bool ascendingIndex)
{
    if (keys.size() < 2) return true;
    int minDepth = keys[0].depth, maxDepth = minDepth;
    int minIndex = keys[0].index, maxIndex = minIndex;
    for (const auto &key : keys)
    {
        minDepth = std::min(minDepth, key.depth); maxDepth = std::max(maxDepth, key.depth);
        minIndex = std::min(minIndex, key.index); maxIndex = std::max(maxIndex, key.index);
    }
    if (int64_t(maxDepth) - minDepth > std::numeric_limits<int>::max() ||
        int64_t(maxIndex) - minIndex > std::numeric_limits<int>::max()) return false;
    const auto less = [ascendingIndex](const RenderSpriteKey &a, const RenderSpriteKey &b)
    {
        if (a.depth != b.depth) return a.depth > b.depth;
        return ascendingIndex ? a.index < b.index : a.index > b.index;
    };
    const size_t chunk = (keys.size() + 3) / 4;
    GetRenderWorkers().Run(4, [&](size_t group)
    {
        const size_t first = std::min(keys.size(), group * chunk);
        const size_t last = std::min(keys.size(), first + chunk);
        std::sort(keys.begin() + first, keys.begin() + last, less);
    });
    // Merging on the owner avoids launching tiny follow-up batches.
    const size_t middle = std::min(keys.size(), 2 * chunk);
    std::inplace_merge(keys.begin(), keys.begin() + chunk, keys.begin() + middle, less);
    std::inplace_merge(keys.begin() + middle, keys.begin() + std::min(keys.size(), 3 * chunk), keys.end(), less);
    std::inplace_merge(keys.begin(), keys.begin() + middle, keys.end(), less);
    for (size_t i = 1; i < keys.size(); ++i)
        if (keys[i-1].depth == keys[i].depth && keys[i-1].index == keys[i].index) return false;
    return true;
}
