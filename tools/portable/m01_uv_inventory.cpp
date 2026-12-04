#include "core/scene/arena_source.h"
#include "core/scene/bsp_world_source.h"
#include "core/effects/rw_binary.h"
#include "render/librw/bsp_diffuse_uv_upload.h"
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 2;
    try {
        pal4::portable::ArenaSource source(argv[1]);
        const auto scene = source.ReadOriginalWorld("M01", "2");
        const pal4::graphics::BspDiffuseUvUpload upload(scene);
        const auto bytes = source.ReadObjectMember("gamedata\\PALWorld\\M01\\2\\", "2.bsp");
        if (!bytes) throw std::runtime_error("missing original BSP");
        pal4::portable::rw::Input input(*bytes);
        const auto root = input.ReadChunk(0, input.Size());
        const auto materials = pal4::portable::rw::ReadMaterials(input,
            pal4::portable::rw::First(input.Children(root), 8));
        if (materials.size() <= 2 || materials[2].texture != "dt" ||
            materials[2].lightmap != "Box06LightingMap")
            throw std::runtime_error("unexpected material 2");
        std::size_t bad_refs = 0, bad_vertices = 0, bad_draws = 0, upload_triangles = 0;
        const std::filesystem::path output = argc == 3 ? argv[2] : "";
        if (argc == 3 && !std::filesystem::create_directory(output))
            throw std::runtime_error("new output directory required");
        for (std::size_t s = 0; s < scene.bsp_source->sectors.size(); ++s) {
            const auto& sector = scene.bsp_source->sectors[s];
            for (std::size_t d = sector.firstDraw; d < sector.firstDraw + sector.drawCount; ++d) {
                const auto& draw = scene.draws[d];
                for(std::size_t t=draw.first;t<std::size_t(draw.first)+draw.count;t+=3){
                    bool contaminated=false;
                    for(std::size_t i=t;i<t+3;++i)contaminated=contaminated||!std::isfinite(scene.vertices[i].uv0[0])||!std::isfinite(scene.vertices[i].uv0[1]);
                    upload_triangles+=contaminated;
                    for(std::size_t i=t;i<t+3;++i){
                        const auto uv=upload.At(i);
                        for(unsigned c=0;c<2;++c)if(std::bit_cast<std::uint32_t>(uv[c])!=std::bit_cast<std::uint32_t>(contaminated?0.f:scene.vertices[i].uv0[c]))
                            throw std::runtime_error("unexpected BSP upload UV");
                    }
                }
                std::size_t count = 0;
                for (std::size_t i = draw.first; i < draw.first + draw.count; ++i)
                    if (!std::isfinite(scene.vertices[i].uv0[0]) || !std::isfinite(scene.vertices[i].uv0[1])) ++count;
                if (count) {
                    if (scene.uv_bindings->draw_materials[d] != 2 || draw.diffuse < 0 || draw.lightmap < 0)
                        throw std::runtime_error("unexpected non-finite UV material");
                    bad_refs += count; ++bad_draws;
                    if (argc == 3) {
                        std::ofstream settings(output / ("draw-" + std::to_string(d) + "-settings.bin"), std::ios::binary);
                        settings.write(reinterpret_cast<const char*>(scene.saturation.data()), 3 * sizeof(float));
                        settings.write(reinterpret_cast<const char*>(&scene.brightness), sizeof(float));
                        settings.write(reinterpret_cast<const char*>(draw.color), 4 * sizeof(float));
                        if (!settings) throw std::runtime_error("write material settings");
                        std::ofstream vertices(output / ("draw-" + std::to_string(d) + ".bin"), std::ios::binary);
                        vertices.write(reinterpret_cast<const char*>(&scene.vertices[draw.first]),
                            static_cast<std::streamsize>(draw.count * sizeof(pal4::portable::Vertex)));
                        if (!vertices) throw std::runtime_error("write vertices");
                        for (auto [label, index] : {std::pair{"diffuse", draw.diffuse}, std::pair{"lightmap", draw.lightmap}}) {
                            const auto& texture = scene.textures.at(static_cast<std::size_t>(index));
                            std::ofstream file(output / (std::string(label) + ".bin"), std::ios::binary);
                            file.write(reinterpret_cast<const char*>(&texture.width), sizeof(texture.width));
                            file.write(reinterpret_cast<const char*>(&texture.height), sizeof(texture.height));
                            file.write(reinterpret_cast<const char*>(texture.rgba.data()), static_cast<std::streamsize>(texture.rgba.size()));
                            if (!file) throw std::runtime_error("write texture");
                        }
                    }
                    std::cout << "sector=" << s << " draw=" << d << " material="
                    << scene.uv_bindings->draw_materials[d] << " diffuse=" << draw.diffuse
                    << " lightmap=" << draw.lightmap << " bad_refs=" << count << " triangles=" << draw.count / 3 << '\n';
                }
            }
            std::set<unsigned> bad;
            for (const auto& tri : sector.triangles)
                for (auto i : tri.vertices)
                    if (!std::isfinite(sector.uv[0][i][0]) || !std::isfinite(sector.uv[0][i][1])) bad.insert(i);
            if (!bad.empty()) {
                bad_vertices += bad.size();
                std::cout << "sector=" << s << " bad_source_vertices=";
                for (auto i : bad) {
                    if (std::bit_cast<std::uint32_t>(sector.uv[0][i][0]) != 0xffffffffu ||
                        std::bit_cast<std::uint32_t>(sector.uv[0][i][1]) != 0xffffffffu)
                        throw std::runtime_error("unexpected non-finite UV bits");
                    std::cout << i << "(0x" << std::hex
                    << std::bit_cast<std::uint32_t>(sector.uv[0][i][0]) << ",0x"
                    << std::bit_cast<std::uint32_t>(sector.uv[0][i][1]) << std::dec << "),";
                }
                std::cout << '\n';
            }
        }
        if (bad_refs != 43 || bad_vertices != 13 || bad_draws != 2 || upload_triangles != 23)
            throw std::runtime_error("unexpected non-finite UV inventory");
        std::cout<<"upload_compatibility_triangles="<<upload_triangles<<" original_source_preserved=true\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
