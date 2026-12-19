#pragma once
#include "vseats_target.h"

namespace vseats::bench {
// Keep activity points separate from script seats. A positive read of
// "using a scenario" alone does not identify either the bench or its train.
struct Activity {
    int active = -1;
    int task = -1;
    unsigned type = 0;
    bool point = false;
    Entity handle{};
    Entity owner{};
};

inline Activity activity(Ped p) {
    Activity a;
    if (nativeExists(0x7F07AEBCA854B5CFull)) a.active = PED::IS_PED_USING_ANY_SCENARIO(p, FALSE) != FALSE;
    if (nativeExists(0x37863328D6A1C331ull)) a.task = TASK::PED_HAS_USE_SCENARIO_TASK(p) != FALSE;
    if (a.active != 1 && a.task != 1) return a;
    if (nativeExists(0xAA78625DD2FA8E44ull))
        a.type = static_cast<unsigned>(TASK::_GET_SCENARIO_POINT_TYPE_PED_IS_USING(p));
    if (!nativeExists(0x90ADCA6520866CCAull) || !nativeExists(0x69186B2E7BEB8A53ull)) return a;
    const Entity point = TASK::_GET_SCENARIO_POINT_PED_IS_USING(p, FALSE);
    if (!point.valid() || !TASK::DOES_SCENARIO_POINT_EXIST(point)) return a;
    a.point = true;
    a.handle = point;
    if (nativeExists(0x1682C3978B98E9A1ull)) a.owner = TASK::_GET_SCENARIO_POINT_ENTITY(point);
    return a;
}

// Vehicle Interior Bus Sit #2 (observed on metrotrain2), then #1 from
// animations_data.inc. Never treat a standing handrail point as a seat.
constexpr uint32_t benchTypes[] = {0x4AC78505u, 0x8438A898u};
inline bool isBench(uint32_t type) { return type == benchTypes[0] || type == benchTypes[1]; }
constexpr uint64_t pointType = 0x5197855056DBAF4Aull;
constexpr uint64_t pointUser = 0xAC964F1DA459A66Aull;

inline bool seated(Ped p, Vehicle v, const Activity& a) {
    if (!v.valid() || a.active != 1 || !a.point || !isBench(a.type) || a.owner != v) return false;
    // Some seats report a point user without an attached entity. An explicit
    // association to another rider or another vehicle always wins.
    const Entity attached = nativeExists(0x75A99B7EA928EC77ull) ? ENTITY::GET_ENTITY_ATTACHED_TO(p) : Entity{};
    if (attached.valid() && attached != v) return false;
    const Entity user = nativeExists(pointUser) ? vh::invoke<Entity>(pointUser, a.handle) : Entity{};
    return user.valid() ? user == p : attached == v;
}

inline Vehicle activityCar(Ped p) {
    const auto a = activity(p);
    if (!targeting::liveVehicle(a.owner) || !targeting::rail(a.owner) || !seated(p, a.owner, a)) return {};
    return a.owner;
}

inline bool canBoard() {
    return nativeExists(0x068F2E6F0ACC2970ull) && nativeExists(0xB4957DE3332519CDull) &&
           nativeExists(0x69186B2E7BEB8A53ull) && nativeExists(0x1682C3978B98E9A1ull) &&
           nativeExists(0x90ADCA6520866CCAull) &&
           nativeExists(0xAA78625DD2FA8E44ull) && nativeExists(0x7F07AEBCA854B5CFull) &&
           nativeExists(pointType) && nativeExists(pointUser);
}

inline bool freeBench(Entity point, Vehicle v) {
    // Both queries take the whole two-cell scenario handle. A truncated handle can identify a different bench.
    return point.valid() && TASK::DOES_SCENARIO_POINT_EXIST(point) &&
           TASK::_GET_SCENARIO_POINT_ENTITY(point) == v &&
           isBench(vh::invoke<uint32_t>(pointType, point)) &&
           !vh::invoke<Entity>(pointUser, point).valid();
}

inline Entity findBench(Ped p, Vehicle v) {
    auto find = [v](Vector3 center, float radius) -> Entity {
        for (uint32_t type : benchTypes) {
            const Entity point = TASK::FIND_SCENARIO_OF_TYPE_HASH(center, type, radius, FALSE, FALSE);
            if (freeBench(point, v)) return point;
        }
        return {};
    };
    // Prefer the first free verified point in reach, then search the chosen
    // car. Every search result must belong to this car even on parallel tracks.
    if (const Entity point = find(targeting::pos(p), 4.f); point.valid()) return point;
    if (const Entity point = find(targeting::pos(v), 12.f); point.valid()) return point;
    if (nativeExists(0x4F1ED7B7E7660CD7ull)) {
        // An occupied point can hide its neighbours. Offset the search origin
        // in carriage space and verify each result, even across parallel tracks.
        for (float y : {0.f, -2.f, 2.f, -4.f, 4.f, -6.f, 6.f, -8.f, 8.f, -10.f, 10.f}) {
            for (float x : {-0.7f, 0.7f}) {
                const auto origin = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, {x,y,1.7f});
                if (const Entity point = find(origin, 2.5f); point.valid()) return point;
            }
        }
    }
    return {};
}

struct Boarding {
    Ped player;
    Vehicle vehicle;
    Entity point;
    unsigned id = 0;
    double remaining = 0;
};

struct Sample {
    Vehicle vehicle;
    Ped player;
    unsigned id = 0;
    double elapsed = 0;
    int next = 0;
};
} // namespace vseats::bench
