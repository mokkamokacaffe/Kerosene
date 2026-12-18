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

// Vehicle Interior Bus Sit #2 in src/animations_data.inc. Confirmed on a
// metrotrain2 bench. No scenario is created, deleted or assigned by proximity.
constexpr uint32_t benchType = 0x4AC78505u;
constexpr uint64_t pointType = 0x5197855056DBAF4Aull;
constexpr uint64_t pointUser = 0xAC964F1DA459A66Aull;

inline Vehicle activityCar(Ped p) {
    const auto a = activity(p);
    if (a.type != benchType || !a.point || !targeting::liveVehicle(a.owner) ||
        !targeting::rail(a.owner) || !nativeExists(0x75A99B7EA928EC77ull) ||
        ENTITY::GET_ENTITY_ATTACHED_TO(p) != a.owner) return {};
    return a.owner;
}

inline bool canBoard() {
    return nativeExists(0x068F2E6F0ACC2970ull) && nativeExists(0xB4957DE3332519CDull) &&
           nativeExists(0x69186B2E7BEB8A53ull) && nativeExists(0x1682C3978B98E9A1ull) &&
           nativeExists(0x75A99B7EA928EC77ull) && nativeExists(0x90ADCA6520866CCAull) &&
           nativeExists(0xAA78625DD2FA8E44ull) && nativeExists(0x7F07AEBCA854B5CFull) &&
           nativeExists(pointType) && nativeExists(pointUser);
}

inline bool freeBench(Entity point, Vehicle v) {
    // Both queries take the whole two-cell scenario handle. A truncated handle can identify a different bench.
    return point.valid() && TASK::DOES_SCENARIO_POINT_EXIST(point) &&
           TASK::_GET_SCENARIO_POINT_ENTITY(point) == v &&
           vh::invoke<uint32_t>(pointType, point) == benchType &&
           !vh::invoke<Entity>(pointUser, point).valid();
}

inline Entity findBench(Vehicle v) {
    auto find = [](Vector3 center) {
        return TASK::FIND_SCENARIO_OF_TYPE_HASH(center, benchType, 12.f, FALSE, FALSE);
    };
    Entity point = find(targeting::pos(v));
    if (freeBench(point, v)) return point;
    if (nativeExists(0x4F1ED7B7E7660CD7ull)) {
        // An occupied point can hide its neighbours. Offset the search origin
        // in carriage space and verify each result, even across parallel tracks.
        for (float y : {-3.f, 3.f, -7.f, 7.f}) {
            for (float x : {-0.7f, 0.7f}) {
                point = find(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, {x,y,1.7f}));
                if (freeBench(point, v)) return point;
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
