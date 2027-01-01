#pragma once
#include <functional>
namespace pal4::portable {
struct ChapterHost;
// Submit private, render-only actors after the native party. No physics,
// scene registry insertion, gameplay handles, hit testing or save ownership.
struct RoomLease {ChapterHost* owner{};unsigned context{};std::function<void()> draw;};
inline thread_local RoomLease* roomLease{};
}
