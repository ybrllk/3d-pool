#include "core/det_math.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

// The polynomials and their constants are those of fdlibm:
//   Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
//   Developed at SunPro, a Sun Microsystems, Inc. business.
//   Permission to use, copy, modify, and distribute this software is freely granted, provided that this
//   notice is preserved.

namespace snooker::dm {

namespace {

constexpr double kPi = 3.14159265358979311600e+00, kPiLo = 1.2246467991473531772e-16;
constexpr double kPio2 = 1.57079632679489655800e+00, kPio2Lo = 6.12323399573676603587e-17;

// sin and cos of x + y, for |x| up to pi/4 and a tiny y
double kernelSin(double x, double y) {
    const double z = x * x, v = z * x;
    const double r = 8.33333333332248946124e-03 +
                     z * (-1.98412698298579493134e-04 +
                          z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10)));
    return x - ((z * (0.5 * y - v * r) - y) - v * -1.66666666666666324348e-01);
}

double kernelCos(double x, double y) {
    const double z = x * x;
    const double r = z * (4.16666666666666019037e-02 +
                          z * (-1.38888888888741095749e-03 +
                               z * (2.48015872894767294178e-05 +
                                    z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11)))));
    const double hz = 0.5 * z, w = 1.0 - hz;
    return w + (((1.0 - w) - hz) + (z * r - x * y));
}

struct Reduced {
    double x, y;  // The rest, in two parts
    int quarter;  // Quarter turns taken off, 0..3
};

Reduced reduce(double x) {
    if (std::abs(x) > 1e5) x = std::fmod(x, 2.0 * kPi); // Exact; no angle in the game comes near
    const double n = std::floor(x * 6.36619772367581382433e-01 + 0.5);
    // pi/2 in three parts, of which the first two times n are exact
    const double a = x - n * 1.57079632673412561417e+00;
    const double w0 = n * 6.07710050630396597660e-11;
    const double r = a - w0;
    const double w = n * 2.02226624879595063154e-21 - ((a - r) - w0);
    const double y0 = r - w;
    return {y0, (r - y0) - w, static_cast<int>(static_cast<std::int64_t>(n) & 3)};
}

double atanOf(double x) {
    const bool negative = x < 0.0;
    x = std::abs(x);
    double hi = 0.0, lo = 0.0;
    if (x > 1e17) return negative ? -kPio2 : kPio2;
    if (x >= 0.4375) {
        if (x < 0.6875) hi = 4.63647609000806093515e-01, lo = 2.26987774529616870924e-17, x = (2.0 * x - 1.0) / (2.0 + x);
        else if (x < 1.1875) hi = 7.85398163397448278999e-01, lo = 3.06161699786838301793e-17, x = (x - 1.0) / (x + 1.0);
        else if (x < 2.4375) hi = 9.82793723247329054082e-01, lo = 1.39033110312309984516e-17, x = (x - 1.5) / (1.0 + 1.5 * x);
        else hi = kPio2, lo = kPio2Lo, x = -1.0 / x;
    }
    const double z = x * x, w = z * z;
    const double s1 = z * (3.33333333333329318027e-01 +
                           w * (1.42857142725034663711e-01 +
                                w * (9.09088713343650656196e-02 +
                                     w * (6.66107313738753120669e-02 + w * (4.97687799461593236017e-02 + w * 1.62858201153657823623e-02)))));
    const double s2 = w * (-1.99999999998764832476e-01 +
                           w * (-1.11111104054623557880e-01 +
                                w * (-7.69187620504482999495e-02 + w * (-5.83357013379057348645e-02 + w * -3.65315727442169155270e-02))));
    const double r = hi == 0.0 ? x - x * (s1 + s2) : hi - ((x * (s1 + s2) - lo) - x);
    return negative ? -r : r;
}

} // namespace

double sin(double x) {
    if (!std::isfinite(x)) return std::numeric_limits<double>::quiet_NaN();
    const Reduced r = reduce(x);
    const double v = r.quarter & 1 ? kernelCos(r.x, r.y) : kernelSin(r.x, r.y);
    return r.quarter & 2 ? -v : v;
}

double cos(double x) {
    if (!std::isfinite(x)) return std::numeric_limits<double>::quiet_NaN();
    const Reduced r = reduce(x);
    const double v = r.quarter & 1 ? kernelSin(r.x, r.y) : kernelCos(r.x, r.y);
    return r.quarter == 1 || r.quarter == 2 ? -v : v;
}

double tan(double x) { return sin(x) / cos(x); }

double atan2(double y, double x) {
    if (std::isnan(x) || std::isnan(y)) return std::numeric_limits<double>::quiet_NaN();
    if (y == 0.0) return std::signbit(x) ? std::copysign(kPi, y) : y;
    if (x == 0.0) return y > 0.0 ? kPio2 : -kPio2;
    if (std::isinf(x) && std::isinf(y)) return std::copysign(x > 0.0 ? 0.25 * kPi : 0.75 * kPi, y);
    const double a = atanOf(std::abs(y) / std::abs(x));
    const double r = x > 0.0 ? a : kPi - (a - kPiLo);
    return y > 0.0 ? r : -r;
}

double asin(double x) {
    x = std::clamp(x, -1.0, 1.0);
    return atan2(x, std::sqrt((1.0 - x) * (1.0 + x)));
}

double acos(double x) {
    x = std::clamp(x, -1.0, 1.0);
    return atan2(std::sqrt((1.0 - x) * (1.0 + x)), x);
}

double exp(double x) {
    if (std::isnan(x)) return x;
    if (x > 709.0) return std::numeric_limits<double>::infinity();
    if (x < -700.0) return 0.0;
    const double k = std::floor(x * 1.44269504088896338700e+00 + 0.5);
    const double hi = x - k * 6.93147180369123816490e-01, lo = k * 1.90821492927058770002e-10;
    const double r = hi - lo, t = r * r;
    const double c = r - t * (1.66666666666666019037e-01 +
                              t * (-2.77777777770155933842e-03 +
                                   t * (6.61375632143793436117e-05 + t * (-1.65339022054652515390e-06 + t * 4.13813679705723846039e-08))));
    const double y = 1.0 - ((lo - (r * c) / (2.0 - c)) - hi);
    return y * std::bit_cast<double>(static_cast<std::uint64_t>(1023 + static_cast<int>(k)) << 52);
}

double log(double x) {
    if (!(x > 0.0)) return x == 0.0 ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::quiet_NaN();
    if (std::isinf(x)) return x;
    int k = 0;
    if (x < 2.2250738585072014e-308) x *= 18014398509481984.0, k = -54;
    const auto bits = std::bit_cast<std::uint64_t>(x);
    k += static_cast<int>(bits >> 52) - 1023;
    double m = std::bit_cast<double>((bits & 0x000FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL); // 1..2
    if (m > 1.41421356237309514547) m *= 0.5, ++k;
    const double f = m - 1.0, s = f / (2.0 + f), z = s * s, w = z * z, dk = k;
    const double t1 = w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    const double t2 = z * (6.666666666666735130e-01 + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
    const double hfsq = 0.5 * f * f;
    return dk * 6.93147180369123816490e-01 - ((hfsq - (s * (hfsq + t1 + t2) + dk * 1.90821492927058770002e-10)) - f);
}

double pow(double x, double y) {
    if (y == 0.0) return 1.0;
    if (x < 0.0) return std::numeric_limits<double>::quiet_NaN();
    if (x == 0.0) return y > 0.0 ? 0.0 : std::numeric_limits<double>::infinity();
    return exp(y * log(x));
}

} // namespace snooker::dm
