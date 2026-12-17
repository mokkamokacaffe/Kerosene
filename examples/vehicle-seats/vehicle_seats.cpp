// Standalone prototype for #234. Uses the public addon ABI and ViceHook SDK.
#define NOMINMAX
#include "kerosene_addon.h"
#include "targeting.h"
#include <cmath>
#include <cstdio>

namespace {
using namespace targeting;
int rangeIndex, metroSide;
bool snap;
Vehicle preview, railRide;
double previewIn, scanIn;
bool pageVisible;
unsigned marker;

constexpr int maxSeats = 64;  // bound the menu and reject implausible native results before adding one
enum class State { Hidden, Free, Occupied, Current };
struct Row {
    int index;
    KeroItem item;
    State state;
};
struct Ride {
    Ped player;
    Vehicle vehicle;
    int count = 0;
};
struct Handoff {
    Ride ride;
    Ped driver;
    double remaining = 0;
    bool clearing = false;
    bool shifted = false;
};
struct Request {
    Ped player;
    Vehicle vehicle;
    int seat = 0;
    double remaining = 0;
};

const KeroseneApiV1* host;
Row rows[maxSeats];
KeroItem nextButton, message;
KeroMenu seats;
int allocated;
Ride displayed;
Request pending;
struct Passenger {
    Ride ride;
    int seat = 0;
    int corrections = 0;
    double checkIn = 0;
};
Passenger passengerHold;
Handoff handoff;
double refreshIn;
bool freeAim, camera, project, checkExit;

void trace(const char* text) { host->log(host->context, KEROSENE_LOG_INFO, text); }

void report(const char* line) {
    host->log(host->context, KEROSENE_LOG_INFO, line);
    host->notify(host->context, line);
}

void reportSeat(const char* text, int seat) {
    char line[96];
    std::snprintf(line, sizeof line, "%s %d", text, seat + 2);
    report(line);
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
bool alive(Entity e) { return exists(e) && !ENTITY::IS_ENTITY_DEAD(e); }
bool exiting(Ped p, Vehicle v) { return checkExit && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v); }

// Like game::dirFrom. The addon cannot read the host's learned camera units. Where both
// units are plausible, use a projected point to confirm the direction before casting.
Vector3 ahead(Vector3 from, Vector3 r, float unit, float distance) {
    const float pitch = r.x * unit, yaw = r.z * unit;
    const float horizontal = distance * std::cos(pitch);
    return {from.x - horizontal * std::sin(yaw), from.y + horizontal * std::cos(yaw),
            from.z + distance * std::sin(pitch)};
}

bool centered(Vector3 point) {
    alignas(16) float x[4]{}, y[4]{};
    return project && GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(point, reinterpret_cast<Any>(x), reinterpret_cast<Any>(y))
        && std::fabs(x[0] - 0.5f) < 0.005f && std::fabs(y[0] - 0.5f) < 0.005f;
}

Entity underCrosshair(Ped p, float rangeMeters) {
    // A positive free-aim hit on a person or object also ends the search. Never pick a nearby car.
    Entity e{};
    if (freeAim && PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(PLAYER::GET_PLAYER_INDEX(), reinterpret_cast<Any>(&e)))
        return e;
    if (!camera || !CAM::IS_GAMEPLAY_CAM_RENDERING()) return {};
    const Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD(), r = CAM::GET_GAMEPLAY_CAM_ROT(2);
    if (!std::isfinite(r.x) || !std::isfinite(r.z)) return {};
    float unit = 0.01745329252f;
    if (std::fabs(r.x) <= 3.2f && std::fabs(r.z) <= 6.4f && (r.x != 0 || r.z != 0)) {
        // Use a nearby point for projection even when the end of the ray is far beyond the draw distance.
        const bool deg = centered(ahead(from, r, unit, 20.f));
        const bool rad = centered(ahead(from, r, 1.f, 20.f));
        if (deg == rad) return {};
        if (rad) unit = 1.f;
    }
    const Vector3 to = ahead(from, r, unit, rangeMeters);
    // Same first-hit probe as src/sandbox.cpp. Include the world and props so walls block selection.
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, p, 7);
    alignas(16) uint64_t hit[2]{}, end[2]{}, normal[2]{}, entity[2]{};
    const auto status = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, entity, FALSE);
    if (status != 2 || !(hit[0] & 0xff)) return {};
    return {entity[0], entity[1]};
}

