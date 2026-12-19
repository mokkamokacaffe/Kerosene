// Vehicle > Trains & Railway. Keep a real carriage reference across UI rebuilds.
// Driver commands are tied to the occupied cab. A selected car is never a driving authority.
#include "kerosene.h"
#include "vehicle_input.h"
#include "rail_checks.h"

#include <algorithm>
#include <cmath>

namespace railway {
namespace {
constexpr int maxCars = 32;
constexpr float mph = 0.44704f;
constexpr float stationary = .15f;
int picker = -1, carriagePage = -1, driverPage = -1, passengerPage = -1;
int choice, scope;
constexpr int entireTrain = 2;
int doorScope = entireTrain;
Vehicle ride, chosen;
std::vector<Vehicle> rows;
double nextRefresh;
double lastInput, nextCruise;
int limitMode, interior, targetSpeed = 25, headlights, dwell = 15, platform;
bool reverse, cruise, automatic, stations = true, doors, resume = true, exitRequested;
Vehicle controlled, exitRide;
enum class Phase { Running, Braking, Boarding, Closing, Waiting };
Phase phase;
double deadline;
bool atStation, exitAtOrigin;
Vehicle opened;
int openedSide;

} // namespace

bool train(Vehicle v) {
    return game::exists(v) && ENTITY::IS_ENTITY_A_VEHICLE(v) && !ENTITY::IS_ENTITY_DEAD(v) &&
           game::nativeOk(0x3E120E8B03F73707ull) && vh::invoke<bool>(0x3E120E8B03F73707ull, game::modelOf(v));
}

static Vehicle linkedCar(Vehicle v) {
    if (!train(v)) return {};
    if (game::nativeOk(0x5E32AF5A98E5F836ull)) {
        const Vehicle lead = VEHICLE::_GET_TRAIN_CAR(v);
        if (train(lead)) return lead;
    }
    return v;
}

static Vehicle front(Vehicle v, Vehicle linked) {
    // _GET_TRAIN_CAR can return a coach even from the occupied locomotive.
    if (!train(v)) return {};
    if (railspawn::isLead(game::modelOf(v)) &&
        (vseats::drivingRail(v) || !railspawn::isLead(game::modelOf(linked)))) return v;
    return linked;
}

static Vehicle front(Vehicle v) { return front(v, linkedCar(v)); }

bool stopped(Vehicle v) {
    if (!train(v) || !game::nativeOk(0x5ACC207E04945AEFull)) return false;
    const float s = ENTITY::GET_ENTITY_SPEED(v);
    return std::isfinite(s) && std::fabs(s) < stationary;
}

namespace {
bool contains(const std::vector<Vehicle>& list, Vehicle v) {
    return std::find(list.begin(), list.end(), v) != list.end();
}

std::vector<Vehicle> collect(Vehicle aboard, bool menuOrder = true) {
    if (!train(aboard)) return {};
    const Vehicle linked = linkedCar(aboard);
    const Vehicle lead = front(aboard, linked);
    const bool readable = lead.valid() && game::nativeOk(0xB3246CD32F04F6C5ull);
    return vehicleInput::formation(lead, aboard, linked, [=](int i) -> Vehicle {
        if (!readable) return {};
        const Vehicle v = VEHICLE::GET_TRAIN_CARRIAGE(lead, i);
        return train(v) ? v : Vehicle{};
    }, maxCars, menuOrder);
}

void bind(Vehicle aboard) {
    if (ride == aboard) return;
    chosen = ride = aboard;
    choice = scope = 0;
    doorScope = entireTrain;
    rows.clear();
}

std::string carName(Vehicle v, int index) {
    const auto key = game::modelOf(v);
    std::string name = models::vehicleName(key);
    if (name.empty()) name = util::fmt("%016llX", (unsigned long long)key);
    return util::fmt("%d. %s", index + 1, name.c_str()) + (v == ride ? " " + i18n::tr("(Yours)") : "");
}

// Interior proximity is useful for car selection, never for cab authority.
Vehicle passengerRail() {
    const Vehicle v = vseats::currentRail();
    return v.valid() ? v : vseats::metroInterior();
}

bool chooseCar(Vehicle from, Vehicle next) {
    const auto cars = from == passengerRail() ? collect(from) : std::vector<Vehicle>{};
    const auto found = std::find(cars.begin(), cars.end(), next);
    if (found == cars.end()) {
        util::notify("Carriages changed. Select again.");
        ui::refresh();
        return false;
    }
    chosen = next;
    scope = 0;
    util::log("RAIL selection car=%d/%d model=%016llX aboard=%d",
              int(found - cars.begin()) + 1, int(cars.size()), (unsigned long long)game::modelOf(next), next == from);
    return true;
}

void carPicker(ui::Menu& m) {
    bind(passengerRail());
    rows = collect(ride);
    if (rows.empty()) m.info("Board a train first", "Stay aboard while selecting a carriage.");
    for (int i = 0; i < int(rows.size()); ++i) {
        const Vehicle from = ride, next = rows[i];
        m.action(carName(next, i), "Select this vehicle only. You stay in your current seat.", [from, next] {
            if (chooseCar(from, next)) ui::pop();
        });
    }
}

void rebuildCarriages(ui::Menu& m) {
    bind(passengerRail());
    rows = collect(ride);
    if (rows.empty()) {
        m.info("Board a train first", "Use Passenger Management or take the driver seat.");
        return;
    }
    std::vector<std::string> names;
    choice = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i] == chosen) choice = int(i);
        names.push_back(carName(rows[i], int(i)));
    }
    if (!contains(rows, chosen)) {
        // Do not silently redirect a job to a different car at the same index.
        names.emplace_back(i18n::tr("Select again"));
        choice = int(rows.size());
        scope = 0;
    }
    m.list("Selected Carriage", &choice, names, "Choose a carriage for boarding or repair. This keeps your door selection.", [from = ride, shown = rows] {
        if (choice >= 0 && size_t(choice) < shown.size()) chooseCar(from, shown[choice]);
        else ui::refresh();
    }).noSave()
     .link("Choose Carriage", picker, "Pick a numbered car by model without changing seats.");
    doorScopeRow(m);
}

