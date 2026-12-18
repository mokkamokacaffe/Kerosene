// Kerosene - Vehicle > Doors. Targets belong to one player and vehicle, never to a saved setting.
// Script slots on 1.0.2.1 (dot-mike, ragetools/vi-natives d3bcddf): the left doors come first.
// VISE's vehicle-physics-controls notes identify the presence, damage and angle queries.
#include "kerosene.h"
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

bool sameVehicle() {
    return vehicle.valid() && game::me() == player && current(player) == vehicle;
}

// Some models have gaps, including a two-door car with slots 0 and 2. Don't query a missing door's angle.
int countDoors(Vehicle v) {
    return v.valid() && game::nativeOk(0x187C68171888220Cull) ? VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS(v) : -1;
}

float angleOf(Vehicle v, int id) {
    if (!v.valid() || !_UNNAMED::_0x668E1BDBC2DA5019(v, id) ||
        VEHICLE::_0x1CCF9BB8A9653CFA(v, id)) return -1.f;
    const float angle = VEHICLE::_0x098A5D55219FEBD4(v, id);
    return angle >= 0.f && angle <= 1.f ? angle : -1.f;
}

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
int collectiveMode() {
    int mode = -1;
    for (const Door& d : doors) if (d.slot < 4 && d.position != Position::Missing) {
        if (mode == -1) mode = d.mode;
        else if (mode != d.mode) mode = mixed;
    }
    return mode < 0 ? Auto : mode;
}

