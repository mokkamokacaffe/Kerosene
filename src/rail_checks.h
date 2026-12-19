#pragma once
#include <cmath>

namespace railChecks {
// Metrotrain2, 12 reported doors. Only these eight panel IDs moved in the
// stopped lead car. These are carriage-local sides, before reversal.
constexpr int metroPanelSide(int slot) {
    switch (slot) {
        case 0: case 1: case 6: case 8: return -1;
        case 2: case 3: case 9: case 11: return 1;
        default: return 0;
    }
}

// A doorway is indexed front, middle, rear in this carriage's own frame.
// Only the middle pair has two verified, independently readable slots.
// Never turn a reported count of twelve into twelve write targets.
constexpr unsigned metroDoorMask(int side, int door) {
    if (side != -1 && side != 1) return 0;
    if (door == 0) return side < 0 ? 1u << 0 : 1u << 2;
    if (door == 1) return side < 0 ? (1u << 6) | (1u << 8) : (1u << 9) | (1u << 11);
    if (door == 2) return side < 0 ? 1u << 1 : 1u << 3;
    return 0;
}

// Stopped AML passenger coach (traincar2) in the four-slot layout.
// Both the cab and coach expose 0 and 2. Only the coach sides are known.
enum class DoorLayout { Unknown, Metro, Coach };

constexpr int panelSide(DoorLayout layout, int slot) {
    if (layout == DoorLayout::Metro) return metroPanelSide(slot);
    if (layout == DoorLayout::Coach) return slot == 0 ? -1 : slot == 2 ? 1 : 0;
    return 0;
}

inline bool alignment(bool track, float drift, float yaw, float speed) {
    return track && drift >= 0.f && drift <= 2.5f && std::isfinite(yaw) &&
           std::cos(yaw) >= .98f && std::abs(speed) < .15f;
}

// Parallel track candidate relative to the first observation, in metres.
// Reject the same line, overpasses and crossings. This is not a turnout ID.
inline bool adjacent(float dx, float dy, float dz, float h, float other) {
    const float lateral = std::abs(dx * std::cos(h) + dy * std::sin(h));
    const float along = std::abs(dy * std::cos(h) - dx * std::sin(h));
    return lateral >= 3.5f && lateral <= 18.f && along < 10.f &&
           std::abs(dz) < 1.25f && std::abs(std::cos(h - other)) > .98f;
}

inline bool usable(double age, float distance, float dz) {
    return age >= 0 && age <= 300 && distance >= 0.f && distance <= 30.f && std::abs(dz) <= 4.f;
}

inline bool modelBounds(float halfWidth, float halfLength, float bottom) {
    return halfWidth > .6f && halfWidth < 4.f && halfLength > 2.f && halfLength <= 15.f &&
           bottom > .05f && bottom < 5.f;
}

struct Lamps {
    int state;
    bool high;
};

// The generic lights request also changed metro cabin lights in playtests.
// Explicit cabin settings take priority there. Keep a conventional cab
// independent, and try the shared lights path on every passenger coach.
constexpr Lamps lighting(bool metro, bool cab, bool tail, int mode, int cabin) {
    const int requested = mode >= 2 ? 2 : mode;
    const bool overrideCabin = cabin && (metro || !cab);
    const int state = overrideCabin ? cabin : (cab || tail || metro ? requested : 0);
    return {state, cab && mode == 3 && state == 2};
}
}
