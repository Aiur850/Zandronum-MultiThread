#include "vk_scene.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <cstring>

static void Require(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }
static std::string Read(const char *path)
{
    std::ifstream file(path); if (!file) throw std::runtime_error(path);
    return {std::istreambuf_iterator<char>(file), {}};
}

int main(int argc, char **argv)
{
    try
    {
        zanvk::VulkanDevice::Options options;
        for (int i=1;i<argc;++i)
        {
            if (!std::strcmp(argv[i], "--validation")) options.validation=true;
            else if (!std::strcmp(argv[i], "--adapter") && i+1<argc) options.adapter=argv[++i];
            else throw std::invalid_argument("Unknown scene check option");
        }
        auto effect = zanvk::CompileLegacyEffect("scene-colormap",
            Read("wadsrc/static/shaders/glsl/main.vp"),
            Read("wadsrc/static/shaders/glsl/main_colormap.fp")+Read("wadsrc/static/shaders/glsl/func_normal.fp"));
        zanvk::VulkanDevice device(options);
        {
            constexpr uint32_t size=32;
            const auto usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            auto color = std::make_shared<zanvk::Image>(device,size,size,VK_FORMAT_R8G8B8A8_UNORM,usage);
            auto targetCopy = std::make_shared<zanvk::Image>(device,size,size,VK_FORMAT_R8G8B8A8_UNORM,usage);
            auto depth = std::make_shared<zanvk::Image>(device,size,size,VK_FORMAT_D32_SFLOAT_S8_UINT,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
            auto texture = std::make_shared<zanvk::Image>(device,2,2,VK_FORMAT_R8G8B8A8_UNORM,usage);
            VkSamplerCreateInfo samplerInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            samplerInfo.magFilter=samplerInfo.minFilter=VK_FILTER_NEAREST;
            samplerInfo.addressModeU=samplerInfo.addressModeV=samplerInfo.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            auto sampler = std::make_shared<zanvk::SceneSampler>(device,samplerInfo);
            zanvk::PipelineState pipelineState;
            pipelineState.depth=pipelineState.stencil=VK_FORMAT_D32_SFLOAT_S8_UINT;
            pipelineState.depthTest=pipelineState.depthWrite=true;
            auto opaque = std::make_shared<zanvk::ScenePipeline>(device,effect,pipelineState);
            pipelineState.blend=true;
            auto blended = std::make_shared<zanvk::ScenePipeline>(device,effect,pipelineState);
            pipelineState.blend=false; pipelineState.stencilTest=true;
            pipelineState.stencilFront=pipelineState.stencilBack={VK_STENCIL_OP_KEEP,VK_STENCIL_OP_KEEP,VK_STENCIL_OP_KEEP,VK_COMPARE_OP_EQUAL,255,255,0};
            auto stencilPipeline=std::make_shared<zanvk::ScenePipeline>(device,effect,pipelineState);
            zanvk::SceneFrame scene(device);
            zanvk::CommandFrame frame(device); // Destroy/wait commands before scene resources.
            scene.Reset(frame.Begin()); scene.Target(color,depth);
            std::array<uint8_t,16> texels{255,255,255,255, 255,255,255,0, 0,0,0,255, 0,0,0,0};
            scene.Upload(texture,std::as_bytes(std::span(texels)));
            zanvk::EffectState state; state.control[0]=0x206; state.alpha[0]=0.5; state.control[2]=size;
            auto parameters=effect.Parameters(state);
            const float range[3]{1,1,1};
            effect.SetUniform(parameters,effect.FindUniform("colormaprange"),1,3,false,range);
            zanvk::DrawKey key; key.viewport={0,0,float(size),float(size),0,1}; key.scissor={0,0,size,size};
            auto draw = [&](float z, std::array<float,4> tint, std::shared_ptr<zanvk::ScenePipeline> pipeline) {
                std::array<zanvk::Vertex,4> quad;
                quad[0].position={-1,-1,z,1}; quad[1].position={1,-1,z,1}; quad[2].position={1,1,z,1}; quad[3].position={-1,1,z,1};
                quad[0].uv={0,0}; quad[1].uv={1,0}; quad[2].uv={1,1}; quad[3].uv={0,1};
                for(auto &v:quad) v.color=tint;
                zanvk::DrawList list; list.Append(key,zanvk::Primitive::Quads,quad,parameters);
                scene.Draw(list,[&](const auto &) { return zanvk::SceneBindings{pipeline,{texture,{}},{sampler,{}}}; });
            };
            scene.Clear(VK_IMAGE_ASPECT_COLOR_BIT|VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,{0,0,1,1},1,0,{{0,0},{size,size}});
            draw(0,{1,0,0,1},opaque);
            draw(0.5f,{0,1,0,1},opaque); // Behind existing opaque pixels; must not replace them.
            auto first=scene.Readback(color);
            VkImageCopy region{};region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};region.extent={size,size,1};
            scene.Copy(color,targetCopy,region);
            auto copy=scene.Readback(targetCopy);
            scene.Clear(VK_IMAGE_ASPECT_STENCIL_BIT,{},1,3,{{0,0},{size/2,size}});
            key.stencilReference=3;
            draw(-0.25f,{0,1,0,1},stencilPipeline);
            auto second=scene.Readback(color);
            // Readbacks stay owned by the frame even when the client drops texture/pipeline references.
            texture.reset(); sampler.reset(); opaque.reset(); stencilPipeline.reset(); blended.reset();
            frame.Submit(); frame.Wait();
            const auto *a=static_cast<const uint8_t *>(first->mapped);
            const auto *b=static_cast<const uint8_t *>(second->mapped);
            Require(!std::memcmp(a,copy->mapped,size*size*4),"Offscreen copy changed pixels");
            for(unsigned y=0;y<size;++y) for(unsigned x=0;x<size;++x)
            {
                const size_t p=(y*size+x)*4;
                const bool transparent=x>=size/2;
                const bool white=y>=size/2; // Negative viewport keeps the GL texture origin.
                const std::array<uint8_t,4> expected=transparent?std::array<uint8_t,4>{0,0,255,255}:
                    white?std::array<uint8_t,4>{255,0,0,255}:std::array<uint8_t,4>{0,0,0,255};
                Require(!std::memcmp(a+p,expected.data(),4),"Texture/alpha/depth/orientation pixel mismatch");
                auto expectedStencil=expected;
                if(!transparent && white) expectedStencil={0,255,0,255};
                Require(!std::memcmp(b+p,expectedStencil.data(),4),"Stencil pixel mismatch");
            }
            Require(scene.DrawCalls()==3,"Unexpected scene draw count");
            Require(scene.DescriptorAllocations()==2,"Identical scene bindings did not reuse their descriptor");
        }
        {
            const auto usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            auto color=std::make_shared<zanvk::Image>(device,8,8,VK_FORMAT_R8G8B8A8_UNORM,usage);
            auto texture=std::make_shared<zanvk::Image>(device,1,1,VK_FORMAT_R8G8B8A8_UNORM,usage);
            VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            auto sampler=std::make_shared<zanvk::SceneSampler>(device,info);
            auto pipeline=std::make_shared<zanvk::ScenePipeline>(device,effect,zanvk::PipelineState{});
            zanvk::EffectState state;state.control[2]=8;
            auto parameters=effect.Parameters(state);
            const float range[3]{1,1,1};effect.SetUniform(parameters,effect.FindUniform("colormaprange"),1,3,false,range);
            std::array<zanvk::Vertex,4> quad;
            quad[0].position={-1,-1,0,1};quad[1].position={1,-1,0,1};quad[2].position={1,1,0,1};quad[3].position={-1,1,0,1};
            zanvk::DrawKey key;key.viewport={0,0,8,8,0,1};key.scissor={0,0,8,8};
            zanvk::DrawList list;list.Append(key,zanvk::Primitive::Quads,quad,parameters);
            zanvk::SceneFrame scene(device);zanvk::CommandFrame frame(device);
            const std::array<uint8_t,4> white{255,255,255,255},red{255,0,0,255};
            uint64_t allocations=0;
            for(unsigned cycle=0;cycle<4;++cycle)
            {
                scene.Reset(frame.Begin());scene.Target(color);
                if(!(cycle&1))scene.Upload(texture,std::as_bytes(std::span(white)));
                scene.Clear(VK_IMAGE_ASPECT_COLOR_BIT,{0,0,0,0},1,0,{{0,0},{8,8}});
                scene.Draw(list,[&](const auto &){return zanvk::SceneBindings{pipeline,{texture,{}},{sampler,{}}};});
                // A changing transfer/draw order must not churn buffer allocations
                // or let a later upload overwrite an earlier pending draw.
                if(cycle&1)scene.Upload(texture,std::as_bytes(std::span(red)));
                auto pixels=scene.Readback(color);frame.Submit();frame.Wait();
                for(unsigned i=0;i<8*8*4;++i)Require(static_cast<const uint8_t *>(pixels->mapped)[i]==255,"Upload ordering changed pixels");
                if(cycle==0)allocations=scene.UploadAllocations();
                else Require(scene.UploadAllocations()==allocations,"Upload order recreated reusable buffers");
                Require(scene.DescriptorAllocations()==cycle+1,"Descriptor cache survived a retired frame reset");
            }

            // The second draw reuses the first binding with a different scissor.
            // IDs 0 and 128 then compete for the same cache slot.
            auto other=std::make_shared<zanvk::Image>(device,1,1,VK_FORMAT_R8G8B8A8_UNORM,usage);
            scene.Reset(frame.Begin());scene.Target(color);
            scene.Upload(texture,std::as_bytes(std::span(white)));
            const std::array<uint8_t,4> black{0,0,0,255};
            scene.Upload(other,std::as_bytes(std::span(black)));
            scene.Clear(VK_IMAGE_ASPECT_COLOR_BIT,{0,0,0,0},1,0,{{0,0},{8,8}});
            list.Clear();
            for(int column=0;column<4;++column)
            {
                key.scissor={2*column,0,2,8};
                key.textures[0]=column==2 ? 128 : 0;
                list.Append(key,zanvk::Primitive::Quads,quad,parameters);
            }
            unsigned resolutions=0;
            scene.Draw(list,[&](const auto &k){
                ++resolutions;
                return zanvk::SceneBindings{pipeline,{k.textures[0] ? other : texture,{}},{sampler,{}}};
            });
            Require(resolutions<4,"Repeated scene bindings were resolved on every batch");
            auto pixels=scene.Readback(color);frame.Submit();frame.Wait();
            for(unsigned i=0;i<64;++i)
            {
                const auto &expected=(i%8)/2==2 ? black : white;
                Require(!std::memcmp(static_cast<const uint8_t *>(pixels->mapped)+4*i,expected.data(),4),
                        "Repeated or colliding bindings changed the texture or scissor");
            }
            if (device.texturePages)
            {
                const auto paged = zanvk::CompileLegacyEffect("pages",
                    "void main(){gl_Position=gl_Vertex;}",
                    "uniform sampler2D image0; void main(){gl_FragColor=texture2D(image0,vec2(0.5));}", true);
                auto combined = std::make_shared<zanvk::ScenePipeline>(device,paged,zanvk::PipelineState{});
                scene.Reset(frame.Begin());
                scene.Target(color);
                scene.Clear(VK_IMAGE_ASPECT_COLOR_BIT,{0,0,0,0},1,0,{{0,0},{8,8}});
                list.Clear();
                key.scissor={0,0,8,8};
                for(unsigned column=0;column<8;++column)
                {
                    key.textures[0]=column%2;
                    quad[0].position[0]=quad[3].position[0]=column*0.25f-1;
                    quad[1].position[0]=quad[2].position[0]=column*0.25f-0.75f;
                    state.alpha[0]=float(column);
                    list.Append(key,zanvk::Primitive::Quads,quad,paged.Parameters(state),{},true);
                }
                const auto before=scene.DrawCalls();
                scene.Draw(list,[&](const auto &k){
                    return zanvk::SceneBindings{combined,{k.textures[0] ? other : texture,{}},{sampler,{}}};
                });
                auto result=scene.Readback(color);frame.Submit();frame.Wait();
                Require(scene.DrawCalls()==before+1,"Texture page split a compatible batch");
                for(unsigned i=0;i<64;++i)
                    Require(!std::memcmp(static_cast<const uint8_t *>(result->mapped)+4*i,
                            (i%2 ? black : white).data(),4),"Nonuniform texture page pixel mismatch");
                std::cout<<"64 exact alternating texture page pixels passed in one draw\n";
            }
        }
        Require(device.ValidationErrors()==0,"Vulkan validation reported errors");
        std::cout<<"3072 exact scene pixels passed: engine effect, texture upload, alpha, depth, stencil, orientation, copy and retained lifetime\n";
    }
    catch(const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
}
