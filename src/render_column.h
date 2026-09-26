#pragma once
#include <cstdint>

struct RenderColumn
{
    uint8_t *dest;
    const uint8_t *source, *colormap;
    uint32_t frac, step;
    int count, pitch, bits;
};

inline void DrawRenderColumn(const RenderColumn &c)
{
    auto dest = c.dest;
    auto frac = c.frac;
    for (int i = 0; i < c.count; ++i)
    {
        *dest = c.colormap[c.source[frac >> c.bits]];
        frac += c.step;
        dest += c.pitch;
    }
}
