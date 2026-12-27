#define ZAN_VULKAN_DISPATCH_IMPLEMENTATION
#include "vk_legacy.h"
#include <GL/gl.h>
#include "../gl/api/glext.h"
#include "../gl/api/gl_api.h"
#include "vk_dispatch.h"
#include "vk_scene.h"
#include "vk_swapchain.h"
#include "vk_matrix.h"
#include "vk_profile.h"
#include "vk_frame_handoff.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <map>
#include <bitset>
#include <set>
#include <unordered_map>
#include <stdexcept>

void ZanRestoreOpenGLDispatch();
namespace zanvk
{
namespace
{
constexpr auto ImageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
struct Texture
{
    std::shared_ptr<Image> image;
    GLint minFilter=GL_NEAREST_MIPMAP_LINEAR, magFilter=GL_LINEAR, wrapS=GL_REPEAT, wrapT=GL_REPEAT;
    float anisotropy=1;
    bool mipmap=false;
    std::shared_ptr<SceneSampler> sampler;
};
struct Shader { GLenum stage=0; std::string source, error; };
struct Program
{
    GLuint vertex=0, fragment=0;
    std::string error;
    std::unique_ptr<EffectProgram> effect;
    std::vector<std::byte> parameters;
    uint64_t matrixRevision=0;
    std::array<unsigned,2> textureUnits{};
};
struct Array { const void *pointer=nullptr; GLuint buffer=0; GLint size=0; GLsizei stride=0; bool enabled=false; };
struct Target { GLuint texture=0, depth=0; std::shared_ptr<Image> color, depthImage; };
struct MatrixStack { std::vector<Matrix> values{IdentityMatrix()}; };

VkCompareOp Compare(GLenum value)
{
    if(value<GL_NEVER || value>GL_ALWAYS) throw std::invalid_argument("Invalid scene comparison");
    return static_cast<VkCompareOp>(value-GL_NEVER);
}
VkBlendFactor Blend(GLenum value)
{
    switch(value)
    {
    case GL_ZERO:return VK_BLEND_FACTOR_ZERO;case GL_ONE:return VK_BLEND_FACTOR_ONE;
    case GL_SRC_COLOR:return VK_BLEND_FACTOR_SRC_COLOR;case GL_ONE_MINUS_SRC_COLOR:return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case GL_DST_COLOR:return VK_BLEND_FACTOR_DST_COLOR;case GL_ONE_MINUS_DST_COLOR:return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case GL_SRC_ALPHA:return VK_BLEND_FACTOR_SRC_ALPHA;case GL_ONE_MINUS_SRC_ALPHA:return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case GL_DST_ALPHA:return VK_BLEND_FACTOR_DST_ALPHA;case GL_ONE_MINUS_DST_ALPHA:return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case GL_SRC_ALPHA_SATURATE:return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    default:throw std::invalid_argument("Unsupported scene blend factor");
    }
}
VkStencilOp Stencil(GLenum value)
{
    switch(value)
    {
    case GL_KEEP:return VK_STENCIL_OP_KEEP;case GL_ZERO:return VK_STENCIL_OP_ZERO;case GL_REPLACE:return VK_STENCIL_OP_REPLACE;
    case GL_INCR:return VK_STENCIL_OP_INCREMENT_AND_CLAMP;case GL_DECR:return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case GL_INVERT:return VK_STENCIL_OP_INVERT;case GL_INCR_WRAP:return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case GL_DECR_WRAP:return VK_STENCIL_OP_DECREMENT_AND_WRAP;default:throw std::invalid_argument("Unsupported stencil operation");
    }
}
Primitive ConvertPrimitive(GLenum value)
{
    switch(value)
    {
    case GL_POINTS:return Primitive::Points;case GL_LINES:return Primitive::Lines;case GL_LINE_STRIP:return Primitive::LineStrip;
    case GL_TRIANGLES:return Primitive::Triangles;case GL_TRIANGLE_STRIP:return Primitive::TriangleStrip;
    case GL_TRIANGLE_FAN:return Primitive::TriangleFan;case GL_QUADS:return Primitive::Quads;case GL_QUAD_STRIP:return Primitive::QuadStrip;
    default:throw std::invalid_argument("Unsupported scene primitive");
    }
}

class LegacyContext
{
public:
    VulkanDevice device;
    FrameHandoff handoff{device};
    std::unique_ptr<Swapchain> swapchain;
    std::array<std::unique_ptr<SceneFrame>,2> scenes;
    std::array<std::unique_ptr<CommandFrame>,2> frames;
    std::shared_ptr<Image> screenColor,screenDepth,screenMultisample;
    VkSampleCountFlagBits samples=VK_SAMPLE_COUNT_1_BIT;
    unsigned frameIndex=0, width,height,activeTexture=0;
    std::unordered_map<GLuint,Texture> textures;
    std::map<GLuint,Shader> shaders;
    std::map<GLuint,Program> programs;
    std::map<GLuint,std::vector<std::byte>> buffers;
    std::map<GLuint,Target> targets;
    std::map<GLuint,std::shared_ptr<Image>> renderbuffers;
    // Every component is a 32-bit flag, enum, ID or exact float bit pattern.
    // Pipeline and sampler handles in the draw stream remain 64-bit.
    using PipelineKey=std::array<uint32_t,31>;
    using SamplerKey=std::array<uint64_t,5>;
    std::map<PipelineKey,std::shared_ptr<ScenePipeline>> pipelines;
    // Sprite effects alternate a small number of blend modes and programs.
    // The owning map never erases a pipeline during the context lifetime.
    using PipelineEntry = decltype(pipelines)::value_type;
    std::array<const PipelineEntry *, 64> recentPipelines{};
    std::map<SamplerKey,std::shared_ptr<SceneSampler>> samplerCache;
    std::unordered_map<uint64_t,std::shared_ptr<ScenePipeline>> pipelineIDs;
    std::unordered_map<uint64_t,std::shared_ptr<SceneSampler>> samplerIDs;
    GLuint nextID=1,programID=0,arrayBuffer=0,indexBuffer=0,targetID=0,renderbufferID=0;
    // Map element addresses survive insertions and rehash. Clear bindings
    // before erasing their entries. Queued draws still resolve their own IDs.
    Program *currentProgram = nullptr;
    struct TextureBinding { GLuint id; Texture *texture; };
    TextureBinding defaultTexture{};
    std::array<TextureBinding,8> boundTextures{};
    struct FixedUniforms
    {
        int textureEnabled, secondaryMode, sphereMap, fogEnabled, textureMode, fogDensity, fogColor;
    } fixedUniforms{};

    void CacheFixedUniforms(const EffectProgram &effect)
    {
        fixedUniforms = {
            effect.FindUniform("textureEnabled"), effect.FindUniform("secondaryMode"),
            effect.FindUniform("sphereMap"), effect.FindUniform("fogEnabled"),
            effect.FindUniform("textureMode"), effect.FindUniform("fogDensity"),
            effect.FindUniform("fogColor")
        };
    }
    std::array<bool,8> textureEnabled{};
    // Core and extension capabilities fit in 16 bits. Preserve the old
    // behavior for unknown larger values passed through the GL dispatch.
    struct Capabilities
    {
        std::bitset<65536> bits;
        std::set<GLenum> other;
        Capabilities() { bits.set(GL_DITHER); }
        bool contains(GLenum cap) const { return cap < bits.size() ? bits[cap] : other.contains(cap); }
        void insert(GLenum cap) { if (cap < bits.size()) bits.set(cap); else other.insert(cap); }
        void erase(GLenum cap) { if (cap < bits.size()) bits.reset(cap); else other.erase(cap); }
    } enabled;
    Array vertexArray,uvArray;
    MatrixStack modelView,projection;
    std::array<MatrixStack,8> textureMatrices;
    GLenum matrixMode=GL_MODELVIEW;
    uint64_t matrixRevision=1;
    bool normalDirty=false;
    bool standardSpriteProjection=false;
    EffectState effectState;
    PipelineState state;
    DrawKey key;
    DrawList draws;
    struct SpriteMotion { size_t first; std::array<float, 3> delta; };
    std::vector<SpriteMotion> motion;
    std::shared_ptr<Image> redrawColor, redrawDepth;
    bool supportsRedraw = false;
    Vertex current;
    std::vector<Vertex> primitiveVertices, arrayVertices;
    std::vector<Vertex> lightVertices;
    std::vector<uint32_t> lightFans;
    VkBlendOp lightBlend = VK_BLEND_OP_ADD;
    GLenum primitive=0;
    bool insideBegin=false, targetDirty=false;
    std::array<float,4> clearColor{};
    float clearDepth=1;
    GLenum alphaFunction=GL_ALWAYS;
    float alphaReference=0;
    int packAlignment=4,unpackAlignment=4;
    std::array<GLint,8> textureEnvMode{GL_MODULATE,GL_MODULATE,GL_MODULATE,GL_MODULATE,GL_MODULATE,GL_MODULATE,GL_MODULATE,GL_MODULATE};
    std::array<std::map<GLenum,GLint>,8> textureEnv;
    float fogDensity=0;
    std::array<float,4> fogColor{};

