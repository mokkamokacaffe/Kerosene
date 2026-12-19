// Kerosene - Vehicle > Doors. Targets belong to one player and vehicle, never to a saved setting.
// Script slots on 1.0.2.1 (dot-mike, ragetools/vi-natives d3bcddf): the left doors come first.
// VISE's vehicle-physics-controls notes identify the presence, damage and angle queries.
#include "kerosene.h"
#include "vehicle_input.h"
#include "rail_checks.h"
#include "metro_pair.h"
#include <algorithm>
#include <array>

namespace vdoors {
namespace {
enum class Position { Missing, Closed, Ajar, Open };
enum Mode { Auto, ForceOpen, ForceClosed };
const char* const modes[] = {"Auto", "Force Open", "Force Closed"};

struct Door {
    int slot;
    const char* label;
    Position position = Position::Missing;
    int mode = Auto;  // ui::Menu::list changes this before calling selectMode
    double retryAt = 0, stableSince = 0;
    int corrections = 0;
};

Door doors[] = {{0, "Front Left"}, {2, "Front Right"}, {1, "Rear Left"},
                {3, "Rear Right"}, {4, "Hood"}, {5, "Trunk / Cargo"}};
int page = -1, railPage = -1, setupPage = -1;
int allMode = Auto, reported = -1;
int groupsPage = -1, rolesPage = -1;
enum Role { Front, Back, Cargo, Equipment, Bonnet, RoleCount };
constexpr int defaults[6] = {Front, Back, Front, Back, Bonnet, Cargo};
const char* const roleNames[] = {"Front Doors", "Rear Passenger Doors", "Rear Cargo Doors", "Equipment Doors", "Hood"};
int roles[6]{}, requests[RoleCount]{};
Vehicle lockedCar, lightCar;
using vehicleInput::Lights;
Lights lightMode = Lights::Automatic;

bool lightSupport() {
    return game::nativeOk(0x6AD351829D60F5F1ull) && game::nativeOk(0x9408EC238C9C66B2ull);
}

void applyLights(Vehicle v, Lights mode) {
    VEHICLE::SET_VEHICLE_LIGHTS(v, vehicleInput::lampOverride(mode));
    VEHICLE::SET_VEHICLE_FULLBEAM(v, vehicleInput::highBeam(mode));
}

void releaseLights() {
    if (game::exists(lightCar) && lightSupport()) applyLights(lightCar, Lights::Automatic);
    lightCar = {};
    lightMode = Lights::Automatic;
}
int priorLock;

bool onRail = false;
Ped player, changedPed;
Vehicle vehicle;
bool ignore = false;
double nextPoll = 0;

bool supported() {
    return game::nativeOk(0x668E1BDBC2DA5019ull) && game::nativeOk(0x1CCF9BB8A9653CFAull) &&
           game::nativeOk(0x098A5D55219FEBD4ull) && game::nativeOk(0x5B98DBEDAAF31C6Dull) &&
           game::nativeOk(0xE02F15F695C3DB46ull);
}

Vehicle current(const Ped& p) {
    if (!game::exists(p)) return {};
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (!game::exists(v)) return {};
    if (game::nativeOk(0x9FEA8FB799F9C643ull) && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v)) return {};
    return v;
}

void lightRows(ui::Menu& m) {
    const Vehicle v = current(game::me());
    if (!v.valid() || railway::train(v) || !game::driverSeat()) {
        m.info("Headlights", "Use the driver seat of a road vehicle");
        return;
    }
    if (!lightSupport()) { m.info("Headlight controls unavailable", "Check your game build and ViceHook version."); return; }
    auto row = [&](const char* label, Lights mode) {
        const bool active = v == lightCar ? lightMode == mode : mode == Lights::Automatic;
        m.action(util::fmt("%s%s", i18n::tr(label).c_str(), active ? " *" : ""),
                 "The star shows your request. Leaving the driver seat restores automatic lights.", [mode, v] {
            if (current(game::me()) != v || !game::driverSeat() || railway::train(v) || !lightSupport())
                return ui::refresh();
            if (lightCar.valid() && lightCar != v) releaseLights();
            applyLights(v, mode);
            lightCar = mode == Lights::Automatic ? Vehicle{} : v;
            lightMode = mode;
            util::log("vehicle-lights: request mode=%d high=%d", vehicleInput::lampOverride(mode),
                      int(vehicleInput::highBeam(mode)));
            ui::refresh();
        });
    };
    row("Automatic", Lights::Automatic);
    row("Off", Lights::Off);
    row("Low Beam", Lights::Low);
    row("High Beam", Lights::High);
}

bool sameVehicle() {
    return vehicle.valid() && game::me() == player && current(player) == vehicle;
}

bool lockSupport() {
    return game::nativeOk(0xF8A2AA2669087595ull) && game::nativeOk(0xB0DB962C379802EBull);
}

void releaseLock() {
    // Restore only our own lock. A third-party lock change wins.
    if (game::exists(lockedCar) && lockSupport() && VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(lockedCar) == 2)
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(lockedCar, priorLock);
    lockedCar = {};
}

void lockDoors(bool lock) {
    if (!sameVehicle() || !game::driverSeat() || railway::train(vehicle) || !lockSupport())
        return util::notify("Use the driver seat of a road vehicle");
    if (lockedCar.valid() && lockedCar != vehicle) releaseLock();
    const int before = VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(vehicle);
    if (before != 2 && before != 1 && before != 0)
        return util::notify("Special door lock state. No change made.");
    if (lock && before != 2) { priorLock = before; lockedCar = vehicle; }
    if (!lock) lockedCar = {};
    vnokey::cancelAutoUnlock(vehicle);
    const int request = lock ? 2 : 1;
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(vehicle, request);
    const int after = VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(vehicle);
    util::log("vehicle-doors: lock before=%d requested=%d observed=%d", before, request, after);
    if (after != request) return util::notify("Door lock change unconfirmed");
    util::notify(lock ? "Doors locked" : "Doors unlocked");
}

// Some models have gaps, including a two-door car with slots 0 and 2. Don't query a missing door's angle.
int countDoors(Vehicle v) {
    return v.valid() && game::nativeOk(0x187C68171888220Cull) ? VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS(v) : -1;
}

struct PanelReading { float angle; const char* status; };
PanelReading readPanel(Vehicle v, int id) {
    if (!v.valid() || !_UNNAMED::_0x668E1BDBC2DA5019(v, id)) return {-1.f, "absent"};
    if (VEHICLE::_0x1CCF9BB8A9653CFA(v, id)) return {-1.f, "damaged"};
    const float angle = VEHICLE::_0x098A5D55219FEBD4(v, id);
    if (!(angle >= 0.f && angle <= 1.f)) return {-1.f, "invalid-angle"};
    return {angle, "ok"};
}

float angleOf(Vehicle v, int id) { return readPanel(v, id).angle; }

float angleOf(const Door& d) { return angleOf(vehicle, d.slot); }

Position positionOf(float angle) {
    if (angle < 0.f) return Position::Missing;
    if (angle <= 0.01f) return Position::Closed;
    return angle >= 0.99f ? Position::Open : Position::Ajar;
}

const char* stateName(Position p) {
    switch (p) {
    case Position::Closed: return "Closed";
    case Position::Ajar: return "Ajar";
    case Position::Open: return "Open";
    default: return "Unavailable";
    }
}

void report(Vehicle car, const Door& d, const char* event, float angle) {
    util::log("vehicle-doors: %s model=0x%016llX slot=%d (%s) mode=%s state=%s angle=%.3f", event,
              (unsigned long long)game::modelOf(car), d.slot, d.label, modes[d.mode], stateName(positionOf(angle)), angle);
}

// VISE's 1.0.2.1 ped flag notes document PCF_DontCloseVehicleDoor for exit. Its effect while seated
// is experimental. Only undo a false -> true change we made, on the original character.
constexpr int dontClose = 546;
bool canIgnore() {
    return getGameVersion() == KEROSENE_GAME_BUILD && game::nativeOk(0x376D4AEC811ACEE7ull) &&
           game::nativeOk(0x40BE3B9CE6EC01B3ull);
}

// ViceHook can reload the DLL without running Unload Kerosene. Remember only ownership of the
// temporary player flag. Never use a handle from disk to make a game call.
std::string owner(const Ped& p) {
    if (!p.valid() || util::gameSessionId().empty()) return {};
    return util::gameSessionId() + util::fmt(":%016llX:%016llX", (unsigned long long)p.a, (unsigned long long)p.b);
}

void recordOwner() {
    util::Ini ini;
    const auto path = util::dataDir() + L"state.ini";
    ini.load(path);
    ini.set("door_flag_owner", owner(changedPed));
    ini.save(path, "# Kerosene runtime state (used to recover after a hot reload)\n");
}

void restorePlayer() {
    if (!changedPed.valid()) return;
    const Ped p = changedPed;
    changedPed = {};
    recordOwner();
    if (!game::exists(p)) return;
    if (PED::GET_PED_CONFIG_FLAG(p, dontClose)) PED::SET_PED_CONFIG_FLAG(p, dontClose, FALSE);
    if (PED::GET_PED_CONFIG_FLAG(p, dontClose)) {
        util::log("vehicle-doors: ignore: player flag %d still set after restore", dontClose);
        util::notify("Ignore Open Doors could not restore the player setting.");
    } else util::log("vehicle-doors: ignore: released player flag %d", dontClose);
}

void updatePlayer() {
    if (!ignore || (doors[0].mode != ForceOpen && doors[1].mode != ForceOpen)) return restorePlayer();
    if (PED::GET_PED_CONFIG_FLAG(player, dontClose)) return;
    if (changedPed.valid()) {
        // The game revoked our setting. Don't keep writing it back.
        changedPed = {};
        recordOwner();
        ignore = false;
        util::log("vehicle-doors: ignore: game cleared player flag %d", dontClose);
        return;
    }
    PED::SET_PED_CONFIG_FLAG(player, dontClose, TRUE);
    if (PED::GET_PED_CONFIG_FLAG(player, dontClose)) {
        changedPed = player;
        recordOwner();
        util::log("vehicle-doors: ignore: enabled player flag %d", dontClose);
    } else {
        ignore = false;
        util::notify("The game declined Ignore Open Doors.");
    }
}

bool atTarget(const Door& d, Position p) {
    return p == (d.mode == ForceOpen ? Position::Open : Position::Closed);
}

void command(Vehicle car, Door& d, double now) {
    if (d.mode == ForceOpen) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, d.slot, FALSE, FALSE);
    else VEHICLE::SET_VEHICLE_DOOR_SHUT(car, d.slot, FALSE);
    d.retryAt = now + 1.25;  // allow the animation to finish
}

