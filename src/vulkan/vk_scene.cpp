#include "vk_scene.h"
#include "vk_profile.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace zanvk
{
SceneSampler::SceneSampler(VulkanDevice &device, const VkSamplerCreateInfo &info) : device(device)
{
    device.RequireOwner();
    Check(device.CreateSampler(device.device, &info, nullptr, &handle), "Create scene sampler");
}
SceneSampler::~SceneSampler() { device.DestroySampler(device.device, handle, nullptr); }

ScenePipeline::ScenePipeline(VulkanDevice &device, const EffectProgram &effect, const PipelineState &state) : device(device)
{
    device.RequireOwner();
    for (const auto &uniform : effect.uniforms) if (uniform.samplerBinding >= 0) ++textureCount;
    texturePage = effect.texturePage;
    if (texturePage && (!device.texturePages || textureCount != 1))
        throw std::invalid_argument("Unsupported texture page pipeline");
    if (textureCount > 2) throw std::runtime_error("Scene effect exceeds two texture bindings");
    std::array<VkDescriptorSetLayoutBinding, 2> bindings{};
    for (unsigned i = 0; i < textureCount; ++i)
        bindings[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, texturePage ? TexturePage::Capacity : 1u,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.bindingCount = textureCount; info.pBindings = bindings.data();
    Check(device.CreateDescriptorSetLayout(device.device, &info, nullptr, &descriptorLayout), "Create scene descriptor layout");
    try { graphics = std::make_unique<GraphicsPipeline>(device, effect.code, state, std::span(&descriptorLayout, 1)); }
    catch (...) { device.DestroyDescriptorSetLayout(device.device, descriptorLayout, nullptr); throw; }
}
ScenePipeline::~ScenePipeline()
{
    graphics.reset();
    device.DestroyDescriptorSetLayout(device.device, descriptorLayout, nullptr);
}

SceneFrame::SceneFrame(VulkanDevice &device) : device(device) {}
SceneFrame::~SceneFrame()
{
    // Shutdown/error paths can abandon the caller's usual frame-retirement path.
    device.DeviceWaitIdle(device.device);
    for (auto pool : pools) device.DestroyDescriptorPool(device.device, pool, nullptr);
}

void SceneFrame::Reset(VkCommandBuffer next)
{
    device.RequireOwner();
    if (rendering) throw std::logic_error("End scene rendering before resetting frame storage");
    descriptors.clear();
    for (auto pool : pools) Check(device.ResetDescriptorPool(device.device, pool, 0), "Reset scene descriptors");
    retained.clear(); color.reset(); depth.reset(); resolve.reset();
    for(auto &[usage,pool]:uploads)pool.index=0;
    poolIndex = 0; drawCalls = 0; command = next;
}

void SceneFrame::Transition(Image &image, VkImageLayout layout, VkPipelineStageFlags2 stage, VkAccessFlags2 access)
{
    // Queue order alone does not make earlier attachment writes visible to later
    // sampling, copies or attachment loads. Retain this barrier even for equal layouts.
    image.Barrier(command, layout, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
        image.layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
        stage, access);
}

void SceneFrame::Target(std::shared_ptr<Image> nextColor, std::shared_ptr<Image> nextDepth, bool orientation, std::shared_ptr<Image> nextResolve)
{
    device.RequireOwner();
    if (!nextColor || (nextDepth && (nextDepth->extent.width != nextColor->extent.width || nextDepth->extent.height != nextColor->extent.height || nextDepth->samples != nextColor->samples)))
        throw std::invalid_argument("Scene attachment size mismatch");
    if (nextResolve && (nextResolve->extent.width != nextColor->extent.width || nextResolve->extent.height != nextColor->extent.height ||
        nextResolve->samples != VK_SAMPLE_COUNT_1_BIT || nextColor->samples == VK_SAMPLE_COUNT_1_BIT || nextResolve->format != nextColor->format))
        throw std::invalid_argument("Scene resolve attachment mismatch");
    EndRendering();
    color = std::move(nextColor); depth = std::move(nextDepth);
    resolve = std::move(nextResolve);
    windowOrientation = orientation;
    retained.push_back(color); if (depth) retained.push_back(depth);
    if (resolve) retained.push_back(resolve);
}

void SceneFrame::BeginRendering()
{
    if (rendering) return;
    if (!command || !color) throw std::logic_error("No scene render target");
    const bool newColor = color->layout == VK_IMAGE_LAYOUT_UNDEFINED;
    Transition(*color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = color->attachmentView; ca.imageLayout = color->layout;
    ca.loadOp = newColor ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    if (resolve)
    {
        Transition(*resolve,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        ca.resolveMode=VK_RESOLVE_MODE_AVERAGE_BIT;ca.resolveImageView=resolve->attachmentView;ca.resolveImageLayout=resolve->layout;
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    if (depth)
    {
        const bool newDepth = depth->layout == VK_IMAGE_LAYOUT_UNDEFINED;
        Transition(*depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        da.imageView = depth->attachmentView; da.imageLayout = depth->layout;
        da.loadOp = newDepth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE; da.clearValue.depthStencil = {1, 0};
    }
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea.extent = color->extent; info.layerCount = 1;
    info.colorAttachmentCount = 1; info.pColorAttachments = &ca;
    if (depth) { info.pDepthAttachment = &da; if (depth->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) info.pStencilAttachment = &da; }
    device.CmdBeginRendering(command, &info); rendering = true;
}

void SceneFrame::EndRendering()
{
    device.RequireOwner();
    if (rendering) { device.CmdEndRendering(command); rendering = false; }
}

void SceneFrame::Clear(VkImageAspectFlags aspects, const std::array<float, 4> &rgba, float z, uint32_t stencil, VkRect2D rect)
{
    device.RequireOwner(); BeginRendering();
    std::array<VkClearAttachment, 2> clear{};
    uint32_t count = 0;
    if (aspects & VK_IMAGE_ASPECT_COLOR_BIT)
    {
        clear[count].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        std::copy(rgba.begin(), rgba.end(), clear[count++].clearValue.color.float32);
    }
    aspects &= VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    if (aspects)
    {
        if (!depth || (aspects & ~depth->aspect)) throw std::invalid_argument("Missing depth/stencil clear attachment");
        clear[count].aspectMask = aspects; clear[count++].clearValue.depthStencil = {z, stencil};
    }
    VkClearRect region{rect, 0, 1};
    if (count && rect.extent.width && rect.extent.height) device.CmdClearAttachments(command, count, clear.data(), 1, &region);
}

std::shared_ptr<Buffer> SceneFrame::UploadBuffer(const void *source, size_t bytes, VkBufferUsageFlags usage)
{
    ProfileScope measure(ProfilePhase::Upload);
    if (!bytes) throw std::invalid_argument("Empty scene buffer upload");
    // Reset is reached only after this frame's fence. Each upload within a frame
    // gets a distinct slot, so later CPU copies never overwrite pending GPU reads.
    // Texture uploads can appear between any two draws. Separate usage pools
    // keep that ordering from replacing vertex/index/parameter buffers each frame.
    auto &pool=uploads[usage];
    if (pool.index == pool.slots.size()) pool.slots.emplace_back();
    auto &slot = pool.slots[pool.index++];
    if (slot.capacity < bytes)
    {
        // A particle burst can grow both in-flight frames a little every
        // tick. Leave bounded headroom for geometry, never for texture data.
        size_t capacity = std::max(bytes, size_t(65536));
        if (usage != VK_BUFFER_USAGE_TRANSFER_SRC_BIT && slot.buffer)
            capacity = std::max(capacity, slot.capacity + std::min(slot.capacity / 4, size_t(4 << 20)));
        slot.buffer = std::make_shared<Buffer>(device, capacity, usage,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        slot.capacity = capacity;
        ++uploadAllocations;
    }
    std::memcpy(slot.buffer->mapped, source, bytes); return slot.buffer;
}

void SceneFrame::Upload(std::shared_ptr<Image> image, std::span<const std::byte> rgba)
{
    device.RequireOwner();
    if (!image || image->samples != VK_SAMPLE_COUNT_1_BIT || image->format != VK_FORMAT_R8G8B8A8_UNORM || rgba.size() != uint64_t(image->extent.width)*image->extent.height*4)
        throw std::invalid_argument("Scene texture upload size or format mismatch");
    EndRendering(); retained.push_back(image);
    auto staging = UploadBuffer(rgba.data(), rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    Transition(*image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy copy{}; copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {image->extent.width, image->extent.height, 1};
    device.CmdCopyBufferToImage(command, staging->handle, image->handle, image->layout, 1, &copy);
    if (image->mipLevels > 1)
    {
        VkFormatProperties properties{};
        device.GetFormatProperties(device.physical, image->format, &properties);
        if (!(properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))
            throw std::runtime_error("Texture format does not support linear mip generation");
        auto levelBarrier = [&](uint32_t level, VkImageLayout before, VkImageLayout after,
                                VkPipelineStageFlags2 sourceStage, VkAccessFlags2 sourceAccess,
                                VkPipelineStageFlags2 targetStage, VkAccessFlags2 targetAccess)
        {
            VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
            barrier.srcStageMask=sourceStage; barrier.srcAccessMask=sourceAccess;
            barrier.dstStageMask=targetStage; barrier.dstAccessMask=targetAccess;
            barrier.oldLayout=before; barrier.newLayout=after;
            barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            barrier.image=image->handle; barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,level,1,0,1};
            VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dependency.imageMemoryBarrierCount=1; dependency.pImageMemoryBarriers=&barrier;
            device.CmdPipelineBarrier2(command,&dependency);
        };
        int32_t w=image->extent.width,h=image->extent.height;
        for(uint32_t level=1;level<image->mipLevels;++level)
        {
            levelBarrier(level-1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_BLIT_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
            VkImageBlit blit{};
            blit.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level-1,0,1}; blit.srcOffsets[1]={w,h,1};
            blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level,0,1}; blit.dstOffsets[1]={std::max(1,w/2),std::max(1,h/2),1};
            device.CmdBlitImage(command,image->handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                image->handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&blit,VK_FILTER_LINEAR);
            levelBarrier(level-1,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_BLIT_BIT,VK_ACCESS_2_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
            w=std::max(1,w/2); h=std::max(1,h/2);
        }
        levelBarrier(image->mipLevels-1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_2_BLIT_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        image->layout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        return;
    }
    Transition(*image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

VkDescriptorSet SceneFrame::AllocateSet(VkDescriptorSetLayout layout)
{
    VkDescriptorSet set;
    for (;;)
    {
        if (poolIndex == pools.size())
        {
            VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2048};
            VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            info.maxSets = 1024; info.poolSizeCount = 1; info.pPoolSizes = &size;
            VkDescriptorPool pool;
            Check(device.CreateDescriptorPool(device.device, &info, nullptr, &pool), "Create scene descriptor pool");
            pools.push_back(pool);
        }
        VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        info.descriptorPool = pools[poolIndex]; info.descriptorSetCount = 1; info.pSetLayouts = &layout;
        const auto result = device.AllocateDescriptorSets(device.device, &info, &set);
        if (result == VK_ERROR_OUT_OF_POOL_MEMORY || result == VK_ERROR_FRAGMENTED_POOL) { ++poolIndex; continue; }
        Check(result, "Allocate scene descriptor set"); break;
    }
    ++descriptorAllocations;
    return set;
}

VkDescriptorSet SceneFrame::PageDescriptors(const TexturePage &page, DrawKey key,
    const std::function<SceneBindings(const DrawKey &)> &resolve)
{
    ProfileScope measure(ProfilePhase::Descriptors,64);
    std::array<VkDescriptorImageInfo, TexturePage::Capacity> images{};
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    for (unsigned i = 0; i < page.count; ++i)
    {
        key.textures[0] = page.entries[i].texture;
        key.samplers[0] = page.entries[i].sampler;
        const auto binding = resolve(key);
        const auto &image = binding.textures[0];
        if (!binding.pipeline || !binding.pipeline->texturePage || !image || !binding.samplers[0] || image == color || image == this->resolve)
            throw std::invalid_argument("Invalid scene texture page or attachment feedback loop");
        layout = binding.pipeline->descriptorLayout;
        retained.push_back(image);
        retained.push_back(binding.samplers[0]);
        if (image->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        {
            EndRendering();
            Transition(*image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
        images[i] = {binding.samplers[0]->handle, image->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }
    // Fully initialize even the unused descriptors. No partially bound or
    // update-after-bind support is required.
    std::fill(images.begin() + page.count, images.end(), images.front());
    const auto set = AllocateSet(layout);
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set;
    write.descriptorCount = static_cast<uint32_t>(images.size());
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = images.data();
    device.UpdateDescriptorSets(device.device, 1, &write, 0, nullptr);
    return set;
}

VkDescriptorSet SceneFrame::Descriptors(const SceneBindings &bindings)
{
    ProfileScope measure(ProfilePhase::Descriptors,64);
    DescriptorKey key{std::bit_cast<uint64_t>(bindings.pipeline->descriptorLayout)};
    for(unsigned i=0;i<bindings.pipeline->textureCount;++i)
    {
        key[1+i*2]=std::bit_cast<uint64_t>(bindings.textures[i]->view);
        key[2+i*2]=std::bit_cast<uint64_t>(bindings.samplers[i]->handle);
    }
    if(auto found=descriptors.find(key);found!=descriptors.end())return found->second;
    // A descriptor layout belongs to one ScenePipeline. Retaining each unique
    // binding here keeps its resources alive until the frame fence retires,
    // without repeating shared ownership updates for every batch that uses it.
    retained.push_back(bindings.pipeline);
    for(unsigned i=0;i<bindings.pipeline->textureCount;++i)
    {
        retained.push_back(bindings.textures[i]);retained.push_back(bindings.samplers[i]);
    }
    const auto set = AllocateSet(bindings.pipeline->descriptorLayout);
    std::array<VkDescriptorImageInfo, 2> images{};
    std::array<VkWriteDescriptorSet, 2> writes{};
    for (unsigned i=0; i<bindings.pipeline->textureCount; ++i)
    {
        images[i] = {bindings.samplers[i]->handle, bindings.textures[i]->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[i].dstSet = set; writes[i].dstBinding = i; writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; writes[i].pImageInfo = &images[i];
    }
    device.UpdateDescriptorSets(device.device, bindings.pipeline->textureCount, writes.data(), 0, nullptr);
    descriptors.emplace(key,set);
    return set;
}

void SceneFrame::Draw(const DrawList &list, const std::function<SceneBindings(const DrawKey &)> &resolve)
{
    device.RequireOwner();
    if (list.Batches().empty()) return;
    ProfileScope measure(ProfilePhase::Record);
    if(sceneProfile.enabled)
    {
        sceneProfile.batches+=list.Batches().size();
        sceneProfile.vertices+=list.Vertices().size();
        sceneProfile.parameterBytes+=list.Parameters().size();
    }
    auto vertices = UploadBuffer(list.Vertices().data(), list.Vertices().size()*sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    auto indices = UploadBuffer(list.Indices().data(), list.Indices().size()*sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    auto parameters = UploadBuffer(list.Parameters().data(), list.Parameters().size(), VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
    VkDeviceSize offset=0;
    device.CmdBindVertexBuffers(command,0,1,&vertices->handle,&offset);
    device.CmdBindIndexBuffer(command,indices->handle,0,VK_INDEX_TYPE_UINT32);
    VkPipeline lastPipeline=VK_NULL_HANDLE;
    VkDescriptorSet lastDescriptor=VK_NULL_HANDLE;
    std::array<float,6> lastViewport{};
    std::array<int32_t,4> lastScissor{};
    uint32_t lastStencil=0;
    bool hasDynamicState=false;
    // Resource IDs are stable only within this draw list. Descriptors() keeps
    // the underlying objects alive until the frame fence retires. Remember
    // their handles, never mutable viewport/scissor/stencil state or order.
    struct Binding
    {
        GraphicsPipeline *pipeline;
        VkDescriptorSet descriptor;
        Image *textures[2];
        unsigned textureCount;
    };
    constexpr size_t slots = 128;
    std::array<const DrawKey *,slots> keys{};
    std::array<Binding,slots> bindings;
    uint32_t currentPage = 0;
    VkDescriptorSet pageSet = VK_NULL_HANDLE;
    for (const auto &batch : list.Batches())
    {
        const auto &key = batch.key;
        if (key.page && key.page != currentPage)
        {
            pageSet = PageDescriptors(list.Pages().at(key.page - 1), key, resolve);
            currentPage = key.page;
        }
        const auto slot = (key.textures[0] ^ (key.pipeline >> 5) ^ (key.samplers[0] >> 4) ^
                           (key.textures[1] * 31) ^ (key.samplers[1] >> 4)) % slots;
        auto &binding = bindings[slot];
        const auto *previous = keys[slot];
        if (!previous || previous->pipeline != key.pipeline || previous->textures != key.textures ||
            previous->samplers != key.samplers)
        {
            auto lookup = key;
            if (key.page)
            {
                const auto &entry = list.Pages()[key.page - 1].entries[0];
                lookup.textures[0] = entry.texture;
                lookup.samplers[0] = entry.sampler;
            }
            const auto resources = resolve(lookup);
            if (!resources.pipeline || resources.pipeline->texturePage != bool(key.page))
                throw std::invalid_argument("Missing or incompatible scene pipeline");
            binding.pipeline = resources.pipeline->graphics.get();
            binding.textureCount = key.page ? 0 : resources.pipeline->textureCount;
            for (unsigned i=0; i<binding.textureCount; ++i)
            {
                if (!resources.textures[i] || !resources.samplers[i] || resources.textures[i] == color || resources.textures[i] == this->resolve)
                    throw std::invalid_argument("Invalid scene texture or attachment feedback loop");
                binding.textures[i] = resources.textures[i].get();
            }
            if (key.page) retained.push_back(resources.pipeline);
            else binding.descriptor = Descriptors(resources);
            keys[slot] = &key;
        }
        for (unsigned i=0; i<binding.textureCount; ++i)
        {
            if (binding.textures[i]->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
            {
                EndRendering();
                Transition(*binding.textures[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
            }
        }
        const auto descriptor = key.page ? pageSet : binding.descriptor;
        BeginRendering();
        // The existing scene frontend uses bottom-origin GL viewport/scissor coordinates.
        VkViewport viewport{key.viewport[0], float(color->extent.height)-key.viewport[1],
            key.viewport[2], -key.viewport[3], key.viewport[4], key.viewport[5]};
        if (!windowOrientation) { viewport.y=key.viewport[1]; viewport.height=key.viewport[3]; }
        const int32_t left = std::max(0, key.scissor[0]);
        const int32_t bottom = std::max(0, key.scissor[1]);
        const int32_t right = std::min(int32_t(color->extent.width), key.scissor[0]+key.scissor[2]);
        const int32_t top = std::min(int32_t(color->extent.height), key.scissor[1]+key.scissor[3]);
        if (right <= left || top <= bottom) continue;
        VkRect2D scissor{{left, int32_t(color->extent.height)-top}, {uint32_t(right-left), uint32_t(top-bottom)}};
        if (!windowOrientation) scissor.offset.y=bottom;
        auto &pipeline = *binding.pipeline;
        const bool pipelineChanged=lastPipeline!=pipeline.handle;
        if(pipelineChanged)
        {
            device.CmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline.handle);
            device.CmdPushConstants(command,pipeline.layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                0,sizeof(parameters->address),&parameters->address);
            lastPipeline=pipeline.handle;
        }
        if(pipelineChanged || descriptor!=lastDescriptor)
        {
            device.CmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline.layout,0,1,&descriptor,0,nullptr);
            lastDescriptor=descriptor;
        }
        if(!hasDynamicState || lastViewport!=key.viewport){device.CmdSetViewport(command,0,1,&viewport);lastViewport=key.viewport;}
        if(!hasDynamicState || lastScissor!=key.scissor){device.CmdSetScissor(command,0,1,&scissor);lastScissor=key.scissor;}
        if(!hasDynamicState || lastStencil!=key.stencilReference)
        {device.CmdSetStencilReference(command,VK_STENCIL_FACE_FRONT_AND_BACK,key.stencilReference);lastStencil=key.stencilReference;}
        hasDynamicState=true;
        device.CmdDrawIndexed(command, batch.indexCount, 1, batch.firstIndex, 0, 0); ++drawCalls;
    }
}

std::shared_ptr<Buffer> SceneFrame::Readback(std::shared_ptr<Image> image)
{
    device.RequireOwner(); EndRendering();
    if (!image || image->samples != VK_SAMPLE_COUNT_1_BIT || image->format != VK_FORMAT_R8G8B8A8_UNORM) throw std::invalid_argument("Unsupported scene readback format");
    retained.push_back(image);
    auto result = std::make_shared<Buffer>(device, uint64_t(image->extent.width)*image->extent.height*4,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    retained.push_back(result);
    Transition(*image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy copy{}; copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {image->extent.width, image->extent.height, 1};
    device.CmdCopyImageToBuffer(command, image->handle, image->layout, result->handle, 1, &copy);
    VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; dependency.memoryBarrierCount=1; dependency.pMemoryBarriers=&barrier;
    device.CmdPipelineBarrier2(command, &dependency);
    return result;
}

void SceneFrame::Copy(std::shared_ptr<Image> source, std::shared_ptr<Image> destination, const VkImageCopy &region)
{
    device.RequireOwner(); EndRendering();
    if (!source || !destination || source == destination || source->samples != destination->samples) throw std::invalid_argument("Invalid scene image copy");
    retained.push_back(source); retained.push_back(destination);
    Transition(*source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    Transition(*destination, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    device.CmdCopyImage(command, source->handle, source->layout, destination->handle, destination->layout, 1, &region);
}

void SceneFrame::Blit(std::shared_ptr<Image> source, std::shared_ptr<Image> destination, const VkImageBlit &region)
{
    device.RequireOwner(); EndRendering();
    if (!source || !destination || source == destination || source->samples != VK_SAMPLE_COUNT_1_BIT || destination->samples != VK_SAMPLE_COUNT_1_BIT) throw std::invalid_argument("Invalid scene image blit");
    retained.push_back(source); retained.push_back(destination);
    Transition(*source,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_PIPELINE_STAGE_2_BLIT_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
    Transition(*destination,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_PIPELINE_STAGE_2_BLIT_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
    device.CmdBlitImage(command,source->handle,source->layout,destination->handle,destination->layout,1,&region,VK_FILTER_NEAREST);
}
}