Vehicle cab(bool warn = true) {
    const Vehicle v = vseats::currentRail();
    if (v.valid() && vseats::drivingRail(v) && railspawn::isLead(game::modelOf(v))) return v;
    if (warn) util::notify("Take the rail driver seat first");
    return {};
}

bool speedControl() {
    return game::nativeOk(0x0833504420459440ull) && game::nativeOk(0x169486C3FEFDE14Dull);
}

float speed() { return (reverse ? -1.f : 1.f) * mph * float(targetSpeed); }

void brake(Vehicle v) {
    if (game::nativeOk(0x169486C3FEFDE14Dull)) VEHICLE::SET_TRAIN_CRUISE_SPEED(v, 0.f);
    if (game::nativeOk(0x0833504420459440ull)) VEHICLE::SET_TRAIN_SPEED(v, 0.f);
}

void clearService() {
    automatic = cruise = false;
    phase = Phase::Running;
    atStation = false;
    opened = {};
    openedSide = 0;
}

std::vector<Vehicle> litCars;
bool cabinOverride = false;
void releaseLighting() {
    for (Vehicle car : litCars) if (train(car)) {
        if (cabinOverride && game::nativeOk(0x0A0EB658A09199B2ull)) VEHICLE::SET_VEHICLE_INTERIORLIGHT(car, FALSE);
        if (game::nativeOk(0x9408EC238C9C66B2ull)) VEHICLE::SET_VEHICLE_FULLBEAM(car, FALSE);
        if (game::nativeOk(0x6AD351829D60F5F1ull)) VEHICLE::SET_VEHICLE_LIGHTS(car, 0);
    }
    litCars.clear();
    cabinOverride = false;
}

void changeLighting() {
    const Vehicle v = cab();
    if (!v.valid() || !game::nativeOk(0x6AD351829D60F5F1ull) ||
        !game::nativeOk(0x9408EC238C9C66B2ull)) {
        releaseLighting();
        headlights = interior = 0;
        return util::notify("Rail lighting unavailable");
    }
    controlled = v;
    releaseLighting();
    const auto cars = collect(v, false);
    const auto key = game::modelOf(v);
    const bool metro = key == util::modelKey("metrotrain2") || key == util::modelKey("metromule");
    const bool cabin = game::nativeOk(0x0A0EB658A09199B2ull);
    int index = 0;
    for (Vehicle car : cars) {
        const auto lamp = railChecks::lighting(metro, car == v, car == cars.back(), headlights, interior);
        if (interior && cabin) VEHICLE::SET_VEHICLE_INTERIORLIGHT(car, interior == 2);
        VEHICLE::SET_VEHICLE_LIGHTS(car, lamp.state);
        VEHICLE::SET_VEHICLE_FULLBEAM(car, lamp.high);
        if (headlights || interior) litCars.push_back(car);
        util::log("RAIL lights request car=%d model=%016llX metro=%d cab=%d last=%d state=%d high=%d cabin=%d",
                  ++index, (unsigned long long)game::modelOf(car), metro, car == v, car == cars.back(),
                  lamp.state, lamp.high, cabin ? interior : -1);
    }
    cabinOverride = interior != 0 && cabin;
    util::log("RAIL lights mode=%d interior=%d cars=%d", headlights, interior, int(cars.size()));
}