void selectMode(Vehicle car, Door& d, float angle, bool road) {
    if (angle < 0.f) d.mode = Auto;
    d.corrections = 0;
    const double now = util::now();
    d.retryAt = d.stableSince = now;
    report(car, d, "request", angle);
    if (road) updatePlayer();
    if (d.mode != Auto && !atTarget(d, positionOf(angle))) command(car, d, now);
    nextPoll = 0;
}

void maintain(Vehicle car, Door& d, Position p, float angle, double now) {
    if (d.mode == Auto) return;
    if (p != d.position) report(car, d, "observed", angle);
    if (p == Position::Missing) {
        d.mode = Auto;
    } else if (atTarget(d, p)) {
        if (p != d.position) d.stableSince = now;
        if (now - d.stableSince >= 3.0) d.corrections = 0;
    } else if (now >= d.retryAt) {
        // Bound repeated attempts if obstructed or if a character keeps shutting the door.
        if (d.corrections >= 3) {
            report(car, d, "released after repeated resistance", angle);
            d.mode = Auto;
            util::notify("Door resisted control. Returned to Auto.");
        } else {
            ++d.corrections;
            report(car, d, "correction", angle);
            command(car, d, now);
        }
    }
}

bool holding() {
    for (const Door& d : doors) if (d.mode != Auto) return true;
    return false;
}

// All Doors intentionally excludes the hood and cargo. A mixed set uses a separate display value.
constexpr int mixed = 3;
bool cabinSlot(int slot) { return roles[slot] == Front || roles[slot] == Back; }

int collectiveMode() {
    int mode = -1;
    for (const Door& d : doors) if (cabinSlot(d.slot) && d.position != Position::Missing) {
        if (mode == -1) mode = d.mode;
        else if (mode != d.mode) mode = mixed;
    }
    return mode < 0 ? Auto : mode;
}

void setAll() {
    if (!sameVehicle()) return reset();
    // Mixed is display-only. Skip over it when wrapping from a uniform mode.
    const int requested = allMode == mixed ? (collectiveMode() == Auto ? ForceClosed : Auto) : allMode;
    for (Door& d : doors) if (cabinSlot(d.slot) && d.position != Position::Missing) {
        d.mode = requested;
        selectMode(vehicle, d, angleOf(d), true);
    }
    allMode = collectiveMode();
}

void releaseRoad() {
    if (holding()) util::log("vehicle-doors: release: all doors returned to Auto");
    for (Door& d : doors) d.mode = Auto;
    allMode = Auto;
    ignore = false;
    restorePlayer();
    nextPoll = 0;
}

