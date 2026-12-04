#include "core/saves/native_dialog_settings_file_writer.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <bit>
#include <cerrno>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace pal4 {
namespace {

constexpr std::uint32_t kHandle = 1u;

}  // namespace

NativeDialogSettingsFileWriter::NativeDialogSettingsFileWriter(
    std::filesystem::path game_root,
    INativeDialogSettingsStateSource& source)
    : target_path_(std::move(game_root) / "pal4.set"), source_(source) {}

NativeDialogSettingsFileWriter::~NativeDialogSettingsFileWriter() {
    if (output_.is_open()) output_.close();
    if (!temporary_path_.empty()) {
        std::error_code ignored;
        std::filesystem::remove(temporary_path_, ignored);
    }
}

void NativeDialogSettingsFileWriter::ClearData(DialogManagerState& state) {
    source_.SynchronizeStoryData(state);
}

std::uint32_t NativeDialogSettingsFileWriter::OpenFile(
    const char* path, const char* mode) {
    if (std::strcmp(path, "pal4.set") != 0 ||
        std::strcmp(mode, "wb+") != 0 || file_open_)
        throw std::invalid_argument("PAL4 settings output request");
#ifdef _WIN32
    wchar_t name[MAX_PATH]{};
    if (GetTempFileNameW(target_path_.parent_path().c_str(), L"p4s", 0u,
                         name) == 0u)
        throw std::runtime_error("cannot create PAL4 settings temporary file");
    temporary_path_ = name;
#else
    auto name = (target_path_.parent_path() / "p4sXXXXXX").string();
    const int descriptor = mkstemp(name.data());
    if (descriptor < 0) throw std::system_error(errno, std::generic_category(), "cannot create PAL4 settings temporary file");
    close(descriptor);
    temporary_path_ = name;
#endif
    output_.open(temporary_path_, std::ios::binary | std::ios::trunc);
    if (!output_) {
        std::filesystem::remove(temporary_path_);
        temporary_path_.clear();
        throw std::runtime_error("cannot open PAL4 settings temporary file");
    }
    file_open_ = true;
    complete_ = false;
    return kHandle;
}

void NativeDialogSettingsFileWriter::RequireFile(
    const std::uint32_t handle) const {
    if (handle != kHandle || !file_open_)
        throw std::logic_error("PAL4 settings file is not open");
}

void NativeDialogSettingsFileWriter::InitializeFileStream(
    const std::uint32_t file) {
    RequireFile(file);
}

std::uint32_t NativeDialogSettingsFileWriter::CreateOutputArchive(
    const std::uint32_t file) {
    RequireFile(file);
    return kHandle;
}

void NativeDialogSettingsFileWriter::WriteBytes(
    const std::uint32_t archive, const void* data,
    const std::size_t length) {
    RequireFile(archive);
    if (length > static_cast<std::size_t>(
                     std::numeric_limits<std::streamsize>::max()))
        throw std::length_error("PAL4 settings write is too large");
    output_.write(static_cast<const char*>(data),
                  static_cast<std::streamsize>(length));
    if (!output_) throw std::runtime_error("PAL4 settings write failed");
}

std::uint32_t NativeDialogSettingsFileWriter::AudioManager() {
    return kHandle;
}

float NativeDialogSettingsFileWriter::AudioLevel(
    const std::uint32_t manager, const std::uint32_t index) {
    if (manager != kHandle || index > 1u)
        throw std::invalid_argument("PAL4 settings audio level request");
    return source_.AudioLevel(index);
}