int capacity(Vehicle v) {
    const int n = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v);
    if (n <= 0 && rail(v) && nativeExists(0x00C5E83C65A878C9ull)) {
        const int seats = vh::invoke<int>(0x00C5E83C65A878C9ull, model(v));
        if (seats > 0 && seats <= maxSeats) return seats;
    }
    return n >= 0 && n < maxSeats ? n + 1 : 0;
}

bool aboard(Ped p, Vehicle v) {
    return (nativeExists(0x86DCF03D57F755E2ull) && PED::IS_PED_SITTING_IN_VEHICLE(p, v)) ||
           (nativeExists(0x1231FF17EA610A49ull) && AITRANSPORT::_IS_PED_ON_TRANSPORT_ENTITY(p, v));
}

Vehicle rideOf(Ped p, bool scan = false) {
    const Vehicle normal = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (exists(normal)) return normal;
    // A rider using a metro bench may be attached to transport without a normal car seat.
    if (liveVehicle(railRide) && aboard(p, railRide)) return railRide;
    railRide = {};
    if (scan && scanIn <= 0 && nativeExists(0x6C660BB25792A0F9ull)) {
        scanIn = 0.5;
        if (nativeExists(0x75A99B7EA928EC77ull)) {
            const Vehicle attached = ENTITY::GET_ENTITY_ATTACHED_TO(p);
            if (liveVehicle(attached) && rail(attached) && aboard(p, attached)) {
                railRide = attached;
                return railRide;
            }
        }
        const Vector3 here = pos(p);
        nearby(p, [&](Vehicle v) {
            if (distance(here, pos(v)) > 35.f || !rail(v) || !aboard(p, v)) return false;
            railRide = v;
            return true;
        });
    }
    return railRide;
}

Ride currentRide() {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p)) return {};
    const Vehicle v = rideOf(p, true);
    if (!alive(v) || exiting(p, v)) return {};
    return {p, v, capacity(v)};
}

Ped occupantOf(Vehicle v, int seat) {
    Ped result = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
    if (!result.valid() && nativeExists(0xE5C12AEA0013B4F5ull) && rail(v))
        result = AITRANSPORT::_GET_PED_IN_TRANSPORT_SEAT(v, seat);
    return result;
}

// Menu row 0 is script seat -1 (driver). An empty seat can still be reserved.
State stateOf(const Ride& r, int index) {
    const Ped occupant = occupantOf(r.vehicle, index - 1);
    if (occupant == r.player) return State::Current;
    if (occupant.valid() || !VEHICLE::IS_VEHICLE_SEAT_FREE(r.vehicle, index - 1)) return State::Occupied;
    if (rail(r.vehicle) && nativeExists(0xC2F89CE1D1D1F9FDull) &&
        AITRANSPORT::_IS_TRANSPORT_SEAT_OCCUPIED(r.vehicle, index - 1)) return State::Occupied;
    return State::Free;
}

void watchPassenger(double dt) {
    auto& hold = passengerHold;
    if (!hold.ride.vehicle.valid() || pending.vehicle.valid()) return;
    hold.checkIn -= dt;
    if (hold.checkIn > 0) return;
    hold.checkIn = 0.15;
    const Ride& r = hold.ride;
    if (PLAYER::PLAYER_PED_ID() != r.player || !alive(r.player) || !alive(r.vehicle) ||
        exiting(r.player, r.vehicle) || rideOf(r.player) != r.vehicle || capacity(r.vehicle) != r.count) {
        hold = {};
        return;
    }
    if (occupantOf(r.vehicle, hold.seat) == r.player) return;
    // Correct a shuffle into the driver seat only. Never displace another passenger or fight exit tasks.
    if (occupantOf(r.vehicle, -1) != r.player || stateOf(r, hold.seat + 1) != State::Free) {
        hold = {};
        return;
    }
    if (hold.corrections >= 2) {
        hold = {};
        return report("Game keeps moving you. Passenger hold released.");
    }
    ++hold.corrections;
    trace("SEAT SHUFFLE restoring requested passenger seat");
    pending = {r.player, r.vehicle, hold.seat, 1.0};
    PED::SET_PED_INTO_VEHICLE(r.player, r.vehicle, hold.seat);
}

