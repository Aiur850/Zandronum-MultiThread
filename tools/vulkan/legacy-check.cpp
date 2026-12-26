#include "vk_legacy.h"
#include <GL/gl.h>
#include "../gl/api/glext.h"
#include "../gl/api/gl_api.h"
#include "vk_dispatch.h"
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <cstring>

int main(int argc, char **argv)
{
    HWND window=CreateWindowExW(0,L"STATIC",L"Native scene adapter check",WS_OVERLAPPEDWINDOW,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    try
    {
        if(!window)throw std::runtime_error("Cannot create test window");
        const unsigned samples=argc==2 && !std::strcmp(argv[1],"--msaa")?4:1;
        zanvk::Initialize(window,32,32,true,nullptr,samples);zanvk::InstallDispatch();
        if(wglGetCurrentContext())throw std::runtime_error("Native adapter created an OpenGL context");
        glViewport(0,0,32,32);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,32,0,32,-1,1);
        glMatrixMode(GL_MODELVIEW);glLoadIdentity();

        // A sprite can span the screen even with every corner outside.
        auto outside=[](float left,float right,float bottom,float top,float z){
            const float a[]={left,top,z}, b[]={right,top,z}, c[]={left,bottom,z}, d[]={right,bottom,z};
            return zanvk::OutsideSpriteView(a,b,c,d);
        };
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
        glFrustum(-1,1,-1,1,1,100);glMatrixMode(GL_MODELVIEW);
        if(outside(20,21,0,1,-5))throw std::runtime_error("Unverified vertex projection culled a sprite");
        zanvk::SetStandardSpriteProjection(true);
        if(!outside(20,21,0,1,-5) || !outside(-21,-20,0,1,-5) ||
           !outside(0,1,20,21,-5) || !outside(0,1,-21,-20,-5) || !outside(-1,1,-1,1,5))
            throw std::runtime_error("Missed offscreen sprite");
        if(outside(-20,20,-20,20,-5) || outside(4,20,-1,1,-5) || outside(5.001f,7,0,1,-5) ||
           outside(0,1,0,1,-150) || outside(-1,1,-1,1,-0.1f))
            throw std::runtime_error("Visible, borderline or depth-only sprite culled");
        zanvk::SpriteView snapshot;
        if (!zanvk::GetSpriteView(snapshot)) throw std::runtime_error("Missing sprite projection");
        glPushMatrix();glTranslatef(-20,0,0);
        const float a[]={20,1,-5}, b[]={21,1,-5}, c[]={20,0,-5}, d[]={21,0,-5};
        if (!snapshot.Outside(a,b,c,d)) throw std::runtime_error("Sprite snapshot changed with live view");
        if(outside(20,21,0,1,-5))throw std::runtime_error("Ignored model-view transform");
        glScalef(-1,1,1);
        if(outside(-21,-20,0,1,-5))throw std::runtime_error("Ignored reflected view");
        glPopMatrix();
        glActiveTexture(GL_TEXTURE7);glMatrixMode(GL_TEXTURE);glPushMatrix();glTranslatef(-20,0,0);
        if(zanvk::GetSpriteView(snapshot) || outside(20,21,0,1,-5))
            throw std::runtime_error("Ignored model transform");
        glPopMatrix();glActiveTexture(GL_TEXTURE0);
        if(!outside(20,21,0,1,-5))throw std::runtime_error("Lost sprite projection after matrix pop");
        zanvk::SetStandardSpriteProjection(false);
        if(outside(20,21,0,1,-5))throw std::runtime_error("Replacement vertex projection culled a sprite");
        glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);

        for(int frame=0;frame<12;++frame)
        {
            glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
            // Alternate between the translated and restored view on the same
            // program. Stale matrix bytes would draw into the wrong half.
            if(frame&1){glPushMatrix();glTranslatef(16,0,0);}
            glColor4f(1,0,0,1);glBegin(GL_QUADS);glVertex2f(0,0);glVertex2f(16,0);glVertex2f(16,32);glVertex2f(0,32);glEnd();
            if(frame&1)glPopMatrix();
            // The next readback must see this frame, even when the last
            // batch was still pending at handoff. Also force WSI changes.
            if(frame>=6)
            {
                zanvk::Present(true);
                if(frame==7)SetWindowPos(window,nullptr,0,0,160,192,SWP_NOMOVE|SWP_NOZORDER);
                if(frame==8 || frame==10)zanvk::SetVSync(frame==8);
                if(frame==9)zanvk::FinishPresent();
            }
            std::array<unsigned char,32*32*4> pixels{};glReadPixels(0,0,32,32,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
            {
                const auto p=(y*32+x)*4;
                const bool red=(x/16)==unsigned(frame&1);
                if(pixels[p]!=(red?255:0) || pixels[p+1]!=0 || pixels[p+2]!=(red?0:255) || pixels[p+3]!=255)
                    throw std::runtime_error("Legacy scene matrix or pixel mismatch");
            }
            if(frame<6)zanvk::Present();
        }
        auto quad=[](){glBegin(GL_QUADS);glTexCoord2f(0,0);glVertex2f(0,0);glTexCoord2f(1,0);glVertex2f(32,0);glTexCoord2f(1,1);glVertex2f(32,32);glTexCoord2f(0,1);glVertex2f(0,32);glEnd();};
        // STYLEOP_None reaches the legacy frontend as equation zero. OpenGL
        // rejects the enum without changing the previous blend equation.
        glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE);
        glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);glBlendEquation(0);
        glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
        glColor4f(1,0,0,0);quad();
        std::array<unsigned char,4> retainedBlend{};
        glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,retainedBlend.data());
        if(retainedBlend!=std::array<unsigned char,4>{0,0,255,255})
            throw std::runtime_error("Invalid blend enum changed the retained equation");
        glBlendEquation(GL_FUNC_ADD);glDisable(GL_BLEND);
        auto check=[](bool split){
            std::array<unsigned char,32*32*4> pixels{};glReadPixels(0,0,32,32,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){auto p=(y*32+x)*4;bool red=!split || y<16;
                if(pixels[p]!=(red?255:0) || pixels[p+1]!=0 || pixels[p+2]!=(red?0:255) || pixels[p+3]!=255)
                    throw std::runtime_error("Camera/copy/culling pixel mismatch at "+std::to_string(x)+","+std::to_string(y));}
        };
        glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glColor4f(1,0,0,1);
        const GLdouble clip[]{1,0,0,-16};glClipPlane(GL_CLIP_PLANE0,clip);glEnable(GL_CLIP_PLANE0);quad();
        std::array<unsigned char,4> clipped{},visible{};
        glReadPixels(8,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,clipped.data());
        glReadPixels(24,8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,visible.data());
        if(clipped[0]!=0 || clipped[2]!=255 || visible[0]!=255 || visible[2]!=0)throw std::runtime_error("User clip plane mismatch");
        glDisable(GL_CLIP_PLANE0);
        glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glEnable(GL_CULL_FACE);glFrontFace(GL_CCW);
        glColor4f(1,0,0,1);quad();check(false);glDisable(GL_CULL_FACE);
        const float tl[]={0,32,0}, tr[]={32,32,0}, bl[]={0,0,0}, br[]={32,0,0};
        for (bool textured : {false, true})
        {
            glClear(GL_COLOR_BUFFER_BIT);
            zanvk::DrawSprite(bl, br, tl, tr, 0, 1, 0, 1, textured);
            check(false);
        }
        // Render a front occluder into the prefix, move an overlapping
        // red quad to the right. Both copies must respect the saved depth.
        // A fresh game readback must still show the original on the left.
        glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
        bool redrawn = false;
        for (int attempt = 0; attempt < 4 && !redrawn; ++attempt)
        {
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
            glColor4f(0,1,0,1);
            glBegin(GL_QUADS);glVertex3f(12,0,.5f);glVertex3f(20,0,.5f);
            glVertex3f(20,32,.5f);glVertex3f(12,32,.5f);glEnd();glFlush();
            const float lo[]={16,0,0}, hi[]={16,32,0};
            const std::array<float,3> motion{16,0,0};
            glColor4f(1,0,0,1);
            for (int i=0;i<16;++i) zanvk::DrawSprite(bl,lo,tl,hi,0,1,0,1,false,&motion);
            zanvk::Present(true);
            // Service sent WSI messages while leaving the renderer alone.
            const auto until = GetTickCount64()+65;
            while (GetTickCount64()<until)
            {
                MSG msg;
                PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE|PM_QS_SENDMESSAGE);
                Sleep(1);
            }
            std::array<unsigned char,32*32*4> primary{}, extra{};
            glReadPixels(0,0,32,32,GL_RGBA,GL_UNSIGNED_BYTE,primary.data());
            redrawn = zanvk::ReadRedraw(extra.data());
            if (samples > 1 && redrawn) throw std::runtime_error("MSAA attempted a redraw");
            for (unsigned y=0;y<32;++y) for (unsigned x=0;x<32;++x)
            {
                auto p=(y*32+x)*4;
                const bool front = x>=12 && x<20;
                if (primary[p+(front?1:x<16?0:2)]!=255 ||
                    (redrawn && extra[p+(front?1:x<16?2:0)]!=255))
                    throw std::runtime_error("Sprite motion or prefix depth mismatch");
            }
            if (samples > 1) break;
        }
        std::cout << "Interpolated image checked: " << redrawn << '\n';
        glDisable(GL_DEPTH_TEST);
        // Changing blend equation must flush the old batch with its own
        // operation, even when the next group also varies vertex colors.
        {
            const zanvk::FlatPoint fan[]{{0,0,0,0,0}, {32,0,0,0,0}, {32,32,0,0,0}, {0,32,0,0,0}};
            glClear(GL_COLOR_BUFFER_BIT);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE,GL_ONE);
            glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
            glColor4f(0,0,1,0);
            zanvk::DrawFlatLight(fan,4);
            glBlendEquation(GL_FUNC_ADD);
            glColor4f(1,0,0,0);
            zanvk::DrawFlatLight(fan,4);
            glColor4f(0,0,0,0);
            zanvk::DrawFlatLight(fan,4);
            zanvk::FinishFlatLights();
            glDisable(GL_BLEND);
            check(false);
        }
        // Compare a sloped wall with the immediate fan, including the UV
        // left behind for a second wall with no texture coordinates.
        {
            const float top[]{27, 31}, bottom[]{4, 1};
            const zanvk::WallUV uv[]{{0, 0}, {0, 1}, {1, 1}, {0.75f, 0.25f}};
            const unsigned char pattern[]{255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,255,255};
            GLuint wallTexture;
            glGenTextures(1, &wallTexture);
            glBindTexture(GL_TEXTURE_2D, wallTexture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, pattern);
            glEnable(GL_TEXTURE_2D);
            glColor4f(1, 1, 1, 1);
            auto render = [&](bool fast) {
                glClear(GL_COLOR_BUFFER_BIT);
                glTexCoord2f(0.25f, 0.25f);
                for (int i = 0; i < 2; ++i)
                {
                    const float x = i * 16.f;
                    if (fast)
                        zanvk::DrawWallQuad(x, 0, x+16, 0, top, bottom, i ? nullptr : uv);
                    else
                    {
                        glBegin(GL_TRIANGLE_FAN);
                        for (unsigned k = 0; k < 4; ++k)
                        {
                            if (!i) glTexCoord2f(uv[k].u, uv[k].v);
                            glVertex3f(x + (k >= 2 ? 16 : 0), (k == 0 || k == 3 ? bottom : top)[k/2], 0);
                        }
                        glEnd();
                    }
                }
                std::array<unsigned char, 32*32*4> result{};
                glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
                return result;
            };
            const auto reference = render(false);
            if (reference[(16*32+24)*4+1] != 255 || render(true) != reference)
                throw std::runtime_error("Vulkan wall fan or inherited texture coordinate changed");
            // The texture stays bound across sampler changes. A queued
            // sampler can outlive a change, but subsequent draws must see it.
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            if (render(true) == reference) throw std::runtime_error("Stale magnification filter");
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            if (render(true) != reference) throw std::runtime_error("Failed to restore texture sampler");
            glDisable(GL_TEXTURE_2D);
            glActiveTexture(GL_TEXTURE7);
            glBindTexture(GL_TEXTURE_2D, wallTexture);
            glDeleteTextures(1, &wallTexture);
            // Deletion must clear every binding before the map entry dies.
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glActiveTexture(GL_TEXTURE0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glColor4f(1, 0, 0, 1);
        }
        // Two disjoint ranges in an interleaved VBO, with a hidden fan between them.
        const float flats[][5] = {
            {}, {0,0}, {16,0}, {16,32}, {0,32}, {}, {}, {},
            {16,0}, {32,0}, {32,32}, {16,32}
        };
        const unsigned starts[] = {1, 8}, counts[] = {4, 4};
        glEnableClientState(GL_VERTEX_ARRAY);
        glClear(GL_COLOR_BUFFER_BIT);
        glVertexPointer(2, GL_FLOAT, sizeof(flats[0]), flats);
        for (unsigned start : starts) glDrawArrays(GL_TRIANGLE_FAN, start, 4);
        check(false);
        GLuint buffer;
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, sizeof(flats), flats, GL_STATIC_DRAW);
        glVertexPointer(3, GL_FLOAT, sizeof(flats[0]), nullptr);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, sizeof(flats[0]), reinterpret_cast<void *>(3 * sizeof(float)));
        glClear(GL_COLOR_BUFFER_BIT);
        zanvk::DrawFlatFans(starts, counts, 2);
        check(false);
        // The game uses the same layout with a fourth float of padding.
        // Reuse the VBO name and change its contents and layout.
        float padded[12][6]{};
        for (unsigned i = 0; i < 12; ++i)
        {
            std::memcpy(padded[i], flats[i], 3 * sizeof(float));
            padded[i][3] = -1;
        }
        glBufferData(GL_ARRAY_BUFFER, sizeof(padded), padded, GL_DYNAMIC_DRAW);
        glVertexPointer(3, GL_FLOAT, sizeof(padded[0]), nullptr);
        glTexCoordPointer(2, GL_FLOAT, sizeof(padded[0]), reinterpret_cast<void *>(4 * sizeof(float)));
        glClear(GL_COLOR_BUFFER_BIT);
        zanvk::DrawFlatFans(starts, counts, 2);
        check(false);
        bool rejected = false;
        const unsigned invalid[] = {1, 9};
        try { zanvk::DrawFlatFans(invalid, counts, 2); }
        catch (const std::out_of_range &) { rejected = true; }
        if (!rejected) throw std::runtime_error("Accepted out-of-bounds fan");
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDeleteBuffers(1, &buffer);
        GLuint texture,framebuffer;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_GENERATE_MIPMAP,GL_TRUE);
        std::array<unsigned char,32*32*4> red{};for(unsigned i=0;i<32*32;++i){red[i*4]=red[i*4+3]=255;}
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,32,32,0,GL_RGBA,GL_UNSIGNED_BYTE,red.data());
        glEnable(GL_TEXTURE_2D);glColor4f(1,1,1,1);quad();check(false);glDisable(GL_TEXTURE_2D);
        glGenFramebuffers(1,&framebuffer);glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        glClear(GL_COLOR_BUFFER_BIT);glEnable(GL_CULL_FACE);glColor4f(1,0,0,1);quad();check(false);glDisable(GL_CULL_FACE);
        glClear(GL_COLOR_BUFFER_BIT);glEnable(GL_SCISSOR_TEST);glScissor(0,0,32,16);
        glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);check(true);
        glBindFramebuffer(GL_FRAMEBUFFER,0);glEnable(GL_TEXTURE_2D);glColor4f(1,1,1,1);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        quad();check(true);
        GLuint copy;glGenTextures(1,&copy);glBindTexture(GL_TEXTURE_2D,copy);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,32,32,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,32,32);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);quad();check(true);
        glDeleteFramebuffers(1,&framebuffer);
        glBindTexture(GL_TEXTURE_2D,copy);
        const std::array<unsigned char,4> mask{255,255,255,128};
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,mask.data());
        glActiveTexture(GL_TEXTURE1);glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
        const std::array<unsigned char,4> second{255,0,0,255};
        glTexParameteri(GL_TEXTURE_2D,GL_GENERATE_MIPMAP,GL_FALSE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,second.data());
        glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV,GL_COMBINE_RGB,GL_REPLACE);glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE0_RGB,GL_TEXTURE1);
        glTexEnvi(GL_TEXTURE_ENV,GL_COMBINE_ALPHA,GL_REPLACE);glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE0_ALPHA,GL_PREVIOUS);
        glMultiTexCoord2f(GL_TEXTURE1,.5f,.5f);glActiveTexture(GL_TEXTURE0);
        glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);quad();
        std::array<unsigned char,4> burn{};glReadPixels(16,16,1,1,GL_RGBA,GL_UNSIGNED_BYTE,burn.data());
        if(burn[0]!=128 || burn[1]!=0 || burn[2]!=127)throw std::runtime_error("Two-texture burn blend mismatch");
        GLuint orphanTexture,orphanTarget;
        glGenTextures(1,&orphanTexture);glBindTexture(GL_TEXTURE_2D,orphanTexture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,32,32,0,GL_RGBA,GL_UNSIGNED_BYTE,red.data());
        glGenFramebuffers(1,&orphanTarget);glBindFramebuffer(GL_FRAMEBUFFER,orphanTarget);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,orphanTexture,0);
        glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteTextures(1,&orphanTexture);
        // An unbound framebuffer retains its attachment after the texture name is deleted.
        glBindFramebuffer(GL_FRAMEBUFFER,orphanTarget);check(false);
        glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&orphanTarget);
        glDeleteTextures(1,&texture);glDeleteTextures(1,&copy);
        glFinish();
        if(zanvk::ValidationErrors())throw std::runtime_error("Native adapter reported validation errors");
        zanvk::Present(true); // Shutdown must drain the final frame.
        zanvk::Shutdown();DestroyWindow(window);
        std::cout<<"Adapter pixels, synchronous and overlapped presentations, mip upload, camera orientation, culling, screen copy and two-texture burn passed; no WGL context\n";
    }
    catch(const std::exception &e){std::cerr<<e.what()<<'\n';if(zanvk::Active())zanvk::Shutdown();if(window)DestroyWindow(window);return 1;}
}