void setAll() {
    if (!sameVehicle()) return reset();
    // Mixed is display-only. Skip over it when wrapping from a uniform mode.
    const int requested = allMode == mixed ? (collectiveMode() == Auto ? ForceClosed : Auto) : allMode;
    for (Door& d : doors) if (d.slot < 4 && d.position != Position::Missing) {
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

void buildRows(ui::Menu& m) {
    if (!supported()) {
        m.info("Door controls unavailable", "Check your game build and ViceHook version.");
        return;
    }
    poll(util::now(), true);
    if (onRail) {
        m.link("Carriage Doors", railPage, "Use the carriage and scope selected in Trains & Railway.");
        return;
    }
    int operable = 0, cabin = 0;
    for (const Door& d : doors) if (d.position != Position::Missing) {
        ++operable;
        if (d.slot < 4) ++cabin;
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
    if (reported > operable)
        m.info(util::fmt("%d operable slots / %d doors reported", operable, reported),
               "This model reports extra or damaged panels. Only usable script slots 0-5 are shown.");
    if (!operable) {
        m.info(vehicle.valid() ? "No operable doors" : "Get in a vehicle", "Only intact door slots reported by the vehicle are shown.");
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
struct Map { Vehicle car; int sides[6]{}; };
std::vector<Map> mappings;
Vehicle anchor, viewed;
int testSlot, choices[6];
double nextRailPoll;
struct Held {
    Vehicle car;
    std::array<Door, 6> panels{};
};
std::vector<Held> holds;
std::vector<Vehicle> scope;

const char* sideName(int side) { return side < 0 ? "Left" : side > 0 ? "Right" : "Unassigned"; }
int sideOf(Vehicle car, int id) {
    for (const Map& m : mappings) if (m.car == car) return m.sides[id];
    return 0;
}

void releaseRail() {
    if (!holds.empty()) util::log("vehicle-doors: released carriage holds");
    holds.clear();
    scope.clear();
}

void checkRide() {
    const Vehicle ride = vseats::currentRail();
    if (ride == anchor) return;
    releaseRail();
    mappings.clear();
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

void buildSetup(ui::Menu& m) {
    checkRide();
    const Vehicle car = viewed = railway::selected();
    if (!supported() || !railway::train(car)) {
        m.info("Select a carriage", "Use Trains & Railway > Carriage Management.");
        return;
    }
    m.integer("Test Slot", &testSlot, 0, 5, 1, "%d", "Choose a slot listed below.")
     .action("Toggle Test Panel", "Release manual holds and test one panel on this carriage while stopped.", [car] {
         if (!canTest(car)) return;
         const float angle = angleOf(car, testSlot);
         if (angle < 0.f) return util::notify("This slot has no operable panel.");
         releaseRail();
         if (angle <= .01f) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, testSlot, FALSE, FALSE);
         else VEHICLE::SET_VEHICLE_DOOR_SHUT(car, testSlot, FALSE);
         util::log("vehicle-doors: test carriage=%016llX slot=%d requested=%s",
                   (unsigned long long)car.a, testSlot, angle <= .01f ? "open" : "shut");
     });
    for (int id = 0; id < 6; ++id) {
        if (angleOf(car, id) < 0.f) continue;
        const int side = sideOf(car, id);
        choices[id] = side < 0 ? 1 : side > 0 ? 2 : 0;
        m.list(util::fmt("Slot %d", id), &choices[id], {"Unassigned", "Left", "Right"},
               "Face the front of this carriage. Assign both halves of a doorway to the same side.", [id, car] {
            if (!canTest(car) || angleOf(car, id) < 0.f) {
                const int old = sideOf(car, id);
                choices[id] = old < 0 ? 1 : old > 0 ? 2 : 0;
                return;
            }
            releaseRail();
            const int next = choices[id] == 1 ? -1 : choices[id] == 2 ? 1 : 0;
            for (Map& map : mappings) if (map.car == car) { map.sides[id] = next; return; }
            mappings.push_back({car});
            mappings.back().sides[id] = next;
        });
    }
}

void request(Vehicle selected, int side, bool open) {
    if (!canTest(selected)) return;
    const auto targets = railway::targets();
    if (targets.empty()) return util::notify("Check your carriage and select it again.");
    if (!std::all_of(targets.begin(), targets.end(), railway::stopped))
        return util::notify("Wait for all targeted carriages to stop.");
    if (scope != targets) releaseRail();
    scope = targets;
    int eligible = 0;
    for (Vehicle car : targets) {
        auto it = std::find_if(holds.begin(), holds.end(), [car](const Held& h) { return h.car == car; });
        if (it == holds.end()) {
            holds.push_back({car});
            it = holds.end() - 1;
        }
        for (int id = 0; id < 6; ++id) {
            if (side && side != sideOf(car, id)) continue;
            const float angle = angleOf(car, id);
            if (angle < 0.f) continue;
            ++eligible;
            Door& d = it->panels[id];
            d = {id, "Panel", positionOf(angle), open ? ForceOpen : ForceClosed};
            selectMode(car, d, angle, false);
        }
    }
    if (!eligible) util::notify(side ? "Assign panels in Set Door Sides first." : "No operable door slots.");
    else util::notify("Requested %d door panels", eligible);
}

void buildRail(ui::Menu& m) {
    checkRide();
    const Vehicle car = viewed = railway::selected();
    if (!supported() || !railway::train(car)) {
        m.info("Select a carriage", "Use Trains & Railway > Carriage Management.");
        return;
    }
    struct Group { const char* label; int side; bool open; };
    const Group groups[] = {
        {"Open All Doors", 0, true}, {"Open Left Doors", -1, true}, {"Open Right Doors", 1, true},
        {"Close All Doors", 0, false}, {"Close Left Doors", -1, false}, {"Close Right Doors", 1, false}
    };
    const auto targets = railway::targets();
    m.info("Target carriages", "Change the scope in Carriage Management.", [n = targets.size()] {
        return std::to_string(n);
    });
    for (const Group& g : groups) {
        m.action(g.label, g.side ? "Use assigned panels on each targeted carriage while stopped." :
                                   "Use every operable panel on the targeted carriages while stopped.",
                 [car, g, targets] {
            if (targets != railway::targets()) return util::notify("Carriages changed. Check the selected scope.");
            request(car, g.side, g.open);
        });
    }
    m.link("Set Door Sides", setupPage, "Identify each panel on the selected carriage only.")
        .action("Release Door Control", "Stop manual corrections. Holds also end when the train moves.", releaseRail);
}

void railTick(double now) {
    const bool visible = ui::isOpen() && (ui::currentMenu() == railPage || ui::currentMenu() == setupPage);
    if ((!visible && mappings.empty() && holds.empty()) || now < nextRailPoll) return;
    nextRailPoll = now + .1;
    checkRide();
    if (visible && viewed != railway::selected()) ui::refresh();
    if (holds.empty()) return;
    if (scope != railway::targets() || !std::all_of(scope.begin(), scope.end(), railway::stopped))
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
    setupPage = ui::create("Set Door Sides");
    ui::get(setupPage).remember = false;
    ui::get(setupPage).rebuild = buildSetup;
    railPage = ui::create("Carriage Doors");
    ui::get(railPage).remember = false;
    ui::get(railPage).rebuild = buildRail;
    return railPage;
}

int build() {
    railMenu();
    page = ui::create("Doors");
    ui::get(page).remember = false;
    ui::get(page).rebuild = buildRows;
    return page;
}

void logMarker() {
    if (!supported()) return;
    const Vehicle car = vseats::currentRail().valid() ? railway::selected() : current(game::me());
    if (!game::exists(car)) return util::notify("Select an available vehicle or carriage first.");
    const bool train = railway::train(car);
    util::log("vehicle-doors: snapshot model=%016llX rail=%d selected=%016llX reported=%d script-slots=0..5",
              (unsigned long long)game::modelOf(car), int(train), (unsigned long long)car.a, countDoors(car));
    for (const Door& d : doors) {
        if (train) util::log("vehicle-doors: snapshot slot=%d side=%s angle=%.3f", d.slot,
                             sideName(sideOf(car, d.slot)), angleOf(car, d.slot));
        else if (sameVehicle() && car == vehicle) report(car, d, "snapshot", angleOf(car, d.slot));
        else util::log("vehicle-doors: snapshot slot=%d angle=%.3f", d.slot, angleOf(car, d.slot));
    }
    util::notify("Door states sent to ViceHook.log");
}

bool mapped(Vehicle car, int side) {
    if (!supported() || !railway::train(car)) return false;
    for (int id = 0; id < 6; ++id)
        if ((!side || side == sideOf(car, id)) && angleOf(car, id) >= 0.f) return true;
    return false;
}

// Re-sample the actual panels before automatic departure. A mapped panel that
// disappeared, broke or gave a bad angle can no longer confirm closure.
bool closed(Vehicle car, int side) {
    if (!supported() || !railway::train(car)) return false;
    bool found = false;
    for (int id = 0; id < 6; ++id) {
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
    for (int id = 0; id < 6; ++id) {
        if (side && side != sideOf(car, id)) continue;
        const float angle = angleOf(car, id);
        if (angle < 0.f) continue;
        if (open && angle < .99f) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, id, FALSE, FALSE);
        if (!open && angle > .01f) VEHICLE::SET_VEHICLE_DOOR_SHUT(car, id, FALSE);
    }
}

void reset() {
    releaseRoad();
    releaseRail();
    mappings.clear();
    anchor = {};
    nextRailPoll = 0;
}

void tick() {
    const double now = util::now();
    railTick(now);
    if (ignore && !ui::settings.experimental) {
        ignore = false;
        restorePlayer();
    }
    const bool visible = ui::isOpen() && ui::currentMenu() == page;
    if (!visible && !holding()) {
        if (ignore) releaseRoad();
        return;
    }
    if (now < nextPoll || !supported()) return;
    if (poll(now, visible) && visible) ui::refresh();
}
}  // namespace vdoors