void verifyMove(double dt) {
    if (!pending.vehicle.valid()) return;
    const Request q = pending;
    pending.remaining -= dt;
    if (q.player != PLAYER::PLAYER_PED_ID() || !alive(q.player) || !alive(q.vehicle)) {
        report("Seat change cancelled. Player or vehicle changed.");
    } else if ((rideOf(q.player) == q.vehicle || (rail(q.vehicle) && aboard(q.player, q.vehicle))) &&
               occupantOf(q.vehicle, q.seat) == q.player) {
        if (rail(q.vehicle)) railRide = q.vehicle;
        reportSeat("Now in seat", q.seat);
    } else if (q.seat >= 0 && rideOf(q.player) == q.vehicle && occupantOf(q.vehicle, -1) == q.player) {
        // Some vehicles shuffle immediately, before the first confirmation tick.
        trace("SEAT SHUFFLE skipped passenger confirmation");
    } else if (pending.remaining > 0) return;
    else reportSeat("Could not confirm seat", q.seat);
    pending = {};
    refreshIn = 0;
}

bool stopped(Vehicle v);

void move(const Ride& ride, int index) {
    if (!index && rail(ride.vehicle) && !stopped(ride.vehicle)) return report("Wait for the train to stop");
    if (pending.vehicle.valid()) return;
    if (stateOf(ride, index) != State::Free) return report("That seat is unavailable");
    passengerHold = {};
    if (index > 0) passengerHold = {ride, index - 1};
    pending = {ride.player, ride.vehicle, index - 1, 1.0};
    PED::SET_PED_INTO_VEHICLE(ride.player, ride.vehicle, index - 1);
    verifyMove(0);  // subsequent ticks only read the result, never repeat a move
}

Vehicle target(Ped p) {
    const Band band = bands[rangeIndex];
    if (snap) return nearest(p, band);
    Entity v = underCrosshair(p, band.high);
    if (exists(v) && v != p && nativeExists(0xD225B15A307E896Eull) && ENTITY::IS_ENTITY_A_PED(v))
        v = PED::GET_VEHICLE_PED_IS_USING(v, FALSE);
    return liveVehicle(v) && band.contains(distance(pos(p), pos(v))) ? v : Vehicle{};
}

void logState(const char* stage, Ped p, Vehicle v) {
    char line[256];
    if (!liveVehicle(v)) {
        std::snprintf(line, sizeof line, "SEAT #%u %s no vehicle mode=%s band=%d", marker, stage,
                      snap ? "nearest" : "aim", rangeIndex);
    } else {
        const int seat = nativeExists(0xDDD5FF1AB18934A8ull) ? PED::GET_SEAT_PED_IS_USING(p) : -99;
        const int raw = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v);
        const Ped driver = occupantOf(v, -1);
        const int seated = nativeExists(0x86DCF03D57F755E2ull) ? int(PED::IS_PED_SITTING_IN_VEHICLE(p,v) != FALSE) : -1;
        const int transport = nativeExists(0x1231FF17EA610A49ull) ? int(AITRANSPORT::_IS_PED_ON_TRANSPORT_ENTITY(p,v) != FALSE) : -1;
        std::snprintf(line, sizeof line,
            "SEAT #%u %s model=%016llX rail=%d normal=%d aboard=%d sitting=%d transport=%d rawPassengers=%d total=%d seat=%d driver=%s free=%d dist=%.2fm",
            marker, stage, static_cast<unsigned long long>(model(v)), int(rail(v)),
            int(PED::GET_VEHICLE_PED_IS_USING(p, FALSE) == v), int(seated > 0 || transport > 0), seated, transport, raw, capacity(v), seat,
            driver == p ? "self" : driver.valid() ? "other" : "none", int(VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1)),
            distance(pos(p), pos(v)));
    }
    trace(line);
}