    LegacyContext(HWND window,unsigned w,unsigned h,bool validation,unsigned requestedSamples):device({window,validation,{}}),width(w),height(h)
    {
        const auto sampleMask=device.properties.limits.framebufferColorSampleCounts &
            device.properties.limits.framebufferDepthSampleCounts & device.properties.limits.framebufferStencilSampleCounts;
        for(unsigned candidate=2;candidate<=64 && candidate<=requestedSamples;candidate*=2)
            if(sampleMask & candidate)samples=static_cast<VkSampleCountFlagBits>(candidate);
        if(samples!=VK_SAMPLE_COUNT_1_BIT)
            screenMultisample=std::make_shared<Image>(device,w,h,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT,1,samples);
        screenColor=std::make_shared<Image>(device,w,h,VK_FORMAT_R8G8B8A8_UNORM,ImageUsage);
        constexpr auto depthFormat = VK_FORMAT_D32_SFLOAT_S8_UINT;
        constexpr auto aspects = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        constexpr auto transfers = VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        VkFormatProperties properties{};
        device.GetFormatProperties(device.physical, depthFormat, &properties);
        if (!screenMultisample && (properties.optimalTilingFeatures & transfers) == transfers)
        {
            try
            {
                screenDepth = std::make_shared<Image>(device, w, h, depthFormat,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, aspects);
                supportsRedraw = true;
            }
            catch (const std::runtime_error &) {} // Retry with the original usage below.
        }
        if (!screenDepth)
            screenDepth = std::make_shared<Image>(device, w, h, depthFormat,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, aspects, 1, samples);
        swapchain=std::make_unique<Swapchain>(device,window,false);
        for(unsigned i=0;i<2;++i) { scenes[i]=std::make_unique<SceneFrame>(device);frames[i]=std::make_unique<CommandFrame>(device); }
        key.viewport={0,0,float(w),float(h),0,1};key.scissor={0,0,int(w),int(h)};
        state.depthWrite=true;state.stencilFront.compareOp=VK_COMPARE_OP_ALWAYS;
        state.stencilFront.compareMask=state.stencilFront.writeMask=255;state.stencilBack=state.stencilFront;
        Scene().Reset(Frame().Begin());BindTarget();
        textures[0].image=std::make_shared<Image>(device,1,1,VK_FORMAT_R8G8B8A8_UNORM,ImageUsage);
        std::array<std::byte,4> white{std::byte{255},std::byte{255},std::byte{255},std::byte{255}};
        Scene().Upload(textures[0].image,white);
        defaultTexture = {0, &textures.at(0)};
        boundTextures.fill(defaultTexture);
        Program fixed;
        fixed.effect=std::make_unique<EffectProgram>(CompileLegacyEffect("fixed scene state",R"(
varying vec4 pixelpos;
uniform int sphereMap;
void main(){vec4 world=gl_TextureMatrix[7]*gl_Vertex;pixelpos=gl_ModelViewMatrix*world;
gl_Position=gl_ProjectionMatrix*pixelpos;gl_FrontColor=gl_Color;gl_TexCoord[0]=gl_TextureMatrix[0]*gl_MultiTexCoord0;
gl_TexCoord[1]=gl_TextureMatrix[1]*gl_MultiTexCoord1;
if(sphereMap!=0){vec3 r=reflect(normalize(pixelpos.xyz),normalize(gl_NormalMatrix*gl_Normal));
float m=2*length(vec3(r.xy,r.z+1));gl_TexCoord[0].xy=r.xy/m+0.5;}}
)",R"(
uniform sampler2D tex; uniform sampler2D texture2; uniform int textureEnabled; uniform int textureMode;
uniform int secondaryMode;
uniform int fogEnabled; uniform float fogDensity; uniform vec4 fogColor;
varying vec4 pixelpos;
void main(){vec4 t=textureEnabled!=0?texture2D(tex,gl_TexCoord[0].xy):vec4(1);
if(textureMode==1)t.rgb=vec3(1); if(textureMode==2)t.a=1;
if(textureMode==3)t.rgb=1-t.rgb; if(textureMode==4){t.rgb=1-t.rgb;t.a=1;}
gl_FragColor=t*gl_Color;
if(secondaryMode==1)gl_FragColor.rgb=texture2D(texture2,gl_TexCoord[1].xy).rgb;
else if(secondaryMode==2)gl_FragColor*=texture2D(texture2,gl_TexCoord[1].xy);
if(fogEnabled!=0)gl_FragColor.rgb=mix(fogColor.rgb,gl_FragColor.rgb,clamp(exp(-fogDensity*abs(pixelpos.z)),0,1));}
)"));
        fixed.textureUnits[1]=1;
        fixed.parameters=fixed.effect->Parameters(effectState);
        CacheFixedUniforms(*fixed.effect);
        currentProgram = &programs.emplace(0, std::move(fixed)).first->second;
    }
    ~LegacyContext()
    {
        // Shutdown normally drains explicitly. Also cover static destruction.
        handoff.Stop();
        sceneProfile.Report();
        // No command can reference a destroyed texture, descriptor or pipeline.
        try
        {
            if (!handoff.Failed()) { Flush(); Scene().EndRendering(); Frame().Submit(); }
            device.WaitIdle();
        }
        catch (...) { device.DeviceWaitIdle(device.device); }
        frames={};scenes={};swapchain.reset();
    }
    SceneFrame &Scene() { return *scenes[frameIndex]; }
    CommandFrame &Frame() { return *frames[frameIndex]; }
    Matrix &MatrixValue()
    {
        if(matrixMode==GL_MODELVIEW)return modelView.values.back();
        if(matrixMode==GL_PROJECTION)return projection.values.back();
        return textureMatrices[activeTexture].values.back();
    }
    MatrixStack &Stack()
    {
        if(matrixMode==GL_MODELVIEW)return modelView;if(matrixMode==GL_PROJECTION)return projection;
        return textureMatrices[activeTexture];
    }
    void MatrixChanged()
    {
        ++matrixRevision;
        if(matrixMode==GL_MODELVIEW)normalDirty=true;
    }
    void Multiply(const Matrix &m) { MatrixValue()=MultiplyMatrix(MatrixValue(),m);MatrixChanged(); }
    const std::shared_ptr<Image> &ColorTarget()
    {
        if(targetDirty)BindTarget();
        if(targetDirty)throw std::runtime_error("Incomplete native framebuffer");
        return targetID?targets.at(targetID).color:screenColor;
    }
    void BindTarget()
    {
        if(!targetID)Scene().Target(screenMultisample?screenMultisample:screenColor,screenDepth,true,screenMultisample?screenColor:nullptr);
        else
        {
            const auto &target=targets.at(targetID);
            if(!target.color || (target.depthImage && (target.color->extent.width!=target.depthImage->extent.width || target.color->extent.height!=target.depthImage->extent.height)))
            { Scene().EndRendering();targetDirty=true;return; }
            Scene().Target(target.color,target.depthImage,false);
        }
        targetDirty=false;
    }
    void Record()
    {
        Scene().Draw(draws,[&](const DrawKey &k) {
            SceneBindings b;b.pipeline=pipelineIDs.at(k.pipeline);
            for(unsigned i=0;i<b.pipeline->textureCount;++i) { b.textures[i]=textures.at(static_cast<GLuint>(k.textures[i])).image;b.samplers[i]=samplerIDs.at(k.samplers[i]); }
            return b;
        });
    }
    void Flush()
    {
        Record();
        draws.Clear();
        motion.clear();
    }
    const std::shared_ptr<SceneSampler> &Sampler(Texture &texture)
    {
        ProfileScope measure(ProfilePhase::Sampler,64);
        // Texture parameter setters invalidate this cache on a bitwise
        // change. The context still owns the old sampler through samplerIDs.
        if (texture.sampler) return texture.sampler;
        SamplerKey k{uint64_t(texture.minFilter),uint64_t(texture.magFilter),uint64_t(texture.wrapS),uint64_t(texture.wrapT),std::bit_cast<uint32_t>(texture.anisotropy)};
        if (auto it = samplerCache.find(k); it != samplerCache.end())
            return texture.sampler = it->second;
        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.magFilter=texture.magFilter==GL_NEAREST?VK_FILTER_NEAREST:VK_FILTER_LINEAR;
        info.minFilter=(texture.minFilter==GL_NEAREST || texture.minFilter==GL_NEAREST_MIPMAP_NEAREST || texture.minFilter==GL_NEAREST_MIPMAP_LINEAR)?VK_FILTER_NEAREST:VK_FILTER_LINEAR;
        info.mipmapMode=(texture.minFilter==GL_LINEAR_MIPMAP_LINEAR || texture.minFilter==GL_NEAREST_MIPMAP_LINEAR)?VK_SAMPLER_MIPMAP_MODE_LINEAR:VK_SAMPLER_MIPMAP_MODE_NEAREST;
        info.addressModeU=texture.wrapS==GL_REPEAT?VK_SAMPLER_ADDRESS_MODE_REPEAT:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.addressModeV=texture.wrapT==GL_REPEAT?VK_SAMPLER_ADDRESS_MODE_REPEAT:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.maxLod=(texture.minFilter==GL_NEAREST || texture.minFilter==GL_LINEAR)?0:VK_LOD_CLAMP_NONE;
        info.anisotropyEnable=device.samplerAnisotropy && texture.anisotropy>1;
        info.maxAnisotropy=std::clamp(texture.anisotropy,1.f,device.properties.limits.maxSamplerAnisotropy);
        auto result=std::make_shared<SceneSampler>(device,info);samplerCache.emplace(k,result);
        samplerIDs.emplace(reinterpret_cast<uint64_t>(result.get()),result);
        return texture.sampler=result;
    }
    void Capture(GLenum mode, std::span<const Vertex> vertices, std::span<const uint32_t> fans = {},
                 const VkBlendOp *overrideBlend = nullptr)
    {
        ProfileScope measure(ProfilePhase::Capture,64);
        auto &program = *currentProgram;
        if(!program.effect)throw std::runtime_error("Drawing with an unlinked native effect");
        // Each program owns its parameter bytes. The matrix prefix stays
        // valid across draws and program switches until a stack changes.
        constexpr auto matrixBytes=offsetof(EffectState,clipPlanes);
        if(program.matrixRevision!=matrixRevision)
        {
            effectState.modelView=modelView.values.back();effectState.projection=projection.values.back();
            for(unsigned i=0;i<8;++i)effectState.textureMatrix[i]=textureMatrices[i].values.back();
            if(normalDirty){effectState.normalMatrix=TransposeMatrix(InverseMatrix(effectState.modelView));normalDirty=false;}
            std::memcpy(program.parameters.data(),&effectState,matrixBytes);
            program.matrixRevision=matrixRevision;
        }
        effectState.control[0]=enabled.contains(GL_ALPHA_TEST)?alphaFunction:0;
        const auto extent = ColorTarget()->extent;
        effectState.control[3]=targetID==0;effectState.control[2]=extent.height;effectState.alpha[0]=alphaReference;
        // Clip planes, alpha state and render target can change independently.
        std::memcpy(program.parameters.data()+matrixBytes,reinterpret_cast<const std::byte *>(&effectState)+matrixBytes,
                    sizeof(effectState)-matrixBytes);
        if(!programID)
        {
            auto integer=[&](int location,int v){program.effect->SetUniform(program.parameters,location,1,1,true,&v);};
            integer(fixedUniforms.textureEnabled,textureEnabled[0]);
            integer(fixedUniforms.secondaryMode,textureEnabled[1]?(textureEnvMode[1]==GL_COMBINE?1:2):0);
            integer(fixedUniforms.sphereMap, enabled.contains(GL_TEXTURE_GEN_S) && enabled.contains(GL_TEXTURE_GEN_T));
            integer(fixedUniforms.fogEnabled, enabled.contains(GL_FOG));
            const auto &env=textureEnv[0];int textureMode=0;
            if(textureEnvMode[0]==GL_COMBINE)
            {
                if(auto it=env.find(GL_COMBINE_RGB);it!=env.end() && it->second==GL_REPLACE)textureMode=1;
                else if(auto it=env.find(GL_OPERAND0_RGB);it!=env.end() && it->second==GL_ONE_MINUS_SRC_COLOR)textureMode=3;
                if(auto it=env.find(GL_COMBINE_ALPHA);it!=env.end() && it->second==GL_REPLACE)textureMode=textureMode==3?4:2;
            }
            integer(fixedUniforms.textureMode,textureMode);
            program.effect->SetUniform(program.parameters,fixedUniforms.fogDensity,1,1,false,&fogDensity);
            program.effect->SetUniform(program.parameters,fixedUniforms.fogColor,1,4,false,fogColor.data());
        }
        const auto prim=ConvertPrimitive(mode);
        auto ps=state;ps.samples=targetID?VK_SAMPLE_COUNT_1_BIT:samples;
        if (overrideBlend) ps.blendOperation = *overrideBlend;
        if(targetID)ps.front=ps.front==VK_FRONT_FACE_CLOCKWISE?VK_FRONT_FACE_COUNTER_CLOCKWISE:VK_FRONT_FACE_CLOCKWISE;
        ps.topology=prim==Primitive::Points?VK_PRIMITIVE_TOPOLOGY_POINT_LIST:(prim==Primitive::Lines || prim==Primitive::LineStrip)?VK_PRIMITIVE_TOPOLOGY_LINE_LIST:VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        ps.depthTest=enabled.contains(GL_DEPTH_TEST);ps.depthClamp=enabled.contains(GL_DEPTH_CLAMP);
        ps.stencilTest=enabled.contains(GL_STENCIL_TEST);ps.blend=enabled.contains(GL_BLEND);
        ps.cull=enabled.contains(GL_CULL_FACE)?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_NONE;
        ps.depthBias=enabled.contains(GL_POLYGON_OFFSET_FILL);
        const auto targetDepth=targetID?(targets.at(targetID).depthImage!=nullptr):true;
        ps.depth=ps.stencil=targetDepth?VK_FORMAT_D32_SFLOAT_S8_UINT:VK_FORMAT_UNDEFINED;
        PipelineKey pkey{
            programID, uint32_t(ps.samples), uint32_t(ps.topology), ps.cull, uint32_t(ps.front),
            ps.depthTest, ps.depthWrite, ps.depthClamp, uint32_t(ps.depthCompare), ps.stencilTest,
            ps.blend, uint32_t(ps.sourceBlend), uint32_t(ps.destinationBlend), uint32_t(ps.blendOperation),
            ps.colorMask, ps.depthBias, std::bit_cast<uint32_t>(ps.biasConstant),
            std::bit_cast<uint32_t>(ps.biasSlope), uint32_t(ps.depth)
        };
        size_t keyIndex = 19;
        for (const auto &s : {ps.stencilFront, ps.stencilBack})
        {
            pkey[keyIndex++] = uint32_t(s.failOp);
            pkey[keyIndex++] = uint32_t(s.passOp);
            pkey[keyIndex++] = uint32_t(s.depthFailOp);
            pkey[keyIndex++] = uint32_t(s.compareOp);
            pkey[keyIndex++] = s.compareMask;
            pkey[keyIndex++] = s.writeMask;
        }
        const size_t slot = (programID * 13u + ps.sourceBlend + ps.destinationBlend * 7u +
                             ps.blendOperation * 17u + ps.depthWrite * 3u) % recentPipelines.size();
        auto &cached = recentPipelines[slot];
        if (!cached || cached->first != pkey)
        {
            auto entry = pipelines.try_emplace(pkey).first;
            if (!entry->second)
            {
                auto created = std::make_shared<ScenePipeline>(device, *program.effect, ps);
                pipelineIDs.emplace(reinterpret_cast<uint64_t>(created.get()), created);
                entry->second = std::move(created);
            }
            cached = &*entry;
        }
        const auto &pipeline = cached->second;
        auto drawkey=key;drawkey.pipeline=reinterpret_cast<uint64_t>(pipeline.get());
        if(!enabled.contains(GL_SCISSOR_TEST))drawkey.scissor={0,0,int(extent.width),int(extent.height)};
        for(unsigned i=0;i<pipeline->textureCount;++i)
        {
            const auto unit = program.textureUnits[i];
            const auto &binding = (!programID && !textureEnabled[unit]) ? defaultTexture : boundTextures.at(unit);
            auto &texture = *binding.texture;
            if(!texture.image)throw std::runtime_error("Scene uses an uninitialized texture");
            drawkey.textures[i] = binding.id;
            drawkey.samplers[i] = reinterpret_cast<uint64_t>(Sampler(texture).get());
        }
        draws.Append(drawkey, prim, vertices, program.parameters, fans, program.effect->texturePage, program.matrixRevision);
    }
    void Finish()
    {
        Flush();Scene().EndRendering();Frame().Submit();Frame().Wait();Scene().Reset(Frame().Begin());BindTarget();
    }
    // Preserve the prefix already emitted before the final ordered draw
    // list. Include depth and stencil so the same geometry still occludes
    // the redraw. Both images are private to the presentation context.
    bool SaveBackground()
    {
        // Allocation is optional. Only recover before recording any commands.
        if (!redrawColor)
        {
            try
            {
                auto color = std::make_shared<Image>(device, width, height, screenColor->format, ImageUsage);
                redrawDepth = std::make_shared<Image>(device, width, height, screenDepth->format,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
                redrawColor = std::move(color);
            }
            catch (const std::exception &error)
            {
                std::fprintf(stderr, "Vulkan sprite interpolation disabled: %s\n", error.what());
                supportsRedraw = false;
                return false;
            }
        }
        VkImageCopy copy{};
        copy.extent = {width, height, 1};
        copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        Scene().Copy(screenColor, redrawColor, copy);
        for (auto aspect : {VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_ASPECT_STENCIL_BIT})
        {
            copy.srcSubresource.aspectMask = copy.dstSubresource.aspectMask = aspect;
            Scene().Copy(screenDepth, redrawDepth, copy);
        }
        return true;
    }

    bool Submit(Image &output, bool acquired = false)
    {
        Record();
        Scene().EndRendering();
        output.Barrier(Frame().command,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            VK_ACCESS_2_MEMORY_WRITE_BIT|VK_ACCESS_2_MEMORY_READ_BIT,VK_PIPELINE_STAGE_2_BLIT_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
        Frame().Submit();
        const bool visible = acquired || swapchain->Begin() != VK_NULL_HANDLE;
        if (visible) swapchain->Present(output);
        frameIndex=(frameIndex+1)%2;
        { ProfileScope wait(ProfilePhase::ReuseWait);Scene().Reset(Frame().Begin()); }
        BindTarget();
        return visible;
    }
    bool CanRedraw() const
    {
        return supportsRedraw && motion.size() >= 16 && swapchain->AllowsRedraw() &&
            screenColor->layout != VK_IMAGE_LAYOUT_UNDEFINED && screenDepth->layout != VK_IMAGE_LAYOUT_UNDEFINED;
    }
    void Swap()
    {
        bool redraw;
        bool visible;
        {
            ProfileScope measure(ProfilePhase::Present);
            redraw = FrameHandoff::OnWorker() && handoff.IdleFor(0) && SaveBackground();
            visible = Submit(*screenColor);
        }
        // The first frame has its own uploaded vertices. Reuse only the
        // CPU data for a single intermediate frame if the game is busy.
        // The game may already be modifying actors. All motion, transforms
        // and bindings come from the handed-off frame. After acquiring a
        // display image we must submit it, even if the game wakes up.
        if (redraw && visible && handoff.IdleFor(10) && frames[frameIndex ^ 1]->Ready() &&
            handoff.IdleFor(0) && swapchain->Begin(true))
        {
            ProfileScope measure(ProfilePhase::Present);
            for (const auto &m : motion) draws.TranslateSprite(m.first, m.delta);
            Scene().Target(redrawColor, redrawDepth);
            Submit(*redrawColor, true);
        }
        draws.Clear();
        motion.clear();
        sceneProfile.EndFrame();
    }
};
std::unique_ptr<LegacyContext> context;
void (*reportFatalError)(const char *) = nullptr;
LegacyContext &C()
{
    if (!context) throw std::logic_error("Native renderer is not initialized");
    // Acquire verifies the frontend thread and restores device ownership.
    context->handoff.Acquire();
    return *context;
}

void APIENTRY Begin(GLenum mode){auto &c=C();if(c.insideBegin)throw std::logic_error("Nested scene primitive");ConvertPrimitive(mode);c.insideBegin=true;c.primitive=mode;c.primitiveVertices.clear();}
void APIENTRY End(){auto &c=C();if(!c.insideBegin)throw std::logic_error("Unmatched scene primitive");c.insideBegin=false;c.Capture(c.primitive,c.primitiveVertices);}
void APIENTRY Vertex3f(GLfloat x,GLfloat y,GLfloat z){auto &c=C();if(!c.insideBegin)throw std::logic_error("Vertex outside scene primitive");c.current.position={x,y,z,1};c.primitiveVertices.push_back(c.current);}
void APIENTRY Vertex3fv(const GLfloat *p){Vertex3f(p[0],p[1],p[2]);}
void APIENTRY Vertex2f(GLfloat x,GLfloat y){Vertex3f(x,y,0);}
void APIENTRY Vertex2d(GLdouble x,GLdouble y){Vertex3f(float(x),float(y),0);}
void APIENTRY Vertex2i(GLint x,GLint y){Vertex3f(float(x),float(y),0);}
void APIENTRY TexCoord2f(GLfloat x,GLfloat y){C().current.uv={x,y};}
void APIENTRY TexCoord2fv(const GLfloat *p){TexCoord2f(p[0],p[1]);}
void APIENTRY Color4f(GLfloat r,GLfloat g,GLfloat b,GLfloat a){C().current.color={r,g,b,a};}
void APIENTRY Color4fv(const GLfloat *p){Color4f(p[0],p[1],p[2],p[3]);}
void APIENTRY Color3f(GLfloat r,GLfloat g,GLfloat b){Color4f(r,g,b,1);}
void APIENTRY Color4ub(GLubyte r,GLubyte g,GLubyte b,GLubyte a){Color4f(r/255.f,g/255.f,b/255.f,a/255.f);}
void APIENTRY Color3ub(GLubyte r,GLubyte g,GLubyte b){Color4ub(r,g,b,255);}
void APIENTRY Normal3fv(const GLfloat *p){C().current.normal={p[0],p[1],p[2]};}
void APIENTRY VertexAttrib1f(GLuint index,GLfloat x){if(index!=13)throw std::invalid_argument("Unknown scalar scene attribute");C().current.light=x;}
void APIENTRY VertexAttrib2f(GLuint index,GLfloat x,GLfloat y){if(index!=15)throw std::invalid_argument("Unknown pair scene attribute");C().current.glow={x,y};}
void APIENTRY VertexAttrib4f(GLuint index,GLfloat x,GLfloat y,GLfloat z,GLfloat w){if(index!=14)throw std::invalid_argument("Unknown vector scene attribute");C().current.fog={x,y,z,w};}
void APIENTRY ActiveTexture(GLenum unit){if(unit<GL_TEXTURE0 || unit>=GL_TEXTURE0+8)throw std::invalid_argument("Texture unit out of range");C().activeTexture=unit-GL_TEXTURE0;}
void APIENTRY MultiTexCoord2f(GLenum unit,GLfloat x,GLfloat y){if(unit==GL_TEXTURE0)TexCoord2f(x,y);else if(unit==GL_TEXTURE1)C().current.uv1={x,y};else throw std::invalid_argument("Unsupported texture coordinate unit");}

void APIENTRY Enable(GLenum cap){auto &c=C();if(cap==GL_TEXTURE_2D){c.textureEnabled[c.activeTexture]=true;return;}c.enabled.insert(cap);if(cap>=GL_CLIP_PLANE0 && cap<GL_CLIP_PLANE0+6)c.effectState.control[1]|=1u<<(cap-GL_CLIP_PLANE0);}
void APIENTRY Disable(GLenum cap){auto &c=C();if(cap==GL_TEXTURE_2D){c.textureEnabled[c.activeTexture]=false;return;}c.enabled.erase(cap);if(cap>=GL_CLIP_PLANE0 && cap<GL_CLIP_PLANE0+6)c.effectState.control[1]&=~(1u<<(cap-GL_CLIP_PLANE0));}
GLboolean APIENTRY IsEnabled(GLenum cap){auto &c=C();return (cap==GL_TEXTURE_2D?c.textureEnabled[c.activeTexture]:c.enabled.contains(cap))?GL_TRUE:GL_FALSE;}
void APIENTRY AlphaFunc(GLenum func,GLclampf ref){Compare(func);C().alphaFunction=func;C().alphaReference=std::clamp(ref,0.f,1.f);}
void APIENTRY BlendFunc(GLenum source,GLenum destination){C().state.sourceBlend=Blend(source);C().state.destinationBlend=Blend(destination);}
void APIENTRY BlendEquation(GLenum equation)
{
    auto &s=C().state;
    switch(equation)
    {
    // gl_GetRenderStyle maps STYLEOP_None to zero. OpenGL rejects that enum
    // without changing its blend state; preserve the same state here.
    case 0:break;
    case GL_FUNC_ADD:s.blendOperation=VK_BLEND_OP_ADD;break;
    case GL_FUNC_SUBTRACT:s.blendOperation=VK_BLEND_OP_SUBTRACT;break;
    case GL_FUNC_REVERSE_SUBTRACT:s.blendOperation=VK_BLEND_OP_REVERSE_SUBTRACT;break;
    default:throw std::invalid_argument("Unsupported blend equation: "+std::to_string(equation));
    }
}
void APIENTRY ColorMask(GLboolean r,GLboolean g,GLboolean b,GLboolean a){C().state.colorMask=(r?1:0)|(g?2:0)|(b?4:0)|(a?8:0);}
void APIENTRY DepthFunc(GLenum func){C().state.depthCompare=Compare(func);}
void APIENTRY DepthMask(GLboolean enabled){C().state.depthWrite=enabled!=0;}
void APIENTRY DepthRange(GLclampd nearValue,GLclampd farValue){C().key.viewport[4]=float(std::clamp(nearValue,0.,1.));C().key.viewport[5]=float(std::clamp(farValue,0.,1.));}
void APIENTRY FrontFace(GLenum winding){if(winding!=GL_CW && winding!=GL_CCW)throw std::invalid_argument("Invalid face winding");C().state.front=winding==GL_CCW?VK_FRONT_FACE_COUNTER_CLOCKWISE:VK_FRONT_FACE_CLOCKWISE;}
void APIENTRY PolygonOffset(GLfloat factor,GLfloat units){C().state.biasConstant=units;C().state.biasSlope=factor;}
void APIENTRY StencilFunc(GLenum func,GLint ref,GLuint mask){auto &c=C();c.state.stencilFront.compareOp=c.state.stencilBack.compareOp=Compare(func);c.state.stencilFront.compareMask=c.state.stencilBack.compareMask=mask;c.key.stencilReference=std::clamp(ref,0,255);}
void APIENTRY StencilOp(GLenum fail,GLenum depthFail,GLenum pass){auto &s=C().state;s.stencilFront.failOp=Stencil(fail);s.stencilFront.depthFailOp=Stencil(depthFail);s.stencilFront.passOp=Stencil(pass);s.stencilFront.writeMask=255;s.stencilBack=s.stencilFront;}
void APIENTRY Viewport(GLint x,GLint y,GLsizei w,GLsizei h){if(w<0 || h<0)throw std::invalid_argument("Invalid viewport");auto &v=C().key.viewport;v[0]=float(x);v[1]=float(y);v[2]=float(w);v[3]=float(h);}
void APIENTRY Scissor(GLint x,GLint y,GLsizei w,GLsizei h){if(w<0 || h<0)throw std::invalid_argument("Invalid scissor");C().key.scissor={x,y,w,h};}
void APIENTRY ClearColor(GLclampf r,GLclampf g,GLclampf b,GLclampf a){C().clearColor={r,g,b,a};}
void APIENTRY ClearDepth(GLclampd value){C().clearDepth=float(std::clamp(value,0.,1.));}
void APIENTRY Clear(GLbitfield bits)
{
    auto &c=C();c.Flush();auto image=c.ColorTarget();VkRect2D rect{{0,0},image->extent};
    if(c.enabled.contains(GL_SCISSOR_TEST))
    {
        auto s=c.key.scissor;int l=std::max(0,s[0]),b=std::max(0,s[1]),r=std::min(int(image->extent.width),s[0]+s[2]),t=std::min(int(image->extent.height),s[1]+s[3]);
        if(r<=l || t<=b)return;rect={{l,c.targetID?b:int(image->extent.height)-t},{uint32_t(r-l),uint32_t(t-b)}};
    }
    VkImageAspectFlags aspects=0;if(bits&GL_COLOR_BUFFER_BIT)aspects|=VK_IMAGE_ASPECT_COLOR_BIT;
    if((bits&GL_DEPTH_BUFFER_BIT) && c.state.depthWrite)aspects|=VK_IMAGE_ASPECT_DEPTH_BIT;if(bits&GL_STENCIL_BUFFER_BIT)aspects|=VK_IMAGE_ASPECT_STENCIL_BIT;
    if(c.state.colorMask==0)aspects&=~VK_IMAGE_ASPECT_COLOR_BIT;
    else if((aspects&VK_IMAGE_ASPECT_COLOR_BIT) && c.state.colorMask!=15)throw std::runtime_error("Partially masked scene clear requires a draw implementation");
    c.Scene().Clear(aspects,c.clearColor,c.clearDepth,0,rect);
}
void APIENTRY Flush(){C().Flush();}
void APIENTRY Finish(){C().Finish();}
void APIENTRY MatrixMode(GLenum mode){if(mode!=GL_MODELVIEW && mode!=GL_PROJECTION && mode!=GL_TEXTURE)throw std::invalid_argument("Invalid matrix mode");C().matrixMode=mode;}
void APIENTRY LoadIdentity(){auto &c=C();c.MatrixValue()=IdentityMatrix();c.MatrixChanged();}
void APIENTRY PushMatrix(){auto &s=C().Stack().values;s.push_back(s.back());}
void APIENTRY PopMatrix(){auto &c=C();auto &s=c.Stack().values;if(s.size()==1)throw std::logic_error("Scene matrix stack underflow");s.pop_back();c.MatrixChanged();}
void APIENTRY Translatef(GLfloat x,GLfloat y,GLfloat z){auto m=IdentityMatrix();m[12]=x;m[13]=y;m[14]=z;C().Multiply(m);}
void APIENTRY Scalef(GLfloat x,GLfloat y,GLfloat z){auto m=IdentityMatrix();m[0]=x;m[5]=y;m[10]=z;C().Multiply(m);}
void APIENTRY Rotatef(GLfloat angle,GLfloat x,GLfloat y,GLfloat z)
{
    float length=std::sqrt(x*x+y*y+z*z);if(length==0)return;x/=length;y/=length;z/=length;
    float c=std::cos(angle*0.017453292519943295f),s=std::sin(angle*0.017453292519943295f),t=1-c;
    auto m=IdentityMatrix();m[0]=t*x*x+c;m[4]=t*x*y-s*z;m[8]=t*x*z+s*y;m[1]=t*x*y+s*z;m[5]=t*y*y+c;m[9]=t*y*z-s*x;m[2]=t*x*z-s*y;m[6]=t*y*z+s*x;m[10]=t*z*z+c;C().Multiply(m);
}
void APIENTRY Ortho(GLdouble l,GLdouble r,GLdouble b,GLdouble t,GLdouble n,GLdouble f){if(l==r || b==t || n==f)throw std::invalid_argument("Invalid orthographic matrix");auto m=IdentityMatrix();m[0]=float(2/(r-l));m[5]=float(2/(t-b));m[10]=float(-2/(f-n));m[12]=float(-(r+l)/(r-l));m[13]=float(-(t+b)/(t-b));m[14]=float(-(f+n)/(f-n));C().Multiply(m);}
void APIENTRY Frustum(GLdouble l,GLdouble r,GLdouble b,GLdouble t,GLdouble n,GLdouble f){if(l==r || b==t || n<=0 || f<=0 || n==f)throw std::invalid_argument("Invalid perspective matrix");Matrix m{};m[0]=float(2*n/(r-l));m[5]=float(2*n/(t-b));m[8]=float((r+l)/(r-l));m[9]=float((t+b)/(t-b));m[10]=float(-(f+n)/(f-n));m[11]=-1;m[14]=float(-2*f*n/(f-n));C().Multiply(m);}
void APIENTRY Perspective(GLdouble fovy,GLdouble aspect,GLdouble nearValue,GLdouble farValue)
{
    const double height=std::tan(fovy*0.008726646259971648)*nearValue;
    Frustum(-height*aspect,height*aspect,-height,height,nearValue,farValue);
}
void APIENTRY ClipPlane(GLenum plane,const GLdouble *equation)
{
    auto &c=C();if(plane<GL_CLIP_PLANE0 || plane>=GL_CLIP_PLANE0+6)throw std::invalid_argument("Invalid clip plane");
    auto m=TransposeMatrix(InverseMatrix(c.modelView.values.back()));auto &out=c.effectState.clipPlanes[plane-GL_CLIP_PLANE0];out={};
    for(int r=0;r<4;++r)for(int k=0;k<4;++k)out[r]+=float(m[k*4+r]*equation[k]);
}

void APIENTRY GenTextures(GLsizei count,GLuint *ids){auto &c=C();for(int i=0;i<count;++i){ids[i]=c.nextID++;c.textures.emplace(ids[i],Texture{});}}
void APIENTRY BindTexture(GLenum target,GLuint id)
{
    if (target != GL_TEXTURE_2D) throw std::invalid_argument("Invalid texture target");
    auto &c = C();
    auto &binding = c.boundTextures[c.activeTexture];
    if (binding.id != id)
        binding = {id, &c.textures.try_emplace(id).first->second};
}
void APIENTRY DeleteTextures(GLsizei count,const GLuint *ids)
{
    auto &c=C();c.Flush();
    for(int i=0;i<count;++i)if(ids[i])
    {
        for (auto &binding : c.boundTextures)
            if (binding.id == ids[i]) binding = c.defaultTexture;
        for(auto &[id,target]:c.targets)if(target.texture==ids[i])
        {
            target.texture=0;
            if(id==c.targetID){target.color.reset();c.targetDirty=true;}
        }
        c.textures.erase(ids[i]);
    }
}
void APIENTRY TexParameteri(GLenum target,GLenum pname,GLint value)
{
    if (target != GL_TEXTURE_2D) throw std::invalid_argument("Invalid texture parameter target");
    auto &c = C();
    auto &t = *c.boundTextures[c.activeTexture].texture;
    auto update = [&](GLint &field)
    {
        if (field != value)
        {
            field = value;
            t.sampler.reset();
        }
    };
    switch (pname)
    {
    case GL_GENERATE_MIPMAP: t.mipmap = value != 0; break;
    case GL_TEXTURE_MIN_FILTER: update(t.minFilter); break;
    case GL_TEXTURE_MAG_FILTER: update(t.magFilter); break;
    case GL_TEXTURE_WRAP_S: update(t.wrapS); break;
    case GL_TEXTURE_WRAP_T: update(t.wrapT); break;
    default: throw std::invalid_argument("Unsupported texture parameter");
    }
}
void APIENTRY TexParameterf(GLenum target,GLenum pname,GLfloat value)
{
    if (pname != GL_TEXTURE_MAX_ANISOTROPY_EXT) { TexParameteri(target,pname,GLint(value)); return; }
    auto &c = C();
    auto &t = *c.boundTextures[c.activeTexture].texture;
    if (std::bit_cast<uint32_t>(t.anisotropy) != std::bit_cast<uint32_t>(value))
    {
        t.anisotropy = value;
        t.sampler.reset();
    }
}
void APIENTRY TexImage2D(GLenum target,GLint level,GLint internal,GLsizei w,GLsizei h,GLint border,GLenum format,GLenum type,const void *data)
{
    if(target!=GL_TEXTURE_2D || level || border || w<=0 || h<=0 || type!=GL_UNSIGNED_BYTE || (format!=GL_RGBA && format!=GL_RGB && format!=GL_ALPHA))throw std::invalid_argument("Unsupported scene texture upload");
    auto &c=C();
    auto &t=*c.boundTextures[c.activeTexture].texture;
    // Capture rejects uninitialized textures. No pending draw can read
    // a first upload. Replacements must still drain users of the old image.
    if (t.image) c.Flush();
    t.image=std::make_shared<Image>(c.device,w,h,VK_FORMAT_R8G8B8A8_UNORM,ImageUsage,VK_IMAGE_ASPECT_COLOR_BIT,t.mipmap?std::bit_width(unsigned(std::max(w,h))):1);
    std::vector<std::byte> pixels(size_t(w)*h*4);
    unsigned components=format==GL_RGBA?4:format==GL_RGB?3:1;
    const size_t stride=(size_t(w)*components+c.unpackAlignment-1)&~size_t(c.unpackAlignment-1);
    if(data)for(int y=0;y<h;++y)for(int x=0;x<w;++x)
    {
        auto *out=pixels.data()+(size_t(y)*w+x)*4;const auto *in=static_cast<const std::byte *>(data)+y*stride+x*components;
        if(format==GL_ALPHA){out[0]=out[1]=out[2]=std::byte{255};out[3]=in[0];}
        else {std::memcpy(out,in,components);if(components==3)out[3]=std::byte{255};}
        if(internal==GL_ALPHA8)out[0]=out[1]=out[2]=std::byte{255};
    }
    c.Scene().Upload(t.image,pixels);
    for(auto &[id,target]:c.targets)if(target.texture==c.boundTextures[c.activeTexture].id)
    {target.color=t.image;if(id==c.targetID)c.targetDirty=true;}
}
void APIENTRY PixelStorei(GLenum name,GLint value){if(value!=1 && value!=2 && value!=4 && value!=8)throw std::invalid_argument("Invalid pixel alignment");if(name==GL_PACK_ALIGNMENT)C().packAlignment=value;else if(name==GL_UNPACK_ALIGNMENT)C().unpackAlignment=value;else throw std::invalid_argument("Unsupported pixel store");}
void APIENTRY TexEnvi(GLenum target,GLenum name,GLint value){if(target!=GL_TEXTURE_ENV)throw std::invalid_argument("Unsupported texture environment");auto &c=C();if(name==GL_TEXTURE_ENV_MODE)c.textureEnvMode[c.activeTexture]=value;else c.textureEnv[c.activeTexture][name]=value;}
void APIENTRY TexGeni(GLenum coordinate,GLenum name,GLint mode){if((coordinate!=GL_S && coordinate!=GL_T) || name!=GL_TEXTURE_GEN_MODE || mode!=GL_SPHERE_MAP)throw std::invalid_argument("Unsupported texture coordinate generation");}
void APIENTRY Fogf(GLenum name,GLfloat value){if(name!=GL_FOG_DENSITY)throw std::invalid_argument("Unsupported fog parameter");C().fogDensity=value;}
void APIENTRY Fogfv(GLenum name,const GLfloat *values){if(name!=GL_FOG_COLOR)throw std::invalid_argument("Unsupported fog vector");std::copy_n(values,4,C().fogColor.begin());}
void APIENTRY Fogi(GLenum name,GLint value){if(name!=GL_FOG_MODE || value!=GL_EXP)throw std::invalid_argument("Unsupported fog mode");}
void APIENTRY Hint(GLenum,GLenum){} // GL hints do not change required rendering results.
void APIENTRY ShadeModel(GLenum value){if(value!=GL_SMOOTH)throw std::invalid_argument("Unsupported flat shading");}
void APIENTRY LineWidth(GLfloat value){if(value!=1)throw std::invalid_argument("Wide scene lines require native line support");}
void APIENTRY DrawBuffer(GLenum value){if(value!=GL_BACK && value!=GL_BACK_LEFT && value!=GL_COLOR_ATTACHMENT0)throw std::invalid_argument("Unsupported stereo draw buffer");}
void APIENTRY GetBooleanv(GLenum value,GLboolean *out){if(value==GL_STEREO)*out=GL_FALSE;else if(value==GL_DOUBLEBUFFER)*out=GL_TRUE;else *out=IsEnabled(value);}
void APIENTRY GetIntegerv(GLenum value,GLint *out){if(value==GL_DRAW_BUFFER)*out=GL_BACK;else if(value==GL_MAX_TEXTURE_SIZE)*out=MaxTextureSize();else throw std::invalid_argument("Unsupported scene integer query");}
const GLubyte *APIENTRY GetString(GLenum value){if(value==GL_RENDERER)return reinterpret_cast<const GLubyte *>(DeviceName());if(value==GL_VENDOR)return reinterpret_cast<const GLubyte *>("Native Vulkan");if(value==GL_VERSION)return reinterpret_cast<const GLubyte *>("Vulkan 1.4");return reinterpret_cast<const GLubyte *>("");}

GLuint APIENTRY CreateShader(GLenum stage){auto &c=C();GLuint id=c.nextID++;c.shaders[id].stage=stage;return id;}
void APIENTRY ShaderSource(GLuint id,GLsizei count,const GLchar *const *strings,const GLint *lengths){auto &s=C().shaders.at(id).source;s.clear();for(int i=0;i<count;++i){if(lengths && lengths[i]>=0)s.append(strings[i],lengths[i]);else s+=strings[i];}}
void APIENTRY CompileShader(GLuint id){C().shaders.at(id).error.clear();} // Both stages are compiled and linked together below.
GLuint APIENTRY CreateProgram(){auto &c=C();GLuint id=c.nextID++;c.programs.try_emplace(id);return id;}
void APIENTRY AttachShader(GLuint program,GLuint shader){auto &c=C();auto &p=c.programs.at(program);auto stage=c.shaders.at(shader).stage;if(stage==GL_VERTEX_SHADER)p.vertex=shader;else if(stage==GL_FRAGMENT_SHADER)p.fragment=shader;else throw std::invalid_argument("Unsupported shader stage");}
void APIENTRY LinkProgram(GLuint id)
{
    auto &c=C();auto &p=c.programs.at(id);p.error.clear();p.effect.reset();p.matrixRevision=0;
    try
    {
        auto compile = [&](bool pages) {
            return CompileLegacyEffect("game effect " + std::to_string(id),
                c.shaders.at(p.vertex).source, c.shaders.at(p.fragment).source, pages);
        };
        // A custom legacy effect may be incompatible with rewriting its
        // sampler. Retain the regular single-image path in that case.
        if (c.device.texturePages)
        {
            try { p.effect = std::make_unique<EffectProgram>(compile(true)); }
            catch (const std::runtime_error &) {}
        }
        if (!p.effect) p.effect = std::make_unique<EffectProgram>(compile(false));
        p.parameters = p.effect->Parameters(c.effectState);
        if (!id) c.CacheFixedUniforms(*p.effect);
    }
    catch(const std::exception &e){p.error=e.what();}
}
void APIENTRY UseProgram(GLuint id)
{
    auto &c = C();
    auto &program = c.programs.at(id);
    if (!program.effect) throw std::runtime_error(program.error);
    c.programID = id;
    c.currentProgram = &program;
}
void APIENTRY DeleteProgram(GLuint id)
{
    auto &c = C();
    c.Flush();
    if (c.programID == id)
    {
        c.programID = 0;
        c.currentProgram = &c.programs.at(0);
    }
    if (id) c.programs.erase(id);
}
void APIENTRY DeleteShader(GLuint id){C().shaders.erase(id);}
void APIENTRY BindAttribLocation(GLuint,GLuint,const GLchar *){} // Known engine attributes have explicit native locations.
void CopyLog(const std::string &text,GLsizei capacity,GLsizei *length,GLchar *output){auto size=capacity>0?std::min<size_t>(text.size(),capacity-1):0;if(size)std::memcpy(output,text.data(),size);if(capacity>0)output[size]=0;if(length)*length=GLsizei(size);}
void APIENTRY GetShaderInfoLog(GLuint id,GLsizei capacity,GLsizei *length,GLchar *output){CopyLog(C().shaders.at(id).error,capacity,length,output);}
void APIENTRY GetProgramInfoLog(GLuint id,GLsizei capacity,GLsizei *length,GLchar *output){CopyLog(C().programs.at(id).error,capacity,length,output);}
void APIENTRY GetObjectParameteriv(GLhandleARB id,GLenum name,GLint *value){if(name!=GL_LINK_STATUS)throw std::invalid_argument("Unsupported shader status query");*value=C().programs.at(id).effect?1:0;}
GLint APIENTRY GetUniformLocation(GLuint id,const GLchar *name){auto &p=C().programs.at(id);return p.effect?p.effect->FindUniform(name):-1;}
void Uniform(GLint location,GLsizei count,unsigned components,bool integer,const void *values)
{
    if (location < 0) return;
    auto &p = *C().currentProgram;
    const auto &u = p.effect->uniforms.at(location);
    if(u.samplerBinding>=0){if(!integer || count!=1 || components!=1)throw std::invalid_argument("Invalid sampler uniform");int unit=*static_cast<const int *>(values);if(unit<0 || unit>=8)throw std::invalid_argument("Invalid sampler unit");p.textureUnits.at(u.samplerBinding)=unit;}
    else p.effect->SetUniform(p.parameters,location,count,components,integer,values);
}
void APIENTRY Uniform1f(GLint l,GLfloat x){Uniform(l,1,1,false,&x);}
void APIENTRY Uniform1i(GLint l,GLint x){Uniform(l,1,1,true,&x);}
void APIENTRY Uniform3fv(GLint l,GLsizei n,const GLfloat *p){Uniform(l,n,3,false,p);}
void APIENTRY Uniform3iv(GLint l,GLsizei n,const GLint *p){Uniform(l,n,3,true,p);}
void APIENTRY Uniform4fv(GLint l,GLsizei n,const GLfloat *p){Uniform(l,n,4,false,p);}
void APIENTRY Uniform4f(GLint l,GLfloat x,GLfloat y,GLfloat z,GLfloat w){float p[]{x,y,z,w};Uniform(l,1,4,false,p);}

void APIENTRY GenBuffers(GLsizei count,GLuint *ids){auto &c=C();for(int i=0;i<count;++i){ids[i]=c.nextID++;c.buffers.try_emplace(ids[i]);}}
void APIENTRY BindBuffer(GLenum target,GLuint id){auto &c=C();if(target==GL_ARRAY_BUFFER)c.arrayBuffer=id;else if(target==GL_ELEMENT_ARRAY_BUFFER)c.indexBuffer=id;else throw std::invalid_argument("Unsupported scene buffer target");}
std::vector<std::byte> &BufferDataFor(GLenum target){auto &c=C();return c.buffers.at(target==GL_ARRAY_BUFFER?c.arrayBuffer:target==GL_ELEMENT_ARRAY_BUFFER?c.indexBuffer:0);}
void APIENTRY BufferData(GLenum target,GLsizeiptr size,const void *data,GLenum){if(size<0)throw std::invalid_argument("Negative scene buffer size");auto &b=BufferDataFor(target);b.resize(size);if(data && size)std::memcpy(b.data(),data,size);}
void APIENTRY BufferSubData(GLenum target,GLintptr offset,GLsizeiptr size,const void *data){auto &b=BufferDataFor(target);if(offset<0 || size<0 || uint64_t(offset)+uint64_t(size)>b.size())throw std::out_of_range("Scene buffer update");std::memcpy(b.data()+offset,data,size);}
void *APIENTRY MapBufferRange(GLenum target,GLintptr offset,GLsizeiptr size,GLbitfield){auto &b=BufferDataFor(target);if(offset<0 || size<0 || uint64_t(offset)+uint64_t(size)>b.size())throw std::out_of_range("Scene buffer map");return b.data()+offset;}
GLboolean APIENTRY UnmapBuffer(GLenum){return GL_TRUE;}
void APIENTRY FlushMappedBufferRange(GLenum,GLintptr,GLsizeiptr){} // Host shadow is captured into immutable frame storage by each draw.
void APIENTRY DeleteBuffers(GLsizei count,const GLuint *ids){auto &c=C();for(int i=0;i<count;++i){c.buffers.erase(ids[i]);if(c.arrayBuffer==ids[i])c.arrayBuffer=0;if(c.indexBuffer==ids[i])c.indexBuffer=0;}}
void SetArray(Array &a,GLint size,GLenum type,GLsizei stride,const void *pointer){if(type!=GL_FLOAT || size<2 || size>4 || stride<0)throw std::invalid_argument("Unsupported scene vertex array");a.size=size;a.stride=stride?stride:size*4;a.pointer=pointer;a.buffer=C().arrayBuffer;}
void APIENTRY VertexPointer(GLint size,GLenum type,GLsizei stride,const void *pointer){SetArray(C().vertexArray,size,type,stride,pointer);}
void APIENTRY TexCoordPointer(GLint size,GLenum type,GLsizei stride,const void *pointer){SetArray(C().uvArray,size,type,stride,pointer);}
void APIENTRY EnableClientState(GLenum name){if(name==GL_VERTEX_ARRAY)C().vertexArray.enabled=true;else if(name==GL_TEXTURE_COORD_ARRAY)C().uvArray.enabled=true;else if(name!=GL_INDEX_ARRAY)throw std::invalid_argument("Unsupported client array");}
void APIENTRY DisableClientState(GLenum name){if(name==GL_VERTEX_ARRAY)C().vertexArray.enabled=false;else if(name==GL_TEXTURE_COORD_ARRAY)C().uvArray.enabled=false;else if(name!=GL_COLOR_ARRAY && name!=GL_NORMAL_ARRAY && name!=GL_INDEX_ARRAY && name!=GL_EDGE_FLAG_ARRAY)throw std::invalid_argument("Unsupported client array");}
void ReadArray(const Array &array,uint32_t index,float *out,unsigned maximum)
{
    if(!array.enabled)return;const std::byte *source;uint64_t offset=uint64_t(index)*array.stride;
    if(array.buffer){const auto &b=C().buffers.at(array.buffer);offset+=reinterpret_cast<uintptr_t>(array.pointer);if(offset+array.size*4>b.size())throw std::out_of_range("Scene vertex array read");source=b.data()+offset;}
    else{if(!array.pointer)throw std::invalid_argument("Null scene vertex array");source=static_cast<const std::byte *>(array.pointer)+offset;}
    std::memcpy(out,source,std::min<unsigned>(array.size,maximum)*4);
}
void CaptureArray(GLenum mode,std::span<const uint32_t> indices)
{
    auto &c=C();std::vector<Vertex> vertices;vertices.reserve(indices.size());for(auto index:indices){Vertex v=c.current;v.position={0,0,0,1};ReadArray(c.vertexArray,index,v.position.data(),4);ReadArray(c.uvArray,index,v.uv.data(),2);vertices.push_back(v);}c.Capture(mode,vertices);
}
// Flat geometry uses the same two arrays for thousands of small fans.
// Resolve and bounds-check each stream once per draw on the device owner.
static const std::byte *ArrayStart(const LegacyContext &c, const Array &a, uint32_t first, uint32_t count)
{
    if (!a.enabled || !count) return nullptr;
    const uint64_t start = uint64_t(first) * a.stride;
    if (!a.buffer)
    {
        if (!a.pointer) throw std::invalid_argument("Null scene vertex array");
        return static_cast<const std::byte *>(a.pointer) + start;
    }
    const auto &buffer = c.buffers.at(a.buffer);
    const auto offset = reinterpret_cast<uintptr_t>(a.pointer);
    const uint64_t end = start + uint64_t(count - 1) * a.stride + a.size * sizeof(float);
    if (offset > buffer.size() || end > buffer.size() - offset)
        throw std::out_of_range("Scene vertex array read");
    return buffer.data() + offset + start;
}

static void AppendArray(LegacyContext &c, uint32_t first, uint32_t count)
{
    const auto &pos = c.vertexArray;
    const auto &uv = c.uvArray;
    const auto *positions = ArrayStart(c, pos, first, count);
    const auto *texcoords = ArrayStart(c, uv, first, count);
    auto &vertices = c.arrayVertices;
    for (size_t i = 0; i < size_t(count); ++i)
    {
        auto &v = vertices.emplace_back(c.current);
        v.position = {0, 0, 0, 1};
        if (positions) std::memcpy(v.position.data(), positions + i * pos.stride, pos.size * sizeof(float));
        if (texcoords) std::memcpy(v.uv.data(), texcoords + i * uv.stride, sizeof(v.uv));
    }
}

void APIENTRY DrawArrays(GLenum mode, GLint first, GLsizei count)
{
    if (first < 0 || count < 0) throw std::invalid_argument("Invalid scene array range");
    auto &c = C();
    c.arrayVertices.clear();
    c.arrayVertices.reserve(count);
    AppendArray(c, first, count);
    c.Capture(mode, c.arrayVertices);
}

void CaptureFlatFans(const unsigned *first, const unsigned *counts, unsigned size)
{
    auto &c = C();
    c.arrayVertices.clear();
    const auto &pos = c.vertexArray;
    const auto &uv = c.uvArray;
    // FFlatVertex stores xyz, one float of padding and uv. Resolve the
    // resident buffer once per group. Read its live bytes on every draw,
    // including after moving planes update the VBO.
    constexpr size_t stride = 6 * sizeof(float);
    if (pos.enabled && uv.enabled && pos.buffer && pos.buffer == uv.buffer &&
        pos.size == 3 && uv.size == 2 && pos.stride == stride && uv.stride == stride &&
        !pos.pointer && reinterpret_cast<uintptr_t>(uv.pointer) == 4 * sizeof(float))
    {
        const auto &buffer = c.buffers.at(pos.buffer);
        for (unsigned i = 0; i < size; ++i)
        {
            if (uint64_t(first[i]) + counts[i] > buffer.size() / stride)
                throw std::out_of_range("Scene flat fan read");
            for (unsigned j = 0; j < counts[i]; ++j)
            {
                const auto *p = buffer.data() + (size_t(first[i]) + j) * stride;
                auto &v = c.arrayVertices.emplace_back(c.current);
                std::memcpy(v.position.data(), p, 3 * sizeof(float));
                v.position[3] = 1;
                std::memcpy(v.uv.data(), p + 4 * sizeof(float), sizeof(v.uv));
            }
        }
    }
    else
    {
        for (unsigned i = 0; i < size; ++i)
            AppendArray(c, first[i], counts[i]);
    }
    c.Capture(GL_TRIANGLE_FAN, c.arrayVertices, {counts, size});
}

void APIENTRY DrawElements(GLenum mode,GLsizei count,GLenum type,const void *pointer)
{
    if(count<0 || (type!=GL_UNSIGNED_INT && type!=GL_UNSIGNED_SHORT && type!=GL_UNSIGNED_BYTE))throw std::invalid_argument("Invalid scene index array");
    auto &c=C();const unsigned bytes=type==GL_UNSIGNED_INT?4:type==GL_UNSIGNED_SHORT?2:1;const std::byte *data=static_cast<const std::byte *>(pointer);
    if(c.indexBuffer){const auto &b=c.buffers.at(c.indexBuffer);auto offset=reinterpret_cast<uintptr_t>(pointer);if(offset+uint64_t(count)*bytes>b.size())throw std::out_of_range("Scene index buffer read");data=b.data()+offset;}
    std::vector<uint32_t> indices(count);for(int i=0;i<count;++i)std::memcpy(&indices[i],data+size_t(i)*bytes,bytes);CaptureArray(mode,indices);
}

void APIENTRY GenFramebuffers(GLsizei count,GLuint *ids){auto &c=C();for(int i=0;i<count;++i){ids[i]=c.nextID++;c.targets.try_emplace(ids[i]);}}
void APIENTRY BindFramebuffer(GLenum target,GLuint id){if(target!=GL_FRAMEBUFFER)throw std::invalid_argument("Invalid framebuffer target");auto &c=C();c.Flush();c.Scene().EndRendering();c.targetID=id;c.BindTarget();}
void APIENTRY DeleteFramebuffers(GLsizei count,const GLuint *ids){auto &c=C();c.Flush();for(int i=0;i<count;++i){if(c.targetID==ids[i])BindFramebuffer(GL_FRAMEBUFFER,0);c.targets.erase(ids[i]);}}
void APIENTRY FramebufferTexture2D(GLenum,GLenum attachment,GLenum,GLuint texture,GLint level)
{
    if(attachment!=GL_COLOR_ATTACHMENT0 || level)throw std::invalid_argument("Unsupported framebuffer texture attachment");
    auto &c=C();c.Flush();auto &target=c.targets.at(c.targetID);target.texture=texture;
    target.color=texture?c.textures.at(texture).image:nullptr;c.BindTarget();
}
void APIENTRY GenRenderbuffers(GLsizei count,GLuint *ids){auto &c=C();for(int i=0;i<count;++i){ids[i]=c.nextID++;c.renderbuffers.try_emplace(ids[i]);}}
void APIENTRY BindRenderbuffer(GLenum,GLuint id){C().renderbufferID=id;}
void APIENTRY RenderbufferStorage(GLenum,GLenum format,GLsizei w,GLsizei h)
{
    if(format!=GL_DEPTH24_STENCIL8 || w<=0 || h<=0)throw std::invalid_argument("Unsupported depth/stencil target");
    auto &c=C();c.Flush();auto &image=c.renderbuffers.at(c.renderbufferID);
    image=std::make_shared<Image>(c.device,w,h,VK_FORMAT_D32_SFLOAT_S8_UINT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT);
    for(auto &[id,target]:c.targets)if(target.depth==c.renderbufferID)
    {target.depthImage=image;if(id==c.targetID)c.targetDirty=true;}
}
void APIENTRY FramebufferRenderbuffer(GLenum,GLenum attachment,GLenum,GLuint buffer)
{
    if(attachment!=GL_DEPTH_STENCIL_ATTACHMENT)throw std::invalid_argument("Unsupported renderbuffer attachment");
    auto &c=C();c.Flush();auto &target=c.targets.at(c.targetID);target.depth=buffer;
    target.depthImage=buffer?c.renderbuffers.at(buffer):nullptr;c.BindTarget();
}
void APIENTRY DeleteRenderbuffers(GLsizei count,const GLuint *ids)
{
    auto &c=C();c.Flush();
    for(int i=0;i<count;++i)if(ids[i])
    {
        for(auto &[id,target]:c.targets)if(target.depth==ids[i])
        {
            target.depth=0;
            if(id==c.targetID){target.depthImage.reset();c.targetDirty=true;}
        }
        if(c.renderbufferID==ids[i])c.renderbufferID=0;
        c.renderbuffers.erase(ids[i]);
    }
}
void APIENTRY ReadPixels(GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,void *data)
{
    auto &c=C();auto image=c.ColorTarget();if(type!=GL_UNSIGNED_BYTE || (format!=GL_RGB && format!=GL_RGBA && format!=GL_BGR && format!=GL_BGRA) || x<0 || y<0 || w<0 || h<0 || uint64_t(x)+w>image->extent.width || uint64_t(y)+h>image->extent.height)throw std::invalid_argument("Unsupported pixel readback");
    c.Flush();auto readback=c.Scene().Readback(image);c.Finish();const unsigned components=(format==GL_RGB || format==GL_BGR)?3:4;
    size_t stride=(size_t(w)*components+c.packAlignment-1)&~size_t(c.packAlignment-1);
    for(int row=0;row<h;++row)for(int column=0;column<w;++column)
    {
        auto *output=static_cast<std::byte *>(data)+row*stride+column*components;
        std::memcpy(output,static_cast<const std::byte *>(readback->mapped)+(size_t(c.targetID?y+row:image->extent.height-1-y-row)*image->extent.width+x+column)*4,components);
        if(format==GL_BGR || format==GL_BGRA)std::swap(output[0],output[2]);
    }
}
void APIENTRY CopyTexSubImage2D(GLenum target,GLint level,GLint dx,GLint dy,GLint sx,GLint sy,GLsizei w,GLsizei h)
{
    if(target!=GL_TEXTURE_2D || level)throw std::invalid_argument("Unsupported texture copy");auto &c=C();c.Flush();
    auto source=c.ColorTarget(),dest=c.boundTextures[c.activeTexture].texture->image;
    if(!dest || dx<0 || dy<0 || sx<0 || sy<0 || w<0 || h<0 ||
        uint64_t(dx)+w>dest->extent.width || uint64_t(dy)+h>dest->extent.height ||
        uint64_t(sx)+w>source->extent.width || uint64_t(sy)+h>source->extent.height)
        throw std::out_of_range("Scene texture copy bounds");
    if(!w || !h)return;
    VkImageBlit region{};region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    region.srcOffsets[0]={sx,c.targetID?sy:int(source->extent.height)-sy,0};
    region.srcOffsets[1]={sx+w,c.targetID?sy+h:int(source->extent.height)-sy-h,1};
    region.dstOffsets[0]={dx,dy,0};region.dstOffsets[1]={dx+w,dy+h,1};
    c.Scene().Blit(source,dest,region);
}
// Adjacent light fans of one GLFlat share the shader, textures and
// projection. gl_SetupLight only varies vertex color and blend operation.
void EndFlatLights()
{
    auto &c = C();
    if (c.lightFans.empty()) return;
    c.Capture(GL_TRIANGLE_FAN, c.lightVertices, c.lightFans, &c.lightBlend);
    c.lightVertices.clear();
    c.lightFans.clear();
}

void CaptureFlatLight(const FlatPoint *vertices, unsigned count)
{
    auto &c = C();
    if (c.lightBlend != c.state.blendOperation) EndFlatLights();
    c.lightBlend = c.state.blendOperation;
    for (unsigned i = 0; i < count; ++i)
    {
        const auto &point = vertices[i];
        c.current.position = {point.x, point.z, point.y, 1};
        c.current.uv = {point.u, point.v};
        c.lightVertices.push_back(c.current);
    }
    c.lightFans.push_back(count);
}

void CaptureWallQuad(float x1, float y1, float x2, float y2, const float *top, const float *bottom,
                     const WallUV *uv)
{
    auto &state = C();
    if (state.insideBegin) throw std::logic_error("Nested scene primitive");

    // Same fan origin and winding as GLWall::RenderWall. Untextured
    // passes inherit the current texture coordinate for all four corners.
    Vertex fan[] = {state.current, state.current, state.current, state.current};
    fan[0].position = {x1, bottom[0], y1, 1};
    fan[1].position = {x1, top[0], y1, 1};
    fan[2].position = {x2, top[1], y2, 1};
    fan[3].position = {x2, bottom[1], y2, 1};
    if (uv)
        for (unsigned i = 0; i < 4; ++i) fan[i].uv = {uv[i].u, uv[i].v};
    state.current = fan[3];
    state.Capture(GL_TRIANGLE_FAN, fan);
}

void CaptureSprite(const float *a, const float *b, const float *c, const float *d,
                float left, float right, float top, float bottom, bool textured, const std::array<float, 3> *motion)
{
    auto &state = C();
    if (state.insideBegin) throw std::logic_error("Nested scene primitive");
    // Snapshot color, fog, light and secondary attributes just once. Leave
    // the current coordinates as if the four immediate vertices ran in order.
    Vertex strip[] = {state.current, state.current, state.current, state.current};
    strip[0].position = {a[0], a[1], a[2], 1};
    strip[1].position = {b[0], b[1], b[2], 1};
    strip[2].position = {c[0], c[1], c[2], 1};
    strip[3].position = {d[0], d[1], d[2], 1};
    if (textured)
    {
        strip[0].uv = {left, top};
        strip[1].uv = {right, top};
        strip[2].uv = {left, bottom};
        strip[3].uv = {right, bottom};
    }
    state.current = strip[3];
    state.Capture(GL_TRIANGLE_STRIP, strip);
    if (motion && !state.targetID && state.supportsRedraw)
        state.motion.push_back({state.draws.Vertices().size() - 4, *motion});
}

// A game tick may release resources before the next display boundary.
// Let context teardown own any outstanding objects if the previous frame
// failed. Never throw through an engine resource destructor.
template<auto Function> struct IsRelease { static constexpr bool value = false; };
#define RELEASE(name) template<> struct IsRelease<&name> { static constexpr bool value = true; }
RELEASE(DeleteTextures);
RELEASE(DeleteProgram);
RELEASE(DeleteShader);
RELEASE(DeleteBuffers);
RELEASE(DeleteFramebuffers);
RELEASE(DeleteRenderbuffers);
#undef RELEASE

template<auto Function> struct CheckedCall;
template<class Result,class... Arguments,Result (*Function)(Arguments...)>
struct CheckedCall<Function>
{
    static Result APIENTRY Call(Arguments... arguments)
    {
        try { return Function(arguments...); }
        catch(const std::exception &error)
        {
            if constexpr (IsRelease<Function>::value)
                if (context && context->handoff.Failed()) return;
            std::fprintf(stderr,"Native Vulkan error in %s: %s\n",__FUNCSIG__,error.what());
            std::fflush(stderr);
            if(reportFatalError)reportFatalError(error.what());
            throw;
        }
    }
};
}

bool Active(){return context!=nullptr;}

void DrawFlatLight(const FlatPoint *vertices, unsigned count)
{
    CheckedCall<&CaptureFlatLight>::Call(vertices, count);
}

void FinishFlatLights()
{
    CheckedCall<&EndFlatLights>::Call();
}

void DrawWallQuad(float x1, float y1, float x2, float y2, const float *top, const float *bottom,
                  const WallUV *uv)
{
    CheckedCall<&CaptureWallQuad>::Call(x1, y1, x2, y2, top, bottom, uv);
}
void DrawFlatFans(const unsigned *first, const unsigned *counts, unsigned size)
{
    CheckedCall<&CaptureFlatFans>::Call(first, counts, size);
}
void DrawSprite(const float *a, const float *b, const float *c, const float *d,
                float left, float right, float top, float bottom, bool textured, const std::array<float, 3> *motion)
{
    CheckedCall<&CaptureSprite>::Call(a, b, c, d, left, right, top, bottom, textured, motion);
}
void SetStandardSpriteProjection(bool standard)
{
    C().standardSpriteProjection = standard;
}

static bool CanProjectSprites()
{
    // These frontend matrices are never touched by Swap. Worker sprite
    // jobs read only the copied SpriteView, never the context.
    return context && context->standardSpriteProjection &&
        context->textureMatrices[7].values.back() == IdentityMatrix();
}

bool GetSpriteView(SpriteView &view)
{
    if (!CanProjectSprites()) return false;
    view = {context->modelView.values.back(), context->projection.values.back()};
    return true;
}

static unsigned ClipMask(const Matrix &mv, const Matrix &pr, const float *v)
{
    auto eye = [&](unsigned i) {
        return mv[i] * v[0] + mv[i+4] * v[1] + mv[i+8] * v[2] + mv[i+12];
    };
    const float x=eye(0), y=eye(1), z=eye(2), w=eye(3);
    auto clip = [&](unsigned i) {
        return pr[i] * x + pr[i+4] * y + pr[i+8] * z + pr[i+12] * w;
    };
    const float cx=clip(0), cy=clip(1), cw=clip(3);
    // Allow for rounding in both projection * (view * v) and
    // (projection * view) * v, especially near the edge of large maps.
    const float guard = 1.0f + 0.0001f * std::abs(cw);
    const float boundary = cw + guard;
    return unsigned(cx < -boundary) | (unsigned(cx > boundary) << 1) |
               (unsigned(cy < -boundary) << 2) | (unsigned(cy > boundary) << 3);
}

unsigned SideMask(const SpriteView &view, float x, float z, float y)
{
    const float point[] = {x, z, y};
    return ClipMask(view.modelView, view.projection, point);
}

static bool Outside(const Matrix &mv, const Matrix &pr,
                    const float *a, const float *b, const float *c, const float *d)
{
    // Use the current view, including portals and mirrors. Reject only when
    // every corner lies strictly beyond the same homogeneous side plane.
    // Leave depth clipping to the GPU (depth clamp may be enabled).
    unsigned outside = 15;
    for (const float *v : {a, b, c, d})
    {
        outside &= ClipMask(mv, pr, v);
        if (!outside) return false;
    }
    return true;
}

bool SpriteView::Outside(const float *a, const float *b, const float *c, const float *d) const
{
    return zanvk::Outside(modelView, projection, a, b, c, d);
}

bool OutsideSpriteView(const float *a, const float *b, const float *c, const float *d)
{
    if (!CanProjectSprites()) return false;
    return Outside(context->modelView.values.back(), context->projection.values.back(), a, b, c, d);
}

void Initialize(HWND window,unsigned width,unsigned height,bool validation,void (*fatalError)(const char *),unsigned samples){if(context)throw std::logic_error("Native renderer already initialized");context=std::make_unique<LegacyContext>(window,width,height,validation,samples);reportFatalError=fatalError;}
void Shutdown()
{
    if (context) context->handoff.Stop();
    context.reset();
    ZanRestoreOpenGLDispatch();
}
bool OnPresentationThread() noexcept { return FrameHandoff::OnWorker(); }
void FinishPresent()
{
    try { if (context) context->handoff.Acquire(); }
    catch (const std::exception &error)
    {
        if (reportFatalError) reportFatalError(error.what());
        throw;
    }
}
void Present(bool overlap)
{
    try
    {
        auto &c = C();
        // No actor, sector, engine or window callback is captured. Lend the
        // whole finished DrawList and its resource maps until the next GL
        // access. SceneFrame retains GPU references through fence retirement.
        if (overlap && !c.targetID && !c.insideBegin &&
            c.handoff.Start(&c, [](void *arg) { static_cast<LegacyContext *>(arg)->Swap(); }, c.CanRedraw()))
            return;
        c.Swap();
    }
    catch (const std::exception &error)
    {
        if (reportFatalError) reportFatalError(error.what());
        throw;
    }
}
void SetVSync(bool enabled){try{C().swapchain->SetVSync(enabled);}catch(const std::exception &error){if(reportFatalError)reportFatalError(error.what());throw;}}
const char *DeviceName(){return C().device.properties.deviceName;}
unsigned MaxTextureSize(){return C().device.properties.limits.maxImageDimension2D;}
unsigned ValidationErrors(){return C().device.ValidationErrors();}
#ifdef ZAN_VULKAN_CHECKS
bool ReadRedraw(unsigned char *rgba)
{
    auto &c = C();
    if (!c.redrawColor || c.redrawColor->layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) return false;
    auto pixels = c.Scene().Readback(c.redrawColor);
    c.Finish();
    std::memcpy(rgba, pixels->mapped, size_t(c.width) * c.height * 4);
    return true;
}
#endif
void InstallDispatch()
{
    zanvk_gluPerspective=&CheckedCall<&Perspective>::Call;
#define CORE(name) zanvk_gl##name = &CheckedCall<&name>::Call
    CORE(AlphaFunc);CORE(Begin);CORE(BindTexture);CORE(BlendFunc);CORE(Clear);CORE(ClearColor);CORE(ClearDepth);
    CORE(ClipPlane);CORE(Color3f);CORE(Color3ub);CORE(Color4f);CORE(Color4fv);CORE(Color4ub);CORE(ColorMask);
    CORE(CopyTexSubImage2D);CORE(DeleteTextures);CORE(DepthFunc);CORE(DepthMask);CORE(DepthRange);CORE(Disable);
    CORE(DisableClientState);CORE(DrawArrays);CORE(DrawBuffer);CORE(DrawElements);CORE(Enable);CORE(EnableClientState);
    CORE(End);CORE(Finish);CORE(Flush);CORE(Fogf);CORE(Fogfv);CORE(Fogi);CORE(FrontFace);CORE(Frustum);CORE(GenTextures);
    CORE(GetBooleanv);CORE(GetIntegerv);CORE(GetString);CORE(Hint);CORE(IsEnabled);CORE(LineWidth);CORE(LoadIdentity);
    CORE(MatrixMode);CORE(Normal3fv);CORE(Ortho);CORE(PixelStorei);CORE(PolygonOffset);CORE(PopMatrix);CORE(PushMatrix);
    CORE(ReadPixels);CORE(Rotatef);CORE(Scalef);CORE(Scissor);CORE(ShadeModel);CORE(StencilFunc);CORE(StencilOp);
    CORE(TexCoord2f);CORE(TexCoord2fv);CORE(TexCoordPointer);CORE(TexEnvi);CORE(TexGeni);CORE(TexImage2D);
    CORE(TexParameterf);CORE(TexParameteri);CORE(Translatef);CORE(Vertex2d);CORE(Vertex2f);CORE(Vertex2i);
    CORE(Vertex3f);CORE(Vertex3fv);CORE(VertexPointer);CORE(Viewport);
#undef CORE
#define EXT(name) ::gl##name = &CheckedCall<&name>::Call
    EXT(ActiveTexture);EXT(AttachShader);EXT(BindAttribLocation);EXT(BindBuffer);EXT(BindFramebuffer);
    EXT(BindRenderbuffer);EXT(BlendEquation);EXT(BufferData);EXT(BufferSubData);EXT(CompileShader);EXT(CreateProgram);
    EXT(CreateShader);EXT(DeleteBuffers);EXT(DeleteFramebuffers);EXT(DeleteProgram);EXT(DeleteRenderbuffers);
    EXT(DeleteShader);EXT(FlushMappedBufferRange);EXT(FramebufferRenderbuffer);EXT(FramebufferTexture2D);
    EXT(GenBuffers);EXT(GenFramebuffers);EXT(GenRenderbuffers);EXT(GetObjectParameteriv);EXT(GetProgramInfoLog);
    EXT(GetShaderInfoLog);EXT(GetUniformLocation);EXT(LinkProgram);EXT(MapBufferRange);EXT(MultiTexCoord2f);
    EXT(RenderbufferStorage);EXT(ShaderSource);EXT(Uniform1f);EXT(Uniform1i);EXT(Uniform3fv);EXT(Uniform3iv);
    EXT(Uniform4f);EXT(Uniform4fv);EXT(UnmapBuffer);EXT(UseProgram);EXT(VertexAttrib1f);EXT(VertexAttrib2f);EXT(VertexAttrib4f);
#undef EXT
}
}
