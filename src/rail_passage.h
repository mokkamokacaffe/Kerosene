#pragma once
#include "vseats_exit.h"

// These observations never authorize a placement or a door command.
namespace railPassage {
struct Line {
    float from{}, to{}, y{}, z{};
    bool valid() const { return from != to; }
};

// Pin the wall intersection once so that motion during Y cannot move the measurement.
inline Line metroLine(engine::Vec3 player, engine::Vec3 direction) {
    // A press can start on the sill after the player leaves the exit prompt.
    // Only the observer accepts these extra 40 cm.
    if (!(std::abs(player.x) <= 1.50f)) return {};
    const int side = metroExit::direction(std::clamp(player.x, -1.1f, 1.1f), direction.x, direction.y);
    if (!side || !(player.z >= 1.2f && player.z <= 2.6f && std::abs(player.y) <= 10.f)) return {};
    const float y = player.y + (1.42f * side - player.x) * direction.y / direction.x;
    if (!(std::abs(y - player.y) < .96f && std::abs(y) <= 10.5f)) return {};
    return {.52f * side, 2.04f * side, y, player.z};
}

// The operator stands alongside the stopped AML cab. Reuse this local line
// for the open-door sample so a changed camera cannot change the comparison.
inline Line cabLine(engine::Vec3 p) {
    if (!(std::abs(p.x) >= 1.45f && std::abs(p.x) <= 4.25f &&
          std::abs(p.y) <= 12.f && p.z >= -1.f && p.z <= 4.f)) return {};
    return {p.x, p.x < 0.f ? -.60f : .60f, p.y, p.z};
}

// Keep the old reference points for comparing captures. The end references
// can be off centre, even where an aimed line gave a successful exit.
inline Line doorCentre(int side, int door) {
    if ((side != -1 && side != 1) || door < 0 || door > 2) return {};
    return {.52f * side, 2.04f * side, (1 - door) * 8.20f, 2.14f};
}

struct Reading {
    unsigned clear{}, car{}, other{}, world{}, unknown{};
};

// On foot, sample across the end opening instead of assuming its seam.
// Bits 0..5 run from the aisle toward the end of either car at |Y| =
// 7.20, 7.45, 7.70, 7.95, 8.20, 8.45 m. The two bands each use six rays.
inline Line endBand(int side, int door, int band) {
    if ((door != 0 && door != 2) || (band != 0 && band != 1)) return {};
    auto line = doorCentre(side, door);
    line.y = (1 - door) * (band ? 8.20f : 7.45f);
    return line;
}

// inspect samples the centre first. Sort each triplet along the car.
inline unsigned columns(unsigned mask, int band) {
    return (((mask & 1u) << 1) | ((mask & 2u) >> 1) | (mask & 4u)) << (band * 3);
}
inline unsigned clearColumns(const Reading& r, int band) {
    return columns(r.clear & (r.clear >> 3), band);
}
inline unsigned openedColumns(const Reading& before, const Reading& after, int band) {
    // Require two resolved heights before, at least one hit on this car,
    // and both heights clear afterwards. Window-only clearance is insufficient.
    const auto known = before.clear | before.car;
    const auto blocked = (before.car | (before.car >> 3)) & known & (known >> 3);
    return columns(blocked, band) & clearColumns(after, band);
}

// Describe the sampled post-state only. The number of visible leaves and the
// reason for an opening cannot be inferred from collision. The four central
// columns span both halves; 06 is the observed inner-only opening.
inline const char* profileWidth(unsigned clear, bool resolved) {
    if (!resolved || clear > 0x3Fu) return "inconclusive";
    if (!clear) return "none";
    if ((clear & 0x1Eu) == 0x1Eu) return "wide";
    if ((clear & 0x06u) == 0x06u && !(clear & 0x38u)) return "narrow";
    return "inconclusive";
}

// Low three bits are at shin height and high three at shoulder height.
// For each height sample the centre, then negative and positive local Y.
template<class Cast>
Reading inspect(Line line, engine::Handle train, Cast cast, float spread = .21f) {
    using engine::world::Probe;
    Reading result;
    unsigned bit = 1;
    for (const float dz : {-.50f, .40f}) for (const float dy : {0.f, -spread, spread}) {
        engine::Handle entity{};
        const auto hit = cast(line.from, line.to, line.y + dy, line.z + dz, entity);
        if (hit == Probe::Unknown) result.unknown |= bit;
        else if (hit == Probe::Clear) result.clear |= bit;
        else if (!entity.valid()) result.world |= bit;
        else if (entity == train) result.car |= bit;
        else result.other |= bit;
        bit <<= 1;
    }
    return result;
}
}