void KEROSENE_CALL mark(void*) {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p)) return;
    ++marker;
    scanIn = 0;
    Vehicle v = rideOf(p, true);
    if (!v.valid()) v = target(p);
    logState("OBSERVE", p, v);
    if (!v.valid() || !rail(v)) {
        // A nearby train is evidence for the log only. Proximity alone never makes it your ride.
        const Vector3 here = pos(p);
        nearby(p, [&](Vehicle e) {
            if (!rail(e) || distance(here, pos(e)) > 35.f) return false;
            logState("NEARBY_RAIL", p, e);
            return true;
        });
    }
    char line[48];
    std::snprintf(line, sizeof line, "Seat marker SEAT #%u", marker);
    host->notify(host->context, line);
}

int firstPassenger(const Ride& r) {
    for (int i = 1; i < r.count; ++i)
        if (stateOf(r, i) == State::Free) return i;
    return -1;
}

bool npc(Ped p) {
    return nativeExists(0x73934974EDACB3CBull) && nativeExists(0xD225B15A307E896Eull) &&
           alive(p) && ENTITY::IS_ENTITY_A_PED(p) && !PED::IS_PED_A_PLAYER(p);
}

void cancelHandoff(const char* reason) {
    handoff = {};
    report(reason);
}

void clearDriver() {
    if (!nativeExists(0x834CDF67555CB075ull)) return cancelHandoff("Cannot clear the driver seat on this build");
    // Same immediate exit as src/vehicles.cpp. The seat may not be released until a later frame.
    handoff.clearing = true;
    handoff.remaining = 1.5;
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(handoff.driver, FALSE, FALSE);
}

bool stopped(Vehicle v) {
    return nativeExists(0x5ACC207E04945AEFull) && std::fabs(ENTITY::GET_ENTITY_SPEED(v)) < 0.1f;
}

bool moveRailDriver(const Ride& r, Ped driver) {
    if (!metroSide || !rail(r.vehicle) || !stopped(r.vehicle) ||
        !nativeExists(0x4F1ED7B7E7660CD7ull) || !nativeExists(0x53E25C7ADC65CCAEull)) return false;
    const Vector3 center = pos(r.vehicle), npcPos = pos(driver);
    const float side = metroSide == 1 ? -3.f : 3.f;
    const Vector3 offset = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(r.vehicle, {side, 0, 0});
    const float delta = distance(offset, center);
    if (!(delta > 2.9f && delta < 3.1f && distance(npcPos, center) < 25.f)) return false;
    const Vector3 to{npcPos.x + offset.x - center.x, npcPos.y + offset.y - center.y, npcPos.z};
    handoff.shifted = true;
    handoff.remaining = 1.5;
    trace(side < 0 ? "SEAT RAIL_SHIFT left 3m" : "SEAT RAIL_SHIFT right 3m");
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(driver, to, FALSE, FALSE, FALSE, -1.f);
    return true;
}

bool driving(Ped driver, Vehicle v) {
    return PED::GET_VEHICLE_PED_IS_USING(driver, FALSE) == v || (rail(v) && aboard(driver, v));
}

void advanceHandoff(double dt) {
    if (!handoff.driver.valid()) return;
    const Ride r = handoff.ride;
    if (PLAYER::PLAYER_PED_ID() != r.player || !alive(r.player) || !alive(r.vehicle) ||
        exists(rideOf(r.player)) || !bands[rangeIndex].contains(distance(pos(r.player), pos(r.vehicle))) ||
        capacity(r.vehicle) != r.count || (rail(r.vehicle) && !stopped(r.vehicle)))
        return cancelHandoff("Driver change cancelled. Player or vehicle changed.");
    const Ped occupant = occupantOf(r.vehicle, -1);
    if (!occupant.valid() && stateOf(r, 0) == State::Free) {
        handoff = {};
        return move(r, 0);
    }
    if (occupant.valid() && occupant != handoff.driver)
        return cancelHandoff("A different driver took the seat");
    handoff.remaining -= dt;
    if (handoff.remaining > 0) return;
    // Only the original NPC, still driving this vehicle, can receive the fallback exit.
    if (occupant == handoff.driver && npc(occupant) && driving(occupant, r.vehicle)) {
        if (!handoff.clearing) return clearDriver();
        if (!handoff.shifted && moveRailDriver(r, occupant)) return;
    }
    logState("HANDOFF_FAILED", r.player, r.vehicle);
    cancelHandoff("The driver seat did not become free");
}

