// Standalone C++17 packet and clearance checks. No game runtime.
#include "../src/rail_native.h"
#include <cassert>
#include <cstdio>
#include <limits>

int main() {
    using namespace railNative;
    constexpr uint32_t config = 0xe37ab901u;
    constexpr uint32_t type = 0x217fu;
    const auto args = request(config, 1.0f, -2.0f, 3.0f, -.5f, type);
    assert(args.size() == 8 && args[0] == config && !args[1]);
    assert(args[2] == 0xc00000003f800000ull && args[3] == 0x40400000ull);
    assert(args[4] == 0xbf000000ull && !args[5] && !args[6] && args[7] == type);
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    assert(valid(0, -33, 140, -6.28f));
    assert(!valid(nan, 300, 7, 0) && !valid(1, 2, nan, 0));
    assert(!valid(1, 2, 3, nan) && !valid(1, 2, 3, 7));
    assert(obstructed(-105, -3, 0, false) && obstructed(105, 3, 0, false));
    assert(!obstructed(0, 6, 0, false) && !obstructed(0, 0, 8, false));
    assert(obstructed(138, 5, 0, true) && !obstructed(138, 5, 0, false));
    assert(obstructed(175, 0, 0, false, true) && obstructed(-205, 5, 0, true, true));
    assert(!obstructed(220, 0, 0, true, true) && !obstructed(0, 7, 0, true, true));
    assert(obstructed(nan, 0, 0, false) && obstructed(0, nan, 0, true));
    assert(spacing(18, 0, 0) && spacing(20, .1f, 3.14159265f));
    assert(!spacing(0, 0, 0) && !spacing(100, 0, 0) && !spacing(15, 0, 1.57f));
    assert(!spacing(15, 9, 0) && !spacing(15, 0, nan));
    assert(!axial(18, 0, 0) && axial(0, -18, 0) && axial(18, 0, 1.57f));
    assert(!axial(4, 6, 0) && !axial(nan, 13, 0));
    std::puts("Passed native train packet, bounds, obstruction and spacing tests.");
}