// Only the visible page needs every position. In the background check the held doors alone.
bool poll(double now, bool visible) {
    const Ped p = game::me();
    const Vehicle v = current(p);
    const bool rail = visible && vseats::currentRail().valid();
    bool changed = v != vehicle || p != player || rail != onRail;
    if (changed) {
        releaseRoad();
        onRail = rail;
        player = p;
        vehicle = v;
        std::copy_n(defaults, 6, roles);
    }
    nextPoll = now + 0.1;
    if (onRail) return changed;
    if (visible) {
        const int count = countDoors(v);
        changed |= reported != count;
        reported = count;
    }
    for (Door& d : doors) {
        if (!visible && d.mode == Auto) continue;
        const float angle = angleOf(d);
        const Position pos = positionOf(angle);
        maintain(vehicle, d, pos, angle, now);
        changed |= d.position != pos;
        d.position = pos;
    }
    allMode = collectiveMode();
    if (changedPed.valid()) updatePlayer();
    return changed;
}

void roleRows(ui::Menu& m) {
    poll(util::now(), true);
    if (onRail || !sameVehicle()) { m.info("Get in a vehicle", "Choose a road vehicle first."); return; }
    const std::vector<std::string> names(roleNames, roleNames + RoleCount);
    for (const Door& d : doors) {
        if (d.position == Position::Missing) continue;
        m.list(util::fmt("Slot %d (%s)", d.slot, d.label), &roles[d.slot], names,
               "Assign this panel for this ride. Check which panel moves before assigning cargo or equipment.",
               [] { allMode = collectiveMode(); }).noSave();
    }
}

void groupRows(ui::Menu& m) {
    poll(util::now(), true);
    if (onRail || !sameVehicle()) { m.info("Get in a vehicle", "Choose a road vehicle first."); return; }
    for (int i = 0; i < RoleCount; ++i) {
        int mode = -1;
        for (const Door& d : doors) if (roles[d.slot] == i && d.position != Position::Missing)
            mode = mode < 0 || d.mode == mode ? d.mode : mixed;
        if (mode < 0) continue;
        requests[i] = mode;
        m.list(roleNames[i], &requests[i], {"Auto", "Force Open", "Force Closed", "Mixed"},
               "Control the intact panels assigned to this group.", [i, mode, owner = vehicle] {
            if (owner != vehicle || !sameVehicle()) return ui::refresh();
            const int next = requests[i] == mixed ? (mode == Auto ? ForceClosed : Auto) : requests[i];
            for (Door& d : doors) if (roles[d.slot] == i && d.position != Position::Missing) {
                d.mode = next;
                selectMode(vehicle, d, angleOf(d), true);
            }
            allMode = collectiveMode();
            ui::refresh();
        }).noSave();
    }
    m.link("Assign Door Groups", rolesPage, "Identify cargo and equipment panels on vans, ambulances and other vehicles.");
}

void buildRows(ui::Menu& m) {
    if (!supported()) {
        m.info("Door controls unavailable", "Check your game build and ViceHook version.");
        return;
    }
    poll(util::now(), true);
    if (onRail) {
        m.link("Carriage Doors", railPage, "Stopped driver, menu closed and cruise off. Tap D-pad Left or Right to toggle that side.");
        return;
    }
    int operable = 0, cabin = 0;
    for (const Door& d : doors) if (d.position != Position::Missing) {
        ++operable;
        if (cabinSlot(d.slot)) ++cabin;
    }
    if (cabin) m.list("All Doors", &allMode, {"Auto", "Force Open", "Force Closed", "Mixed"},
                      "Applies to cabin doors. Hood and cargo remain independent.", setAll);
    for (Door& d : doors) {
        if (d.position == Position::Missing) continue;
        m.list(util::fmt("%s  [%s]", d.label, stateName(d.position)), &d.mode, {modes[0], modes[1], modes[2]},
               util::fmt("Slot %d. Left/right sets the target. Brackets show the actual position. Auto releases control.", d.slot),
               [&d] {
                   if (!sameVehicle()) return reset();
                   selectMode(vehicle, d, angleOf(d), true);
                   allMode = collectiveMode();
               }).saveAs(d.label);  // the binding survives a position change
    }
    if (vehicle.valid()) {
        if (lockSupport()) {
            m.action("Lock All Doors", "Lock against outside entry while driving. Leaving releases this lock.", [] { lockDoors(true); })
             .action("Unlock All Doors", "Request normal unlocked doors.", [] { lockDoors(false); });
        }
        if (operable) m.link("Door Groups", groupsPage, "Control front, rear passenger, cargo and assigned equipment doors.");
        m.link("Trailer Doors", trailers::doorMenu(), "Use only the trailer currently on your hitch.", trailers::selectHitch);
    }
    if (!operable) {
        m.info(vehicle.valid() ? "No operable doors" : "Get in a vehicle", "Only working doors are shown.");
        return;
    }
    if (canIgnore()) {
        m.toggle("Ignore Open Doors", &ignore,
                 "Experimental. Try to stop the player closing a forced-open front door while seated. Released on exit.",
                 [] { if (sameVehicle()) updatePlayer(); else reset(); }).exp();
    }
    m.action("Release All", "Return every door to Auto and turn off Ignore Open Doors.", releaseRoad);
}

// A physical doorway can have two script panels. Never infer sides from the road vehicle layout.
// Calibrations belong to the actual carriage handle and this ride only.
constexpr int maxPanels = 12;
int slotLimit(int reported) { return std::clamp(reported, 6, maxPanels); }
int slotLimit(Vehicle car) { return slotLimit(countDoors(car)); }

// Use the observed preset for operator controls only. Station automation
// still requires an explicit calibration. Do not infer sides from slot parity.
using railChecks::DoorLayout;
DoorLayout operatorLayout(Vehicle car, int reported) {
    static const auto metro = util::modelKey("metrotrain2");
    static const auto coach = util::modelKey("traincar2");
    const auto model = game::modelOf(car);
    if (reported == 12 && metro && model == metro) return DoorLayout::Metro;
    if (reported == 4 && coach && model == coach) return DoorLayout::Coach;
    return DoorLayout::Unknown;
}
struct Map { Vehicle car; int sides[maxPanels]{}; };
std::vector<Map> mappings;
Vehicle anchor, viewed;
int testSlot, choices[maxPanels], railSide;
double nextRailPoll;
struct Held {
    Vehicle car;
    std::array<Door, maxPanels> panels{};
};
std::vector<Held> holds;
std::vector<Vehicle> scope;

const char* sideName(int side) { return side < 0 ? "Left" : side > 0 ? "Right" : "Unassigned"; }
int sideOf(Vehicle car, int id, DoorLayout preset = DoorLayout::Unknown) {
    for (const Map& m : mappings) if (m.car == car && m.sides[id]) return m.sides[id];
    // Reuse local panel labels only when matching coaches agree.
    const auto model = game::modelOf(car);
    if (!model) return 0;
    int shared = 0;
    for (const Map& m : mappings) {
        if (!m.sides[id] || !railway::train(m.car) || game::modelOf(m.car) != model) continue;
        if (shared && shared != m.sides[id]) return 0;
        shared = m.sides[id];
    }
    return shared ? shared : railChecks::panelSide(preset, id);
}

