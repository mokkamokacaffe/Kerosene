#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

// Xbox 1.0.2.1 only. See docs/RAIL-NATIVE.md for sources and limits.
namespace railNative {
constexpr uint64_t create = 0xD726B338CE1546BFull;
constexpr uint64_t count = 0xA357B0379CABDC2Aull;
constexpr uint64_t model = 0x60660F2A720A095Eull;
constexpr uint64_t room = 0x45D0C48719C61BB6ull;
constexpr uint64_t onTrack = 0x4B42F2AA7A8534F5ull;
constexpr uint64_t loaded = 0x2AF6DFA142C3B5D1ull;
constexpr uint64_t remove = 0xF8174A8FF2C9CF04ull;

// Six by-value parameter cells, the empty cancellation token and the
// calling program's Task<Vehicle> type. Keep all optional flags clear.
// Neither a vehicle model nor a handle belongs in the configuration cell.
using Cells = std::array<uint64_t, 8>;
inline Cells request(uint32_t config, float x, float y, float z, float heading, uint32_t type) {
    static_assert(sizeof(float) == 4);
    Cells result{};
    result[0] = config;
    const float xyz[] = {x, y, z};
    std::memcpy(&result[2], xyz, sizeof(xyz));
    std::memcpy(&result[4], &heading, sizeof(heading));
    result[7] = type;
    return result;
}

inline bool valid(float x, float y, float z, float angle) {
    return std::abs(x) < 1e5f && std::abs(y) < 1e5f && std::abs(z) < 1e5f &&
           std::isfinite(angle) && std::abs(angle) < 6.3f;
}

// Nearby lists are bounded. Use a conservative envelope extending in
// either direction since the engine resolves the track's orientation.
inline bool obstructed(float along, float across, float height, bool rail, bool freight = false) {
    if (!(std::isfinite(along) && std::isfinite(across) && std::isfinite(height))) return true;
    // Freight spans ~152 m between first and last centres in the captured formation.
    const float corridor = freight ? (rail ? 210.f : 185.f) : (rail ? 145.f : 110.f);
    return std::abs(height) < 6.f && std::abs(along) < corridor &&
           std::abs(across) < (rail ? 6.f : 3.5f);
}
inline bool spacing(float distance, float height, float yaw) {
    return distance >= 6.f && distance <= 36.f && std::abs(height) <= 3.f &&
           std::abs(std::cos(yaw)) >= .80f;
}
// Reject side-by-side cars, even if every individual heading looks right.
inline bool axial(float dx, float dy, float heading) {
    const float along = dy * std::cos(heading) - dx * std::sin(heading);
    const float across = dx * std::cos(heading) + dy * std::sin(heading);
    return std::abs(along) >= 5.f && std::abs(across) <= std::abs(along) * .35f;
}
}
