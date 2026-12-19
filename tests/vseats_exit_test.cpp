// Standalone C++17. No controller, game, or hook required.
#include "../src/vseats_exit.h"
#include "../src/rail_checks.h"
#include <cassert>
#include <cstdio>
#include <limits>

static void testDoorPairs() {
    using namespace metroExit;
    using railChecks::metroDoorMask;
    assert(doorway(-7.23f) == 2 && doorway(-7.82f) == 2 && doorway(8.20f) == 0);
    assert(doorway(0.f) == 1 && doorway(1.2f) < 0 && doorway(-6.9f) < 0);
    assert(doorway(std::numeric_limits<float>::quiet_NaN()) < 0);
    assert(metroDoorMask(0, 1) == 0 && metroDoorMask(1, -1) == 0 && metroDoorMask(-1, 3) == 0);
    unsigned seen = 0;
    for (int side : {-1, 1}) {
        unsigned group = 0;
        for (int door : {0, 1, 2}) {
            const unsigned mask = metroDoorMask(side, door);
            assert(mask && !(seen & mask));
            seen |= mask;
            group |= mask;
            for (int i = 0; i < 12; ++i)
                if (mask & (1u << i)) assert(railChecks::metroPanelSide(i) == side);
        }
        assert(group == (side == -1 ? 0x143u : 0xA0Cu));
        for (float end : {1.f, -1.f}) {
            float through{};
            auto openingAtSeam = [&](float x, float, float y, float) {
                assert(x * side > 0);
                return std::abs(y - end * 7.80f) < .25f;
            };
            assert(passage(side, end * 7.23f, 2.15f, end * 7.51f, through, openingAtSeam));
            assert(std::abs(through - end * 7.8f) < .01f);
            assert(!passage(side, end * 7.23f, 2.15f, 0.f, through, openingAtSeam));
            auto narrow = [&](float, float, float y, float) { return std::abs(y - end * 7.5f) < .16f; };
            assert(!passage(side, end * 7.7f, 2.15f, end * 7.7f, through, narrow));
        }
    }
    assert(seen == 0xB4F);
    puts("PASS six local doorways, separate side masks, clear off-centre exits and narrow gaps");
}

static void testMetroDoor() {
    using namespace metroExit;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    assert(cabFacing(-.22f, 7.71f, 2.14f, 0.f, 1.f)); // observed aisle exit
    assert(cabFacing(.24f, 9.93f, 2.11f, .1f, .99f));
    assert(!cabFacing(.76f, 8.f, 2.14f, 0.f, 1.f));
    assert(!cabFacing(.22f, -8.f, 2.14f, 0.f, 1.f));
    assert(!cabFacing(.22f, 8.f, 1.20f, 0.f, 1.f));
    assert(!cabFacing(.22f, 8.f, 2.14f, 0.f, -1.f));
    assert(!cabFacing(.22f, nan, 2.14f, 0.f, 1.f));
    assert(!cabFacing(.22f, 8.f, 2.14f, 1.f, 0.f));
    for (int side : {-1, 1}) {
        const float sign = float(side);
        assert(direction(sign * .7f, sign * .9f, .3f) == side);
        assert(direction(sign * .7f, -sign, 0) == 0); // Looking across from the far side.
        assert(sameDoor(side, 7.5f, side, 7.f));
        assert(!sameDoor(side, 7.51f, side, 7.f));
        assert(!sameDoor(side, 7.f, -side, 7.f));

        unsigned rays = 0;
        auto gap = [&](float from, float to, float y, float z) {
            assert(from * sign > 0 && from * sign < 1.f && to * sign > 2.f);
            const int column = y < 6.9f ? 0 : y > 7.1f ? 2 : 1;
            rays |= 1u << (2 * column + (z > 2.14f));
            return true;
        };
        assert(opening(side, 7.f, 2.14f, gap) && rays == 0x3fu);
        auto window = [](float, float, float, float z) { return z > 2.f; };
        auto narrow = [](float, float, float y, float) { return y < 7.1f; };
        assert(!opening(side, 7.f, 2.14f, window));
        assert(!opening(side, 7.f, 2.14f, narrow));
        assert(!opening(side, 10.1f, 2.14f, gap));
        assert(!opening(side, 7.f, nan, gap));
    }
    assert(!direction(0, .5f, .86f)); // Looking down the aisle.
    assert(!direction(1.2f, 1.f, 0));
    assert(!direction(0, nan, 0));
    assert(!sameDoor(0, 7.f, 0, 7.f));
    assert(!sameDoor(1, nan, 1, 7.f));
}

