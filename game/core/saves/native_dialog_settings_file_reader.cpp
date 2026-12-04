#include "core/saves/native_dialog_settings_file_reader.h"

#include <cstring>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pal4 {
namespace {

constexpr std::uint32_t kHandle = 1u;

}  // namespace

void NativeDialogSettingsFileReader::Reset(DialogManagerState& state) {
    sink_.Reset(state);
    // IDA 5CE0A0 calls 5CD050 before attempting to open pal4.set.
    GlobalDataSettingsState defaults;
    static_cast<void>(GlobalDataSettings::ResetDefaults(defaults, *this));
    for (std::size_t i = 0; i < defaults.words.size(); ++i)
        state.SetWord(i * 4u, defaults.words[i]);
    state.SetByte(20u, defaults.byte_14);
}

std::uint32_t NativeDialogSettingsFileReader::OpenFile(
    const char* path, const char* mode) {
    if (std::strcmp(path, "pal4.set") != 0 ||
        std::strcmp(mode, "rb") != 0 || file_open_)
        throw std::invalid_argument("PAL4 settings input request");
    input_.open(path_, std::ios::binary);
#ifdef __SWITCH__
    if (!input_) {
        std::error_code error;
        if (!std::filesystem::exists(path_, error) && !error) {
            auto backup = path_;
            backup += ".bak";
            input_.open(backup, std::ios::binary);
        }
    }
#endif
    if (!input_) return 0u;
    file_open_ = true;
    return kHandle;
}

void NativeDialogSettingsFileReader::RequireFile(
    const std::uint32_t handle) const {
    if (handle != kHandle || !file_open_)
        throw std::logic_error("PAL4 settings input is not open");
}

void NativeDialogSettingsFileReader::InitializeFileStream(
    const std::uint32_t file) {
    RequireFile(file);
}

std::uint32_t NativeDialogSettingsFileReader::CreateInputArchive(
    const std::uint32_t file) {
    RequireFile(file);
    return kHandle;
}

void NativeDialogSettingsFileReader::ReadBytes(
    const std::uint32_t archive, void* data, const std::size_t length) {
    RequireFile(archive);
    if (length > static_cast<std::size_t>(
                     std::numeric_limits<std::streamsize>::max()))
        throw std::length_error("PAL4 settings read is too large");
    input_.read(static_cast<char*>(data),
                static_cast<std::streamsize>(length));
    if (!input_) throw std::runtime_error("PAL4 settings read failed");
}

void NativeDialogSettingsFileReader::WriteBytes(
    std::uint32_t, const void*, std::size_t) {
    throw std::logic_error("PAL4 settings input cannot write");
}

std::uint32_t NativeDialogSettingsFileReader::AudioManager() {
    return kHandle;
}

float NativeDialogSettingsFileReader::AudioLevel(
    std::uint32_t, std::uint32_t) {
    throw std::logic_error("PAL4 settings input cannot query output level");
}

void NativeDialogSettingsFileReader::RequireAudioManager(
    const std::uint32_t handle) const {
    if (handle != kHandle)
        throw std::invalid_argument("PAL4 audio manager handle");
}

void NativeDialogSettingsFileReader::SetAudioLevel(
    const std::uint32_t manager, const std::uint32_t index,
    const float value) {
    RequireAudioManager(manager);
    sink_.SetAudioLevel(index, value);
}

std::size_t NativeDialogSettingsFileReader::AudioStreamCount(
    const std::uint32_t manager,
    const GlobalDataAudioCollection collection) {
    RequireAudioManager(manager);
    return sink_.AudioStreamCount(collection);
}

std::uint32_t NativeDialogSettingsFileReader::AudioStreamAt(
    const std::uint32_t manager,
    const GlobalDataAudioCollection collection, const std::size_t index) {
    RequireAudioManager(manager);
    return sink_.AudioStreamAt(collection, index);
}

std::uint32_t NativeDialogSettingsFileReader::AudioStreamKind(
    const std::uint32_t stream) {
    return sink_.AudioStreamKind(stream);
}

void NativeDialogSettingsFileReader::SetStreamVolume(
    const std::uint32_t stream, const float value) {
    sink_.SetStreamVolume(stream, value);
}

void NativeDialogSettingsFileReader::RefreshStream(
    const std::uint32_t stream) {
    sink_.RefreshStream(stream);
}

void NativeDialogSettingsFileReader::SetAtomicPluginFloatData(
    const float value) {
    sink_.SetAtomicPluginFloatData(value);
}

bool NativeDialogSettingsFileReader::HasEffectSystem() {
    return sink_.HasEffectSystem();
}

std::int32_t NativeDialogSettingsFileReader::SetEffectSystemSquaredValue(
    const float value) {
    return sink_.SetEffectSystemSquaredValue(value);
}

std::string NativeDialogSettingsFileReader::ReadFlagString(
    const std::uint32_t archive) {
    std::uint32_t length{};
    ReadBytes(archive, &length, sizeof(length));
    if (length > 1024u * 1024u)
        throw std::length_error("PAL4 settings flag string is too large");
    std::string result(length, '\0');
    if (length != 0u) ReadBytes(archive, result.data(), length);
    return result;
}

void NativeDialogSettingsFileReader::ClearTree(
    DialogManagerState& state, const std::size_t tree_offset) {
    sink_.ClearTree(state, tree_offset);
}

void NativeDialogSettingsFileReader::InsertTreeValue(
    DialogManagerState& state, const std::size_t tree_offset,
    const std::uint32_t value) {
    sink_.InsertTreeValue(state, tree_offset, value);
}

void NativeDialogSettingsFileReader::WriteArrayWord(
    const std::uint32_t address, const std::uint32_t value) {
    sink_.WriteStoryWord(address, value);
}

std::uint32_t NativeDialogSettingsFileReader::CreateXml(const char* root) {
    if (xml_open_) throw std::logic_error("PAL4 settings XML already open");
    const std::vector<std::uint8_t> data{
        std::istreambuf_iterator<char>(input_),
        std::istreambuf_iterator<char>()};
    if (!xml_.Parse(data) || xml_.Root().name != root)
        throw std::runtime_error("PAL4 settings XML is invalid");
    xml_open_ = true;
    return kHandle;
}

void NativeDialogSettingsFileReader::RequireXml(
    const std::uint32_t handle) const {
    if (handle != kHandle || !xml_open_)
        throw std::logic_error("PAL4 settings XML is not open");
}

bool NativeDialogSettingsFileReader::XmlVersionMatches(
    const std::uint32_t xml, const std::uint32_t archive) {
    RequireXml(xml);
    RequireFile(archive);
    return xml_.MajorVersion() == 1u && xml_.MinorVersion() == 1u;
}

std::optional<std::uint32_t> NativeDialogSettingsFileReader::XmlInteger(
    const std::uint32_t xml, const std::string& name) {
    RequireXml(xml);
    const auto* attribute = xml_.Root().FindAttribute(name);
    if (attribute == nullptr) return std::nullopt;
    return attribute->ToInt(0u);
}

void NativeDialogSettingsFileReader::CloseFile(
    const std::uint32_t file) {
    if (!file_open_) return;
    RequireFile(file);
    input_.close();
    file_open_ = false;
}

void NativeDialogSettingsFileReader::DestroyXml(
    const std::uint32_t xml) {
    RequireXml(xml);
    xml_open_ = false;
    xml_ = {};
}

void NativeDialogSettingsFileReader::DestroyArchive(
    const std::uint32_t archive) {
    if (archive != kHandle)
        throw std::invalid_argument("PAL4 settings input archive handle");
}

}  // namespace pal4
