#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vehicleInput {
constexpr uint16_t left = 4, right = 8, y = 0x8000;
constexpr double holdSeconds = .6;
enum class Action { None, Tap, Hold };
struct Button {
    double since = 0;
    bool armed = false;
    Action update(bool down, bool fresh, bool allowed, double now) {
        if (!allowed) armed = false;
        if (allowed && fresh && down) { armed = true; since = now; }
        if (!armed) return Action::None;
        if (now - since >= holdSeconds) { armed = false; return Action::Hold; }
        if (!down) { armed = false; return Action::Tap; }
        return Action::None;
    }
};

// A solo D-pad tap belongs to the driver who started it. Cancel on a
// modifier, hold, menu, movement or lost cab without leaking the release.
struct RailTap {
    uint16_t captured = 0;
    Button button;
    struct Result { uint16_t hide = 0; int side = 0; };
    Result update(bool ready, uint16_t down, uint16_t fresh, uint16_t blocked, double now) {
        Result r{captured, 0};
        if (ready && (down == left || down == right) && (fresh & down) && !(blocked & down)) {
            // A direction change can arrive without an intermediate neutral frame.
            captured = down;
            r.hide |= captured;
        }
        if (!captured) return {};
        const bool held = (down & captured) != 0;
        const bool solo = !(down & ~captured) && !(blocked & captured);
        const bool start = held && (fresh & captured);
        const auto event = button.update(held, start, ready && solo && (start || now >= button.since), now);
        if (!held) {
            if (event == Action::Tap) r.side = captured == left ? -1 : 1;
            captured = 0;
        }
        return r;
    }
};

struct Road {
    Button takeover, signal, hitch;
    uint16_t consumed = 0, replay = 0;
    double until = 0;
    struct Result {
        uint16_t hide = 0, pass = 0, indicator = 0;
        bool releaseSeat = false;
    };
    Result update(uint16_t scope, uint16_t down, uint16_t fresh, uint16_t blocked, double now) {
        Result r;
        // Continue swallowing a held button across a seat change or detachment.
        r.hide = scope | consumed;
        consumed = down & r.hide;
        auto read = [&](Button& button, uint16_t bit) {
            return button.update(down & bit, fresh & bit, scope & ~blocked & bit, now);
        };
        auto emit = [&](uint16_t bit) { replay = bit; until = now + .1; };
        if (read(signal, left) != Action::None) r.indicator = left;
        const Action a = read(takeover, y);
        if (a != Action::None) {
            r.releaseSeat = true;
            emit(a == Action::Tap ? y : left);
        }
        const Action b = read(hitch, right);
        if (b == Action::Tap) r.indicator = right;
        if (b == Action::Hold) emit(right);
        if (now >= until || !(scope & replay) || (blocked & replay)) replay = 0;
        r.pass = replay;
        return r;
    }
};

// Negative raw seat IDs are the driver (-1) and unknown (-2). A cabin
// passenger changing to a different cabin seat is not an exterior shuffle.
enum class SeatDrift { Wait, Release, Correct, Fallback };
inline SeatDrift seatDrift(int actual, bool extra, bool hadDriver, bool targetFree,
                           bool settled, int corrections) {
    if (actual == -1 && hadDriver) return SeatDrift::Release;
    if (actual < -1 || (actual >= 0 && !extra) || !targetFree || !settled) return SeatDrift::Wait;
    return corrections >= 2 ? SeatDrift::Fallback : SeatDrift::Correct;
}
inline bool boardCab(bool lead, int capacity, float distance) {
    return lead && capacity > 0 && distance >= 0.f && distance <= 20.f;
}

enum class Lights { Automatic, Off, Low, High };
constexpr int lampOverride(Lights mode) {
    return mode == Lights::Automatic ? 0 : mode == Lights::Off ? 1 : 2;
}
constexpr bool highBeam(Lights mode) { return mode == Lights::High; }

// Use handles rather than model IDs. Enumeration can include the lead or
// begin at one, and the linked car can already be in the enumeration.
template<class Car, class Read>
std::vector<Car> formation(Car lead, Car aboard, Car linked, Read read, size_t limit, bool menuOrder) {
    std::vector<Car> list;
    auto add = [&](Car car) {
        if (car != Car{} && list.size() < limit && std::find(list.begin(), list.end(), car) == list.end())
            list.push_back(car);
    };
    add(lead);
    for (size_t i = 0; i < limit && list.size() < limit; ++i) {
        const Car car = read(int(i));
        if (car == Car{} && i != 0) break;
        add(car);
    }
    add(linked);
    // The rider can be far down a truncated formation. Keep that handle
    // without inventing adjacency for next/previous-car transfers.
    const auto it = std::find(list.begin(), list.end(), aboard);
    if (it != list.end()) {
        if (menuOrder) std::rotate(list.begin(), it, it + 1);
    } else if (menuOrder && limit) {
        if (list.size() == limit) list.pop_back();
        list.insert(list.begin(), aboard);
    } else if (list.size() < limit) add(aboard);
    return list;
}

// Local projection onto a manually recorded rail axis. These are advisory
// observations of car centres, never permission to operate gates or points.
struct RailAlert {
    enum Event { None, Approach, Passage, Beyond, Lost };
    int from = 0;
    bool passed = false;
    float last = 0;
    Event sample(float along, float across, float height, float facing,
                 float low, float high, bool complete) {
        if (!std::isfinite(along) || !(std::fabs(across) <= 5.f) || !(std::fabs(height) <= 3.f) ||
            !(std::fabs(facing) >= .90f) || !complete || !(low <= along && along <= high)) {
            const bool active = from != 0;
            *this = {};
            return active ? Lost : None;
        }
        const float before = last;
        last = along;
        if (!from) {
            if (std::fabs(along) > 100.f || std::fabs(along) < 10.f ||
                std::fabs(before) <= std::fabs(along) || along * before <= 0) return None;
            from = along > 0 ? 1 : -1;
            return Approach;
        }
        if (from * along > 110.f) { *this = {}; return Lost; }
        if (!passed && from * along <= 0.f) {
            passed = true;
            return Passage;
        }
        if (passed && (from == 1 ? high < -25.f : low > 25.f)) {
            *this = {};
            return Beyond;
        }
        return None;
    }
};

inline float pressure(unsigned raw) {
    return raw <= 30 ? 0.f : (raw - 30) / 225.f;
}
inline float trainSpeed(float current, unsigned lt, unsigned rt, double dt, bool unrestricted = false) {
    const float rate = pressure(lt) > 0 ? -5.f * pressure(lt) : 2.5f * pressure(rt);
    const float next = std::max(0.f, std::fabs(current) + rate * float(std::clamp(dt, 0., .1)));
    return unrestricted ? next : std::min(next, 44.704f);
}
} // namespace vehicleInput
