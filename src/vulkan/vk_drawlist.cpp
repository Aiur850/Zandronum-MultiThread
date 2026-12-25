#include "vk_drawlist.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace zanvk
{
void DrawList::Clear()
{
    vertices.clear(); indices.clear(); parameters.clear(); batches.clear();
}

void DrawList::Append(const DrawKey &key, Primitive primitive, std::span<const Vertex> input,
                      std::span<const std::byte> data, std::span<const uint32_t> fanSizes)
{
    const size_t count = input.size();
    constexpr size_t maxIndex = std::numeric_limits<uint32_t>::max();
    if (count > maxIndex) throw std::length_error("Native primitive exceeds 32-bit addressing");
    Topology topology = Topology::Triangles;
    size_t indexCount = 0;
    if (!fanSizes.empty())
    {
        if (primitive != Primitive::TriangleFan) throw std::invalid_argument("Expected triangle fans");
        size_t remaining = count;
        for (size_t n : fanSizes)
        {
            if (n > remaining) throw std::invalid_argument("Triangle fan exceeds vertex range");
            remaining -= n;
            if (n >= 3) indexCount += (n - 2) * 3;
        }
        if (remaining) throw std::invalid_argument("Incomplete triangle fan ranges");
    }
    else switch (primitive)
    {
    case Primitive::Points: topology = Topology::Points; indexCount = count; break;
    case Primitive::Lines: topology = Topology::Lines; indexCount = count / 2 * 2; break;
    case Primitive::LineStrip: topology = Topology::Lines; indexCount = count < 2 ? 0 : (count - 1) * 2; break;
    case Primitive::Triangles: indexCount = count / 3 * 3; break;
    case Primitive::TriangleStrip:
    case Primitive::TriangleFan: indexCount = count < 3 ? 0 : (count - 2) * 3; break;
    case Primitive::Quads: indexCount = count / 4 * 6; break;
    case Primitive::QuadStrip: indexCount = count < 4 ? 0 : (count / 2 - 1) * 6; break;
    default: throw std::invalid_argument("Unsupported native draw primitive");
    }
    if (!indexCount) return;
    // Adjacent sprites often change texture or vertex color while sharing all
    // shader parameters. Offsets remain valid across buffer reallocations.
    const size_t previous = vertices.empty() ? 0 : vertices.back().parameters;
    const bool reuse = !data.empty() && data.size() == parameters.size() - previous &&
        std::memcmp(parameters.data() + previous, data.data(), data.size()) == 0;
    const size_t offset = reuse ? previous : (parameters.size() + 15) & ~size_t(15);
    if (count > maxIndex || vertices.size() > maxIndex - count ||
        indexCount > maxIndex || indices.size() > maxIndex - indexCount ||
        offset > maxIndex || data.size() > maxIndex - offset)
        throw std::length_error("Native draw list exceeds 32-bit addressing; flush it before appending");
    const auto base = static_cast<uint32_t>(vertices.size());
    const auto first = static_cast<uint32_t>(indices.size());
    const auto paramOffset = static_cast<uint32_t>(offset);
    // Allocate before mutating observable list sizes. A failed allocation leaves
    // existing batches intact, so callers can report the failure consistently.
    auto grow = [](auto &buffer, size_t needed) {
        if (needed > buffer.capacity())
            buffer.reserve(std::max(needed, std::max<size_t>(64, buffer.capacity() + buffer.capacity() / 2)));
    };
    grow(vertices, vertices.size() + count);
    grow(indices, indices.size() + indexCount);
    grow(parameters, offset + data.size());
    grow(batches, batches.size() + 1);
    if (!reuse)
    {
        parameters.resize(offset, std::byte{0});
        parameters.insert(parameters.end(), data.begin(), data.end());
    }
    vertices.insert(vertices.end(), input.begin(), input.end());
    for (size_t i = base; i < vertices.size(); ++i) vertices[i].parameters = paramOffset;
    auto emit = [&](size_t n) { indices.push_back(base + static_cast<uint32_t>(n)); };
    auto triangle = [&](size_t a, size_t b, size_t c) { emit(a); emit(b); emit(c); };
    switch (primitive)
    {
    case Primitive::Points:
    case Primitive::Lines:
    case Primitive::Triangles:
        for (size_t i = 0; i < indexCount; ++i) emit(i);
        break;
    case Primitive::LineStrip:
        for (size_t i = 1; i < count; ++i) { emit(i - 1); emit(i); }
        break;
    case Primitive::TriangleStrip:
        for (size_t i = 2; i < count; ++i)
            if (i & 1) triangle(i - 1, i - 2, i); else triangle(i - 2, i - 1, i);
        break;
    case Primitive::TriangleFan:
        if (fanSizes.empty())
        {
            for (size_t i = 2; i < count; ++i) triangle(0, i - 1, i);
        }
        else
        {
            size_t start = 0;
            for (size_t n : fanSizes)
            {
                for (size_t i = 2; i < n; ++i) triangle(start, start + i - 1, start + i);
                start += n;
            }
        }
        break;
    case Primitive::Quads:
        for (size_t i = 0; i + 3 < count; i += 4) { triangle(i, i + 1, i + 2); triangle(i, i + 2, i + 3); }
        break;
    case Primitive::QuadStrip:
        for (size_t i = 0; i + 3 < count; i += 2) { triangle(i, i + 1, i + 3); triangle(i, i + 3, i + 2); }
        break;
    }
    if (!batches.empty() && batches.back().key == key && batches.back().topology == topology)
        batches.back().indexCount += static_cast<uint32_t>(indexCount);
    else batches.push_back({key, topology, first, static_cast<uint32_t>(indexCount)});
}
}