// End doors. A count isn't a maximum key. Keep the four additional
// presence lookups separate from the indexed panel UI. readPanel rejects
// absent keys before querying damage or angle. No brute-force open calls.
metroPair::Map partners;
struct PairWatch {
    Ped ped;
    Vehicle car;
    int slot{}, side{};
    unsigned receipt{};
    double start{}, next{}, deadline{};
    metroPair::Trace trace;
    bool requested{}, compared{};
    unsigned before{}, after{}, opened{}, sent{};
};
PairWatch pairWatch{};
struct TrialClose { Vehicle car; unsigned receipt{}, mask{}; };
TrialClose trialClose[4]{};

metroPair::Frame readLeaves(Vehicle car) {
    metroPair::Frame frame{};
    for (int i = 0; i < 16; ++i) {
        const auto state = positionOf(angleOf(car, i));
        if (state == Position::Missing) continue;
        frame.valid |= 1u << i;
        if (state == Position::Ajar) frame.moving |= 1u << i;
        if (state == Position::Open) frame.open |= 1u << i;
    }
    return frame;
}

bool pairContext(const PairWatch& w) {
    return ui::settings.experimental && !ui::isOpen() && !ui::hidden() && supported() &&
           game::me() == w.ped && game::exists(w.ped) && railway::train(w.car) &&
           operatorLayout(w.car, countDoors(w.car)) == DoorLayout::Metro &&
           (!w.receipt || (railway::stopped(w.car) && vseats::metroInterior() == w.car));
}

void tickPair(double now) {
    auto& w = pairWatch;
    if (!w.car.valid()) return;
    const double age = now - w.start;
    if (!(age >= 0. && age <= 4.65) || ui::isOpen() || !ui::settings.experimental) { w = {}; return; }
    if (now < w.next) return;
    if (!pairContext(w)) { w = {}; return; }
    w.next = now + .12;
    const auto f = readLeaves(w.car);
    w.trace.add(f);
    if (w.trace.bad) { w = {}; return; }
    if (!w.compared || w.sent) return;
    if (!w.receipt) {
        // The native animation can finish just after the width scan.
        if (f.moving && now < w.deadline) return;
        const auto mask = w.trace.native(f, w.before, w.after, w.opened);
        const bool matched = mask && partners.observe(w.slot, mask, f.valid);
        util::log("RAIL PARTNER native slot=%d valid=%04X change=%04X together=%04X open=%04X width=%02X key=%d accepted=%d",
                  w.slot, f.valid, w.trace.changed, w.trace.simultaneous, f.open, w.opened, metroPair::key(mask), int(matched));
        w = {};
        return;
    }
    // A completed local hold opened only the known leaf. A key that
    // aliases that leaf would already have moved, disqualifying the trial.
    const unsigned partner = partners.lookup(w.slot, f.valid, false);
    if (now > w.deadline || !partner || (f.open & partner) || !w.requested || !w.trace.half(f, w.before, w.after, w.opened) ||
        !canToggleRailSide() || sideOf(w.car, w.slot, DoorLayout::Metro) != w.side ||
        railtrial::metroReceipt(w.car, false, true) != w.receipt) {
        util::log("RAIL PARTNER withheld slot=%d spawnId=%u key=%d change=%04X width=%02X requested=%d",
                  w.slot, w.receipt, metroPair::key(partner), w.trace.changed, w.opened, int(w.requested));
        w = {};
        return;
    }
    w.sent = partner;
    trialClose[w.slot] = {w.car, w.receipt, partner};
    VEHICLE::SET_VEHICLE_DOOR_OPEN(w.car, metroPair::key(partner), FALSE, FALSE);
    util::log("RAIL PARTNER trial slot=%d spawnId=%u key=%d width=%02X", w.slot, w.receipt, metroPair::key(partner), w.after);
}

// Side selection and reversal have already been resolved to primary keys.
// Even a proven mapping never confers write authority on an NPC metro.
bool pairedCommand(Vehicle car, unsigned mask, bool open, bool query = false) {
    unsigned possible = 0;
    for (int i = 0; i < 4; ++i)
        if ((mask & (1u << i)) && (partners.slots[i].verified || (!open && trialClose[i].car == car)))
            possible |= 1u << i;
    if (!possible || !ui::settings.experimental || !canToggleRailSide()) return false;
    const unsigned receipt = railtrial::metroReceipt(car, false, true);
    if (!receipt) return false;
    const auto f = readLeaves(car);
    bool sent = false;
    for (int i = 0; i < 4; ++i) {
        if (!(possible & f.valid & (1u << i)) || sideOf(car, i, DoorLayout::Metro) != railChecks::metroPanelSide(i)) continue;
        unsigned partner = partners.lookup(i, f.valid);
        auto& trial = trialClose[i];
        if (!open && trial.car == car && trial.receipt == receipt) partner = trial.mask;
        if (!(f.valid & partner)) continue;
        const bool active = ((f.moving | f.open) & partner) != 0;
        if (query) {
            if (active) return true;
            continue;
        }
        if (open && !active) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, metroPair::key(partner), FALSE, FALSE);
        else if (!open && active) VEHICLE::SET_VEHICLE_DOOR_SHUT(car, metroPair::key(partner), FALSE);
        else continue;
        util::log("RAIL PARTNER operator spawnId=%u slot=%d key=%d open=%d", receipt, i, metroPair::key(partner), int(open));
        sent = true;
    }
    return sent;
}

void releaseRail() {
    pairWatch = {};
    if (!holds.empty()) util::log("vehicle-doors: released carriage holds");
    holds.clear();
    scope.clear();
}

Vehicle doorRide() {
    const Vehicle ride = vseats::currentRail();
    return ride.valid() ? ride : vseats::metroInterior();
}

void checkRide() {
    const Vehicle ride = doorRide();
    if (ride == anchor) return;
    releaseRail();
    // A seat transfer within one verified formation keeps assignments for
    // its remaining cars. Never carry over a command or an unrelated map.
    if (ride.valid() && anchor.valid() && !mappings.empty()) {
        const auto cars = railway::formation(ride);
        if (std::find(cars.begin(), cars.end(), anchor) != cars.end()) {
            mappings.erase(std::remove_if(mappings.begin(), mappings.end(), [&](const Map& item) {
                return std::find(cars.begin(), cars.end(), item.car) == cars.end();
            }), mappings.end());
        } else mappings.clear();
    } else mappings.clear();
    if (mappings.empty()) railSide = 0;
    anchor = ride;
}

bool sameCar(Vehicle car) {
    checkRide();
    return anchor.valid() && railway::selected() == car && railway::train(car);
}

bool canTest(Vehicle car) {
    if (!sameCar(car) || !railway::stopped(car)) {
        util::notify("Select a stopped carriage first.");
        return false;
    }
    return true;
}