void speedRange(int id) {
    for (auto& row : ui::get(id).items)
        if (row.i == &targetSpeed) row.imax = limitMode ? 999 : 100;
    if (!limitMode) targetSpeed = std::min(targetSpeed, 100);
}

void forgetControl() {
    releaseLighting();
    interior = 0;
    clearService();
    controlled = {};
    reverse = false;
    headlights = 0;
}

void takeControls() {
    Vehicle v = vseats::currentRail();
    if (!v.valid()) v = vseats::railTarget();
    v = front(v);
    if (!v.valid() || !railspawn::isLead(game::modelOf(v))) return util::notify("Aim at a locomotive or board one first");
    vseats::takeDriver(v);
}

void stop() {
    const Vehicle v = cab();
    if (!v.valid()) return;
    clearService();
    if (game::nativeOk(0x169486C3FEFDE14Dull)) VEHICLE::SET_TRAIN_CRUISE_SPEED(v, 0.f);
    vseats::railStop();  // one speed request, followed by the same ten-second trace as the addon
}

void setMotion() {
    const Vehicle v = cab();
    if (!v.valid()) return;
    if (!speedControl()) return util::notify("Train speed control unavailable");
    if (phase != Phase::Running) return util::notify("Finish the station stop or switch off automatic driving");
    controlled = v;
    if (targetSpeed == 0) return stop();
    VEHICLE::SET_TRAIN_SPEED(v, speed());
    if (cruise || automatic) VEHICLE::SET_TRAIN_CRUISE_SPEED(v, speed());
}

bool doorsReady(Vehicle v);
void depart(Vehicle v) {
    // The cruise target alone can leave a stationary cab at zero.
    VEHICLE::SET_TRAIN_SPEED(v, speed());
    VEHICLE::SET_TRAIN_CRUISE_SPEED(v, speed());
    nextCruise = util::now() + .5;
    util::log("RAIL service model=%016llX requested=%.2fm/s automatic=%d",
              (unsigned long long)game::modelOf(v), speed(), int(automatic));
}

void changeCruise() {
    const Vehicle v = cab();
    if (!v.valid() || !speedControl()) {
        cruise = automatic = false;
        if (v.valid()) util::notify("Train speed control unavailable");
        return;
    }
    controlled = v;
    if (!cruise) {
        clearService();
        brake(v);
        return;
    }
    if (phase != Phase::Running) return;
    if (!targetSpeed || !doorsReady(v)) {
        clearService();
        brake(v);
        return util::notify("Check train doors and set a positive target speed");
    }
    depart(v);
}

// Include manually operated panels and other carriages, regardless of edit scope.
bool doorsReady(Vehicle v) {
    const auto cars = collect(v);
    return !cars.empty() && std::all_of(cars.begin(), cars.end(),
                                       [](Vehicle car) { return vdoors::closed(car, 0); });
}

void setAutomation() {
    const Vehicle v = cab();
    if (!v.valid() || !speedControl()) {
        clearService();
        if (v.valid()) util::notify("Train speed control unavailable");
        return;
    }
    controlled = v;
    if (!automatic) {
        clearService();
        brake(v);
        return;
    }
    if (targetSpeed <= 0) {
        clearService();
        return util::notify("Set a positive target speed first");
    }
    if (!doorsReady(v)) {
        clearService();
        brake(v);
        return util::notify("Automatic departure held. Check train doors.");
    }
    int side = 0;
    atStation = railspawn::station(v, side); // depart the current stop without immediately stopping again
    cruise = true;
    phase = Phase::Running;
    depart(v);
}