void NativeDialogSettingsFileWriter::WriteFlagString(
    const std::uint32_t archive, const std::string& flags) {
    if (flags.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::length_error("PAL4 dialog flags are too large");
    const auto length = static_cast<std::uint32_t>(flags.size());
    WriteBytes(archive, &length, sizeof(length));
    WriteBytes(archive, flags.data(), flags.size());
}

std::uint32_t NativeDialogSettingsFileWriter::FirstNode(
    const DialogManagerState& state, const std::size_t tree_offset) {
    return source_.FirstNode(state, tree_offset);
}

std::uint32_t NativeDialogSettingsFileWriter::NextNode(
    const std::uint32_t node, const bool primary_tree) {
    return source_.NextNode(node, primary_tree);
}

std::uint32_t NativeDialogSettingsFileWriter::NodeValue(
    const std::uint32_t node) {
    return source_.NodeValue(node);
}

std::uint32_t NativeDialogSettingsFileWriter::ReadArrayWord(
    const std::uint32_t address) {
    return source_.StoryWord(address);
}

std::uint32_t NativeDialogSettingsFileWriter::CreateXml(const char* root) {
    if (xml_open_) throw std::logic_error("PAL4 settings XML already open");
    xml_ = {};
    xml_.name = root;
    xml_open_ = true;
    return kHandle;
}

void NativeDialogSettingsFileWriter::RequireXml(
    const std::uint32_t handle) const {
    if (handle != kHandle || !xml_open_)
        throw std::logic_error("PAL4 settings XML is not open");
}

std::uint32_t NativeDialogSettingsFileWriter::FindAttribute(
    const std::uint32_t xml, const std::string& name) {
    RequireXml(xml);
    for (std::size_t index = 0u; index < xml_.attributes.size(); ++index)
        if (xml_.attributes[index].name == name)
            return static_cast<std::uint32_t>(index + 1u);
    return 0u;
}

void NativeDialogSettingsFileWriter::SetAttribute(
    const std::uint32_t attribute, const std::uint32_t value) {
    if (!xml_open_ || attribute == 0u ||
        attribute > xml_.attributes.size())
        throw std::out_of_range("PAL4 settings XML attribute");
    xml_.attributes[attribute - 1u].value =
        std::bit_cast<std::int32_t>(value);
}

void NativeDialogSettingsFileWriter::AddAttribute(
    const std::uint32_t xml, const std::string& name,
    const std::uint32_t value) {
    RequireXml(xml);
    const auto position = std::lower_bound(
        xml_.attributes.begin(), xml_.attributes.end(), name,
        [](const BinaryXmlAttribute& attribute, const std::string& key) {
            return attribute.name < key;
        });
    xml_.attributes.insert(
        position, {name, 1u, std::bit_cast<std::int32_t>(value)});
}

void NativeDialogSettingsFileWriter::WriteConfig(
    const std::uint32_t xml, const std::uint32_t archive) {
    RequireXml(xml);
    const auto encoded = BinaryXmlConfig::Serialize(xml_);
    if (!encoded) throw std::runtime_error("PAL4 settings XML cannot serialize");
    WriteBytes(archive, encoded->data(), encoded->size());
    complete_ = true;
}

void NativeDialogSettingsFileWriter::CloseFile(const std::uint32_t file) {
    if (!file_open_) return;
    RequireFile(file);
    output_.flush();
    output_.close();
    const bool good = static_cast<bool>(output_);
    file_open_ = false;
    if (!good || !complete_) {
        std::filesystem::remove(temporary_path_);
        temporary_path_.clear();
        if (!good) throw std::runtime_error("PAL4 settings flush failed");
        return;
    }
#ifdef _WIN32
    const bool committed = MoveFileExW(
        temporary_path_.c_str(), target_path_.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    const auto error = committed ? ERROR_SUCCESS : GetLastError();
    if (!committed) (void)DeleteFileW(temporary_path_.c_str());
    temporary_path_.clear();
    if (!committed)
        throw std::system_error(error, std::system_category(),
                                "PAL4 settings commit failed");
#else
    std::error_code error;
#ifdef __SWITCH__
    // libnx cannot rename over an existing file. Keep the previous settings
    // readable while the replacement is installed.
    auto backup = target_path_;
    backup += ".bak";
    if (std::filesystem::exists(target_path_, error) && !error) {
        std::filesystem::remove(backup, error);
        if (!error)
            std::filesystem::rename(target_path_, backup, error);
    }
    if (!error)
        std::filesystem::rename(temporary_path_, target_path_, error);
    std::error_code ignored;
    if (!error)
        std::filesystem::remove(backup, ignored);
    else if (!std::filesystem::exists(target_path_, ignored) && !ignored)
        std::filesystem::rename(backup, target_path_, ignored);
#else
    std::filesystem::rename(temporary_path_, target_path_, error);
#endif
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary_path_, ignored);
        temporary_path_.clear();
        throw std::system_error(error, "PAL4 settings commit failed");
    }
    temporary_path_.clear();
#endif
}

void NativeDialogSettingsFileWriter::DestroyXml(
    const std::uint32_t xml) {
    RequireXml(xml);
    xml_ = {};
    xml_open_ = false;
}

void NativeDialogSettingsFileWriter::DestroyArchive(
    const std::uint32_t archive) {
    if (archive != kHandle)
        throw std::invalid_argument("PAL4 settings archive handle");
}

}  // namespace pal4
