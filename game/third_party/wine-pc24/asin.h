/*
 * msvcrt.dll math functions
 *
 * Copyright 2000 Jon Griffiths
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 *
 *
 * For functions copied from musl libc (http://musl.libc.org/):
 * ====================================================
 * Copyright 2005-2020 Rich Felker, et al.
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 * ====================================================
 */

// Portable adaptation of Wine x87_asin's operation order for the PAL4
// camera's observed binary32 arithmetic boundary. See PROVENANCE.md.
#pragma once
#include <cmath>
#include <limits>

namespace pal4::wine_pc24 {
static_assert(std::numeric_limits<float>::is_iec559 &&
              std::numeric_limits<float>::digits == 24 && sizeof(float) == 4);

inline float Asin(float value) {
    if (!(std::fabs(value) < 1.0f))
        return static_cast<float>(std::asin(static_cast<double>(value)));
    // Wine's public x87 sequence forms (1-x)*(1+x), not 1-x*x.
    // Each intermediate rounds as binary32, independently of host registers.
    volatile float one_minus = 1.0f - value;
    volatile float one_plus = 1.0f + value;
    volatile float product = one_minus * one_plus;
    volatile float root = std::sqrt(static_cast<float>(product));
    volatile float result = static_cast<float>(std::atan2(
        static_cast<double>(value), static_cast<double>(root)));
    return result;
}
}  // namespace pal4::wine_pc24