void stationTick(Vehicle v, double now) {
    int side = 0;
    const bool here = railspawn::station(v, side);
    if (phase == Phase::Running) {
        const bool arrived = here && !atStation;
        atStation = here;
        if (!arrived || !stations) return;
        brake(v);
        phase = Phase::Braking;
        deadline = now + 3.;
        return;
    }
    if (!here || !stopped(v)) {
        if (phase == Phase::Braking && here && now < deadline) return;
        clearService();
        brake(v);
        return util::notify("Automatic driving stopped. Check station position and doors.");
    }
    if (phase == Phase::Braking) {
        phase = Phase::Boarding;
        deadline = now + dwell;
        if (!doors) return;
        side = platform == 1 ? -1 : platform == 2 ? 1 : side;
        if (side == 0 || !vdoors::mapped(v, side)) {
            phase = Phase::Waiting;
            return util::notify("No calibrated platform doors. Waiting for manual departure.");
        }
        // Only the car matched at the marker is known to be beside this platform.
        opened = v;
        openedSide = side;
        vdoors::group(v, side, true);
        return;
    }
    if (phase == Phase::Boarding && now >= deadline) {
        if (opened.valid()) vdoors::group(opened, openedSide, false);
        phase = Phase::Closing;
        deadline = now + 5.;
        return;
    }
    if (phase != Phase::Closing) return;
    // A manual remap during dwell must not hide an open panel.
    if ((opened.valid() && (opened != v || !vdoors::closed(opened, openedSide))) || !doorsReady(v)) {
        if (now >= deadline) {
            phase = Phase::Waiting;
            util::notify("Automatic departure held. Check train doors.");
        }
        return;
    }
    opened = {};
    if (!resume || targetSpeed == 0) {
        phase = Phase::Waiting;
        return;
    }
    phase = Phase::Running;
    depart(v);
}

void moveCar(int step) {
    const Vehicle v = vseats::currentRail();
    if (!train(v)) return util::notify("Board a train first");
    const auto list = orderedCars();
    auto it = std::find(list.begin(), list.end(), v);
    if (it == list.end() || (step < 0 && it == list.begin()) || (step > 0 && it + 1 == list.end()))
        return util::notify("No carriage in that direction");
    vseats::board(*(it + step));
}

void passengerTick() {
    const Vehicle v = vseats::currentRail();
    if (v != exitRide || !v.valid() || cab(false).valid()) {
        exitRequested = false;
        return;
    }
    int side = 0;
    if (!railspawn::station(front(v), side)) {
        exitAtOrigin = false;
        return;
    }
    if (exitAtOrigin || !stopped(v)) return;
    exitRequested = false;
    if (vseats::onBench()) {
        vseats::standUp();
        util::notify("At the station. Walk out on the platform side.");
    } else if (game::vehicle() == v && game::nativeOk(0xC090DDB8AFB2AB20ull)) {
        TASK::TASK_LEAVE_ANY_VEHICLE(game::me(), 0, 0);
    } else util::notify("At the station. Leave on the platform side.");
}

int driverMenu() {
    const int cabin = ui::create("Interior Lighting", "rail_cabin");
    ui::get(cabin).list("Whole Train", &interior, {"Auto", "Off", "On"},
                         "Metro cabin settings take priority over shared exterior lamps on every reported car.", changeLighting).noSave();
    const int id = ui::create("Driver Controls", "rail_driver");
    ui::Menu& m = ui::get(id);
    m.remember = false;
    m.action("Take Driver Seat", "On foot, face a locomotive within 20 m and press Y with the menu closed. Works in motion.", takeControls)
     .list("Rail Driver Exit", &vseats::railExitSide(), {"Off", "Left 3 m", "Right 3 m"},
           "Choose the side for cab exits. Off disables the assisted exit. A stopped metro and a clear landing are required.")
     .action("Start Engine", "Request ignition in the occupied cab.", [] {
        const Vehicle v = cab(); if (v.valid()) vengine::setRunning(v, true);
     })
     .action("Shut Engine Off", "Cancel cruise and stop before switching off.", [] {
        const Vehicle v = cab(); if (!v.valid()) return;
        clearService(); brake(v); vengine::setRunning(v, false);
     })
     .integer("Target Speed", &targetSpeed, 0, 100, 1, "%d mph", "Set your speed for cruise or Apply Speed.", [] {
        if (cruise && phase == Phase::Running) changeCruise();
     })
     .toggle("Cruise Speed", &cruise, "Set the rail cruise speed. Switching off also stops the train.", changeCruise)
     .action("Apply Speed", "Set speed once. With the menu closed, RT accelerates and LT brakes. Both cancel cruise.", setMotion)
     .action("Emergency Stop", "Cancel cruise and automatic driving and stop the train.", stop)
     .action("Reverse Direction", "Change the direction of the next speed request while stopped.", [] {
        const Vehicle v = cab(); if (!v.valid()) return;
        if (!stopped(v)) return util::notify("Stop the train before reversing");
        controlled = v;
        clearService();
        brake(v);
        reverse = !reverse;
     }).val([] { return i18n::tr(reverse ? "Reverse" : "Forward"); }).exp()
     .action("Sound Horn", "Request the train whistle once.", [] {
        const Vehicle v = cab(); if (!v.valid()) return;
        if (game::nativeOk(0x9CA33D4D301EDD13ull)) VEHICLE::_TRIGGER_TRAIN_WHISTLE(v, int(util::joaat("passing")), TRUE, FALSE);
        else util::notify("Train whistle unavailable");
     }).exp()
     .list("Headlights", &headlights, {"Auto", "Off", "Low Beam", "High Beam"},
           "Choose the cab lights. On metros, this can also change the interior lights.", changeLighting).noSave().exp()
     .link("Interior Lighting", cabin, "Control lights in every reported carriage.")
     .list("Max Speed", &limitMode, {"Restricted", "Unrestricted"},
           "Restricted caps speed at 100 mph. Unrestricted removes the trigger cap and allows targets to 999 mph.", [id] {
            speedRange(id);
            if (cruise && phase == Phase::Running) changeCruise();
     }).noSave();
    return id;
}