void enter(bool passenger) {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p) || pending.vehicle.valid() || handoff.driver.valid()) return;
    if (!nativeExists(0x6C660BB25792A0F9ull)) return report("Targeting unavailable");
    if (exists(rideOf(p, true))) return report("Exit first or use Switch Seat");
    const Vehicle v = target(p);
    if (!v.valid()) return report(snap ? "No nearby vehicle in this band" : "Aim at a vehicle in this band");
    if (preview.valid() && preview != v) return report("Target changed. Check the marker.");
    const Ride ride{p, v, capacity(v)};
    ++marker;
    logState(passenger ? "PASSENGER" : "DRIVER", p, v);
    if (!ride.count) return report("Vehicle seat count unavailable");
    if (passenger) {
        if (rail(v) && ride.count == 1) return report("Rail car reports no passenger slots. Log a seat marker.");
        const int seat = firstPassenger(ride);
        if (seat < 0) return report("No free passenger seat");
        return move(ride, seat);
    }
    if (rail(v) && !stopped(v)) return report("Wait for the train to stop");
    const Ped driver = occupantOf(v, -1);
    if (!driver.valid()) return move(ride, 0);
    if (driver == p || !npc(driver) || !driving(driver, v))
        return report("Cannot move this driver");
    const int seat = firstPassenger(ride);
    handoff = {ride, driver, 0.75, false};
    if (seat < 0) clearDriver();
    else PED::SET_PED_INTO_VEHICLE(driver, v, seat - 1);
}

void KEROSENE_CALL drive(void*) { enter(false); }
void KEROSENE_CALL rideAlong(void*) { enter(true); }

void resetTarget() {
    preview = {};
    previewIn = 0;
    handoff = {};
}
void KEROSENE_CALL setMode(void*, int32_t value) { snap = value != 0; resetTarget(); }
void KEROSENE_CALL setRange(void*, int32_t value) {
    if (value >= 0 && value < 3) rangeIndex = value;
    resetTarget();
}
void KEROSENE_CALL setSide(void*, int32_t value) { metroSide = value; resetTarget(); }
void stopHolding() { passengerHold = {}; handoff = {}; }
void KEROSENE_CALL release(void*) { stopHolding(); report("Seat hold released"); }
void KEROSENE_CALL effectsOff(void*, const KeroEventV1*) { stopHolding(); pending = {}; }

// The 1.1 API exposes page drawing, not row focus. Keep probes out of the drawing callback.
void KEROSENE_CALL aimDot(void*, char* out, uint32_t size) {
    const uint32_t state = host->get_state(host->context);
    if (!(state & KEROSENE_STATE_MENU_OPEN) || (state & KEROSENE_STATE_CLEAN_MODE)) return;
    if (liveVehicle(displayed.vehicle)) {
        std::snprintf(out, size, "%s", rail(displayed.vehicle) ? "Rail" : "Seated");
        return;
    }
    pageVisible = true;
    if (!snap) {
        drawRect(0.4975f, 0.4955f, 0.005f, 0.009f, 0x101015EFu);
        drawRect(0.4985f, 0.4973f, 0.003f, 0.0054f, 0xFFFFFFFFu);
    }
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p) || !liveVehicle(preview)) { std::snprintf(out, size, "No target"); return; }
    const float d = distance(pos(p), pos(preview));
    if (!bands[rangeIndex].contains(d)) { std::snprintf(out, size, "Out of range"); return; }
    const bool shown = project && highlight(preview, snap);
    std::snprintf(out, size, "%.3f mi%s", d / metersPerMile, shown ? "" : " (off screen)");
}

