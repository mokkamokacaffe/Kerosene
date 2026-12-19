// Standalone C++17 checks. No game, layer, controller or SDK needed.
#include "../src/vehicle_input.h"
#include "../src/rail_checks.h"
#include <cassert>
#include <cstdio>
#include <limits>

int main() {
    using namespace vehicleInput;
    constexpr uint16_t passenger = left | y;
    {
        RailTap tap;
        for (auto bit : {left, right}) {
            const auto press = tap.update(true, bit, bit, 0, 0.);
            assert(!press.side && press.hide == bit);
            const auto release = tap.update(true, 0, 0, 0, .12);
            assert(release.side == (bit == left ? -1 : 1) && release.hide == bit);
            assert(!tap.update(true, 0, 0, 0, .14).side);
            tap.update(true, bit, bit, 0, 1.);
            assert(!tap.update(true, bit, 0, 0, 1.7).side);
            assert(!tap.update(true, 0, 0, 0, 1.8).side);
            assert(!tap.update(true, bit, bit, bit, 2.).hide);
            assert(!tap.update(true, 0, 0, 0, 2.1).side);
            tap.update(true, bit, bit, 0, 3.);
            tap.update(false, bit, 0, 0, 3.1);
            assert(!tap.update(true, 0, 0, 0, 3.2).side);
            tap.update(true, bit, bit, 0, 4.);
            tap.update(true, bit | y, y, 0, 4.1);
            assert(!tap.update(true, 0, 0, 0, 4.2).side);
            tap.update(true, bit, bit, 0, 5.);
            assert(!tap.update(true, 0, 0, 0, 4.9).side);
        }
        assert(!tap.update(true, left | right, left | right, 0, 6.).hide);
        assert(!tap.update(true, right | 0x0200, right | 0x0200, 0, 7.).hide);
        assert(!tap.update(false, left, left, 0, 8.).hide);
        assert(!tap.update(true, 0, 0, 0, 8.1).side);
        tap.update(true, left, left, 0, 9.);
        auto switched = tap.update(true, right, right, 0, 9.1);
        assert(!switched.side && switched.hide == (left | right));
        assert(tap.update(true, 0, 0, 0, 9.2).side == 1);
        puts("PASS rail taps, holds, chords, menu, movement, clock rollback and release isolation");
    }
    Road r;
    auto step = [&](uint16_t scope, uint16_t down, double t, uint16_t blocked = 0) {
        static uint16_t prev = 0;
        auto result = r.update(scope, down, down & ~prev, blocked, t);
        prev = down;
        return result;
    };
    assert(step(passenger, 0, 0).hide == passenger);
    assert(!step(passenger, left, .1).pass);
    auto signal = step(passenger, 0, .2);
    assert(signal.indicator == left && !signal.pass && !signal.releaseSeat);
    step(passenger, left, .3);
    step(passenger, left, .4, left);
    assert(!step(passenger, 0, .5).indicator);
    assert(!step(passenger, y, 1).pass);
    auto exit = step(passenger, 0, 1.15);
    assert(exit.pass == y && exit.releaseSeat);
    assert(!step(passenger, 0, 1.35).pass);
    step(passenger, y, 2);
    assert(!step(passenger, y, 2.59).pass);
    auto take = step(passenger, y, 2.61);
    assert(take.pass == left && take.releaseSeat && !take.indicator);
    assert(!step(passenger, y, 2.8).pass);
    assert(step(0, y, 3).hide & y);
    assert(!step(0, 0, 3.1).pass);
    assert(!step(0, 0, 3.2).hide);
    assert(step(right, right, 4).hide == right);
    auto tap = step(right, 0, 4.25);
    assert(tap.indicator == right && !tap.pass);
    step(right, right, 5);
    auto detach = step(right, right, 5.61);
    assert(detach.pass == right && !detach.indicator);
    assert(!step(right, right, 5.8).pass);
    assert(!step(right, 0, 6).indicator);
    step(right, right, 7);
    step(0, right, 7.1);
    assert(!step(right, right, 8).pass);
    assert(!step(right, 0, 8.1).indicator);
    assert(trainSpeed(0, 0, 30, .1) == 0);
    assert(trainSpeed(.1f, 255, 255, .1) == 0);
    assert(trainSpeed(44.7f, 0, 255, .1) == 44.704f);
    assert(trainSpeed(0, 0, 255, 5.) == .25f);
    assert(trainSpeed(45.f, 0, 255, .1, true) == 45.25f);
    assert(trainSpeed(45.f, 255, 255, .1, true) == 44.5f);
    for (int hz : {30, 60, 120}) {
        float v = 0;
        for (int i = 0; i < hz; ++i) v = trainSpeed(v, 0, 255, 1. / hz);
        assert(std::fabs(v - 2.5f) < .001f);
    }
    // Contender #26 drifted to raw seat 0. Never recover an occupied seat,
    // deliberately vacated position, or the wheel of a displaced driver.
    using D = SeatDrift;
    assert(seatDrift(0, true, false, true, true, 0) == D::Correct);
    assert(seatDrift(0, false, false, true, true, 0) == D::Wait);
    assert(seatDrift(-2, true, false, true, true, 0) == D::Wait);
    assert(seatDrift(1, true, false, false, true, 0) == D::Wait);
    assert(seatDrift(-1, true, false, true, false, 0) == D::Wait);
    assert(seatDrift(-1, true, false, true, true, 1) == D::Correct);
    assert(seatDrift(-1, true, true, true, true, 0) == D::Release);
    assert(seatDrift(0, true, false, true, true, 2) == D::Fallback);
    assert(boardCab(true, 1, 20.f) && boardCab(true, 2, 0.f));
    assert(!boardCab(true, 1, 20.01f) && !boardCab(false, 4, 2.f));
    assert(!boardCab(true, 0, 1.f) && !boardCab(true, 2, std::numeric_limits<float>::quiet_NaN()));
    assert(lampOverride(Lights::Automatic) == 0 && !highBeam(Lights::Automatic));
    assert(lampOverride(Lights::Off) == 1 && !highBeam(Lights::Off));
    assert(lampOverride(Lights::Low) == 2 && !highBeam(Lights::Low));
    assert(lampOverride(Lights::High) == 2 && highBeam(Lights::High));

    // The cab is 10 and the three same-model coaches have different handles.
    auto enumerate = [](int i) { return i < 4 ? 10 + i : 0; };
    auto oneBased = [](int i) { return i > 0 && i < 4 ? 10 + i : 0; };
    std::vector<int> physical{10, 11, 12, 13}, menu{12, 10, 11, 13};
    assert(formation(10, 12, 10, enumerate, 32, false) == physical);
    assert(formation(10, 12, 10, enumerate, 32, true) == menu);
    assert(formation(10, 10, 13, oneBased, 32, false) == physical);
    assert(formation(10, 10, 13, [](int) { return 10; }, 32, false) == std::vector<int>({10, 13}));
    assert(formation(10, 13, 10, enumerate, 3, true) == std::vector<int>({13, 10, 11}));

    // Approach from either end, keep tracking until the final reported
    // centre has passed, and drop the observation on uncertain geometry.
    using A = RailAlert;
    for (float sign : {-1.f, 1.f}) {
        A watch;
        auto sample = [&](float offset) {
            const float cab = offset * sign, end = cab + 65 * sign;
            return watch.sample(cab, 0, 0, sign, std::min(cab, end), std::max(cab, end), true);
        };
        assert(sample(105) == A::None);
        assert(sample(99) == A::Approach);
        assert(sample(30) == A::None);
        assert(sample(-1) == A::Passage);
        assert(sample(-70) == A::None);
        assert(sample(-91) == A::Beyond);
        assert(sample(-99) == A::None);
        assert(sample(-85) == A::Approach);
        assert(watch.sample(0, 0, 0, 1, 0, 0, false) == A::Lost);
        assert(sample(55) == A::None);
        assert(watch.sample(45, 8, 0, 1, -10, 60, true) == A::None);
        assert(sample(55) == A::None);
        assert(watch.sample(45, 0, 7, 1, -10, 60, true) == A::None);
        assert(sample(55) == A::None);
        assert(watch.sample(45, 0, 0, 0, -10, 60, true) == A::None);
    }
    {
        using namespace railChecks;
        const auto nan = std::numeric_limits<float>::quiet_NaN();
        constexpr int metroSides[] = {-1, -1, 1, 1, 0, 0, -1, 0, -1, 1, 0, 1};
        for (int slot = 0; slot < 12; ++slot) assert(metroPanelSide(slot) == metroSides[slot]);
        assert(metroPanelSide(-1) == 0 && metroPanelSide(12) == 0);
        for (int slot = -1; slot <= 12; ++slot) {
            assert(panelSide(DoorLayout::Metro, slot) == metroPanelSide(slot));
            assert(panelSide(DoorLayout::Coach, slot) == (slot == 0 ? -1 : slot == 2 ? 1 : 0));
            assert(panelSide(DoorLayout::Unknown, slot) == 0);
        }
        assert(alignment(true, 2.5f, 6.28f, .149f));
        assert(!alignment(false, 0, 0, 0) && !alignment(true, 2.51f, 0, 0));
        assert(!alignment(true, 0, .3f, 0) && !alignment(true, 0, 0, .15f));
        assert(!alignment(true, nan, 0, 0) && !alignment(true, 0, nan, 0) && !alignment(true, 0, 0, nan));
        assert(usable(300., 30, -4) && !usable(301., 0, 0) && !usable(-1., 0, 0));
        assert(!usable(0., 0, 6) && !usable(0., 31, 0));
        assert(adjacent(5, 1, 0, 0, 3.14159f) && adjacent(1, -5, 0, 1.57f, 1.57f));
        assert(!adjacent(1, 3, 0, 0, 0) && !adjacent(5, 0, 8, 0, 0));
        assert(!adjacent(5, 0, 0, 0, 1.57f) && !adjacent(5, 14, 0, 0, 0));
        assert(modelBounds(1.8f, 11.f, 1.6f) && !modelBounds(2, 16, 2) && !modelBounds(2, 12, 0));
        for (int mode = 0; mode <= 3; ++mode) {
            const auto request = lampOverride(Lights(mode));
            assert(lighting(false, true, false, mode, 1).state == request);
            assert(lighting(false, false, true, mode, 0).state == request);
            assert(lighting(true, false, false, mode, 0).state == request);
            assert(lighting(false, true, false, mode, 0).high == (mode == 3));
            assert(!lighting(false, false, true, mode, 0).high);
            for (int cabin = 1; cabin <= 2; ++cabin) {
                assert(lighting(true, true, false, mode, cabin).state == cabin);
                assert(lighting(false, false, false, mode, cabin).state == cabin);
                assert(lighting(true, false, true, mode, cabin).state == cabin);
            }
        }
    }
    std::puts("Passed input, cab, formation, alerts, rail placement, clearance and lamp checks");
}
