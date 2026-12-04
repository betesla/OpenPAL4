#pragma once

#include "core/inventory/native_inventory_session.h"
#include <windows.h>

#include <filesystem>
#include <sstream>
#include <stdexcept>

namespace pal4::test {

inline constexpr unsigned kPrivateM17OrbMessage = 0x8530u;

class PrivateM17Orbs final {
public:
    void TopUp(unsigned request, unsigned item, HWND window,
               const std::filesystem::path& config, std::int32_t story,
               std::uint64_t completed_frame, NativeInventorySession& inventory) {
        // GameObjs.gob in original M17/5 requires three matching orbs.
        constexpr unsigned red = 3250u, blue = 3252u, required = 3u;
        if (!request || (item != red && item != blue))
            throw std::invalid_argument("invalid M17 orb request");
        auto& used = item == red ? red_used_ : blue_used_;
        if (used) throw std::logic_error("M17 orb request already used for this colour");

        const auto directory = PrivateDirectory(window, config);
        if (!inventory.Address() || !inventory.PropertyAddress(item) || !inventory.RewardObserversBound())
            throw std::logic_error("M17 original inventory owner is unavailable");
        const auto before = inventory.ItemCount(item);
        const auto addition = before < required ? required - before : 0u;
        const auto path = directory / (L"m17-orb-receipt-" + std::to_wstring(request) + L".txt");
        const auto handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                        CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("M17 orb receipt is unavailable or already exists");
        struct Receipt { HANDLE file; ~Receipt() { CloseHandle(file); } } receipt{handle};
        const auto write = [&](const std::string& line) {
            const auto size = static_cast<DWORD>(line.size());
            DWORD written{};
            if (!WriteFile(receipt.file, line.data(), size, &written, nullptr) ||
                written != size || !FlushFileBuffers(receipt.file))
                throw std::runtime_error("M17 orb receipt write failed");
        };
        std::ostringstream prepared;
        prepared << "prepared pid=" << GetCurrentProcessId() << " request=" << request
                 << " frame=" << completed_frame << " world=M17 area=5 story=" << story
                 << " item=" << item << " before=" << before << " add=" << addition << '\n';
        write(prepared.str());
        used = true;
        if (addition) (void)inventory.AddItem(item, static_cast<std::int32_t>(addition));
        const auto after = inventory.ItemCount(item);
        if (after != before + addition) {
            write("readback-failed after=" + std::to_string(after) + '\n');
            throw std::runtime_error("M17 orb inventory readback mismatch");
        }
        write("complete after=" + std::to_string(after) + '\n');
    }

private:
    static std::filesystem::path PrivateDirectory(HWND window, const std::filesystem::path& config) {
        for (const auto* flag : {L"PAL4_PRIVATE_M17_ORB_FIXTURE", L"PAL4_PRIVATE_HIDDEN_PLAY",
                                 L"PAL4_TEST_DISPLAY", L"PAL4_COMPARE_SCRIPTED_INPUT",
                                 L"PAL4_COMPARE_NONACTIVATING"}) {
            wchar_t value[3]{};
            if (GetEnvironmentVariableW(flag, value, 3u) != 1u || value[0] != L'1')
                throw std::logic_error("M17 private orb fixture is disabled");
        }
        DWORD pid{};
        if (!GetWindowThreadProcessId(window, &pid) || pid != GetCurrentProcessId() || IsWindowVisible(window))
            throw std::logic_error("M17 orb fixture requires its hidden game window");

        namespace fs = std::filesystem;
        const fs::path root(L"G:/codex-builds/pal4/hidden14");
        wchar_t executable[32768]{};
        const auto length = GetModuleFileNameW(nullptr, executable, 32768u);
        if (!length || length >= 32768u || fs::canonical(fs::current_path()) != root ||
            fs::canonical(executable) != root / L"OpenPAL4-RmlUi.exe" ||
            fs::canonical(config) != root / L"config.cfg")
            throw std::logic_error("M17 orb fixture requires the isolated hidden14 install");
        const auto directory = root / L"runtime";
        const auto attributes = GetFileAttributesW(directory.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (attributes & FILE_ATTRIBUTE_REPARSE_POINT) || fs::canonical(directory) != directory)
            throw std::logic_error("M17 orb receipt directory is unavailable or redirected");
        return directory;
    }

    bool red_used_{};
    bool blue_used_{};
};

}  // namespace pal4::test
