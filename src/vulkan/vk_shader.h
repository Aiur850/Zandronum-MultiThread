#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace zanvk
{
struct ShaderCode
{
    std::vector<uint32_t> vertex;
    std::vector<uint32_t> fragment;
};
// Link both stages before emitting SPIR-V so interface mismatches are errors.
ShaderCode CompileShaderPair(const std::string &name, const std::string &vertex, const std::string &fragment);
}
