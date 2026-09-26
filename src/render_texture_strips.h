#pragma once
#include "render_workers.h"
#include <cstring>
#include <cstdint>

// Input remains immutable through the join. Each job owns its temporary image
// and copies only its central rows into a disjoint part of the final buffer.
// Two halo rows also cover the two consecutive Scale2x passes in Scale4x.
template<class Pixel, class Kernel>
void RenderTextureStrips(RenderWorkers &workers, Pixel *input, unsigned char *output,
    int width, int height, int scale, Kernel kernel)
{
    const int rows=32;
    const size_t pitch=size_t(width)*scale*4;
    workers.Run((size_t(height)+rows-1)/rows,[&](size_t job)
    {
        const int begin=int(job)*rows;
        const int end=std::min<int>(height,begin+rows);
        const int first=std::max<int>(0,begin-2);
        const int last=std::min<int>(height,end+2);
        std::vector<uint32_t> scratch(size_t(last-first)*scale*width*scale);
        kernel(input+size_t(first)*width,reinterpret_cast<unsigned char*>(scratch.data()),width,last-first);
        std::memcpy(output+size_t(begin)*scale*pitch,
            reinterpret_cast<unsigned char*>(scratch.data())+size_t(begin-first)*scale*pitch,
            size_t(end-begin)*scale*pitch);
    });
}