static void testMetroLanding() {
    using namespace engine;
    using world::Probe;
    const Vec3 start{125, 222, 42};
    Vec3 root{};
    float floorZ = 40.75f, edgeStep = .08f, offset = 0;
    Probe floor = Probe::Hit, ceiling = Probe::Clear;
    Handle surface{};
    int down = 0, up = 0;
    // Keep the centre clear. Simulate a hazard under just one edge of the footprint.
    auto cast = [&](Vec3 from, Vec3 to, Vec3* hit, Handle* owner) {
        assert(from.x == to.x && from.y == to.y);
        const bool edge = from.y < start.y - .2f;
        if (to.z < from.z) {
            ++down;
            assert(hit && owner);
            *hit = {from.x + offset, from.y, floorZ + (edge ? edgeStep : 0.f)};
            *owner = edge ? surface : Handle{};
            return edge ? floor : Probe::Hit;
        }
        ++up;
        assert(!hit && !owner && to.z - from.z > 1.8f);
        return edge ? ceiling : Probe::Clear;
    };
    auto stable = [](Handle owner) { return !owner.valid(); };
    auto land = [&] { return metroExit::landing(start, cast, stable, root); };
    assert(land() && down == 5 && up == 5);
    assert(dist(root, {125, 222, 41.75f}) < .001f);
    for (Probe missing : {Probe::Clear, Probe::Unknown}) {
        floor = missing;
        assert(!land());
    }
    floor = Probe::Hit;
    for (Probe blocked : {Probe::Hit, Probe::Unknown}) {
        ceiling = blocked;
        assert(!land());
    }
    ceiling = Probe::Clear;
    surface = {0, 3};
    assert(!land());
    surface = {};
    edgeStep = -.25f;
    assert(!land());
    edgeStep = 0;
    offset = .2f;
    assert(!land());
    offset = 0;
    for (float bad : {39.55f, 41.6f, std::numeric_limits<float>::quiet_NaN()}) {
        floorZ = bad;
        assert(!land());
    }
}

int main() {
    testDoorPairs();
    using namespace cabExit;
    Gesture press;
    press.button.update(true, true, true, 1.);
    auto tap = press;
    assert(tap.update(1.1, false, false, false) == Step::Wait);
    assert(tap.update(1.5, false, false, true) == Step::Wait);
    assert(tap.update(1.55, false, false, false) == Step::Wait);
    assert(tap.update(1.7, false, false, true) == Step::Wait);
    assert(tap.update(1.79, false, false, true) == Step::Place);
    auto hold = press;
    assert(hold.update(1.5, true, false, true) == Step::Wait);
    assert(hold.update(1.65, true, false, true) == Step::Cancel);
    assert(press.update(1.15, true, true, true) == Step::Cancel);
    assert(press.update(6., false, false, true) == Step::Cancel);
    assert(press.update(.2, false, false, false) == Step::Cancel);

    using namespace engine;
    using world::Probe;
    const Handle car{3, 4};
    Handle owner = car;
    Vec3 root{}, start{125, 222, 42.14f}, floor{125, 222, 41.14f};
    Probe ground = Probe::Hit, obstruction = Probe::Clear;
    int checks = 0;
    auto cast = [&](Vec3 from, Vec3 to, Vec3* hit, Handle* what) {
        if (from.z > to.z) {
            *hit = floor;
            *what = owner;
            return ground;
        }
        ++checks;
        assert(to.z - floor.z > 1.89f && from.z > floor.z);
        return obstruction;
    };
    assert(!landing(start, car, cast, root));
    assert(checks == 5 && dist(root, start) < .01f);
    owner = {3, 5};
    assert(landing(start, car, cast, root));
    owner = car;
    for (Probe failure : {Probe::Clear, Probe::Unknown}) {
        ground = failure;
        assert(landing(start, car, cast, root));
    }
    ground = Probe::Hit;
    for (Probe failure : {Probe::Hit, Probe::Unknown}) {
        obstruction = failure;
        assert(landing(start, car, cast, root));
    }
    obstruction = Probe::Clear;
    for (float bad : {39.f, 42.1f, std::numeric_limits<float>::quiet_NaN()}) {
        floor.z = bad;
        assert(landing(start, car, cast, root));
    }
    floor = {126, 222, 41.14f};
    assert(landing(start, car, cast, root));
    std::puts("Cab exit timing and aisle checks passed");
    testMetroDoor();
    testMetroLanding();
    std::puts("Metro doorway, side, pinned door and landing checks passed");
}
