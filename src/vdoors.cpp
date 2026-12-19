// Kerosene - Vehicle > Doors. Targets belong to one player and vehicle, never to a saved setting.
// Script slots on 1.0.2.1 (dot-mike, ragetools/vi-natives d3bcddf): the left doors come first.
// VISE's vehicle-physics-controls notes identify the presence, damage and angle queries.
#include "kerosene.h"
#include "vehicle_input.h"
#include "rail_checks.h"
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
int page = -1, railPage = -1;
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
Vehicle anchor, viewed;
int railSide;
double nextRailPoll;
struct Held {
    Vehicle car;
    std::array<Door, maxPanels> panels{};
};
std::vector<Held> holds;
std::vector<Vehicle> scope;

int sideOf(Vehicle, int id, DoorLayout preset = DoorLayout::Unknown) {
    return railChecks::panelSide(preset, id);
}

void releaseRail() {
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
    railSide = 0;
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

// Convert car sides into the driver’s frame, including reversed carriages.
int orientation(Vehicle car, Vehicle lead) {
    if (car == lead) return 1;
    if (!game::nativeOk(0x91D0AAF83DCF226Aull)) return 0;
    const float facing = std::cos(game::heading(car) - game::heading(lead));
    return facing > .7f ? 1 : facing < -.7f ? -1 : 0;
}

// Use the measured state for a menu-independent tap. If the side is mixed,
// close it. A second press during the opening animation also requests closure.
bool anyOpen(const std::vector<Vehicle>& targets, Vehicle lead, int side) {
    for (const auto car : targets) {
        const int local = side * orientation(car, lead);
        if (!local) continue;
        const int reported = countDoors(car);
        const auto preset = operatorLayout(car, reported);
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
    const auto targets = railway::doorTargets();
    if (targets.empty()) return util::notify("Check your carriage and select it again.");
    if (!std::all_of(targets.begin(), targets.end(), railway::stopped))
        return util::notify("Wait for all targeted carriages to stop.");
    const auto cars = railway::orderedCars();
    if (cars.empty() || !railway::stopped(cars.front())) return util::notify("Wait for the lead to stop.");
    if (scope != targets) releaseRail();
    if (toggle) {
        open = !anyOpen(targets, cars.front(), side);
        util::log("RAIL DPAD side=%s request=%s targets=%d", side < 0 ? "Left" : "Right", open ? "open" : "close", int(targets.size()));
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
        affected += eligible > before;
        util::log("RAIL doors target=%d model=%016llX side=%d open=%d panels=%d reported=%d local=%d preset=%d mask=%03X",
                  ordinal, (unsigned long long)game::modelOf(car),
                  side, open, eligible - before, reported, local, int(preset), mask);
    }
    if (!eligible) util::notify(side ? "This carriage has no available doors on that side." : "No working doors found.");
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
           "Choose a side as you face the front of the train.").noSave()
     .action("Open Doors", "Open the chosen side on the targeted carriages while stopped.", [command] { command(true); })
     .action("Close Doors", "Close the chosen side on the targeted carriages while stopped.", [command] { command(false); })
     .action("Release Door Control", "Stop manual corrections. Holds also end when the train moves.", releaseRail);
}

void railTick(double now) {
    const bool visible = ui::isOpen() && ui::currentMenu() == railPage;
    if ((!visible && holds.empty()) || now < nextRailPoll) return;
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
    railPage = ui::create("Carriage Doors");
    ui::get(railPage).remember = false;
    ui::get(railPage).rebuild = buildRail;
    return railPage;
}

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
    const Vehicle car = current(game::me());
    if (!car.valid()) return;
    for (const auto& d : doors)
        if (d.position != Position::Missing) report(car, d, "snapshot", angleOf(car, d.slot));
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
    releaseLights();
    releaseLock();
    releaseRoad();
    releaseRail();
    anchor = {};
    railSide = 0;
    nextRailPoll = 0;
}

void tick() {
    const double now = util::now();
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