int passengerMenu() {
    const int id = ui::create("Passenger Management", "rail_riders");
    ui::get(id)
        .action("Board Train", "On foot, aim at a moving or stopped train. Aboard, use Choose Carriage first.", [] {
            const Vehicle aboard = vseats::currentRail();
            if (!aboard.valid()) {
                if (const Vehicle inside = vseats::metroInterior(); inside.valid()) return vseats::sitOnBench(inside);
                return vseats::board(vseats::railTarget());
            }
            const Vehicle v = selected();
            if (!v.valid()) return util::notify("Carriages changed. Select again.");
            if (v == aboard) return util::notify("Already aboard this carriage");
            vseats::board(v);
        })
        .action("Sit on Available Bench", "Try a verified bench on the selected car or targeted train.", [] {
            const Vehicle v = passengerRail().valid() ? selected() : vseats::railTarget();
            vseats::sitOnBench(v);
        })
        .action("Stand Up", "Leave a verified metro bench.", vseats::standUp)
        .action("Move to Next Carriage", "Try the next carriage on your train.", [] { moveCar(1); })
        .action("Move to Previous Carriage", "Try the previous carriage on your train.", [] { moveCar(-1); })
        .action("Take Driver Seat", "On foot, face a locomotive within 20 m and press Y with the menu closed. Works in motion.", takeControls)
        .link("Kick Passengers Out", vseats::railKickMenu(), "Choose passengers from your train while stopped.")
        .toggle("Exit at Next Station", &exitRequested, "Leave your seat at the next saved stop. Save stops in Railway Automation.", [] {
            exitRide = vseats::currentRail();
            int side = 0;
            exitAtOrigin = exitRequested && exitRide.valid() && railspawn::station(front(exitRide), side);
            if (exitRequested && (!exitRide.valid() || cab(false).valid())) {
                exitRequested = false;
                util::notify("Board as a passenger first");
            }
        }).noSave()
        .link("Choose Carriage", picker, "Pick a car aboard your train, then use Board Train.");
    return id;
}

// The crossing flag exposed by current native research is global. Track
// only user-marked locations, without changing traffic or switch states.
struct AlertPoint {
    Vehicle owner;
    Vector3 center{};
    float heading = 0;
    std::vector<Vehicle> cars;
    vehicleInput::RailAlert watch;
};
AlertPoint alerts[2];
double nextAlert;

void markAlert(int kind) {
    const Vehicle v = cab();
    if (!v.valid()) return;
    if (!stopped(v) || !game::nativeOk(0x4B42F2AA7A8534F5ull) || !ENTITY::_IS_ENTITY_ON_TRAIN_TRACK(v))
        return util::notify("Stop the cab on the track before marking it");
    auto& point = alerts[kind];
    point = {v, game::coords(v), game::heading(v), collect(v), {}};
    util::log("RAIL alert marked kind=%s cars=%d", kind ? "switch" : "crossing", int(point.cars.size()));
    util::notify(kind ? "Switch alert set for this drive" : "Crossing alert set for this drive");
}

