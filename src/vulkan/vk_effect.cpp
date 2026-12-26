#include "vk_effect.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <regex>
#include <stdexcept>

namespace zanvk
{
namespace
{
struct Declaration { std::string qualifier, type, name; uint32_t count = 1; bool array = false; };
struct Stage { std::string body; std::vector<Declaration> declarations; };

Stage ReadStage(const std::string &name, const std::string &source, bool vertex)
{
    Stage result{PreprocessLegacyShader(name, source, vertex), {}};
    // The preprocessor removes comments and inactive declarations first. Reject
    // unsupported interface syntax rather than silently changing a mod effect.
    const std::regex declaration(R"(\b(uniform|varying|attribute)\s+(\w+)\s+(\w+)\s*(\[\s*(\d+)\s*\])?\s*;)");
    std::string body;
    size_t previous = 0;
    for (auto it = std::sregex_iterator(result.body.begin(), result.body.end(), declaration);
         it != std::sregex_iterator(); ++it)
    {
        const auto &match = *it;
        body.append(result.body, previous, match.position() - previous);
        const auto declarationText = match.str();
        body.append(std::count(declarationText.begin(), declarationText.end(), '\n'), '\n');
        Declaration d{match[1], match[2], match[3]};
        if (match[4].matched) { d.count = static_cast<uint32_t>(std::stoul(match[5])); d.array = true; }
        if (!d.count || d.count > 4096) throw std::runtime_error(name + ": invalid shader array size");
        result.declarations.push_back(d);
        previous = match.position() + match.length();
    }
    body.append(result.body, previous, std::string::npos);
    if (std::regex_search(body, std::regex(R"(\b(uniform|varying|attribute)\b)")))
        throw std::runtime_error(name + ": unsupported legacy interface declaration");
    // Version/extension directives described the old GL compiler. Native feature
    // declarations are emitted explicitly below; other preprocessor lines remain.
    result.body = std::regex_replace(body, std::regex(R"(#[ \t]*(version|extension)[^\n]*\n?)"), "\n");
    return result;
}

std::string ReplaceTokens(const std::string &source, const std::map<std::string, std::string> &mapping)
{
    const std::regex token(R"(\b[A-Za-z_][A-Za-z_0-9]*\b)");
    std::string result;
    size_t previous = 0;
    for (auto it = std::sregex_iterator(source.begin(), source.end(), token); it != std::sregex_iterator(); ++it)
    {
        result.append(source, previous, it->position() - previous);
        const auto found = mapping.find(it->str());
        result += found == mapping.end() ? it->str() : found->second;
        previous = it->position() + it->length();
    }
    result.append(source, previous, std::string::npos);
    return result;
}

uint32_t Components(const std::string &type)
{
    if (type == "float" || type == "int" || type == "bool") return 1;
    if (type == "vec2" || type == "ivec2") return 2;
    if (type == "vec3" || type == "ivec3") return 3;
    if (type == "vec4" || type == "ivec4") return 4;
    if (type == "mat4") return 16;
    throw std::runtime_error("Unsupported legacy uniform type: " + type);
}
}

EffectState::EffectState()
{
    control[3] = 1;
    auto identity = [](auto &matrix) { for (size_t i = 0; i < 4; ++i) matrix[i * 5] = 1; };
    identity(modelView); identity(projection); identity(normalMatrix);
    for (auto &matrix : textureMatrix) identity(matrix);
}

int EffectProgram::FindUniform(const std::string &name) const
{
    for (size_t i = 0; i < uniforms.size(); ++i)
        if (uniforms[i].name == name || uniforms[i].name + "[0]" == name) return static_cast<int>(i);
    return -1;
}

std::vector<std::byte> EffectProgram::Parameters(const EffectState &state) const
{
    std::vector<std::byte> result(parameterBytes);
    std::memcpy(result.data(), &state, sizeof(state));
    return result;
}

void EffectProgram::SetUniform(std::span<std::byte> parameters, int location, uint32_t count,
                               uint32_t components, bool integer, const void *values) const
{
    if (location == -1) return; // GL ignores inactive uniform locations.
    if (location < 0 || static_cast<size_t>(location) >= uniforms.size()) throw std::out_of_range("Effect uniform location");
    const auto &u = uniforms[location];
    if (u.samplerBinding >= 0) throw std::invalid_argument("Sampler values belong to descriptor state");
    const bool expectsInteger = u.type == "int" || u.type == "bool" || u.type.starts_with("ivec");
    if (parameters.size() != parameterBytes || components != u.components || count > u.count ||
        integer != expectsInteger || (count && !values)) throw std::invalid_argument("Effect uniform shape mismatch");
    for (uint32_t i = 0; i < count; ++i)
        std::memcpy(parameters.data() + u.offset + i * u.stride,
                    static_cast<const std::byte *>(values) + i * components * 4, components * 4);
}

EffectProgram CompileLegacyEffect(const std::string &name, const std::string &vertex, const std::string &fragment, bool allowTexturePage)
{
    const auto vs = ReadStage(name + " vertex", vertex, true);
    const auto fs = ReadStage(name + " fragment", fragment, false);
    EffectProgram result;
    std::map<std::string, Declaration> uniformDeclarations, varyingDeclarations;
    for (const auto *stage : {&vs, &fs}) for (const auto &d : stage->declarations)
    {
        if (d.qualifier == "attribute") continue;
        auto &map = d.qualifier == "uniform" ? uniformDeclarations : varyingDeclarations;
        const auto [it, added] = map.emplace(d.name, d);
        if (!added && (it->second.type != d.type || it->second.count != d.count || it->second.array != d.array))
            throw std::runtime_error(name + ": inconsistent declaration of " + d.name);
    }
    std::string fields = R"(
mat4 modelView; mat4 projection; mat4 textureMatrix[8]; mat4 normalMatrix;
vec4 clipPlanes[6]; uvec4 control; vec4 alpha;
)";
    std::map<std::string, std::string> substitutions;
    result.texturePage = allowTexturePage && std::count_if(uniformDeclarations.begin(), uniformDeclarations.end(),
        [](const auto &entry) { return entry.second.type == "sampler2D"; }) == 1;
    unsigned sampler = 0;
    std::string descriptors;
    for (const auto &[key, d] : uniformDeclarations)
    {
        EffectUniform u{key, d.type, result.parameterBytes, d.count};
        if (d.type == "sampler2D")
        {
            if (d.array) throw std::runtime_error(name + ": sampler arrays are unsupported");
            u.samplerBinding = sampler++;
            if (result.texturePage)
            {
                descriptors = "layout(set=0,binding=0) uniform sampler2D zan_textures[16];\n";
                substitutions[key] = "zan_textures[nonuniformEXT(zan_offset & 15u)]";
            }
            else descriptors += "layout(set=0,binding=" + std::to_string(u.samplerBinding) + ") uniform sampler2D " + key + ";\n";
        }
        else
        {
            u.components = Components(d.type); u.stride = u.components == 16 ? 64 : 16;
            // Explicit offsets keep scalar/vector packing independent of host ABI.
            fields += "layout(offset=" + std::to_string(u.offset) + ") " + d.type + " u_" + key;
            if (d.array) fields += "[" + std::to_string(d.count) + "]";
            fields += ";\n";
            if (d.array && u.components != 4 && u.components != 16)
                throw std::runtime_error(name + ": only vec4/mat4 uniform arrays are currently supported");
            result.parameterBytes += u.stride * d.count;
            substitutions[key] = "zan_params.u_" + key;
        }
        result.uniforms.push_back(u);
    }
    auto stageSource = [&](const Stage &stage, bool vertexStage) {
        std::string out = "#version 450\n#extension GL_EXT_buffer_reference : require\n#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require\n";
        if (result.texturePage) out += "#extension GL_EXT_nonuniform_qualifier : require\n";
        out += "layout(buffer_reference,std430,buffer_reference_align=16) readonly buffer ZanParameters {\n" + fields + "};\n";
        out += "layout(push_constant) uniform ZanAddress { uint64_t address; } zan_address;\n" + descriptors;
        out += vertexStage ? "layout(location=30) flat out uint zan_offset;\n" : "layout(location=30) flat in uint zan_offset;\n";
        if (result.texturePage)
            out += "#define zan_params ZanParameters(zan_address.address + uint64_t(zan_offset & ~15u))\n";
        else out += "#define zan_params ZanParameters(zan_address.address + uint64_t(zan_offset))\n";
        const std::string direction = vertexStage ? "out" : "in";
        out += "layout(location=0) " + direction + " vec4 zan_color;\nlayout(location=1) " + direction + " vec4 zan_texcoord[8];\n";
        unsigned location = 9;
        for (const auto &[key, d] : varyingDeclarations)
        {
            if (d.array || !(d.type == "float" || d.type == "vec2" || d.type == "vec3" || d.type == "vec4"))
                throw std::runtime_error(name + ": unsupported varying " + key);
            out += "layout(location=" + std::to_string(location++) + ") " + direction + " " + d.type + " " + key + ";\n";
        }
        if (location > 30) throw std::runtime_error(name + ": too many varyings");
        auto replacements = substitutions;
        replacements.insert({{"main", "zan_effect_main"}, {"gl_TexCoord", "zan_texcoord"},
            {"gl_ModelViewMatrix", "zan_params.modelView"}, {"gl_ProjectionMatrix", "zan_params.projection"},
            {"gl_ModelViewProjectionMatrix", "(zan_params.projection * zan_params.modelView)"},
            {"gl_TextureMatrix", "zan_params.textureMatrix"}, {"gl_NormalMatrix", "mat3(zan_params.normalMatrix)"},
            {"texture2D", "texture"}, {"texture2DProj", "textureProj"}, {"texture2DLod", "textureLod"}});
        if (vertexStage)
        {
            out += R"(
layout(location=0) in vec4 zan_vertex;
layout(location=1) in vec2 zan_uv;
layout(location=2) in vec4 zan_inputColor;
layout(location=3) in vec4 zan_fog;
layout(location=4) in vec2 zan_glow;
layout(location=5) in float zan_light;
layout(location=6) in uint zan_inputOffset;
layout(location=7) in vec3 zan_normal;
layout(location=8) in vec2 zan_uv1;
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[6]; };
vec4 zan_position, zan_clipVertex;
vec4 zan_ftransform() { return zan_params.projection * zan_params.modelView * zan_vertex; }
)";
            replacements.insert({{"gl_Vertex", "zan_vertex"}, {"gl_Color", "zan_inputColor"},
                {"gl_FrontColor", "zan_color"}, {"gl_Normal", "zan_normal"},
                {"gl_MultiTexCoord0", "vec4(zan_uv,0,1)"}, {"gl_MultiTexCoord1", "vec4(zan_uv1,0,1)"}, {"gl_Position", "zan_position"},
                {"gl_ClipVertex", "zan_clipVertex"}, {"ftransform", "zan_ftransform"}});
            for (const auto &d : stage.declarations) if (d.qualifier == "attribute")
            {
                if (d.name == "fogparams" && d.type == "vec4") replacements[d.name] = "zan_fog";
                else if (d.name == "glowdistance" && d.type == "vec2") replacements[d.name] = "zan_glow";
                else if (d.name == "lightlevel_in" && d.type == "float") replacements[d.name] = "zan_light";
                else throw std::runtime_error(name + ": unsupported attribute " + d.name);
            }
            out += ReplaceTokens(stage.body, replacements);
            out += R"(
void main() {
    zan_offset = zan_inputOffset;
    zan_color = zan_inputColor;
    for (int i=0;i<8;++i) zan_texcoord[i]=vec4(0,0,0,1);
    zan_clipVertex = zan_params.modelView * zan_params.textureMatrix[7] * zan_vertex;
    zan_effect_main();
    gl_Position = vec4(zan_position.xy, (zan_position.z + zan_position.w)*0.5, zan_position.w);
    gl_PointSize = 1;
    for(int i=0;i<6;++i) gl_ClipDistance[i] = (zan_params.control.y & (1u<<i)) != 0 ? dot(zan_params.clipPlanes[i],zan_clipVertex) : 1;
}
)";
        }
        else
        {
            out += "layout(location=0) out vec4 zan_fragment;\n";
            replacements.insert({{"gl_Color", "zan_color"}, {"gl_FragColor", "zan_fragment"},
                {"gl_FragCoord", "vec4(gl_FragCoord.x,zan_params.control.w!=0u?float(zan_params.control.z)-gl_FragCoord.y:gl_FragCoord.y,gl_FragCoord.zw)"}});
            out += ReplaceTokens(stage.body, replacements);
            out += R"(
void main() {
    zan_effect_main();
    uint f=zan_params.control.x; float a=zan_fragment.a, r=zan_params.alpha.x;
    bool pass = f==0u || f==519u || (f==513u && a<r) || (f==514u && a==r) ||
        (f==515u && a<=r) || (f==516u && a>r) || (f==517u && a!=r) || (f==518u && a>=r);
    if(!pass) discard;
}
)";
        }
        return out;
    };
    result.vertexSource = stageSource(vs, true);
    result.fragmentSource = stageSource(fs, false);
    result.code = CompileShaderPair(name, result.vertexSource, result.fragmentSource);
    return result;
}
}