void KEROSENE_CALL switchSeat(void* user) {
    if (handoff.driver.valid()) return;
    const Ride r = currentRide();
    if (!r.count || r.player != displayed.player || r.vehicle != displayed.vehicle || r.count != displayed.count)
        return report("Vehicle changed. Check the seat list.");
    int current = -1;
    for (int i = 0; i < r.count; ++i)
        if (occupantOf(r.vehicle, i - 1) == r.player) { current = i; break; }
    if (current < 0 && !rail(r.vehicle)) return report("Wait until you are seated");
    // A transport bench may have no car-seat index. Only offer verified passenger slots in that case.
    if (current < 0) {
        const int seat = user ? static_cast<Row*>(user)->index : firstPassenger(r);
        if (seat <= 0 || seat >= r.count) return report("No confirmed rail passenger seat");
        return move(r, seat);
    }
    if (user) {
        const int i = static_cast<Row*>(user)->index;
        if (i == current) return reportSeat("Already in seat", i - 1);
        if (i >= 0 && i < r.count) move(r, i);
        return;
    }
    for (int step = 1; step < r.count; ++step) {
        const int i = (current + step) % r.count;
        if (stateOf(r, i) == State::Free) return move(r, i);
    }
    report("No other seat is free");
}

void update(Row& row, State state) {
    if (row.state == state) return;
    void* c = host->context;
    row.state = state;
    host->item_set_visible(c, row.item, state != State::Hidden);
    if (state == State::Hidden) return;
    const char* names[] = {" - Driver", " - Front passenger", " - Rear left", " - Rear right"};
    const char* suffix = state == State::Current ? "  [You]" : state == State::Occupied ? "  [Occupied]" : "";
    char label[80];
    std::snprintf(label, sizeof label, "Seat %d%s%s", row.index + 1, row.index < 4 ? names[row.index] : "", suffix);
    host->item_set_label(c, row.item, label);
    host->item_set_badge(c, row.item, state == State::Occupied ? KEROSENE_BADGE_NA : KEROSENE_BADGE_NONE);
}

void KEROSENE_CALL tick(void*, double dt) {
    verifyMove(dt);
    advanceHandoff(dt);
    watchPassenger(dt);
    scanIn -= dt;
    previewIn -= dt;
    if (!pageVisible || displayed.vehicle.valid()) { preview = {}; previewIn = 0; }
    else if (previewIn <= 0) {
        previewIn = 0.15;
        const Ped p = PLAYER::PLAYER_PED_ID();
        preview = alive(p) && !exists(rideOf(p)) ? target(p) : Vehicle{};
    }
    pageVisible = false;
    void* c = host->context;
    if (!(host->get_state(c) & KEROSENE_STATE_MENU_OPEN)) { refreshIn = 0; return; }
    refreshIn -= dt;
    if (refreshIn > 0) return;
    refreshIn = 0.2;
    const Ride r = currentRide();
    if (r.vehicle != displayed.vehicle || r.count != displayed.count || r.player != displayed.player) {
        host->item_set_visible(c, nextButton, r.count != 0);
        const bool train = r.vehicle.valid() && rail(r.vehicle);
        host->item_set_visible(c, message, r.count == 0 || train);
        if (train && r.count) host->item_set_label(c, message, "Rail transport - reported seats only");
        if (!r.count) host->item_set_label(c, message, r.vehicle.valid() ? "Seat count unavailable" : "Get in a vehicle");
        // Allocate new rows only for larger vehicles. A lower page limit still allows cycling through all seats.
        while (allocated < r.count) {
            Row& row = rows[allocated];
            const auto item = host->add_action(c, seats, "Seat", "Move to this seat. Layouts vary by model.", switchSeat, &row);
            if (!item) break;
            row = {allocated, item, State::Hidden};
            ++allocated;
        }
    }
    for (int i = 0; i < allocated && (i < r.count || i < displayed.count); ++i)
        update(rows[i], i < r.count ? stateOf(r, i) : State::Hidden);
    displayed = r;
}