// Assignments are stored in the model's own frame. Both Diagnostics and the
// operator face the lead, even with a reversed carriage selected.
int orientation(Vehicle car, Vehicle lead) {
    if (car == lead) return 1;
    if (!game::nativeOk(0x91D0AAF83DCF226Aull)) return 0;
    const float facing = std::cos(game::heading(car) - game::heading(lead));
    return facing > .7f ? 1 : facing < -.7f ? -1 : 0;
}

Map& panelMap(Vehicle car) {
    for (Map& map : mappings) if (map.car == car) return map;
    mappings.push_back({car});
    return mappings.back();
}

void learnOpen(Vehicle car, Vehicle lead, int side) {
    if (!canTest(car)) return;
    const auto cars = railway::orderedCars();
    if (cars.empty() || cars.front() != lead || !std::all_of(cars.begin(), cars.end(), railway::stopped))
        return util::notify("Check the train and wait for it to stop.");
    const int local = side * orientation(car, lead);
    if (!local) return util::notify("Wait for the carriage to align with the lead.");
    const auto model = game::modelOf(car);
    std::array<bool, maxPanels> open{};
    int count = 0, closedCount = 0;
    for (int id = 0, end = slotLimit(car); id < end; ++id) {
        const Position pos = positionOf(angleOf(car, id));
        if (pos == Position::Ajar) return util::notify("Wait for the doors to finish moving.");
        if (pos == Position::Closed) ++closedCount;
        if (pos != Position::Open) continue;
        for (const Map& m : mappings) {
            if (m.sides[id] != -local || !railway::train(m.car)) continue;
            if (m.car == car || (model && game::modelOf(m.car) == model))
                return util::notify("An open panel is assigned to the other side.");
        }
        open[id] = true;
        ++count;
    }
    if (!count || !closedCount) return util::notify("Open just one side and leave the other closed.");
    releaseRail();
    Map& map = panelMap(car);
    for (int id = 0; id < maxPanels; ++id) if (open[id]) map.sides[id] = local;
    util::log("RAIL doors learned model=%016llX side=%d local=%d panels=%d",
              (unsigned long long)model, side, local, count);
    util::notify("Learned %d panels on the %s side", count, sideName(side));
    ui::refresh();
}

void buildSetup(ui::Menu& m) {
    checkRide();
    railway::diagnosticCarRow(m);
    m.action("Log Door States", "Record every car and panel, including unavailable slots.", logMarker);
    const Vehicle car = viewed = railway::selected();
    if (!supported() || !railway::train(car)) {
        m.info("Select a carriage", "Use Trains & Railway > Carriage Management.");
        return;
    }
    const auto cars = railway::orderedCars();
    if (cars.empty()) return;
    const Vehicle lead = cars.front();
    const int facing = orientation(car, lead);
    const char* learn = "Face the lead. Only this side should be open on the selected car. Matching cars share assignments.";
    m.action("Learn Open as Left", learn, [car, lead] { learnOpen(car, lead, -1); })
     .action("Learn Open as Right", learn, [car, lead] { learnOpen(car, lead, 1); });
    const auto preset = operatorLayout(car, countDoors(car));
    testSlot = std::min(testSlot, slotLimit(car)-1);
    m.integer("Test Slot", &testSlot, 0, slotLimit(car)-1, 1, "%d", "Choose a slot listed below.")
     .action("Toggle Test Panel", "Release manual holds and test one panel on this carriage while stopped.", [car] {
         if (!canTest(car)) return;
         if (testSlot >= slotLimit(car)) return ui::refresh();
         const auto consist = railway::carriages();
         const auto found = std::find(consist.begin(), consist.end(), car);
         if (found == consist.end()) return ui::refresh();
         const auto panel = readPanel(car, testSlot);
         const float angle = panel.angle;
         util::log("vehicle-doors: test car=%d/%d model=%016llX slot=%d status=%s requested=%s",
                   int(found - consist.begin()) + 1, int(consist.size()), (unsigned long long)game::modelOf(car),
                   testSlot, panel.status, angle < 0.f ? "none" : angle <= .01f ? "open" : "shut");
         if (angle < 0.f) return util::notify("This slot has no operable panel.");
         releaseRail();
         if (angle <= .01f) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, testSlot, FALSE, FALSE);
         else VEHICLE::SET_VEHICLE_DOOR_SHUT(car, testSlot, FALSE);
     });
    if (!facing) {
        m.info("Check alignment", "Wait for the carriage to align with the lead.");
        return;
    }
    for (int id = 0, end = slotLimit(car); id < end; ++id) {
        if (angleOf(car, id) < 0.f) continue;
        const int side = facing * sideOf(car, id);
        choices[id] = side < 0 ? 1 : side > 0 ? 2 : 0;
        const int automatic = facing * railChecks::panelSide(preset, id);
        const char* fallback = automatic < 0 ? "Auto (Left)" : automatic > 0 ? "Auto (Right)" : "Unassigned";
        m.list(util::fmt("Slot %d", id), &choices[id], {fallback, "Left", "Right"},
               "Face the lead. Matching cars share assignments. Assign both halves to one side.", [id, car, lead, facing] {
            if (!canTest(car)) return ui::refresh();
            const auto currentCars = railway::orderedCars();
            if (currentCars.empty() || currentCars.front() != lead || orientation(car, lead) != facing ||
                id >= slotLimit(car) || angleOf(car, id) < 0.f) return ui::refresh();
            releaseRail();
            const int next = choices[id] == 1 ? -1 : choices[id] == 2 ? 1 : 0;
            panelMap(car).sides[id] = facing * next;
            ui::refresh();
        });
    }
}

// Use the measured state for a menu-independent tap. If the side is mixed,
// close it. A second press during the opening animation also requests closure.
bool anyOpen(const std::vector<Vehicle>& targets, Vehicle lead, int side) {
    for (const auto car : targets) {
        const int local = side * orientation(car, lead);
        if (!local) continue;
        const int reported = countDoors(car);
        const auto preset = operatorLayout(car, reported);
        if (preset == DoorLayout::Metro && pairedCommand(car, local < 0 ? 3u : 12u, false, true)) return true;
        const auto held = std::find_if(holds.begin(), holds.end(), [car](const Held& h) { return h.car == car; });
        for (int id = 0, end = slotLimit(reported); id < end; ++id) {
            if (sideOf(car, id, preset) != local) continue;
            const auto position = positionOf(angleOf(car, id));
            if (position == Position::Missing) continue;
            if (position != Position::Closed || (held != holds.end() && held->panels[id].mode == ForceOpen))
                return true;
        }
    }
    return false;
}

