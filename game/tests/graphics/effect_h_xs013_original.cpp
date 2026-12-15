#include "core/effects/effect_playback.h"
#include "core/effects/effect_thunder.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace pal4::portable;

namespace {
class Random final : public ParticleRandom {
public:
    unsigned Time() override { return 1234; }
    void Seed(unsigned value) override { engine_.seed(value); }
    int Next15() override { return static_cast<int>(engine_() & 32767u); }
private:
    std::mt19937 engine_{1234};
};

class SilentSound final : public pal4::INativeEffectSound {
public:
    std::uint32_t Play(std::string_view path, bool, bool, const Point3&, float, float) override {
        if(path.ends_with("WE012.wav")) heard_lightning = true;
        return 1;
    }
    bool Exists(std::uint32_t handle) override { return handle == 1; }
    bool Playing(std::uint32_t) override { return false; }
    bool Stop(std::uint32_t) override { return true; }
    bool SetPosition(std::uint32_t, const Point3&) override { return true; }
    bool heard_lightning{};
};
}

int main(int argc, char** argv) try {
    if(argc != 2) throw std::invalid_argument("usage: effect-h-xs013-original ORIGINAL-gamedata");
    std::ifstream file(ResolveOriginalPath(std::filesystem::path(argv[1]) / "effect.cpk"), std::ios::binary);
    if(!file) throw std::runtime_error("missing effect.cpk");
    PackageReader package(file);
    const EffectMemberReader read = [&](std::string_view name) -> std::optional<std::vector<std::uint8_t>> {
        if(!package.Find(name)) return {};
        return package.Read(name);
    };
    EffectDocuments documents(read);
    EffectTextures textures(read);
    Random random;
    SilentSound audio;
    ParticleCounts particles;
    EffectObjectCounts objects;
    EffectPlayback playback([&](auto name) { return ReadEffectPlan(*documents.Load(name)); },
                            textures, random, particles, objects, &audio);
    std::vector<std::string> combat_messages;
    playback.BindMessageListener(&combat_messages, [&](auto, std::string_view message) {
        combat_messages.emplace_back(message);
    });
    RenderCamera camera;
    camera.eye = {60, 80, -320};
    camera.right = {1, 0, 0};
    camera.up = {0, 1, 0};
    camera.at = {0, 0, 1};
    camera.nearPlane = 1;
    camera.farPlane = 10000;
    playback.SetSceneCamera(camera);

    const auto issue = playback.SupportIssue("H_XS013");
    if(!issue.empty()) throw std::runtime_error("H_XS013 preflight: " + issue);
    const auto handle = playback.CreateAt("H_XS013", {0, 0, 0}, 1);
    if(!playback.Contains(handle)) throw std::runtime_error("H_XS013 playback was not created");
    bool submitted_lightning = false;
    for(int frame = 0; frame < 360; ++frame) {
        playback.Advance(1.0f / 60.0f);
        const auto* dialog = playback.Dialog(handle);
        if(!dialog) break;
        const auto& sequence = dialog->Sequence();
        for(std::size_t i = 0; i < sequence.ObjectCount(); ++i) {
            const auto* thunder = sequence.Thunder(i);
            if(!thunder || !dialog->Queued(i) || !thunder->Visible()) continue;
            const auto& mesh = thunder->Mesh();
            submitted_lightning |= !mesh.vertices.empty() && !mesh.draws.empty() && !mesh.textures.empty();
        }
    }
    if(!submitted_lightning) throw std::runtime_error("H_XS013 did not emit textured lightning geometry");
    if(combat_messages != std::vector<std::string>{"ATK", "ENDACT"})
        throw std::runtime_error("H_XS013 did not dispatch its original ATK/ENDACT in order");
    if(!audio.heard_lightning) throw std::runtime_error("H_XS013 did not dispatch the original sound");
    if(playback.Contains(handle)) throw std::runtime_error("H_XS013 did not finish");
    playback.Clear();
    if(objects.cylinders || textures.Size()) throw std::runtime_error("H_XS013 leaked effect resources");
    std::cout << "H_XS013 lightning geometry, ATK/ENDACT, sound and resource retirement passed\n";
} catch(const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
