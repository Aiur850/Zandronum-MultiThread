#pragma once
#include <cstddef>
#include <cstdint>

// A value snapshot of one span. Tables and texture pixels are resolved by the
// owner; the renderer joins before they can be changed, unloaded or rebound.
struct RenderSpan
{
    uint8_t *dest;
    const uint8_t *source, *colormap, *rgb;
    const uint32_t *foreground, *background;
    uint32_t xfrac, yfrac, xstep, ystep;
    int count, xbits, ybits;
};

template<bool Masked, int Blend> inline void DrawRenderSpan(const RenderSpan &s)
{
    uint32_t x = s.xfrac, y = s.yfrac;
    const unsigned yshift = 32 - s.ybits, xshift = yshift - s.xbits;
    const uint32_t xmask = ((1u << s.xbits) - 1) << s.ybits;
    for (int i = 0; i < s.count; ++i, x += s.xstep, y += s.ystep)
    {
        const uint8_t texel = s.source[((x >> xshift) & xmask) + (y >> yshift)];
        if (Masked && texel == 0) continue;
        const uint8_t color = s.colormap[texel];
        if (Blend == 0) s.dest[i] = color;
        else
        {
            uint32_t a = s.foreground[color] + s.background[s.dest[i]];
            if (Blend == 1) a |= 0x01f07c1f;
            else
            {
                uint32_t b = a & 0x40100400;
                a = (a | 0x01f07c1f) & 0x3fffffff;
                a |= b - (b >> 5);
            }
            s.dest[i] = s.rgb[a & (a >> 15)];
        }
    }
}