void request(Vehicle selected, int side, bool open, bool toggle = false) {
    if (!canTest(selected)) return;
    pairWatch = {};
    const auto targets = railway::doorTargets();
    if (targets.empty()) return util::notify("Check your carriage and select it again.");
    if (!std::all_of(targets.begin(), targets.end(), railway::stopped))
        return util::notify("Wait for all targeted carriages to stop.");
    const auto cars = railway::orderedCars();
    if (cars.empty() || !railway::stopped(cars.front())) return util::notify("Wait for the lead to stop.");
    if (scope != targets) releaseRail();
    if (toggle) {
        open = !anyOpen(targets, cars.front(), side);
        util::log("RAIL DPAD side=%s request=%s targets=%d", sideName(side), open ? "open" : "close", int(targets.size()));
    }
    scope = targets;
    int eligible = 0, affected = 0;
    int ordinal = 0;
    for (Vehicle car : targets) {
        ++ordinal;
        const int before = eligible;
        auto it = std::find_if(holds.begin(), holds.end(), [car](const Held& h) { return h.car == car; });
        if (it == holds.end()) {
            holds.push_back({car});
            it = holds.end() - 1;
        }
        const int local = side ? side * orientation(car, cars.front()) : 0;
        const int reported = countDoors(car);
        const auto preset = operatorLayout(car, reported);
        unsigned mask = 0;
        for (int id = 0, end = slotLimit(reported); id < end; ++id) {
            if (side && (!local || local != sideOf(car, id, preset))) continue;
            const auto panel = readPanel(car, id);
            const float angle = panel.angle;
            if (angle < 0.f) {
                if (!side && preset == DoorLayout::Metro)
                    util::log("RAIL doors unavailable target=%d slot=%d status=%s", ordinal, id, panel.status);
                continue;
            }
            ++eligible;
            mask |= 1u << id;
            Door& d = it->panels[id];
            d = {id, "Panel", positionOf(angle), open ? ForceOpen : ForceClosed};
            selectMode(car, d, angle, false);
        }
        if (mask && preset == DoorLayout::Metro) pairedCommand(car, mask, open);
        // One selected car suffices for the independent width trace.
        if (car == selected && mask && preset == DoorLayout::Metro)
            railPassage::watchPairs(car, local, open, toggle && car == cars.front());
        affected += eligible > before;
        util::log("RAIL doors target=%d model=%016llX side=%d open=%d panels=%d reported=%d local=%d preset=%d mask=%03X",
                  ordinal, (unsigned long long)game::modelOf(car),
                  side, open, eligible - before, reported, local, int(preset), mask);
    }
    if (!eligible) util::notify(side ? "Use Diagnostics > Rail Door Panels to assign sides." : "No operable door slots.");
    else util::notify("Doors requested on %d of %d carriages", affected, int(targets.size()));
}

void buildRail(ui::Menu& m) {
    checkRide();
    const Vehicle car = viewed = railway::selected();
    if (!supported() || !railway::train(car)) {
        m.info("Select a carriage", "Use Trains & Railway > Carriage Management.");
        return;
    }
    const auto targets = railway::doorTargets();
    const auto command = [car, targets](bool open) {
        if (targets != railway::doorTargets()) return util::notify("Carriages changed. Check the selected scope.");
        request(car, railSide == 1 ? -1 : railSide == 2 ? 1 : 0, open);
    };
    railway::doorScopeRow(m);
    m.info("Target carriages", "Applies to the menu and D-pad taps. Stop in the cab and turn off cruise and automatic driving.", [n = targets.size()] {
        return std::to_string(n);
    })
     .list("Side", &railSide, {"All", "Left", "Right"},
           "Face the lead. Metro and AML passenger coach sides are automatic. Adjust in Diagnostics > Rail Door Panels.").noSave()
     .action("Open Doors", "Open the chosen side on the targeted carriages while stopped.", [command] { command(true); })
     .action("Close Doors", "Close the chosen side on the targeted carriages while stopped.", [command] { command(false); })
     .action("Release Door Control", "Stop manual corrections. Holds also end when the train moves.", releaseRail);
}

// A native exit may move panels that operator controls cannot see. Sample
// the original car briefly after Y, even if the player has stepped off it.
struct ExitSample {
    Vehicle car{};
    double start{}, next{};
    int reported = -1;
    unsigned readable{}, moving{}, open{};
    Ped observer{};
} exitSample;

void sampleExit(double now) {
    auto& sample = exitSample;
    if (!sample.car.valid() || (now >= sample.start && now < sample.next)) return;
    const double elapsed = now - sample.start;
    if (!(elapsed >= 0. && elapsed <= 3.5) || !ui::settings.experimental || !supported() ||
        game::me() != sample.observer || !game::exists(sample.observer) ||
        !railway::train(sample.car) || game::modelOf(sample.car) != util::modelKey("metrotrain2")) {
        sample = {};
        return;
    }
    const int reported = countDoors(sample.car);
    unsigned readable = 0, moving = 0, open = 0;
    for (int id = 0, end = slotLimit(reported); id < end; ++id) {
        const float angle = angleOf(sample.car, id);
        const auto state = positionOf(angle);
        if (state == Position::Ajar)
            util::log("RAIL EXIT moving t=%.2f slot=%d angle=%.3f", elapsed, id, angle);
        if (state == Position::Missing) continue;
        readable |= 1u << id;
        if (state == Position::Ajar) moving |= 1u << id;
        if (state == Position::Open) open |= 1u << id;
    }
    if (!sample.next || reported != sample.reported || readable != sample.readable ||
        moving != sample.moving || open != sample.open || elapsed >= 3.)
        util::log("RAIL EXIT panels t=%.2f reported=%d readable=%03X ajar=%03X open=%03X",
                  elapsed, reported, readable, moving, open);
    sample = {sample.car, sample.start, now + .15, reported, readable, moving, open, sample.observer};
    if (elapsed >= 3.) sample = {};
}

void railTick(double now) {
    const bool visible = ui::isOpen() && (ui::currentMenu() == railPage || ui::currentMenu() == setupPage);
    if ((!visible && mappings.empty() && holds.empty()) || now < nextRailPoll) return;
    nextRailPoll = now + .1;
    checkRide();
    if (visible && viewed != railway::selected()) ui::refresh();
    if (holds.empty()) return;
    if (!railway::stopped(anchor) || scope != railway::doorTargets() ||
        !std::all_of(scope.begin(), scope.end(), railway::stopped))
        return releaseRail();
    bool active = false;
    for (Held& h : holds) {
        for (Door& d : h.panels) if (d.mode != Auto) {
            const float angle = angleOf(h.car, d.slot);
            const Position p = positionOf(angle);
            maintain(h.car, d, p, angle, now);
            d.position = p;
            active |= d.mode != Auto;
        }
    }
    if (!active) releaseRail();
}

}  // namespace

bool canToggleRailSide() { return supported() && railway::manualDoorControl(); }

