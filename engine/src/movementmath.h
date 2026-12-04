/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
#ifndef MOVEMENTMATH_H
#define MOVEMENTMATH_H
#include <algorithm>
#include <cmath>

namespace MovementMath
{
inline double clamp(double value, double low, double high)
{
    return std::max(low, std::min(high, value));
}

// All angles use the fixture's mechanical coordinate system. Never wrap DMX.
inline double nearestPan(double target, double current, double low, double high)
{
    if (!std::isfinite(target) || !std::isfinite(current) ||
        !std::isfinite(low) || !std::isfinite(high) || low > high)
        return target;
    const double first = std::ceil((low - target) / 360.0);
    const double last = std::floor((high - target) / 360.0);
    if (first > last)
        return target; // caller retains exact target if no equivalent is valid
    const double turn = clamp(std::round((current - target) / 360.0), first, last);
    return target + turn * 360.0;
}

inline double advance(double value, double direction, double speed,
                      double seconds, double low, double high)
{
    if (!std::isfinite(value) || !std::isfinite(direction) || !std::isfinite(speed) ||
        !std::isfinite(seconds) || !std::isfinite(low) || !std::isfinite(high) || low > high)
        return low;
    return clamp(value + direction * std::max(0.0, speed) *
                 clamp(seconds, 0.0, 0.1), low, high);
}
}
#endif
