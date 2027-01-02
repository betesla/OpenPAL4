#pragma once
#include "data_import.h"
#include <ostream>

namespace pal4::launcher {
// Synchronous. Write to a private empty stream; discard it on any exception.
// Progress accounts for both hashing and copying. Publish only after closing.
void ExportSavePackage(const DataLocations &, std::ostream &, const DataProgress &progress = {});
}