void alertTick(double now) {
    if ((!alerts[0].owner.valid() && !alerts[1].owner.valid()) || now < nextAlert) return;
    nextAlert = now + .20;
    const Vehicle v = cab(false);
    for (auto& a : alerts) {
        if (!a.owner.valid()) continue;
        if (a.owner != v) { a = {}; continue; }
        const bool crossing = &a == &alerts[0];
        const float c = std::cos(a.heading), s = std::sin(a.heading);
        const auto p = game::coords(v);
        const float dx = p.x - a.center.x, dy = p.y - a.center.y;
        const float along = -dx * s + dy * c;
        if (!a.watch.from && std::fabs(along) > 120.f) { a.watch = {}; continue; }
        float low = along, high = along;
        bool complete = !a.cars.empty() && collect(v) == a.cars;
        if (complete) for (Vehicle car : a.cars) {
            const auto pos = game::coords(car);
            const float d = -(pos.x - a.center.x) * s + (pos.y - a.center.y) * c;
            if (!std::isfinite(d)) { complete = false; break; }
            low = std::min(low, d);
            high = std::max(high, d);
        }
        using Check = vehicleInput::RailAlert;
        const auto event = a.watch.sample(along, dx * c + dy * s, p.z - a.center.z,
                                          std::cos(game::heading(v) - a.heading), low, high, complete);
        if (!complete) {
            a = {};
            util::notify("Train changed. Mark the track alert again.");
            continue;
        }
        if (event == Check::None) continue;
        const char* stage = event == Check::Approach ? "approach" : event == Check::Passage ? "cab-passed" :
                            event == Check::Beyond ? "reported-centres-beyond" : "lost";
        util::log("RAIL alert kind=%s stage=%s cars=%d along=%.1f range=%.1f..%.1f",
                  crossing ? "crossing" : "switch", stage, int(a.cars.size()), along, low, high);
        if (event == Check::Approach)
            util::notify(crossing ? "Crossing ahead. Check road traffic." : "Track switch ahead. Check your route.");
    }
}

int alertMenu() {
    const int id = ui::create("Track Alerts", "rail_alerts");
    ui::get(id).remember = false;
    ui::get(id)
        .action("Mark Crossing", "Warn on return to this crossing. Gates stay under game control.", [] { markAlert(0); })
        .action("Mark Switch", "Warn on return to this switch. Track routing stays under game control.", [] { markAlert(1); })
        .action("Clear Alerts", "Remove both temporary markers. Leaving the cab also clears them.", [] {
            for (auto& point : alerts) point = {};
            util::notify("Track alerts cleared");
        });
    return id;
}

int serviceMenu() {
    const int id = ui::create("Railway Automation", "rail_service");
    ui::Menu& m = ui::get(id);
    m.remember = false;
    m.toggle("Automatic Driving", &automatic, "Cruise at the target speed and serve saved station markers. Turn off to stop.", setAutomation)
     .link("Stations", railspawn::stationsMenu(), "Save a station or remove a saved stop.")
     .toggle("Stop at Stations", &stations, "Stop when the cab crosses a matching saved station marker.")
     .integer("Station Dwell Time", &dwell, 5, 90, 5, "%d s", "Time at the platform before requesting closure.")
     .toggle("Automatic Doors", &doors, "Only operate calibrated doors on the car at the saved marker.")
     .list("Platform Side", &platform, {"Automatic", "Left", "Right"}, "Automatic uses the saved platform side and current heading.")
     .toggle("Resume After Boarding", &resume, "Depart after the dwell and door checks. Otherwise switch automatic driving off to take over.")
     .action("Emergency Stop", "Cancel cruise and automatic driving immediately.", stop)
     .info("Service Status", "Automation runs only while you drive the same train.", [] {
        if (!automatic) return i18n::tr("Off");
        switch (phase) {
            case Phase::Running: return i18n::tr("Cruising");
            case Phase::Braking: return i18n::tr("Braking");
            case Phase::Boarding: return i18n::tr("Boarding");
            case Phase::Closing: return i18n::tr("Checking doors");
            default: return i18n::tr("Manual departure");
        }
     });
    return id;
}

void repairCar() {
    const Vehicle v = selected();
    if (!stopped(v)) return util::notify("Select a stopped carriage first");
    if (!game::nativeOk(0x562E51A9867EED7Dull)) return util::notify("Carriage repair unavailable");
    VEHICLE::SET_VEHICLE_FIXED(v);
    util::notify("Carriage repair requested");
}
} // namespace

std::vector<Vehicle> orderedCars() {
    return collect(passengerRail(), false);
}
std::vector<Vehicle> formation(Vehicle aboard) { return collect(aboard); }
std::vector<Vehicle> carriages() { return collect(passengerRail()); }

Vehicle selected() {
    bind(passengerRail());
    if (!ride.valid() || !chosen.valid()) return {};
    return chosen == ride || contains(collect(ride), chosen) ? chosen : Vehicle{};
}

// Resolve the ride before reading its scopes. Binding a new ride resets them.
static std::vector<Vehicle> collectTargets(bool forDoors) {
    const Vehicle v = selected();
    if (!v.valid()) return {};
    const int mode = forDoors ? doorScope : scope;
    if (mode == 0) return {v};
    auto list = collect(ride);
    if (mode == 1) {
        const Vehicle lead = front(ride);
        list.erase(std::remove(list.begin(), list.end(), lead), list.end());
    }
    return list;
}

std::vector<Vehicle> targets() { return collectTargets(false); }
std::vector<Vehicle> doorTargets() { return collectTargets(true); }

