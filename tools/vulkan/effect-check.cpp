#include "vk_effect.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <cstring>

static std::string Read(const std::filesystem::path &path)
{
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot read " + path.string());
    return {std::istreambuf_iterator<char>(file), {}};
}
static void Require(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }

int main(int argc, char **argv)
{
    try
    {
        const std::filesystem::path root = argc > 1 ? argv[1] : "wadsrc/static/shaders/glsl";
        const auto vertex = Read(root / "main.vp");
        unsigned count = 0, pages = 0;
        auto check = [&](const std::string &name, const std::string &vs, const std::string &fs) {
            const auto ordinary = zanvk::CompileLegacyEffect(name, vs, fs);
            const auto indexed = zanvk::CompileLegacyEffect(name, vs, fs, true);
            Require(!ordinary.code.vertex.empty() && !ordinary.code.fragment.empty() &&
                    !indexed.code.vertex.empty() && !indexed.code.fragment.empty(), "Missing SPIR-V");
            unsigned samplers = 0;
            for (const auto &u : ordinary.uniforms) samplers += u.samplerBinding >= 0;
            Require(!ordinary.texturePage && indexed.texturePage == (samplers == 1) &&
                    ordinary.parameterBytes == indexed.parameterBytes, "Wrong sampler layout or parameter size");
            ++count;
            pages += indexed.texturePage;
        };
        for (const auto &entry : std::filesystem::directory_iterator(root))
        {
            const auto filename = entry.path().filename().string();
            if (!filename.starts_with("func_") && !filename.starts_with("fuzz_")) continue;
            for (unsigned variant = 0; variant < 16; ++variant)
            {
                std::string defines;
                if (!(variant & 1)) defines += "#define NO_GLOW\n";
                if (!(variant & 2)) defines += "#define NO_DESATURATE\n";
                if (variant & 4) defines += "#define DYNLIGHT\n";
                if (variant & 8) defines += "#define SOFTLIGHT\n";
                check(filename + std::to_string(variant), defines + vertex,
                      defines + Read(root / "main.fp") + Read(entry.path()));
            }
        }
        for (const char *fragment : {"main_colormap.fp", "main_foglayer.fp", "fogboundary.fp"})
        {
            auto code = Read(root / fragment);
            if (std::string(fragment) != "fogboundary.fp") code += Read(root / "func_normal.fp");
            check(fragment, vertex, code);
        }
        check("spheremap", "#define SPHEREMAP\n#define SPHEREMAP_0\n" + vertex,
            Read(root / "main.fp") + Read(root / "func_normal.fp"));
        const auto uniform = zanvk::CompileLegacyEffect("uniform storage", vertex,
            "uniform vec3 customVector; uniform float customScalar; uniform vec4 customArray[2];\n"
            "void main(){gl_FragColor=vec4(customVector,customScalar)+customArray[1];}");
        auto bytes = uniform.Parameters({});
        const float vector[] = {1,2,3}, scalar = 4, array[] = {5,6,7,8,9,10,11,12};
        uniform.SetUniform(bytes, uniform.FindUniform("customVector"), 1, 3, false, vector);
        uniform.SetUniform(bytes, uniform.FindUniform("customScalar"), 1, 1, false, &scalar);
        uniform.SetUniform(bytes, uniform.FindUniform("customArray[0]"), 2, 4, false, array);
        for (const auto &u : uniform.uniforms)
        {
            float value; std::memcpy(&value, bytes.data()+u.offset,4);
            Require(value == (u.name == "customVector" ? 1 : u.name == "customScalar" ? 4 : 5), "Uniform offset mismatch");
        }
        bool rejected = false;
        try { uniform.SetUniform(bytes, uniform.FindUniform("customVector"), 1, 4, false, vector); }
        catch (const std::invalid_argument &) { rejected = true; }
        Require(rejected, "Invalid uniform upload was accepted");
        rejected = false;
        try { zanvk::CompileLegacyEffect("mismatch", "uniform vec3 bad; void main(){gl_Position=gl_Vertex;}",
            "uniform vec4 bad; void main(){gl_FragColor=bad;}"); }
        catch (const std::runtime_error &) { rejected = true; }
        Require(rejected, "Mismatched stage uniforms were accepted");
        Require(pages != 0, "No single sampler engine effects tested");
        std::cout << count << " engine variants checked in both modes, " << pages
                  << " used texture pages. Uniform packing and rejection checks passed\n";
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
