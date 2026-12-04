/* kf_sin.c -- float version of k_sin.c
 * Conversion to float by Ian Lance Taylor, Cygnus Support, ian@cygnus.com.
 */

/*
 * ====================================================
 * Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
 *
 * Developed at SunPro, a Sun Microsystems, Inc. business.
 * Permission to use, copy, modify, and distribute this
 * software is freely granted, provided that this notice
 * is preserved.
 * ====================================================
 */

#pragma once
// Reduced, zero-tail polynomial only; not a general sin/range-reduction API.
// See README.md for upstream provenance and the HAnim operand restriction.
namespace pal4_fdlibm {
inline float SinKernel(float x) noexcept {
    constexpr float s1 = -1.6666667163e-01f;
    constexpr float s2 =  8.3333337680e-03f;
    constexpr float s3 = -1.9841270114e-04f;
    constexpr float s4 =  2.7557314297e-06f;
    constexpr float s5 = -2.5050759689e-08f;
    constexpr float s6 =  1.5896910177e-10f;
    const float z = x*x;
    const float v = z*x;
    const float r = s2+z*(s3+z*(s4+z*(s5+z*s6)));
    return x+v*(s1+z*r);
}
} // namespace pal4_fdlibm
