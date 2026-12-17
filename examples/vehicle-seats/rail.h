#pragma once
#include "targeting.h"

namespace railtest {
// Keep activity points separate from script seats. A positive read of
// "using a scenario" alone does not identify either the bench or its train.
struct Activity {
    int active = -1;
    int task = -1;
    unsigned type = 0;
    bool point = false;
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
    if (nativeExists(0x1682C3978B98E9A1ull)) a.owner = TASK::_GET_SCENARIO_POINT_ENTITY(point);
    return a;
}

inline Vehicle activityCar(Ped p) {
    const Entity owner = activity(p).owner;
    return targeting::liveVehicle(owner) && targeting::rail(owner) ? owner : Vehicle{};
}

struct Sample {
    Vehicle vehicle;
    Ped player;
    unsigned id = 0;
    double elapsed = 0;
    int next = 0;
};
} // namespace railtest
