#include "core/saves/save_catalog.h"
#include "core/saves/layer_publication.h"
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
namespace pal4::portable {
std::optional<std::vector<std::uint8_t>> ReadSavePreview(const std::filesystem::path& png) {
    auto dat=png;
    dat.replace_extension(".dat");
    NativeGameSaveArchiveReader reader;
    if(std::filesystem::exists(dat)) {
        if(!reader.OpenFile(dat))return {};
        if(!reader.Layers().snapshot.empty()) {
            const auto preview=reader.Preview();
            if(preview.empty())return {};
            std::vector<std::uint8_t> bytes(preview.size());
            std::memcpy(bytes.data(),preview.data(),preview.size());
            return bytes;
        }
    }
    std::ifstream input(png,std::ios::binary);
    if(!input)return {};
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(input),{});
}
SaveSlotSummary SaveCatalog::ReadSlot(std::int32_t slot) const {
    if(slot<0 || slot>=static_cast<std::int32_t>(slots_per_page*pages))
        throw std::out_of_range("save slot outside menu range");
    pal4::NativeGameSaveSummaryReader reader;SaveSlotSummary result;result.slot=slot;
    result.header=reader.ReadSlot(root_,slot);
    if(!result.header){
        result.error=reader.LastError();
        // A missing slot is normal; a present but unreadable file still
        // belongs to the player and must not be treated as a free slot.
        std::error_code error;
        if(std::filesystem::exists(root_/"save"/(std::to_string(slot)+".dat"),error) || error)
            result.problem=SaveSlotProblem::unreadable;
        error.clear();
        const auto backup=PreviousSavePath(root_/"save"/(std::to_string(slot)+".dat"));
        if(std::filesystem::is_regular_file(backup,error))
            result.error+="; previous save retained: "+backup.filename().string();
    }
    return result;
}
std::array<SaveSlotSummary,SaveCatalog::slots_per_page> SaveCatalog::ReadPage(unsigned page) const {
    if(page>=pages)throw std::out_of_range("save page outside menu range");
    std::array<SaveSlotSummary,slots_per_page> rows;
    // Same slot mapping as LoadWindowSaveList::Populate (IDA447AB0).
    for(unsigned row=0;row<rows.size();++row)rows[row]=ReadSlot(static_cast<std::int32_t>(page*slots_per_page+row));
    return rows;
}
}
