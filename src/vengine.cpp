// Vehicle > Engine. Ignition, engine health and the exit behaviour are separate requests.
#include "kerosene.h"

namespace vengine {
namespace {
constexpr uint64_t kIgnition = 0x3465D18749B305EBull;
constexpr uint64_t kHealth = 0xBC4DDF7E6F240053ull;
constexpr uint64_t kSetHealth = 0x74B9AB107423A466ull;
constexpr uint64_t kKeep = 0x17C5DC7CEAB64580ull;

bool g_keep = false;
Vehicle g_kept;
Ped g_owner;
uint64_t g_keptModel = 0;
Vehicle g_last;
bool g_lastOn = false;

bool usable(Vehicle v) {
    return game::exists(v) && ENTITY::IS_ENTITY_A_VEHICLE(v) && !ENTITY::IS_ENTITY_DEAD(v);
}

Vehicle current() {
    const Ped p = game::me();
    if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p)) return {};
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (!usable(v) || (game::nativeOk(0x9FEA8FB799F9C643ull) && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v))) return {};
    return v;
}

bool ready(Vehicle v, uint64_t id) {
    if (!usable(v)) { util::notify("Get in a working vehicle first"); return false; }
    if (!game::nativeOk(id)) { util::notify("This engine control is unavailable in this build"); return false; }
    return true;
}

bool sameVehicle() {
    return usable(g_kept) && game::modelOf(g_kept) == g_keptModel;
}

void release() {
    if (sameVehicle()) VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(g_kept, FALSE);
    g_keep = false;
    g_kept = {};
    g_owner = {};
    g_keptModel = 0;
}

void keepChanged() {
    if (!g_keep) return release();
    const Vehicle v = current();
    if (!ready(v, kKeep)) { g_keep = false; return; }
    g_kept = v;
    g_owner = game::me();
    g_keptModel = game::modelOf(v);
    VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(v, TRUE);
}
}  // namespace

void setRunning(Vehicle v, bool on) {
    if (!ready(v, kIgnition)) return;
    if (!on && v == g_kept) release();
    // Same flags as Auto Drive. Do not latch a ban on normal engine starts.
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, on ? TRUE : FALSE, TRUE, FALSE);
    g_last = v;
    g_lastOn = on;
    util::notify(on ? "Engine start requested" : "Engine shutoff requested");
}

void repairOnly(Vehicle v) {
    if (!ready(v, kSetHealth)) return;
    VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f);
    util::notify("Engine repair requested");
}

void tick() {
    // Leave the flag set while on foot. Never transfer it to another ride or player.
    if (!g_keep) return;
    const Ped p = game::me();
    if (p != g_owner || !game::exists(p) || ENTITY::IS_ENTITY_DEAD(p) || !sameVehicle()) return release();
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (v.valid() && v != g_kept) release();
}

void reset() {
    release();
    g_last = {};
}

int build() {
    static int id = -1;
    if (id >= 0) return id;
    id = ui::create("Engine", "vehicle_engine");
    auto& m = ui::get(id);
    // This build has an ignition setter but no matching running-state getter.
    m.info("Last Engine Request", "The last ignition request for this vehicle. The game can change it.", [] {
        if (!g_last.valid() || current() != g_last) return std::string("-");
        return i18n::tr(g_lastOn ? "Start" : "Shut Off");
    }).info("Engine Health", "Engine condition as a percentage of full health.", [] {
        const Vehicle v = current();
        if (!v.valid() || !game::nativeOk(kHealth)) return std::string("-");
        const float health = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v);
        return std::isfinite(health) ? util::fmt("%.0f%%", std::clamp(health * 0.1f, 0.f, 100.f)) : std::string("-");
    });
    m.action("Start Engine", "Request ignition without repairing or refuelling.", [] { setRunning(current(), true); });
    if (!game::nativeOk(kIgnition)) m.na();
    m.action("Shut Engine Off", "Switch off this engine and release Keep Engine Running.", [] { setRunning(current(), false); });
    if (!game::nativeOk(kIgnition)) m.na();
    m.action("Fix Engine Only", "Restore engine health. Leave fuel, bodywork, glass and tires alone.", [] { repairOnly(current()); });
    if (!game::nativeOk(kSetHealth)) m.na();
    m.toggle("Keep Engine Running", &g_keep, "Leave a running engine on when you get out. Clears on changing vehicles.", keepChanged).noSave();
    if (!game::nativeOk(kKeep)) m.na();
    return id;
}
}  // namespace vengine
