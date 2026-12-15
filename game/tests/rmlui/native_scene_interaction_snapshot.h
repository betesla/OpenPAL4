#pragma once

#include "core/base/game_text_conversion.h"
#include "core/scene/native_scene_evf_assets.h"
#include "core/scene/native_scene_gob_assets.h"

#include <array>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace pal4::rmlui::test {

// Opt-in test evidence for choosing an existing source interaction. This only
// reads the loaded owners; it never changes visibility, story or puzzle state.
inline void WriteSceneInteractionSnapshot(
    const std::filesystem::path& path, std::string_view world,
    std::string_view area, unsigned story, const std::array<float, 3>& player,
    const NativeSceneGobAssets& objects, NativeSceneEvfAssets& events) {
    std::ofstream out(path);
    const auto text = [&out](std::string_view source) {
        const auto value = ConvertGameTextToUtf8(source);
        if (!value) throw std::runtime_error("interaction snapshot text conversion");
        // Source names/entries cannot contain JSON control characters.
        for (const unsigned char c : *value)
            if (c < 32u) throw std::runtime_error("interaction snapshot control character");
        out << std::quoted(*value);
    };
    const auto vector = [&out](const auto& value) {
        out << '[' << value[0] << ',' << value[1] << ',' << value[2] << ']';
    };
    const auto word = [](unsigned address) {
        return *reinterpret_cast<const unsigned*>(address);
    };
    out << std::setprecision(std::numeric_limits<float>::max_digits10)
        << "{\"scope\":\"read-only loaded source interaction inventory\",\"world\":";
    text(world); out << ",\"area\":"; text(area);
    out << ",\"story\":" << story << ",\"player\":"; vector(player);
    out << ",\"objects\":[";
    bool first = true;
    for (const auto address : objects.ObjectAddresses()) {
        const std::string_view name(reinterpret_cast<const char*>(word(address + 4u)));
        const auto* record = objects.FindRecord(name);
        if (!record) throw std::runtime_error("interaction snapshot missing source GOB");
        if (!first) out << ',';
        first = false;
        out << "{\"name\":"; text(name);
        out << ",\"script\":"; text(record->script_entry);
        out << ",\"type\":" << record->type
            << ",\"visible\":" << word(address + 0x184u) << ",\"position\":";
        vector(std::array{std::bit_cast<float>(word(address + 0xacu)),
                          std::bit_cast<float>(word(address + 0xb0u)),
                          std::bit_cast<float>(word(address + 0xb4u))});
        out << '}';
    }
    out << "],\"events\":["; first = true;
    events.VisitRecords([&](unsigned address) {
        const auto& state = *reinterpret_cast<const SceneEvfRecordState*>(address);
        const auto* record = events.FindByResource(state.words[16]);
        if (!record) throw std::runtime_error("interaction snapshot missing source EVF");
        if (!first) out << ',';
        first = false;
        out << "{\"name\":"; text(record->name);
        out << ",\"script\":"; text(record->script_function);
        out << ",\"kind\":" << record->kind << ",\"effect_type\":" << record->effect_type
            << ",\"geometry_state\":[";
        for (std::size_t i = 0; i < state.words.size(); ++i) {
            if (i) out << ',';
            out << state.words[i];
        }
        out << "],\"vertices\":[";
        bool first_vertex = true;
        for (const auto& vertex : record->Vertices()) {
            if (!first_vertex) out << ',';
            first_vertex = false;
            vector(std::array{std::bit_cast<float>(vertex.words[0]),
                              std::bit_cast<float>(vertex.words[1]),
                              std::bit_cast<float>(vertex.words[2])});
        }
        out << "]}";
        return true;
    });
    out << "],\"actual_story_entry\":false,\"all_ui_migrated\":false}";
    out.close();
    if (!out) throw std::runtime_error("cannot save source interaction inventory");
}

} // namespace pal4::rmlui::test
