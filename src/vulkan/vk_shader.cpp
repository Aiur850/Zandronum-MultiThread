#include "vk_shader.h"
#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace zanvk
{
namespace
{
struct Compiler
{
    std::mutex mutex;
    Compiler() { if (!glslang_initialize_process()) throw std::runtime_error("Cannot initialize glslang"); }
    ~Compiler() { glslang_finalize_process(); }
};
Compiler &GetCompiler() { static Compiler compiler; return compiler; }
using Shader = std::unique_ptr<glslang_shader_t, decltype(&glslang_shader_delete)>;
using Program = std::unique_ptr<glslang_program_t, decltype(&glslang_program_delete)>;

Shader Parse(const std::string &name, const std::string &source, glslang_stage_t stage)
{
    glslang_input_t input{};
    input.language = GLSLANG_SOURCE_GLSL;
    input.stage = stage;
    input.client = GLSLANG_CLIENT_VULKAN;
    input.client_version = GLSLANG_TARGET_VULKAN_1_4;
    input.target_language = GLSLANG_TARGET_SPV;
    input.target_language_version = GLSLANG_TARGET_SPV_1_6;
    input.code = source.c_str();
    input.default_version = 450;
    input.default_profile = GLSLANG_CORE_PROFILE;
    input.messages = static_cast<glslang_messages_t>(GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT);
    input.resource = glslang_default_resource();
    Shader shader(glslang_shader_create(&input), glslang_shader_delete);
    if (!shader) throw std::runtime_error("Cannot allocate shader " + name);
    if (!glslang_shader_preprocess(shader.get(), &input))
        throw std::runtime_error(name + ": " + glslang_shader_get_info_log(shader.get()));
    input.code = glslang_shader_get_preprocessed_code(shader.get());
    if (!glslang_shader_parse(shader.get(), &input))
        throw std::runtime_error(name + ": " + glslang_shader_get_info_log(shader.get()));
    return shader;
}
}

ShaderCode CompileShaderPair(const std::string &name, const std::string &vertex, const std::string &fragment)
{
    auto &compiler = GetCompiler();
    // Compilation happens on load/pipeline creation, never during draw recording.
    std::lock_guard lock(compiler.mutex);
    auto vs = Parse(name + " vertex", vertex, GLSLANG_STAGE_VERTEX);
    auto fs = Parse(name + " fragment", fragment, GLSLANG_STAGE_FRAGMENT);
    Program program(glslang_program_create(), glslang_program_delete);
    if (!program) throw std::runtime_error("Cannot allocate shader program " + name);
    glslang_program_add_shader(program.get(), vs.get());
    glslang_program_add_shader(program.get(), fs.get());
    if (!glslang_program_link(program.get(), GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT))
        throw std::runtime_error(name + ": " + glslang_program_get_info_log(program.get()));
    auto generate = [&](glslang_stage_t stage) {
        glslang_spv_options_t options{};
        options.disable_optimizer = true; // Drivers optimize generated SPIR-V; no optional SPIRV-Tools dependency.
        glslang_program_SPIRV_generate_with_options(program.get(), stage, &options);
        size_t words = glslang_program_SPIRV_get_size(program.get());
        if (!words) throw std::runtime_error(name + ": SPIR-V generation produced no code");
        std::vector<uint32_t> result(words);
        glslang_program_SPIRV_get(program.get(), result.data());
        return result;
    };
    return {generate(GLSLANG_STAGE_VERTEX), generate(GLSLANG_STAGE_FRAGMENT)};
}

std::string PreprocessLegacyShader(const std::string &name, const std::string &source, bool vertex)
{
    std::lock_guard lock(GetCompiler().mutex);
    glslang_input_t input{};
    input.language = GLSLANG_SOURCE_GLSL;
    input.stage = vertex ? GLSLANG_STAGE_VERTEX : GLSLANG_STAGE_FRAGMENT;
    input.client = GLSLANG_CLIENT_NONE;
    input.target_language = GLSLANG_TARGET_NONE;
    input.code = source.c_str();
    input.default_version = 120;
    input.default_profile = GLSLANG_NO_PROFILE;
    input.resource = glslang_default_resource();
    Shader shader(glslang_shader_create(&input), glslang_shader_delete);
    if (!shader || !glslang_shader_preprocess(shader.get(), &input))
        throw std::runtime_error(name + ": " + (shader ? glslang_shader_get_info_log(shader.get()) : "Cannot allocate shader"));
    return glslang_shader_get_preprocessed_code(shader.get());
}
}