void doorScopeRow(ui::Menu& m) {
    m.list("Apply Changes To", &doorScope, {"Selected", "All Compatible Carriages", "Entire Train"},
           "Doors default to the entire train. All Compatible skips the locomotive.",
           [] { ui::refresh(); }).noSave();
}

void diagnosticCarRow(ui::Menu& m) {
    const auto car = selected();
    const auto cars = carriages();
    const auto found = std::find(cars.begin(), cars.end(), car);
    const std::string label = found == cars.end() ? i18n::tr("Select again") : carName(car, int(found - cars.begin()));
    m.link("Choose Carriage", picker, "Inspect one car without changing seats or the door scope.")
     .val([label] { return label; });
}

void logMarker() {
    const auto cars = carriages();
    if (cars.empty()) return util::notify("Board a train first");
    const Vehicle lead = front(cars.front());
    const Vehicle chosenNow = selected();
    const int reported = game::nativeOk(0x3CED96829F482E23ull) ?
        VEHICLE::_GET_TRAIN_CARRIAGE_TRAILER_NUMBER(lead) : -1;
    util::log("RAIL formation enumerated=%d including lead, nativeCount=%d scope=%d parts=%d",
              int(cars.size()), reported, doorScope, scope);
    for (size_t i = 0; i < cars.size(); ++i) {
        const Vehicle v = cars[i];
        const Vector3 p = game::coords(v);
        util::log("RAIL car=%d/%d model=%016llX cab=%d selected=%d aboard=%d pos=%.2f,%.2f,%.2f yaw=%.3f",
                  int(i + 1), int(cars.size()), (unsigned long long)game::modelOf(v),
                  v == lead, v == chosenNow, v == cars.front(), p.x, p.y, p.z, game::heading(v));
    }
    util::notify("Train composition sent to ViceHook.log");
}

void logMotion() {
    const Vehicle v = vseats::currentRail();
    if (!v.valid()) return util::notify("Board a train first");
    util::log("RAIL speed=%.2fm/s cruise=%d target=%.2fm/s auto=%d phase=%d", ENTITY::GET_ENTITY_SPEED(v),
              cruise, speed(), automatic, int(phase));
    util::notify("Rail speed sent to ViceHook.log");
}

int build() {
    const int id = ui::create("Trains & Railway", "trains_railway");
    driverPage = driverMenu();
    const int paint = vfinish::build();
    const int wheels = vfinish::wheelsMenu();
    const int panels = vdoors::railMenu();
    picker = ui::create("Choose Carriage", "rail_picker");
    ui::get(picker).remember = false;
    ui::get(picker).noSearch = true;
    ui::get(picker).rebuild = carPicker;
    carriagePage = ui::create("Carriage Management", "rail_carriages");
    ui::get(carriagePage).remember = false;
    ui::get(carriagePage).rebuild = [=](ui::Menu& m) {
        rebuildCarriages(m);
        if (rows.empty()) return;
        m.link("Doors", panels, "Open or close all panels or choose one side.")
         .action("Board Selected Carriage", "Move into a passenger seat or a verified bench on the selected car.", [] {
            const Vehicle v = selected();
            if (!v.valid()) return util::notify("Carriages changed. Select again.");
            if (v == ride && !vseats::currentRail().valid()) return vseats::sitOnBench(v);
            if (v == ride) return util::notify("Already aboard this carriage");
            vseats::board(v);
         })
         .list("Apply Parts To", &scope, {"Selected", "All Compatible Carriages", "Entire Train"},
               "Paint and wheels default to the selected car. All Compatible skips the lead.").noSave()
         .link("Paint & Appearance", paint, "Choose listed paint, livery or interior parts.")
         .link("Wheels & Tires", wheels, "Change supported wheel and tire parts.")
         .action("Repair Carriage", "Request repairs for the selected carriage only, while stopped.", repairCar)
         .info("Carriage Information", "Model of the selected carriage.", [] {
            const Vehicle v = selected();
            if (!v.valid()) return i18n::tr("Unavailable");
            const auto key = game::modelOf(v);
            const std::string name = models::vehicleName(key);
            return name.empty() ? util::fmt("%016llX", (unsigned long long)key) : name;
         });
    };
    passengerPage = passengerMenu();
    const int automation = serviceMenu();
    ui::get(id)
        .link("Driver Controls", driverPage, "Take the controls, set speed or stop the train.")
        .link("Carriage Management", carriagePage, "Choose a carriage to manage doors, parts or repairs.")
        .link("Passenger Management", passengerPage, "Board a train, change carriages or manage passengers.").exp()
        .link("Railway Automation", automation, "Cruise and stop at saved stations.").exp();
    return id;
}