bool supported() {
    return nativeExists(0x6471F11FF69D8A77ull) && nativeExists(0xD1F0E9882BD42914ull) &&
           nativeExists(0x18AFB44582A4E077ull) && nativeExists(0xA03313B33C26950Bull) &&
           nativeExists(0xE5D157829F6B52FEull) && nativeExists(0xEA19D1F9563AA0E3ull) &&
           nativeExists(0x8F49AC9944BF22DDull) && nativeExists(0x355B131B1FAD3E4Eull) &&
           nativeExists(0x61E3F9C208A4F29Dull);
}
}  // namespace

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    if (!out) return KEROSENE_BAD_ARG;
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 1;
    std::snprintf(out->id, sizeof out->id, "vehicle-seats");
    std::snprintf(out->name, sizeof out->name, "Vehicle Seats");
    std::snprintf(out->version, sizeof out->version, "0.3.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!api || api->abi_major != KEROSENE_ADDON_ABI_MAJOR || !KEROSENE_API_HAS(api, get_state))
        return KEROSENE_UNSUPPORTED_ABI;
    host = api;
    metroSide = 0;
    snap = pageVisible = false;
    rangeIndex = 0;
    previewIn = scanIn = 0;
    preview = railRide = {};
    passengerHold = {};
    displayed = {};
    pending = {};
    handoff = {};
    refreshIn = 0;
    void* c = api->context;
    const KeroMenu page = api->menu_create(c, "Vehicle Seats");
    if (!page) return KEROSENE_ERROR;
    if (!supported())
        return api->add_info(c, page, "Seat controls unavailable", "Check your game build and ViceHook version.",
                             nullptr, nullptr) ? KEROSENE_OK : KEROSENE_ERROR;
    checkExit = nativeExists(0x9FEA8FB799F9C643ull) != FALSE;
    freeAim = nativeExists(0xF47CF152597E83EEull) && nativeExists(0x26A8372BB81C7A4Full);
    camera = nativeExists(0xB7CB1BED799F158Eull) && nativeExists(0xF467A691A6ACDFDFull) &&
             nativeExists(0xA7D6A859FDAD2D4Aull) && nativeExists(0x5CE1AA79C886F927ull) && nativeExists(0xAEF704E212175383ull);
    project = nativeExists(0x3374F13934AF2850ull) != FALSE;
    allocated = 0;
    seats = api->menu_create(c, "Switch Seat");
    if (!seats) return KEROSENE_ERROR;
    const auto button = api->add_action(c, page, "Get in Driver Seat",
        "Move an NPC to a free passenger seat or request exit. Check the red target frame.", drive, nullptr);
    const auto passenger = api->add_action(c, page, "Get in Passenger Seat",
        "Take the first free passenger seat. The driver stays in control.", rideAlong, nullptr);
    if (!button || !passenger || !api->add_link(c, page, "Switch Seat", "Choose a free seat without leaving your vehicle.", seats))
        return KEROSENE_ERROR;
    constexpr const char* modes[] = {"Free Aim", "Nearest"};
    constexpr const char* sides[] = {"Off", "Left 3 m", "Right 3 m"};
    if (!nativeExists(0x6C660BB25792A0F9ull)) {
        api->item_set_badge(c, button, KEROSENE_BADGE_NA);
        api->item_set_badge(c, passenger, KEROSENE_BADGE_NA);
    } else {
        if (!api->add_list(c, page, "Targeting", "Free Aim uses the first hit. Nearest uses the game's nearby list.",
                           modes, 2, 0, setMode, nullptr) ||
            !api->add_list(c, page, "Range", "Close 0-100 m, Medium 100-500 m, Far 500-3000 m. Loaded vehicles only.",
                           bandNames, 3, 0, setRange, nullptr) ||
            !api->add_info(c, page, "Target", "Red frame marks the selected vehicle. Check before entering.", aimDot, nullptr) ||
            !api->add_list(c, page, "Rail Driver Exit", "Stopped train only. If normal exit fails, shift the NPC toward the clear platform side.",
                           sides, 3, 0, setSide, nullptr) ||
            !api->add_action(c, page, "Log Seat Marker", "Snapshot the current ride or target in ViceHook.log.", mark, nullptr))
            return KEROSENE_ERROR;
    }
    if (!api->add_action(c, page, "Release Seat Hold", "Stop passenger correction or cancel an active handoff.", release, nullptr) ||
        !api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, effectsOff, nullptr)) return KEROSENE_ERROR;
    message = api->add_info(c, seats, "Get in a vehicle", "The list follows your current vehicle.", nullptr, nullptr);
    nextButton = api->add_action(c, seats, "Next Available Seat", "Skip occupied seats and wrap around.", switchSeat, nullptr);
    if (!message || !nextButton || api->item_set_visible(c, nextButton, 0) != KEROSENE_OK) return KEROSENE_ERROR;
    return api->register_tick(c, tick, nullptr);
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown() {
    host = nullptr;
    displayed = {};
    pending = {};
    handoff = {};
}
}
