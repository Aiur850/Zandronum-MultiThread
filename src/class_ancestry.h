#ifndef CLASS_ANCESTRY_H
#define CLASS_ANCESTRY_H

#include <cstdint>
#include <limits>
#include <vector>

namespace ClassAncestry
{
struct Range
{
    uint32_t first = 0, end = 0;
    bool Contains(const Range &other) const
    {
        return other.first - first < end - first;
    }
};

// Parents are registry positions, with -1 denoting a root. Publish only after success.
inline bool Build(const std::vector<int> &parents, std::vector<Range> &result)
{
    result.clear();
    const size_t count = parents.size();
    if (count >= static_cast<size_t>((std::numeric_limits<int>::max)())) return false;
    std::vector<std::vector<size_t>> children(count);
    std::vector<size_t> roots;
    for (size_t i = 0; i < count; ++i)
    {
        if (parents[i] == -1) roots.push_back(i);
        else if (parents[i] < 0 || static_cast<size_t>(parents[i]) >= count) return false;
        else children[parents[i]].push_back(i);
    }
    std::vector<Range> ranges(count);
    struct Visit { size_t node; bool finish; };
    std::vector<Visit> stack;
    for (auto root : roots) stack.push_back({root, false});
    uint32_t next = 1;
    while (!stack.empty())
    {
        const Visit visit = stack.back();
        stack.pop_back();
        if (visit.finish)
        {
            ranges[visit.node].end = next;
            continue;
        }
        if (ranges[visit.node].first) return false;
        ranges[visit.node].first = next++;
        stack.push_back({visit.node, true});
        for (auto child : children[visit.node]) stack.push_back({child, false});
    }
    if (next - 1 != count) return false; // A component with no root contains a cycle.
    result.swap(ranges);
    return true;
}
}
#endif