void toggleRailSide(Vehicle cab, int side) {
    if ((side != -1 && side != 1) || !canToggleRailSide() ||
        !railway::stopped(cab) || !vseats::drivingRail(cab) || vseats::currentRail() != cab ||
        !railspawn::isLead(game::modelOf(cab))) return;
    request(railway::selected(), side, false, true);
}

void logCabPanels(Vehicle car) {
    if (!supported() || !railway::stopped(car) || game::modelOf(car) != util::modelKey("train")) {
        util::log("RAIL PASSAGE cab panels unavailable");
        return;
    }
    const auto a = readPanel(car, 0), b = readPanel(car, 2);
    const int lock = game::nativeOk(0xB0DB962C379802EBull) ? VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(car) : -1;
    util::log("RAIL PASSAGE cab slot0=%.3f/%s slot2=%.3f/%s lock=%d", a.angle, a.status, b.angle, b.status, lock);
}

void beginPair(Ped p, Vehicle car, int side, int door, unsigned id, bool overlay, double start) {
    auto& w = pairWatch;
    w = {};
    const int slot = metroPair::primary(side, door);
    if (slot < 0 || (id != 0) != overlay) return;
    w.ped = p;
    w.car = car;
    w.slot = slot;
    w.side = side;
    w.receipt = id;
    w.start = start;
    w.next = start + .12;
    if (!pairContext(w)) { w = {}; return; }
    const auto f = readLeaves(car);
    w.trace.begin(slot, f);
    util::log("RAIL PARTNER start slot=%d spawnId=%u valid=%04X extras=%04X open=%04X baseline=%d",
              slot, id, f.valid, f.valid & metroPair::extra, f.open, int(!w.trace.bad));
    if (w.trace.bad) w = {};
}

void pairProfile(Vehicle car, double start, unsigned before, unsigned after, unsigned opened) {
    auto& w = pairWatch;
    if (!w.car.valid() || w.car != car || w.start != start || w.compared || !pairContext(w)) return;
    w.before = before;
    w.after = after;
    w.opened = opened;
    w.compared = true;
    w.next = 0.;
    w.deadline = util::now() + (w.receipt ? .12 : .48);
}

void pairResult(Vehicle car, double start, unsigned clear, unsigned opened) {
    auto& w = pairWatch;
    if (!w.sent || w.car != car || w.start != start || !pairContext(w)) return;
    const auto f = readLeaves(car);
    w.trace.add(f);
    const bool match = railtrial::metroReceipt(car, false, true) == w.receipt &&
                       partners.lookup(w.slot, f.valid, false) == w.sent;
    const bool proven = match && w.trace.complete(f, w.sent) && metroPair::wide(opened & clear);
    auto& entry = partners.slots[w.slot];
    if (proven) entry.verified = true;
    else if (match) entry.conflict = true;
    util::log("RAIL PARTNER result slot=%d spawnId=%u key=%d width=%02X->%02X change=%04X verified=%d",
              w.slot, w.receipt, metroPair::key(w.sent), w.after, clear, w.trace.changed, int(proven));
    w = {};
}

// Stop correcting the one doorway requested by the passenger. No
// vehicle command, lock change, or controller injection is involved.
void yieldMetroDoor(Vehicle car, int side, int index) {
    const unsigned group = railChecks::metroDoorMask(side, index);
    if (!group || holds.empty() || !supported() || !railway::train(car) ||
        operatorLayout(car, countDoors(car)) != DoorLayout::Metro) return;
    unsigned released = 0;
    for (auto& h : holds) if (h.car == car) {
        for (int i = 0; i < maxPanels; ++i) {
            if (!(group & (1u << i)) || h.panels[i].mode == Auto) continue;
            h.panels[i].mode = Auto;
            released |= 1u << i;
        }
    }
    if (released)
        util::log("RAIL NATIVE yield side=%d door=%d released=%03X", side, index, released);
}

void watchMetroExit(Vehicle car, bool overlay) {
    pairWatch = {};
    // Observation is independent of the stopped-only commands and exit overlay.
    if (!ui::settings.experimental || !railway::train(car) || game::modelOf(car) != util::modelKey("metrotrain2")) return;
    const double now = util::now();
    util::log("RAIL EXIT Y overlay=%d", int(overlay));
    exitSample = {car, now};
    exitSample.observer = game::me();
    sampleExit(now);
}

void recoverAfterReload() {
    util::Ini ini;
    if (!ini.load(util::dataDir() + L"state.ini")) return;
    const auto saved = ini.get("door_flag_owner");
    if (saved.empty()) return;
    const Ped p = game::me();
    if (canIgnore() && saved == owner(p)) {
        changedPed = p;
        restorePlayer();
    } else recordOwner();  // different player or game session
}

int railMenu() {
    if (railPage >= 0) return railPage;
    setupPage = ui::create("Rail Door Panels");
    ui::get(setupPage).noSearch = true;
    ui::get(setupPage).remember = false;
    ui::get(setupPage).rebuild = buildSetup;
    railPage = ui::create("Carriage Doors");
    ui::get(railPage).remember = false;
    ui::get(railPage).rebuild = buildRail;
    return railPage;
}

int railDiagnostics() { railMenu(); return setupPage; }

int buildLights() {
    const int id = ui::create("Headlights");
    ui::get(id).remember = false;
    ui::get(id).noSearch = true;
    ui::get(id).rebuild = lightRows;
    return id;
}

int build() {
    railMenu();
    rolesPage = ui::create("Assign Door Groups");
    groupsPage = ui::create("Door Groups");
    for (int id : {rolesPage, groupsPage}) {
        ui::get(id).remember = false;
        ui::get(id).noSearch = true;
    }
    ui::get(rolesPage).rebuild = roleRows;
    ui::get(groupsPage).rebuild = groupRows;
    page = ui::create("Doors");
    ui::get(page).remember = false;
    ui::get(page).rebuild = buildRows;
    return page;
}

void logMarker() {
    if (!supported()) return;
    checkRide();
    const Vehicle car = anchor.valid() ? railway::selected() : current(game::me());
    if (anchor.valid()) {
        // Keep numbering identical to Choose Carriage even when the player is in a coach.
        const auto cars = railway::carriages();
        const auto ordered = railway::orderedCars();
        if (cars.empty()) return util::notify("Select an available vehicle or carriage first.");
        for (int i = 0; i < int(cars.size()); ++i) {
            const Vehicle v = cars[i];
            if (!railway::train(v)) continue;
            const int reported = countDoors(v);
            const auto preset = operatorLayout(v, reported);
            const int facing = ordered.empty() ? 0 : orientation(v, ordered.front());
            util::log("vehicle-doors: snapshot car=%d/%d model=%016llX selected=%d reported=%d preset=%d facing=%d",
                      i + 1, int(cars.size()), (unsigned long long)game::modelOf(v), int(v == car),
                      reported, int(preset), facing);
            for (int id = 0, end = slotLimit(reported); id < end; ++id) {
                const auto panel = readPanel(v, id);
                util::log("vehicle-doors: snapshot car=%d slot=%d side=%s angle=%.3f status=%s",
                          i + 1, id, sideName(facing * sideOf(v, id, preset)), panel.angle, panel.status);
            }
        }
        return util::notify("Door states sent to ViceHook.log");
    }
    if (!game::exists(car) || railway::train(car)) return util::notify("Select an available vehicle or carriage first.");
    util::log("vehicle-doors: snapshot model=%016llX rail=0 reported=%d preset=0",
              (unsigned long long)game::modelOf(car), countDoors(car));
    for (const Door& d : doors) {
        if (sameVehicle() && car == vehicle) report(car, d, "snapshot", angleOf(car, d.slot));
        else util::log("vehicle-doors: snapshot slot=%d angle=%.3f", d.slot, angleOf(car, d.slot));
    }
    util::notify("Door states sent to ViceHook.log");
}

