// HarmonyOS NDK libc++ 15 provides C++20 ranges core but not the ranges
// algorithms (<algorithm>). Provide the small subset used by OpenPAL4 in terms
// of classic <algorithm> overloads, without changing shared game sources.
#pragma once

#include <cstddef> // pulls in <__config> so _LIBCPP_VERSION is defined
#include <string>
#include <vector>

#if defined(__OHOS__) && defined(_LIBCPP_VERSION) && _LIBCPP_VERSION < 170000

#include <algorithm>
#include <functional>
#include <iterator>
#include <ranges>
#include <type_traits>
#include <utility>

namespace std::ranges {

namespace detail {
template <class R>
constexpr auto begin_of(R&& r) { return std::begin(r); }
template <class R>
constexpr auto end_of(R&& r) { return std::end(r); }
} // namespace detail

template <class R, class Pred>
constexpr bool any_of(R&& r, Pred pred) {
    return std::any_of(detail::begin_of(r), detail::end_of(r), std::move(pred));
}
template <class R, class Pred>
constexpr bool all_of(R&& r, Pred pred) {
    return std::all_of(detail::begin_of(r), detail::end_of(r), std::move(pred));
}
template <class R, class Pred>
constexpr bool none_of(R&& r, Pred pred) {
    return std::none_of(detail::begin_of(r), detail::end_of(r), std::move(pred));
}
template <class R, class Pred>
constexpr auto find_if(R&& r, Pred pred) {
    return std::find_if(detail::begin_of(r), detail::end_of(r), std::move(pred));
}
template <class R, class T, class Proj>
constexpr auto find(R&& r, const T& value, Proj proj) {
    auto first = detail::begin_of(r);
    const auto last = detail::end_of(r);
    for (; first != last; ++first) {
        if (std::invoke(proj, *first) == value) return first;
    }
    return first;
}
template <class R, class T>
constexpr auto find(R&& r, const T& value) {
    return std::find(detail::begin_of(r), detail::end_of(r), value);
}
template <class R, class Pred>
constexpr auto count_if(R&& r, Pred pred) {
    return std::count_if(detail::begin_of(r), detail::end_of(r), std::move(pred));
}
template <class R, class Out>
constexpr auto copy(R&& r, Out out) {
    return std::copy(detail::begin_of(r), detail::end_of(r), out);
}
template <class R1, class R2, class Pred>
constexpr bool equal(R1&& r1, R2&& r2, Pred pred) {
    auto first2 = detail::begin_of(r2);
    auto last2 = detail::end_of(r2);
    auto first1 = detail::begin_of(r1);
    auto last1 = detail::end_of(r1);
    for (; first1 != last1 && first2 != last2; ++first1, (void)++first2) {
        if (!pred(*first1, *first2)) return false;
    }
    return first1 == last1 && first2 == last2;
}
template <class R, class Comp, class Proj>
constexpr void sort(R&& r, Comp comp, Proj proj) {
    std::sort(detail::begin_of(r), detail::end_of(r),
              [&](const auto& a, const auto& b) { return comp(proj(a), proj(b)); });
}

} // namespace std::ranges

#endif // __OHOS__ && _LIBCPP_VERSION < 170000
