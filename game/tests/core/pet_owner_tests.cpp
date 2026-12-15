#include "core/session/pet_owner.h"

#include <stdexcept>

namespace {
void Check(bool value) { if (!value) throw std::runtime_error("chapter pet contract"); }
template<class F> void Reject(F f) {
    bool rejected{};
    try { f(); } catch (const std::exception&) { rejected = true; }
    Check(rejected);
}
}
int main() {
    try {
        pal4::portable::ChapterPetOwner owner;
        Check(owner.Identity() != 0 && !owner.Enabled());
        owner.InitializeStoredData();
        owner.Render(0x1234u);
        Reject([&] { owner.Render(0); });
        Check(!owner.Enabled());
        owner.SetEnabled(true);
        Check(owner.Enabled() && !owner.Attached());
        owner.InitializeStoredData();
        owner.Render(0x1234u);
        owner.Detach();
        Check(owner.Enabled() && !owner.Attached());
        owner.SetEnabled(false);
        Check(!owner.Enabled());
        owner.Close();
        owner.Close();
        Reject([&] { (void)owner.Identity(); });
        Reject([&] { owner.Render(0x1234u); });
        return 0;
    } catch (...) { return 1; }
}
