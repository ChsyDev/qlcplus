/* SPDX-License-Identifier: Apache-2.0 */
#include "../../engine/src/movementmath.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
int main()
{
    using namespace MovementMath;
    assert(nearestPan(30, 400, 0, 540) == 390);
    assert(nearestPan(390, 20, 0, 540) == 30);
    assert(nearestPan(-330, 400, 0, 540) == 390);
    assert(nearestPan(30, 400, 0, 360) == 30);
    assert(nearestPan(30, 400, 0, 300) == 30);
    assert(nearestPan(30, 400, 100, 350) == 30); // no valid equivalent
    assert(nearestPan(30, 400, 100, 450) == 390);
    assert(nearestPan(10, 700, 0, 720) == 370);
    assert(nearestPan(0, 700, 0, 720) == 720);
    for (int travel : {360, 540, 630, 720, 1080})
        for (int current = 0; current <= travel; current += 7)
            for (int target = 0; target <= travel; target += 11)
            {
                const double result = nearestPan(target, current, 0, travel);
                assert(result >= 0 && result <= travel);
                assert(std::abs(std::remainder(result - target, 360)) < 1e-9);
                for (int turn = -4; turn <= 4; ++turn)
                {
                    const double candidate = target + turn * 360;
                    if (candidate >= 0 && candidate <= travel)
                        assert(std::abs(result - current) <= std::abs(candidate - current) + 1e-9);
                }
            }
    double position = .5;
    for (int i = 0; i < 100; ++i) position = advance(position, 1, .2, .025, .2, .8);
    assert(position == .8);
    assert(advance(position, -1, .2, .025, .2, .8) < .8); // no hidden windup
    double coarse = .5, fine = .5;
    for (int i = 0; i < 100; ++i) coarse = advance(coarse, 1, .1, .02, 0, 1);
    for (int i = 0; i < 200; ++i) fine = advance(fine, 1, .1, .01, 0, 1);
    assert(std::abs(coarse - fine) < 1e-10);
    assert(advance(.5, 0, .2, .1, 0, 1) == .5);
    assert(advance(.5, 1, .2, 9, 0, 1) <= .52 + 1e-12);
    assert(advance(.5, 1, .2, -1, 0, 1) == .5);
    assert(advance(std::numeric_limits<double>::quiet_NaN(), 1, .2, .1, .2, .8) == .2);
    std::cout << "Movement route and integration checks passed\n";
}
