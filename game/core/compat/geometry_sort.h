#pragma once
#include <cstdint>

namespace pal4::detail {
template<class Record, class Greater>
Record GeometryMedian(Record first, Record middle, Record last, Greater greater) {
    if (greater(first, middle)) {
        if (greater(middle, last)) return middle;
        return greater(first, last) ? last : first;
    }
    if (greater(first, last)) return first;
    return greater(middle, last) ? last : middle;
}
template<class Index, class Read, class Write, class Greater>
std::uint32_t GeometryQuickSort(Index begin, Index end, Index step, Read& read, Write& write, Greater greater) {
    while ((end - begin) / step > 16u) {
        const auto count = (end - begin) / step;
        const auto pivot = GeometryMedian(read(begin), read(begin + (count / 2u) * step),
                                          read(end - step), greater);
        auto left = begin, right = end;
        for (;;) {
            while (greater(read(left), pivot)) left += step;
            do { right -= step; } while (greater(pivot, read(right)));
            if (right <= left) break;
            const auto value = read(left);
            write(left, read(right));
            write(right, value);
            left += step;
        }
        if (end - left > left - begin) {
            GeometryQuickSort(begin, left, step, read, write, greater); begin = left;
        } else {
            GeometryQuickSort(left, end, step, read, write, greater); end = left;
        }
    }
    return static_cast<std::uint32_t>((end - begin) / step);
}
template<class Index, class Read, class Write, class Greater>
void GeometryInsertionSort(Index begin, Index end, Index step, Read& read, Write& write, Greater greater) {
    for (auto current = begin + step; current < end; current += step) {
        const auto item = read(current);
        auto destination = current;
        while (destination > begin && greater(item, read(destination - step))) {
            write(destination, read(destination - step)); destination -= step;
        }
        write(destination, item);
    }
}
}
