#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace zanvk
{
enum class Primitive { Points, Lines, LineStrip, Triangles, TriangleStrip, TriangleFan, Quads, QuadStrip };
enum class Topology { Points, Lines, Triangles };

struct Vertex
{
    std::array<float, 4> position{0, 0, 0, 1};
    std::array<float, 2> uv{};
    std::array<float, 4> color{1, 1, 1, 1};
    std::array<float, 4> fog{};
    std::array<float, 2> glow{};
    float light = 0;
    uint32_t parameters = 0; // Byte offset in immutable, device-addressable frame data.
    std::array<float, 3> normal{0, 0, 1};
    std::array<float, 2> uv1{};
};

struct DrawKey
{
    uint64_t pipeline = 0;
    std::array<uint64_t, 2> textures{};
    std::array<uint64_t, 2> samplers{};
    std::array<float, 6> viewport{};
    std::array<int32_t, 4> scissor{};
    uint32_t stencilReference = 0;
    uint32_t page = 0; // One-based index, zero uses ordinary bindings.
    bool operator==(const DrawKey &) const = default;
};

struct TexturePage
{
    struct Entry { uint64_t texture, sampler; };
    // Four low bits of the aligned parameter offset (see vk_effect.cpp).
    static constexpr unsigned Capacity = 16;
    std::array<Entry, Capacity> entries;
    unsigned count = 0;
};

struct Batch
{
    DrawKey key;
    Topology topology;
    uint32_t firstIndex, indexCount;
};

// Captures only immutable draw data. State changes remain ordered; only adjacent
// draws with identical GPU bindings can merge. Flush before target changes,
// texture updates, clears, queries or any operation that observes prior draws.
class DrawList
{
public:
    // Within this list, equal nonzero matrix revisions guarantee identical
    // EffectState matrix bytes. Unstamped submissions compare all bytes.
    void Append(const DrawKey &key, Primitive primitive, std::span<const Vertex> input,
                std::span<const std::byte> parameters, std::span<const uint32_t> fanSizes = {}, bool usePage = false,
                uint64_t matrixRevision = 0);
    void Clear();
    // The original vertices have already been copied to the frame upload.
    // Only the exclusive owner can edit the retained CPU copy for a redraw.
    void TranslateSprite(size_t first, const std::array<float, 3> &delta)
    {
        for (size_t i = first; i < first + 4; ++i)
            for (unsigned axis = 0; axis < 3; ++axis)
                vertices.at(i).position[axis] += delta[axis];
    }
    const std::vector<Vertex> &Vertices() const { return vertices; }
    const std::vector<uint32_t> &Indices() const { return indices; }
    const std::vector<std::byte> &Parameters() const { return parameters; }
    const std::vector<TexturePage> &Pages() const { return pages; }
    const std::vector<Batch> &Batches() const { return batches; }
private:
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<std::byte> parameters;
    std::vector<Batch> batches;
    std::vector<TexturePage> pages;
    struct ParameterBlock { uint32_t offset = 0, size = 0; uint64_t matrixRevision = 0; };
    ParameterBlock previous{};
    std::array<ParameterBlock, 128> recent{};
};
}
