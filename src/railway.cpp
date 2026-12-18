// Vehicle > Trains & Railway. Keep a real carriage reference across UI rebuilds.
// Driver commands are tied to the occupied cab. A selected car is never a driving authority.
#include "kerosene.h"

#include <algorithm>
#include <cmath>

namespace railway {
namespace {
constexpr int maxCars = 32;
constexpr float mph = 0.44704f;
constexpr float stationary = .15f;
int carriagePage = -1, driverPage = -1, passengerPage = -1;
int choice, scope;
Vehicle ride, chosen;
std::vector<Vehicle> rows;
double nextRefresh;
int targetSpeed = 25, headlights, dwell = 15, platform;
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

static Vehicle front(Vehicle v) {
    if (!train(v)) return {};
    if (game::nativeOk(0x5E32AF5A98E5F836ull)) {
        const Vehicle lead = VEHICLE::_GET_TRAIN_CAR(v);
        if (train(lead)) return lead;
    }
    return v;
}

bool stopped(Vehicle v) {
    if (!train(v) || !game::nativeOk(0x5ACC207E04945AEFull)) return false;
    const float s = ENTITY::GET_ENTITY_SPEED(v);
    return std::isfinite(s) && std::fabs(s) < stationary;
}

namespace {
bool contains(const std::vector<Vehicle>& list, Vehicle v) {
    return std::find(list.begin(), list.end(), v) != list.end();
}

std::vector<Vehicle> collect(Vehicle aboard) {
    if (!train(aboard)) return {};
    std::vector<Vehicle> list{aboard};
    const Vehicle lead = front(aboard);
    if (lead != aboard && lead.valid()) list.push_back(lead);
    if (lead.valid() && game::nativeOk(0xB3246CD32F04F6C5ull)) {
        for (int i = 0; i < maxCars && list.size() < maxCars; ++i) {
            const Vehicle v = VEHICLE::GET_TRAIN_CARRIAGE(lead, i);
            if (!train(v)) break;
            if (!contains(list, v)) list.push_back(v);
        }
    }
    return list;
}

void bind(Vehicle aboard) {
    if (ride == aboard) return;
    chosen = ride = aboard;
    choice = scope = 0;
    rows.clear();
}

void rebuildCarriages(ui::Menu& m) {
    bind(vseats::currentRail());
    rows = collect(ride);
    if (rows.empty()) {
        m.info("Board a train first", "Use Passenger Management or take the driver seat.");
        return;
    }
    std::vector<std::string> names;
    choice = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i] == chosen) choice = int(i);
        names.push_back(util::fmt("%d / %d", int(i + 1), int(rows.size())) + (i ? "" : " " + i18n::tr("(Yours)")));
    }
    if (!contains(rows, chosen)) {
        // Do not silently redirect a job to a different car at the same index.
        names.emplace_back(i18n::tr("Select again"));
        choice = int(rows.size());
        scope = 0;
    }
    m.list("Selected Carriage", &choice, names, "Your carriage is first. Choose a car to edit.", [] {
        chosen = choice >= 0 && size_t(choice) < rows.size() ? rows[choice] : Vehicle{};
    }).noSave()
     .list("Apply Changes To", &scope, {"Selected", "All Compatible Carriages", "Entire Train"},
           "Selected by default. All Compatible skips the locomotive. Each part must be supported on its destination.").noSave();
}

