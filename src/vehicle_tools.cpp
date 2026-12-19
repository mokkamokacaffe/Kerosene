// One lifecycle for Vehicle's built-in tools, including Turn Everything Off and unload.
#include "kerosene.h"

namespace vehicleTools {
namespace {
bool continuous;
double nextLog;

void snapshot(bool manual) {
    const Vehicle ride = game::vehicle();
    const Vehicle v = game::exists(ride) ? ride : vseats::currentRail();
    if (!game::exists(v)) {
        if (manual) util::notify("Get in a vehicle first");
        return;
    }
    const auto p = game::coords(v);
    util::log("VEH model=%016llX driver=%d pos=%.2f,%.2f,%.2f speed=%.2fm/s",
              (unsigned long long)game::modelOf(v), game::driverSeat(), p.x, p.y, p.z, ENTITY::GET_ENTITY_SPEED(v));
    if (manual) util::notify("Vehicle details sent to ViceHook.log");
}
}

int diagnostics() {
    const int id = ui::create("Diagnostics", "vehicle_diagnostics");
    const int panels = vdoors::railDiagnostics();
    const int research = railway::researchMenu();
    ui::get(id).noSearch = true;
    ui::get(id).remember = false;
    ui::get(id)
        .link("Railway Research", research, "Inspect plans, saved drafts, track alerts and metro controls.")
        .action("Log Vehicle Information", "Record the current model, position, speed and driver status.", [] { snapshot(true); })
        .action("Log Seat Marker", "Record the current seat, hold and bench activity.", vseats::logMarker)
        .action("Log Door States", "Record door states for this vehicle or every car of the train.", vdoors::logMarker)
        .action("Log Cab Doorway", "Stand beside an AML cab door. Repeat from the same stopped cab with doors closed and open.", railPassage::logCabDoorway)
        .link("Rail Door Panels", panels, "Test and assign individual panels on the selected stopped carriage.")
        .action("Log Window States", "Record the glass readings without moving a window.", vwindows::logMarker)
        .action("Log Trailer Information", "Record the current hitch and trailer.", trailers::logMarker)
        .action("Log Train Composition", "Record each carriage the game reports for this train.", railway::logMarker)
        .action("Log Spawned Train", "Record the selected train, carriage order, spacing and track readings.", railtrial::marker)
        .action("Log Railway Motion", "Record current speed and automatic driving state.", railway::logMotion)
        .toggle("Continuous Logging", &continuous, "Write a vehicle sample every two seconds while aboard. Ends on reset or unload.",
                [] { nextLog = 0; }).noSave();
    return id;
}

void tick(double now) {
    vengine::tick();
    vseats::tick();
    vwindows::tick();
    trailers::tick(now);
    railspawn::tick();
    railway::tick(now);
    vdoors::tick();
    railPassage::tick(util::now());
    vfinish::tick();
    if (continuous && now >= nextLog) {
        nextLog = now + 2.;
        snapshot(false);
    }
}

void reset() {
    continuous = false;
    railway::reset();
    vfinish::reset();
    railspawn::reset();
    vdoors::reset();
    railPassage::reset();
    vseats::reset();
    vengine::reset();
    vwindows::reset();
    trailers::reset();
}
}  // namespace vehicleTools
