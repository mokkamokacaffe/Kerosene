#pragma once
#include "engine.h"
#include "vehicle_input.h"

namespace cabExit {
// Observe Y without intercepting it. Wait until the game has actually released
// the player and completed the native exit before testing the aisle.
enum class Step { Wait, Place, Cancel };
struct Gesture {
    vehicleInput::Button button;
    double clearSince = -1;

    Step update(double now, bool down, bool fresh, bool clear) {
        if (fresh || !(now >= button.since && now - button.since < 5.0)) return Step::Cancel;
        if (button.armed) {
            const auto event = button.update(down, false, true, now);
            if (event == vehicleInput::Action::Hold) return Step::Cancel;
            if (event != vehicleInput::Action::Tap) return Step::Wait;
        }
        if (!clear) clearSince = -1;
        else if (clearSince < 0) clearSince = now;
        else if (now - clearSince >= .08) return Step::Place;
        return Step::Wait;
    }
};

// The observed metro standing root is at local z ~2.14 m. Probe inside the
// carriage, reject roofs and other entities, then test headroom from the floor.
template<class Cast>
const char* landing(engine::Vec3 start, engine::Handle car, Cast cast, engine::Vec3& root) {
    using engine::world::Probe;
    engine::Vec3 end{start.x, start.y, start.z - 1.85f}, hit{};
    engine::Handle owner{};
    if (cast(start, end, &hit, &owner) != Probe::Hit) return "no floor hit";
    if (owner != car) return "floor belongs to another entity";
    const float drop = start.z - hit.z;
    if (!(drop > .45f && drop < 1.8f && engine::dist2d(hit, start) <= .1f)) return "invalid floor height";
    // Check the centre and both horizontal axes regardless of train heading.
    for (auto d : {engine::Vec3{}, engine::Vec3{.23f, 0}, engine::Vec3{-.23f, 0},
                   engine::Vec3{0, .23f}, engine::Vec3{0, -.23f}}) {
        if (cast({hit.x + d.x, hit.y + d.y, hit.z + .12f}, {hit.x + d.x, hit.y + d.y, hit.z + 1.9f},
                 nullptr, nullptr) != Probe::Clear) return "aisle obstructed";
    }
    root = {hit.x, hit.y, hit.z + 1.f};
    return nullptr;
}
} // namespace cabExit

namespace metroExit {
// Front aisle only. The player must look along the car, well outside
// the camera directions used by the door prompt.
inline bool cabFacing(float x, float y, float z, float across, float along) {
    return std::abs(x) <= .75f && y >= 7.f && y <= 10.f && z >= 1.85f && z <= 2.40f &&
           std::abs(across) <= .55f && along >= .75f && along <= 1.01f;
}

// Choose a doorway in this car's frame. The camera must be pointing
// across the car, and the player must be close enough to that side.
inline int direction(float x, float across, float along) {
    if (!(std::abs(x) <= 1.1f && std::abs(across) >= .76f && std::abs(across) <= 1.01f &&
          std::abs(along) <= .65f && x * across >= -.15f)) return 0;
    return across < 0.f ? -1 : 1;
}

// Doorway centres inferred from standing users and clear through-lines.
// The first round 11 spawned rear press aimed at -7.23 m. The successful
// platform exit was -7.82 m. Do not extend the hit area along the windows.
inline int doorway(float y) {
    if (std::abs(y) <= .83f) return 1;
    if (std::abs(std::abs(y) - 7.80f) <= .84f) return y > 0.f ? 0 : 2;
    return -1;
}

inline bool sameDoor(int side, float y, int pinnedSide, float pinnedY) {
    return side && side == pinnedSide && std::abs(y - pinnedY) <= .50f;
}

// Cast through the door at shin and shoulder height. A window alone
// cannot qualify. The caller uses carriage-relative coordinates.
template<class Clear>
bool opening(int side, float y, float z, Clear clear) {
    if ((side != 1 && side != -1) || !(std::abs(y) <= 10.f && z >= 1.2f && z <= 2.6f)) return false;
    for (float dy : {0.f, -.21f, .21f})
        for (float dz : {-.50f, .40f})
            if (!clear(float(side) * .52f, float(side) * 2.04f, y + dy, z + dz)) return false;
    return true;
}

// End doors can report a fully open slot while only one half moves.
// Check fresh on-foot clearance along the aim first. Nearby alternatives
// stay in the same end doorway and must pass the identical six-ray test.
template<class Clear>
bool passage(int side, float aim, float z, float playerY, float& through, Clear clear) {
    through = aim;
    if (opening(side, aim, z, clear)) return true;
    const int door = doorway(aim);
    if ((door != 0 && door != 2) || doorway(playerY) != door) return false;
    for (float offset : {7.80f, 7.50f, 8.10f}) {
        const float test = door == 0 ? offset : -offset;
        if (std::abs(test - aim) > .65f || std::abs(test - aim) < .035f ||
            std::abs(test - playerY) >= .96f) continue;
        if (opening(side, test, z, clear)) {
            through = test;
            return true;
        }
    }
    return false;
}

// Verify a short landing beside the actual opening. Reject edges, holes,
// moving surfaces and overhead obstructions. No map-wide ground lookup.
template<class Cast, class Stable>
bool landing(engine::Vec3 start, Cast cast, Stable stable, engine::Vec3& root) {
    using engine::world::Probe;
    float z = 0;
    bool first = true;
    for (const auto d : {engine::Vec3{}, engine::Vec3{.28f,0}, engine::Vec3{-.28f,0},
                         engine::Vec3{0,.28f}, engine::Vec3{0,-.28f}}) {
        const engine::Vec3 from{start.x + d.x, start.y + d.y, start.z};
        engine::Vec3 hit{};
        engine::Handle owner{};
        if (cast(from, {from.x,from.y,from.z - 2.45f}, &hit, &owner) != Probe::Hit ||
            !stable(owner) || !(engine::dist2d(from, hit) < .10f &&
            from.z - hit.z >= .53f && from.z - hit.z < 2.40f)) return false;
        if (first) { z = hit.z; first = false; }
        if (!(std::abs(z - hit.z) < .18f)) return false;
        if (cast({hit.x,hit.y,hit.z + .10f}, {hit.x,hit.y,hit.z + 2.f}, nullptr, nullptr)
            != Probe::Clear) return false;
    }
    root = {start.x,start.y,z + 1.f};
    return true;
}
} // namespace metroExit
