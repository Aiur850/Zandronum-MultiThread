#include "vk_drawlist.h"
#include "vk_effect.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

int main()
{
    try
    {
        zanvk::DrawList list;
        zanvk::DrawKey a{}, b{};
        a.textures[0] = 1; b.textures[0] = 2;
        std::array<zanvk::Vertex, 4> quad{};
        for (unsigned i = 0; i < 10000; ++i)
        {
            std::array<uint32_t, 4> params{i, i + 1, i + 2, i + 3};
            list.Append(a, zanvk::Primitive::Quads, quad, std::as_bytes(std::span(params)));
        }
        Require(list.Batches().size() == 1, "Adjacent matching quads did not merge");
        Require(list.Vertices().size() == 40000 && list.Indices().size() == 60000, "Unexpected quad counts");
        for (unsigned i = 0; i < 10000; ++i)
        {
            uint32_t decoded = 0;
            std::memcpy(&decoded, list.Parameters().data() + list.Vertices()[i * 4].parameters, sizeof(decoded));
            Require(decoded == i, "Per-actor parameter identity was lost during batching");
            const std::array<uint32_t, 6> expected{i * 4, i * 4 + 1, i * 4 + 2, i * 4, i * 4 + 2, i * 4 + 3};
            Require(std::memcmp(list.Indices().data() + i * 6, expected.data(), sizeof(expected)) == 0, "Quad order changed");
        }
        list.Append(b, zanvk::Primitive::Quads, quad, {});
        list.Append(a, zanvk::Primitive::Quads, quad, {});
        Require(list.Batches().size() == 3, "Nonadjacent textures were reordered into one batch");
        list.Append(a, zanvk::Primitive::Lines, quad, {});
        Require(list.Batches().size() == 4, "Topology change did not split batch");
        auto c = a; c.scissor[0] = 1;
        list.Append(c, zanvk::Primitive::Lines, quad, {});
        Require(list.Batches().size() == 5, "Scissor change did not split batch");
        list.Clear();
        Require(list.Batches().empty() && list.Vertices().empty() && list.Parameters().empty() && list.Indices().empty(), "Flush did not reset all storage");
        std::array<std::byte, 33> block{};
        list.Append(a, zanvk::Primitive::Quads, quad, block);
        list.Append(b, zanvk::Primitive::Quads, quad, block);
        Require(list.Parameters().size() == block.size() && list.Vertices().back().parameters == 0 &&
                list.Batches().size() == 2, "Identical parameters should share storage across texture changes");
        block.back() = std::byte{1};
        list.Append(b, zanvk::Primitive::Quads, quad, block);
        Require(list.Vertices().back().parameters == 48 && list.Parameters()[32] == std::byte{0} &&
                list.Parameters()[80] == std::byte{1}, "Changed parameters lost alignment or overwrote an earlier draw");
        list.Append(b, zanvk::Primitive::Quads, quad, std::span(block).first(32));
        Require(list.Vertices().back().parameters == 96, "A matching prefix reused a different size block");
        list.Clear();
        // Compare the stamped path against a full comparison after every
        // draw, including same-hash changes and transitions to generic draws.
        {
            zanvk::DrawList full;
            std::array<std::byte, sizeof(zanvk::EffectState) + 32> data{};
            auto append = [&](uint64_t revision) {
                list.Append(a, zanvk::Primitive::TriangleStrip, quad, data, {}, false, revision);
                full.Append(a, zanvk::Primitive::TriangleStrip, quad, data);
                Require(list.Vertices().back().parameters == full.Vertices().back().parameters &&
                        list.Parameters() == full.Parameters(), "Matrix revision changed the parameter stream");
            };
            append(1);
            append(1);
            data[offsetof(zanvk::EffectState, clipPlanes) + 1] = std::byte{1};
            append(1);
            data[offsetof(zanvk::EffectState, alpha)] = std::byte{2};
            append(1);
            data.back() = std::byte{3};
            append(1);
            data[0] = std::byte{4};
            append(2);
            append(3);
            data[1] = std::byte{5};
            append(0);
            data[1] = std::byte{0};
            append(3);
            list.Clear();
            full.Clear();
            append(3);
            list.Clear();
        }
        // Alternating sprite states must keep exact bytes across growth,
        // collisions, an intervening empty draw and a list reset.
        std::array<std::byte, 960> effect{};
        for (unsigned i = 0; i < 1024; ++i)
        {
            effect[944] = std::byte(i % 2);
            list.Append(i % 2 ? a : b, zanvk::Primitive::TriangleStrip, quad, effect);
            Require(list.Vertices().back().parameters == (i % 2) * effect.size(), "Lost alternating effect");
        }
        Require(list.Parameters().size() == 2 * effect.size() && list.Batches().size() == 1024,
                "Nonadjacent reuse changed submission order or grew storage");
        list.Append(a, zanvk::Primitive::Quads, quad, {});
        effect[0] = std::byte{1};
        list.Append(a, zanvk::Primitive::TriangleStrip, quad, effect);
        Require(list.Vertices().back().parameters == 2 * effect.size(), "Hash collision reused a different matrix");
        list.Clear();
        list.Append(a, zanvk::Primitive::TriangleStrip, quad, effect);
        Require(list.Vertices().back().parameters == 0 && list.Parameters().size() == effect.size(),
                "Reused stale offsets after flush");
        list.Clear();
        list.Append(a, zanvk::Primitive::TriangleStrip, quad, {});
        std::array<uint32_t, 6> strip{0, 1, 2, 2, 1, 3};
        Require(std::memcmp(list.Indices().data(), strip.data(), sizeof(strip)) == 0, "Triangle-strip winding changed");
        list.Clear();
        list.Append(a, zanvk::Primitive::QuadStrip, quad, {});
        std::array<uint32_t, 6> quadStrip{0, 1, 3, 0, 3, 2};
        Require(std::memcmp(list.Indices().data(), quadStrip.data(), sizeof(quadStrip)) == 0, "Quad-strip winding changed");
        list.Clear();
        // A second fan must start at its own anchor, even after previous draws.
        zanvk::DrawList scalar;
        std::array<zanvk::Vertex, 12> fans{};
        for (unsigned i = 0; i < fans.size(); ++i) fans[i].position[0] = float(i);
        const std::array<uint32_t, 3> sizes{4, 3, 5};
        list.Append(b, zanvk::Primitive::Quads, quad, {});
        scalar.Append(b, zanvk::Primitive::Quads, quad, {});
        list.Append(a, zanvk::Primitive::TriangleFan, fans, block, sizes);
        size_t start = 0;
        for (auto size : sizes)
        {
            scalar.Append(a, zanvk::Primitive::TriangleFan, std::span(fans).subspan(start, size), block);
            start += size;
        }
        Require(list.Indices() == scalar.Indices() && list.Parameters() == scalar.Parameters() &&
                list.Batches().size() == 2 && list.Batches().back().firstIndex == 6 &&
                list.Batches().back().indexCount == 18 && list.Vertices().size() == 16,
                "Grouped fans changed geometry, parameters or draw boundaries");
        for (size_t i = 0; i < fans.size(); ++i)
            Require(list.Vertices()[4 + i].position == fans[i].position, "Fan vertex order changed");
        for (uint32_t last : {4u, 6u})
        {
            bool rejected = false;
            try { list.Append(a, zanvk::Primitive::TriangleFan, fans, block, std::array{4u, 3u, last}); }
            catch (const std::invalid_argument &) { rejected = true; }
            Require(rejected && list.Indices() == scalar.Indices() && list.Vertices().size() == 16,
                    "Invalid fan range modified the draw list");
        }
        list.Clear();
        // A changed sampler is a distinct entry even for the same image.
        zanvk::DrawKey paged{};
        for (unsigned i = 0; i < 17; ++i)
        {
            paged.textures[0] = i / 2;
            paged.samplers[0] = i % 2;
            list.Append(paged, zanvk::Primitive::Quads, quad, block, {}, true);
            list.Append(paged, zanvk::Primitive::Quads, quad, block, {}, true);
        }
        Require(list.Pages().size() == 2 && list.Pages()[0].count == 16 && list.Pages()[1].count == 1 &&
                list.Batches().size() == 2 && list.Batches()[0].key.page == 1 &&
                list.Batches()[1].key.page == 2, "Incorrect texture page rollover");
        for (unsigned i = 0; i < 17 * 8; ++i)
            Require(list.Vertices()[i].parameters == (i / 8) % 16, "Incorrect texture or parameter index");
        list.Clear();
        Require(list.Pages().empty(), "Stale texture page after flush");
        list.Append(a, zanvk::Primitive::Triangles, std::span(quad).first(2), {});
        Require(list.Batches().empty(), "Incomplete primitive emitted a draw");
        bool invalid = false;
        try { list.Append(a, static_cast<zanvk::Primitive>(100), quad, {}); }
        catch (const std::invalid_argument &) { invalid = true; }
        Require(invalid, "Unsupported primitive was silently ignored");
        std::puts("PASS: ordered 10000-sprite batching, parameter identity, state boundaries, strips and incomplete primitives");
        return 0;
    }
    catch (const std::exception &error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
}
