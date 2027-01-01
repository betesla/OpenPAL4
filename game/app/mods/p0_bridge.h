#pragma once
#include "content_provider.h"
#include <map>

namespace pal4::mods {
bool ReadDialogueSwitch(const TextContent& selected,std::string_view setting);
// Local observation token, not a persisted lock or a generation number.
inline thread_local std::uint64_t contentRevision{};
std::map<std::string,TextContent> SelectedContent(std::string_view prefix);
std::optional<std::int32_t> InvokeUiAction(std::string_view owner, std::string_view handler,
                                          std::int32_t value) noexcept;
}