Vehicle cab(bool warn = true) {
    const Vehicle v = vseats::currentRail();
    if (v.valid() && game::vehicle() == v && VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == game::me()) return v;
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

void forgetControl() {
    clearService();
    controlled = {};
    reverse = false;
    headlights = 0;
}

void takeControls() {
    Vehicle v = vseats::currentRail();
    if (!v.valid()) v = vseats::railTarget();
    v = front(v);
    if (!v.valid()) return util::notify("Aim at a train or board one first");
    vseats::takeDriver(v);
}

void stop() {
    const Vehicle v = cab();
    if (!v.valid()) return;
    clearService();
    if (game::nativeOk(0x169486C3FEFDE14Dull)) VEHICLE::SET_TRAIN_CRUISE_SPEED(v, 0.f);
    vseats::railStop();  // one speed request, followed by the same ten-second trace as the addon
}

void setMotion(int change) {
    const Vehicle v = cab();
    if (!v.valid()) return;
    if (!speedControl()) return util::notify("Train speed control unavailable");
    if (phase != Phase::Running) return util::notify("Finish the station stop or switch off automatic driving");
    controlled = v;
    if (change) {
        const float actual = ENTITY::GET_ENTITY_SPEED(v);
        if (!std::isfinite(actual)) return;
        targetSpeed = std::clamp(int(std::lround(std::min(std::fabs(actual) / mph, 100.f))) + change, 0, 100);
    }
    if (targetSpeed == 0) return stop();
    VEHICLE::SET_TRAIN_SPEED(v, speed());
    if (cruise || automatic) VEHICLE::SET_TRAIN_CRUISE_SPEED(v, speed());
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
    if (phase == Phase::Running) VEHICLE::SET_TRAIN_CRUISE_SPEED(v, speed());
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
    VEHICLE::SET_TRAIN_CRUISE_SPEED(v, speed());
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
    VEHICLE::SET_TRAIN_CRUISE_SPEED(v, speed());
}

void moveCar(int step) {
    const Vehicle v = vseats::currentRail();
    if (!stopped(v)) return util::notify("Board a stopped train first");
    const auto list = collect(front(v));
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
    const int id = ui::create("Driver Controls", "rail_driver");
    ui::Menu& m = ui::get(id);
    m.remember = false;
    m.action("Take Driver Seat", "Use the cab of your train or a targeted train.", takeControls)
     .list("Rail Driver Exit", &vseats::railExitSide(), {"Off", "Left 3 m", "Right 3 m"},
           "Only allow a stopped metro driver to move aside if the chosen platform side is clear.")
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
     .action("Apply Speed", "Set the current speed to the target.", [] { setMotion(0); })
     .action("Accelerate", "Increase current speed by 5 mph.", [] { setMotion(5); })
     .action("Decelerate", "Reduce current speed by 5 mph.", [] { setMotion(-5); })
     .action("Emergency Stop", "Cancel cruise and automatic driving. Sample speed for ten seconds.", stop)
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
     .list("Headlights", &headlights, {"Auto", "Off", "On"}, "Set the cab lighting mode.", [] {
        const Vehicle v = cab();
        if (!v.valid() || !game::nativeOk(0x6AD351829D60F5F1ull)) {
            headlights = 0;
            if (v.valid()) util::notify("Headlight control unavailable");
            return;
        }
        controlled = v;
        VEHICLE::SET_VEHICLE_LIGHTS(v, headlights);
     }).exp();
    return id;
}

int passengerMenu() {
    const int id = ui::create("Passenger Management", "rail_riders");
    ui::get(id)
        .action("Board Train", "Use the target and range chosen in Seats. Wait for a complete stop.",
                [] { vseats::board(vseats::railTarget()); })
        .action("Sit on Available Bench", "Try a verified bench on the selected car or targeted train.", [] {
            const Vehicle v = vseats::currentRail().valid() ? selected() : vseats::railTarget();
            vseats::sitOnBench(v);
        })
        .action("Stand Up", "Leave a verified metro bench.", vseats::standUp)
        .action("Move to Next Carriage", "Try the next carriage on the stopped train.", [] { moveCar(1); })
        .action("Move to Previous Carriage", "Try the previous carriage on the stopped train.", [] { moveCar(-1); })
        .action("Take Driver Seat", "Use the cab of your train or a targeted train.", takeControls)
        .link("Kick Passengers Out", vseats::railKickMenu(), "Choose passengers from your train while stopped.")
        .toggle("Exit at Next Station", &exitRequested, "At a saved station, leave your seat. Walk out from a metro bench.", [] {
            exitRide = vseats::currentRail();
            int side = 0;
            exitAtOrigin = exitRequested && exitRide.valid() && railspawn::station(front(exitRide), side);
            if (exitRequested && (!exitRide.valid() || cab(false).valid())) {
                exitRequested = false;
                util::notify("Board as a passenger first");
            }
        }).noSave();
    return id;
}

int serviceMenu() {
    const int id = ui::create("Railway Automation", "rail_service");
    ui::Menu& m = ui::get(id);
    m.remember = false;
    m.toggle("Automatic Driving", &automatic, "Cruise at the target speed and serve saved station markers. Turn off to stop.", setAutomation)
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

std::vector<Vehicle> orderedCars() { return collect(front(vseats::currentRail())); }
std::vector<Vehicle> carriages() { return collect(vseats::currentRail()); }

Vehicle selected() {
    bind(vseats::currentRail());
    if (!ride.valid() || !chosen.valid()) return {};
    return chosen == ride || contains(collect(ride), chosen) ? chosen : Vehicle{};
}

std::vector<Vehicle> targets() {
    const Vehicle v = selected();
    if (!v.valid()) return {};
    if (scope == 0) return {v};
    auto list = collect(ride);
    if (scope == 1) {
        const Vehicle lead = front(ride);
        list.erase(std::remove(list.begin(), list.end(), lead), list.end());
    }
    return list;
}

void logMarker() {
    const auto cars = carriages();
    if (cars.empty()) return util::notify("Board a train first");
    const Vehicle lead = front(cars.front());
    const Vehicle chosenNow = selected();
    for (size_t i = 0; i < cars.size(); ++i) {
        const Vehicle v = cars[i];
        const Vector3 p = game::coords(v);
        util::log("RAIL car=%d/%d model=%016llX cab=%d selected=%d pos=%.2f,%.2f,%.2f yaw=%.3f",
                  int(i + 1), int(cars.size()), (unsigned long long)game::modelOf(v),
                  v == lead, v == chosenNow, p.x, p.y, p.z, game::heading(v));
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
    const int spawn = railspawn::build();
    driverPage = driverMenu();
    const int paint = vfinish::build();
    const int wheels = vfinish::wheelsMenu();
    const int panels = vdoors::railMenu();
    carriagePage = ui::create("Carriage Management", "rail_carriages");
    ui::get(carriagePage).remember = false;
    ui::get(carriagePage).rebuild = [=](ui::Menu& m) {
        rebuildCarriages(m);
        if (rows.empty()) return;
        m.link("Doors", panels, "Open or close all panels or one calibrated side.")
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
        .link("Spawn Train", spawn, "Plan a placement using recorded track locations. Requires a verified train creator.")
        .link("Train Composition", railspawn::compositionMenu(), "Choose a locomotive and plan the carriage order.")
        .link("Driver Controls", driverPage, "Take the controls, set speed or stop the train.")
        .link("Carriage Management", carriagePage, "Choose a carriage to manage doors, parts or repairs.")
        .link("Passenger Management", passengerPage, "Board a train, change carriages or manage passengers.")
        .link("Railway Automation", automation, "Cruise and stop at saved stations.").exp()
        .link("Saved Trains", railspawn::savedMenu(), "Manage saved train plans.")
        .action("Despawn Train", "Only trains created by this feature can be removed.", railspawn::despawn).na();
    return id;
}

bool targeting() {
    const int menu = ui::currentMenu(), row = ui::selected();
    if (menu == passengerPage && row == 0) return true;  // Board Train always targets a different ride.
    if ((menu == driverPage && row == 0) || (menu == passengerPage && (row == 1 || row == 5)))
        return !vseats::currentRail().valid();  // Sit on Available Bench or Take Driver Seat.
    return false;
}

void tick(double now) {
    if (controlled.valid()) {
        const Vehicle v = cab(false);
        if (v != controlled) forgetControl();
        else if (automatic) stationTick(v, now);
    }
    if (exitRequested) passengerTick();
    if (ui::isOpen() && ui::currentMenu() == carriagePage && now >= nextRefresh) {
        nextRefresh = now + .5;
        if (carriages() != rows) ui::refresh();
    }
}

void reset() {
    if (controlled.valid() && cab(false) == controlled) {
        if (cruise || automatic) brake(controlled);
        if (headlights && game::nativeOk(0x6AD351829D60F5F1ull)) VEHICLE::SET_VEHICLE_LIGHTS(controlled, 0);
    }
    forgetControl();
    exitRide = ride = chosen = {};
    rows.clear();
    choice = scope = platform = 0;
    exitRequested = exitAtOrigin = doors = false;
    stations = resume = true;
    dwell = 15;
    targetSpeed = 25;
}
}  // namespace railway