// Preflight the complete local group before making a single change. A
// partially open but stationary middle pair can have one closed leaf left.
static unsigned closedMetroLeaves(Vehicle car, int side, int door) {
    const unsigned group = railChecks::metroDoorMask(side, door);
    if (!group || !canToggleRailSide() || !railway::stopped(car) ||
        operatorLayout(car, countDoors(car)) != DoorLayout::Metro) return 0;
    unsigned closed = 0;
    for (int id = 0; id < 12; ++id) {
        if (!(group & (1u << id))) continue;
        if (sideOf(car, id, DoorLayout::Metro) != side) return 0;
        const auto state = positionOf(angleOf(car, id));
        if (state == Position::Missing || state == Position::Ajar) return 0;
        if (state == Position::Closed) closed |= 1u << id;
    }
    // Once a pair is proven, either half may already be open.
    const int slot = metroPair::primary(side, door);
    if (slot >= 0 && partners.slots[slot].verified && railtrial::metroReceipt(car, false, true)) {
        const auto f = readLeaves(car);
        const auto other = partners.lookup(slot, f.valid);
        if (other && (f.moving & other)) return 0;
        closed |= other & ~f.open;
    }
    return closed;
}

bool canOpenMetroDoor(Vehicle car, int side, int door) {
    return closedMetroLeaves(car, side, door) != 0;
}

bool openMetroDoor(Vehicle car, int side, int door, unsigned receipt) {
    if (!receipt || railtrial::metroReceipt(car, false, true) != receipt) return false;
    const unsigned closed = closedMetroLeaves(car, side, door);
    if (!closed) return false;
    const unsigned group = railChecks::metroDoorMask(side, door);
    // A driver can leave a persistent Close behind. Relinquish only this
    // doorway, preserving corrections on the other cars and opposite side.
    for (auto& h : holds) if (h.car == car)
        for (int i = 0; i < 12; ++i)
            if (group & (1u << i)) h.panels[i].mode = Auto;
    for (int i = 0; i < 12; ++i)
        if (closed & (1u << i)) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, i, FALSE, FALSE);
    if (door != 1) {
        const int other = metroPair::key(closed & metroPair::extra);
        if (other >= 0) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, other, FALSE, FALSE);
        auto& w = pairWatch;
        if (w.car == car && w.receipt == receipt && w.slot == metroPair::primary(side, door)) {
            if (other >= 0 || partners.slots[w.slot].verified) w = {};
            else w.requested = true;
        }
    }
    util::log("RAIL OPEN request spawnId=%u side=%d door=%d group=%03X sent=%03X", receipt, side, door, group, closed);
    return true;
}

// A panel angle is a hint. The exit also needs a clear passage at the
// aimed door. When sides are learned, exclude the opposite panels.
bool openPanel(Vehicle car, int side) {
    if (!supported() || !railway::train(car) || !side) return false;
    const int reported = countDoors(car);
    const auto layout = operatorLayout(car, reported) == DoorLayout::Metro ?
                        DoorLayout::Metro : DoorLayout::Unknown;
    for (int i = 0, end = slotLimit(reported); i < end; ++i) {
        if (sideOf(car, i, layout) == -side) continue;
        if (positionOf(angleOf(car, i)) == Position::Open) return true;
    }
    return false;
}

bool mapped(Vehicle car, int side) {
    if (!supported() || !railway::train(car)) return false;
    for (int id = 0, end = slotLimit(car); id < end; ++id)
        if ((!side || side == sideOf(car, id)) && angleOf(car, id) >= 0.f) return true;
    return false;
}

// Re-sample the actual panels before automatic departure. A mapped panel that
// disappeared, broke or gave a bad angle can no longer confirm closure.
bool closed(Vehicle car, int side) {
    if (!supported() || !railway::train(car)) return false;
    bool found = false;
    for (int id = 0, end = slotLimit(car); id < end; ++id) {
        if (side && sideOf(car, id) != side) continue;
        if (!side && !_UNNAMED::_0x668E1BDBC2DA5019(car, id)) continue;
        if (positionOf(angleOf(car, id)) != Position::Closed) return false;
        found = true;
    }
    // A freight car with a verified zero count has nothing to close.
    return found || (!side && countDoors(car) == 0);
}

// Station automation owns the next action. Release manual holds before sending a single request.
void group(Vehicle car, int side, bool open) {
    if (!supported() || !railway::train(car) || (open && !railway::stopped(car))) return;
    releaseRail();
    for (int id = 0, end = slotLimit(car); id < end; ++id) {
        if (side && side != sideOf(car, id)) continue;
        const float angle = angleOf(car, id);
        if (angle < 0.f) continue;
        if (open && angle < .99f) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, id, FALSE, FALSE);
        if (!open && angle > .01f) VEHICLE::SET_VEHICLE_DOOR_SHUT(car, id, FALSE);
    }
}

void reset() {
    partners = {};
    for (auto& trial : trialClose) trial = {};
    exitSample = {};
    releaseLights();
    releaseLock();
    releaseRoad();
    releaseRail();
    mappings.clear();
    anchor = {};
    railSide = 0;
    nextRailPoll = 0;
}

void tick() {
    const double now = util::now();
    sampleExit(now);
    tickPair(now);
    railTick(now);
    if (ignore && !ui::settings.experimental) {
        ignore = false;
        restorePlayer();
    }
    if (lightCar.valid() && (current(game::me()) != lightCar || !game::driverSeat())) releaseLights();
    if (lockedCar.valid() && (current(game::me()) != lockedCar || !game::driverSeat())) releaseLock();
    const int menu = ui::currentMenu();
    const bool visible = ui::isOpen() && (menu == page || menu == groupsPage || menu == rolesPage);
    if (!visible && !holding()) {
        if (ignore) releaseRoad();
        return;
    }
    if (now < nextPoll || !supported()) return;
    if (poll(now, visible) && visible) ui::refresh();
}
}  // namespace vdoors