int researchMenu() {
    const int id = ui::create("Railway Research");
    const int planner = railspawn::build();
    const int alertsMenu = alertMenu();
    auto& m = ui::get(id);
    m.noSearch = true;
    m.remember = false;
    m.link("Formation Planner", planner, "Manage saved points and custom drafts. Use Spawner > Train Spawner to create a train.")
     .link("Train Composition", railspawn::compositionMenu(), "Choose a locomotive and plan the carriage order.")
     .link("Track Alerts", alertsMenu, "Stop at a crossing or switch to mark it for this drive.")
     .link("Saved Trains", railspawn::savedMenu(), "Manage saved train plans.")
     .list("Metro Door Y", &vseats::metroDoorInput(), {"Native", "Assisted"},
           "Assisted shows Hold Y to open or exit on your stopped metro. Native leaves passenger doors to the game.").noSave();
    return id;
}

bool targeting() {
    const int menu = ui::currentMenu(), row = ui::selected();
    if (menu == passengerPage && (row == 0 || row == 1)) return !passengerRail().valid();
    if ((menu == driverPage && row == 0) || (menu == passengerPage && row == 5))
        return !vseats::currentRail().valid();  // Board, bench or cab. On board, keep the selected car.
    return false;
}

bool manualDoorControl() { return !automatic && !cruise; }

void triggers(unsigned lt, unsigned rt, double now) {
    const double elapsed = now - lastInput;
    lastInput = now;
    if ((!vehicleInput::pressure(lt) && !vehicleInput::pressure(rt)) || elapsed <= 0 || elapsed > .25) return;
    const Vehicle v = game::vehicle();
    if (!v.valid() || !vseats::drivingRail(v) || !railspawn::isLead(game::modelOf(v)) || !speedControl() ||
        !game::nativeOk(0x5ACC207E04945AEFull) || phase != Phase::Running) return;
    const float actual = ENTITY::GET_ENTITY_SPEED(v);
    if (!std::isfinite(actual)) return;
    if (controlled.valid() && controlled != v) forgetControl();
    if (cruise || automatic) {
        clearService();
        VEHICLE::SET_TRAIN_CRUISE_SPEED(v, 0.f);
    }
    controlled = v;
    const float next = vehicleInput::trainSpeed(actual, lt, rt, elapsed, limitMode != 0);
    VEHICLE::SET_TRAIN_SPEED(v, reverse ? -next : next);
}

void tick(double now) {
    alertTick(now);
    if (controlled.valid()) {
        const Vehicle v = cab(false);
        if (v != controlled) forgetControl();
        else {
            if (automatic) stationTick(v, now);
            if (cruise && phase == Phase::Running && now >= nextCruise && !spooner::active()) {
                nextCruise = now + .5;
                const float actual = ENTITY::GET_ENTITY_SPEED(v);
                if (!std::isfinite(actual) || !doorsReady(v)) {
                    clearService();
                    brake(v);
                    util::notify("Cruise stopped. Check speed and carriage doors.");
                } else if (std::fabs(actual) >= stationary && std::fabs(std::fabs(actual) - std::fabs(speed())) > .5f) {
                    // Avoid relaunching a stopped train. While moving, correct by
                    // at most 1 m/s per sample even if the cruise native is inert.
                    const float correction = std::clamp(std::fabs(speed()) - std::fabs(actual), -1.f, 1.f);
                    VEHICLE::SET_TRAIN_SPEED(v, std::copysign(std::fabs(actual) + correction, speed()));
                    VEHICLE::SET_TRAIN_CRUISE_SPEED(v, speed());
                }
            }
        }
    }
    if (exitRequested) passengerTick();
    if (ui::isOpen() && (ui::currentMenu() == carriagePage || ui::currentMenu() == picker) && now >= nextRefresh) {
        nextRefresh = now + .5;
        if (passengerRail() != ride || carriages() != rows) ui::refresh();
    }
}

void reset() {
    for (auto& point : alerts) point = {};
    nextAlert = lastInput = nextCruise = 0;
    if (controlled.valid() && cab(false) == controlled) {
        if (cruise || automatic) brake(controlled);
        if (headlights && game::nativeOk(0x6AD351829D60F5F1ull)) VEHICLE::SET_VEHICLE_LIGHTS(controlled, 0);
    }
    forgetControl();
    exitRide = ride = chosen = {};
    rows.clear();
    choice = scope = platform = 0;
    doorScope = entireTrain;
    exitRequested = exitAtOrigin = doors = false;
    stations = resume = true;
    dwell = 15;
    targetSpeed = 25;
    limitMode = 0;
    if (driverPage >= 0) speedRange(driverPage);
}
}  // namespace railway
