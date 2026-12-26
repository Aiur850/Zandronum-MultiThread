#pragma once
#include "vk_shader.h"
#include <array>
#include <cstddef>
#include <span>

namespace zanvk
{
// Column-major matrices and 16-byte lanes match the generated std430 block.
struct alignas(16) EffectState
{
    std::array<float, 16> modelView{}, projection{};
    std::array<std::array<float, 16>, 8> textureMatrix{};
    std::array<float, 16> normalMatrix{};
    std::array<std::array<float, 4>, 6> clipPlanes{};
    // Alpha compare uses the GL comparison enum (0x200..0x207); zero disables it.
    std::array<uint32_t, 4> control{}; // alpha compare, clip mask, target height, window orientation
    std::array<float, 4> alpha{};     // alpha reference
    EffectState();
};

struct EffectUniform
{
    std::string name, type;
    uint32_t offset = 0, count = 1, components = 1, stride = 16;
    int samplerBinding = -1;
};

struct EffectProgram
{
    ShaderCode code;
    bool texturePage = false;
    std::string vertexSource, fragmentSource;
    std::vector<EffectUniform> uniforms;
    uint32_t parameterBytes = sizeof(EffectState);
    int FindUniform(const std::string &name) const;
    std::vector<std::byte> Parameters(const EffectState &state) const;
    // Updates tightly packed GL uniform input into checked, padded GPU storage.
    void SetUniform(std::span<std::byte> parameters, int location, uint32_t count,
                    uint32_t components, bool integer, const void *values) const;
};

// Keeps the original effect body, translating its legacy interface to native
// Vulkan attributes, varyings, descriptors and immutable draw parameters.
EffectProgram CompileLegacyEffect(const std::string &name, const std::string &vertex,
                                  const std::string &fragment, bool allowTexturePage = false);
}
