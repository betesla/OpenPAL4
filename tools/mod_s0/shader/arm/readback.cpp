// Only for the locally generated, spirv-val checked test module.
#include "../reference.h"
#include <fstream>
#include <iostream>
#include <vector>

int main(int argc, char** argv) try {
    if (argc != 3) throw std::runtime_error("usage: mod_s0_check_arm OUTPUT.spv LEVEL");
    const unsigned level = std::stoul(argv[2]);
    if (level < 1 || level > 118) throw std::runtime_error("bad level");
    std::ifstream input(argv[1], std::ios::binary | std::ios::ate);
    const auto bytes = static_cast<std::streamoff>(input.tellg());
    if (bytes < 20 || bytes > 1024*1024 || bytes % 4) throw std::runtime_error("bad module size");
    std::vector<uint32_t> code(bytes / 4);
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(code.data()), bytes) || code[0] != 0x07230203)
        throw std::runtime_error("bad SPIR-V");
    Gpu gpu;
    gpu.open();
    gpu.install(code);
    const auto rgb = verify(gpu.draw(17), level, 17);
    std::cout << "device=" << gpu.info.deviceName << " level=" << level
              << " pixelsChecked=" << rgb.size() / 3 << " frame=17\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
