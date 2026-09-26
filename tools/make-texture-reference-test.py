"""Extract the production ScaleNx kernels; link the actual HQNx kernels."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
source = (root / 'src/gl/textures/gl_hqresize.cpp').read_text()
scale = source[source.index('static void scale2x'):source.index('static unsigned char *scaleNxHelper')]
text = r'''
#include <cassert>
#include <cstdio>
#include <chrono>
#include <functional>
#include <random>
#include "../../src/render_texture_strips.h"
#include "../../src/gl/hqnx/hqx.h"
#ifdef _MSC_VER
#include "../../src/gl/hqnx_asm/hqnx_asm.h"
#pragma pack()
#endif
using uint32=uint32_t;
'''+scale+r'''
int main(int argc,char**)
{
    RenderWorkers workers;
    hqxInit();
#ifdef _MSC_VER
    HQnX_asm::InitLUTs();
#endif
    std::mt19937 rng(12345);
    unsigned cases=0;
    for(int mode=0;mode<9;++mode)
    {
#ifndef _MSC_VER
        if(mode>=6) continue;
#endif
        int n=mode%3+2;
        auto kernel=[&](uint32_t *in,unsigned char *out,int w,int h)
        {
            auto pixels=reinterpret_cast<uint32_t*>(out);
            switch(mode)
            {
            case 0:scale2x(in,pixels,w,h);break;
            case 1:scale3x(in,pixels,w,h);break;
            case 2:scale4x(in,pixels,w,h);break;
            case 3:hq2x_32(in,pixels,w,h);break;
            case 4:hq3x_32(in,pixels,w,h);break;
            case 5:hq4x_32(in,pixels,w,h);break;
#ifdef _MSC_VER
            case 6:HQnX_asm::hq2x_32(reinterpret_cast<int*>(in),out,w,h,w*n*4);break;
            case 7:HQnX_asm::hq3x_32(reinterpret_cast<int*>(in),out,w,h,w*n*4);break;
            case 8:HQnX_asm::hq4x_32(reinterpret_cast<int*>(in),out,w,h,w*n*4);break;
#endif
            }
        };
        for(int w:{1,3,31,128,257}) for(int h:{1,2,31,32,33,63,64,65,129})
        {
            std::vector<uint32_t> input(size_t(w)*h);
            for(auto &p:input) p=rng();
            for(size_t i=0;i<input.size();i+=5) input[i]=0xffffffff;
            for(size_t i=2;i<input.size();i+=11) input[i]=0;
            if(mode>=6) for(auto &p:input) p&=0x1ffff;
            const auto before=input;
            std::vector<uint32_t> serial(input.size()*n*n),parallel(serial.size());
            kernel(input.data(),reinterpret_cast<unsigned char*>(serial.data()),w,h);
            RenderTextureStrips(workers,input.data(),reinterpret_cast<unsigned char*>(parallel.data()),w,h,n,kernel);
            assert(input==before);
            assert(serial==parallel);
            ++cases;
        }
        if(argc>1) for(int size:{128,256,512})
        {
            std::vector<uint32_t> input(size*size),output(size*size*n*n);
            for(auto &p:input) p=rng() & (mode>=6 ? 0x1ffffu : 0xffffffffu);
            for(int round=0;round<4;++round) for(int order=0;order<2;++order)
            {
                bool threaded=(order^(round&1))!=0;
                auto start=std::chrono::steady_clock::now();
                for(int k=0;k<30;++k)
                    if(threaded) RenderTextureStrips(workers,input.data(),reinterpret_cast<unsigned char*>(output.data()),size,size,n,kernel);
                    else kernel(input.data(),reinterpret_cast<unsigned char*>(output.data()),size,size);
                double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/30;
                std::printf("TEXTUREBENCH mode=%d size=%d threaded=%d mean_ms=%.6f\n",mode+1,size,threaded,ms);
            }
        }
    }
    std::printf("Texture serial/parallel equality passed: %u cases\n",cases);
}
'''
target=root/'build/tests/texture_reference_test.cpp'
target.parent.mkdir(parents=True,exist_ok=True)
target.write_text(text)
