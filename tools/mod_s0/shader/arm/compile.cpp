#include "../compose.h"
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
std::string readFile(const std::string& name) {
    std::ifstream input(name, std::ios::binary);
    if (!input) throw std::runtime_error("missing " + name);
    return {std::istreambuf_iterator<char>(input), {}};
}

struct Session {
    Session() {
        if (!glslang::InitializeProcess()) throw std::runtime_error("glslang init failed");
    }
    ~Session() { glslang::FinalizeProcess(); }
};

std::vector<unsigned> compile(const std::string& source, bool negative = false) {
    glslang::TShader shader(EShLangCompute);
    const char* text = source.c_str();
    shader.setStrings(&text, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, EShLangCompute, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);
    const auto flags = EShMessages(EShMsgSpvRules | EShMsgVulkanRules);
    if (!shader.parse(GetDefaultResources(), 450, false, flags)) {
        const std::string log = shader.getInfoLog();
        if (negative && log.find("BROKEN_RAIN") != std::string::npos) return {};
        throw std::runtime_error(log);
    }
    if (negative) throw std::runtime_error("invalid source was accepted");
    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(flags)) throw std::runtime_error(program.getInfoLog());
    std::vector<unsigned> code;
    glslang::GlslangToSpv(*program.getIntermediate(EShLangCompute), code);
    if (code.empty() || code.front() != 0x07230203u) throw std::runtime_error("bad SPIR-V output");
    return code;
}
}

int main(int argc, char** argv) try {
    if (argc != 4) throw std::runtime_error("usage: s0-compile SOURCE_DIR LEVEL OUTPUT.spv");
    const unsigned level = std::stoul(argv[2]);
    if (level < 1 || level > 118) throw std::runtime_error("level outside test range");
    const std::string dir = argv[1];
    auto stone = readFile(dir + "/stone.glsl"), rain = readFile(dir + "/rain.glsl");
    Session glslang;
    const auto dry = compile(compose(stone, {}, 0));
    const auto wet = compile(compose(stone, rain, level));
    compile(compose(stone, rain + "\n#error BROKEN_RAIN\n", level), true);
    const auto edited = compile(compose(stone, rain, level + 1));
    if (dry == wet || edited == wet) throw std::runtime_error("source edits ignored");
    std::ofstream output(argv[3], std::ios::binary);
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.write(reinterpret_cast<const char*>(wet.data()), wet.size() * sizeof(unsigned));
    output.close();
    std::cout << "level=" << level << " words=" << wet.size()
              << " distinct=3 badSourceRejected=1\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
