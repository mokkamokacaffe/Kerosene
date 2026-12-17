// Standalone prototype for #234. Uses the public addon ABI and ViceHook SDK.
#define NOMINMAX
#include "kerosene_addon.h"
#include "targeting.h"
#include "rail.h"
#include <cmath>
#include <cstdio>

namespace {
using namespace targeting;
int rangeIndex, metroSide;
bool snap, exactBands;
TargetInfo targetInfo;
Band range() { return {exactBands ? bands[rangeIndex].low : 0.f, bands[rangeIndex].high}; }
Vehicle preview, railRide;
double previewIn, scanIn;
bool pageVisible;
unsigned marker;

// The game build's seat lookup supports script indices -1 through 14.
constexpr int maxSeats = 16;
enum class State { Hidden, Free, Occupied, Current };
struct Row {
    int index;
    KeroItem item;
    State state;
    bool uncertain = false;
};
struct Ride {
    Ped player;
    Vehicle vehicle;
    int count = 0;
};
struct Handoff {
    Ride ride;
    Ped driver;
    unsigned id = 0;
    Vehicle source{};
    double remaining = 0;
    bool shifted = false;
    int passenger = -1; // menu index, or -1 for the explicitly requested rail exit
    bool confirmed = false;
};
struct Request {
    Ped player;
    Vehicle vehicle;
    int seat = 0;
    double remaining = 0;
};

const KeroseneApiV1* host;
Row rows[maxSeats];
KeroItem nextButton, message, stopButton;
railtest::Sample motion;
railtest::Boarding boarding;
bool showStop;
KeroMenu seats;
int allocated;
Ride displayed;
Request pending;
struct Passenger {
    Ride ride;
    int seat = 0;
    int corrections = 0;
    double checkIn = 0;
    int missing = 0;
    int previous = -1;
    Ped driver{};
    int rearms = 0;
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

// PCF_PreventAutoShuffleToDriversSeat on 1.0.2.1. See the VISE reference in README.md.
// Keep an existing setting intact, including one owned by another addon.
struct ShuffleGuard {
    static constexpr int flag = 51;
    Ped changed{};

    void release() {
        const Ped p = changed;
        changed = {};
        if (!exists(p) || !PED::GET_PED_CONFIG_FLAG(p, flag)) return;
        PED::SET_PED_CONFIG_FLAG(p, flag, FALSE);
        if (PED::GET_PED_CONFIG_FLAG(p, flag)) trace("SEAT flag 51 restore refused");
    }

    bool enable(Ped p) {
        if (changed != p) release();
        if (!nativeExists(0x376D4AEC811ACEE7ull) || !nativeExists(0x40BE3B9CE6EC01B3ull)) return false;
        if (PED::GET_PED_CONFIG_FLAG(p, flag)) return true;
        PED::SET_PED_CONFIG_FLAG(p, flag, TRUE);
        if (!PED::GET_PED_CONFIG_FLAG(p, flag)) return false;
        changed = p;
        return true;
    }
};
ShuffleGuard playerGuard, driverGuard;

struct DriverCheck {
    Vehicle vehicle;
    Ped driver;
    int passenger = -1;
    unsigned id = 0;
    double remaining = 0;
};
DriverCheck driverCheck;

void releasePassenger() {
    passengerHold = {};
    playerGuard.release();
}

void releaseDriver() {
    handoff = {};
    driverGuard.release();
}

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

Entity underCrosshair(Ped p, float rangeMeters, Vehicle source) {
    // A positive free-aim hit on a person or object also ends the search. Never pick a nearby car.
    Entity e{};
    if (freeAim && PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(PLAYER::GET_PLAYER_INDEX(), reinterpret_cast<Any>(&e)) &&
        e.valid()) {
        targetInfo.source = "free-aim";
        return e;
    }
    targetInfo.source = "camera-unavailable";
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
    // Keep the known short ray even at longer settings. Only advance past an
    // explicitly clear segment. Terrain and props also terminate the search.
    Vector3 start = from;
    for (const Band& segment : bands) {
        if (segment.high > rangeMeters) break;
        const Vector3 to = ahead(from, r, unit, segment.high);
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(start, to, -1, source.valid() ? source : p, 7);
        alignas(16) uint64_t hit[2]{}, end[2]{}, normal[2]{}, entity[2]{};
        const auto status = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, entity, FALSE);
        if (status != 2) { targetInfo.source = "probe-incomplete"; return {}; }
        if (hit[0] & 0xff) {
            targetInfo.source = "ray";
            return {entity[0], entity[1]};
        }
        start = to;
    }
    targetInfo.source = "clear-ray";
    return project ? underDot(p, range(), targetInfo, source) : Vehicle{};
}

int modelCount(Vehicle v) {
    const uint64_t key = model(v);
    return key && nativeExists(0x00C5E83C65A878C9ull) ?
        vh::invoke<int>(0x00C5E83C65A878C9ull, key) : -1;
}

int capacity(Vehicle v) {
    const int n = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v);
    if (n <= 0 && rail(v)) {
        const int seats = modelCount(v);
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
    if (liveVehicle(railRide) && (aboard(p, railRide) || railtest::activityCar(p) == railRide)) return railRide;
    railRide = {};
    if (scan && scanIn <= 0 && nativeExists(0x6C660BB25792A0F9ull)) {
        scanIn = 0.5;
        railRide = railtest::activityCar(p);
        if (railRide.valid()) return railRide;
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

// The game exposes exterior holds in the same numbered list as seats. There
// is no reliable seat-kind field. Remember positions that actually shuffled
// on this vehicle, and keep them out of automatic assignment.
struct Unstable {
    Vehicle vehicle;
    unsigned mask = 0;
};
Unstable unstable;

bool risky(const Ride& r, int index) {
    if (index <= 0 || index >= r.count) return false;
    if (unstable.vehicle == r.vehicle && (unstable.mask & (1u << index))) return true;
    // Two model/position pairs with delayed shuffles in the 1.0.2.1 playtest.
    const auto key = model(r.vehicle);
    if ((key == 0x2F81C06CC0A606B0ull && index == 3) ||
        (key == 0xAFB9906D03F76A66ull && index == 4)) return true;
    const int count = modelCount(r.vehicle);
    return count > 0 && index >= count;
}

int firstPassenger(const Ride& r);
void move(const Ride& ride, int index);

void watchPassenger(double dt) {
    auto& hold = passengerHold;
    if (!hold.ride.vehicle.valid() || pending.vehicle.valid() || handoff.driver.valid() || boarding.point.valid()) return;
    hold.checkIn -= dt;
    if (hold.checkIn > 0) return;
    hold.checkIn = 0.15;
    const Ride& r = hold.ride;
    if (PLAYER::PLAYER_PED_ID() != r.player || !alive(r.player) || !alive(r.vehicle) ||
        exiting(r.player, r.vehicle) || capacity(r.vehicle) != r.count) return releasePassenger();
    const Vehicle current = rideOf(r.player);
    if (current.valid() && current != r.vehicle) return releasePassenger();
    if (current == r.vehicle && occupantOf(r.vehicle, hold.seat) == r.player) {
        hold.missing = 0;
        if (playerGuard.changed == r.player && hold.rearms < 3 &&
            !PED::GET_PED_CONFIG_FLAG(r.player, ShuffleGuard::flag)) {
            ++hold.rearms;
            trace(playerGuard.enable(r.player) ? "SEAT HOLD rearmed flag51" : "SEAT HOLD rearm refused");
        }
        return;
    }
    // Seat transitions can temporarily report no vehicle or a reserved destination.
    // Do not issue a move during the gap or once the player has left.
    if (current != r.vehicle || occupantOf(r.vehicle, -1) != r.player ||
        stateOf(r, hold.seat + 1) != State::Free) {
        if (++hold.missing >= 4) releasePassenger();
        return;
    }
    if (hold.corrections >= 2 || hold.driver.valid()) {
        if (unstable.vehicle != r.vehicle) unstable = {r.vehicle};
        unstable.mask |= 1u << (hold.seat + 1);
        const Ride ride = r;
        int fallback = hold.previous;
        if (fallback <= 0 || fallback >= r.count || risky(r, fallback) || stateOf(r, fallback) != State::Free)
            fallback = hold.driver.valid() ? firstPassenger(r) : -1;
        const bool wasOccupied = hold.driver.valid();
        releasePassenger();
        if (fallback > 0) {
            report(wasOccupied ? "Driver changed. Trying a different passenger seat." :
                                 "Position rejected. Returning to a passenger seat.");
            return move(ride, fallback);
        }
        return report("Game keeps moving you. Passenger hold released.");
    }
    ++hold.corrections;
    hold.missing = 0;
    trace(playerGuard.enable(r.player) ? "SEAT SHUFFLE correction flag51=1" : "SEAT SHUFFLE correction flag51=0");
    pending = {r.player, r.vehicle, hold.seat, 1.0};
    if (nativeExists(0xEE3A097B6582F6EBull))
        TASK::TASK_WARP_PED_INTO_VEHICLE(r.player, r.vehicle, hold.seat);
    else PED::SET_PED_INTO_VEHICLE(r.player, r.vehicle, hold.seat);
}

void verifyMove(double dt) {
    if (!pending.vehicle.valid()) return;
    const Request q = pending;
    pending.remaining -= dt;
    if (q.player != PLAYER::PLAYER_PED_ID() || !alive(q.player) || !alive(q.vehicle)) {
        releasePassenger();
        report("Seat change cancelled. Player or vehicle changed.");
    } else if ((rideOf(q.player) == q.vehicle || (rail(q.vehicle) && aboard(q.player, q.vehicle))) &&
               occupantOf(q.vehicle, q.seat) == q.player) {
        if (rail(q.vehicle)) railRide = q.vehicle;
        reportSeat("Now in seat", q.seat);
    } else if (q.seat >= 0 && rideOf(q.player) == q.vehicle && occupantOf(q.vehicle, -1) == q.player) {
        // Some vehicles shuffle immediately, before the first confirmation tick.
        trace("SEAT SHUFFLE skipped passenger confirmation");
    } else if (pending.remaining > 0) return;
    else {
        releasePassenger();
        reportSeat("Could not confirm seat", q.seat);
    }
    if (q.seat == -1) driverGuard.release();
    pending = {};
    refreshIn = 0;
}

bool stopped(Vehicle v);

void move(const Ride& ride, int index) {
    if (!index && rail(ride.vehicle) && !stopped(ride.vehicle)) return report("Wait for the train to stop");
    if (pending.vehicle.valid()) return;
    if (stateOf(ride, index) != State::Free) return report("That seat is unavailable");
    if (index > 0) {
        const Ped driver = occupantOf(ride.vehicle, -1);
        if (driver.valid() && driver != ride.player && risky(ride, index))
            return report("Unstable position. Keeping the driver in place.");
        passengerHold = {ride, index - 1};
        if (driver != ride.player) passengerHold.driver = driver;
        for (int i = 1; i < ride.count; ++i)
            if (occupantOf(ride.vehicle, i - 1) == ride.player) { passengerHold.previous = i; break; }
        trace(playerGuard.enable(ride.player) ? "SEAT PASSENGER flag51=1" : "SEAT PASSENGER flag51 unavailable");
    } else releasePassenger();
    pending = {ride.player, ride.vehicle, index - 1, 1.0};
    if (index > 0 && risky(ride, index) && nativeExists(0xEE3A097B6582F6EBull))
        TASK::TASK_WARP_PED_INTO_VEHICLE(ride.player, ride.vehicle, index - 1);
    else PED::SET_PED_INTO_VEHICLE(ride.player, ride.vehicle, index - 1);
    verifyMove(0);
}

Vehicle target(Ped p, Vehicle source = {}) {
    targetInfo = {};
    const Band band = range();
    if (snap) return nearest(p, band, targetInfo, source);
    Entity v = underCrosshair(p, band.high, source);
    if (exists(v) && v != p && nativeExists(0xD225B15A307E896Eull) && ENTITY::IS_ENTITY_A_PED(v))
        v = PED::GET_VEHICLE_PED_IS_USING(v, FALSE);
    if (source.valid() && v == source) { targetInfo.source = "current-ride"; return {}; }
    if (!liveVehicle(v)) return {};
    targetInfo.distanceM = distance(pos(p), pos(v));
    if (band.contains(targetInfo.distanceM)) return v;
    targetInfo.source = "out-of-range";
    return {};
}

void logTarget(const char* stage) {
    char line[192];
    const Band band = range();
    std::snprintf(line, sizeof line, "SEAT #%u TARGET %s mode=%s min=%.0f max=%.0f source=%s candidates=%d dist=%.2fm",
        marker, stage, snap ? "nearest" : "aim", band.low, band.high, targetInfo.source,
        targetInfo.candidates, targetInfo.distanceM);
    trace(line);
}

void logState(const char* stage, Ped p, Vehicle v, unsigned id) {
    char line[256];
    if (!liveVehicle(v)) {
        std::snprintf(line, sizeof line, "SEAT #%u %s no vehicle mode=%s band=%d", id, stage,
                      snap ? "nearest" : "aim", rangeIndex);
    } else {
        const int seat = nativeExists(0xDDD5FF1AB18934A8ull) ? PED::GET_SEAT_PED_IS_USING(p) : -99;
        const int raw = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v);
        const Ped driver = occupantOf(v, -1);
        const int seated = nativeExists(0x86DCF03D57F755E2ull) ? int(PED::IS_PED_SITTING_IN_VEHICLE(p,v) != FALSE) : -1;
        const int transport = nativeExists(0x1231FF17EA610A49ull) ? int(AITRANSPORT::_IS_PED_ON_TRANSPORT_ENTITY(p,v) != FALSE) : -1;
        std::snprintf(line, sizeof line,
            "SEAT #%u %s model=%016llX rail=%d normal=%d aboard=%d sitting=%d transport=%d rawPassengers=%d total=%d modelSeats=%d seat=%d driver=%s free=%d dist=%.2fm",
            id, stage, static_cast<unsigned long long>(model(v)), int(rail(v)),
            int(PED::GET_VEHICLE_PED_IS_USING(p, FALSE) == v), int(seated > 0 || transport > 0), seated, transport, raw, capacity(v), modelCount(v), seat,
            driver == p ? "self" : driver.valid() ? "other" : "none", int(VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1)),
            distance(pos(p), pos(v)));
    }
    trace(line);
}

void logActivity(Ped p, Vehicle v) {
    const auto a = railtest::activity(p);
    const Entity attached = nativeExists(0x75A99B7EA928EC77ull) ? ENTITY::GET_ENTITY_ATTACHED_TO(p) : Entity{};
    const bool train = liveVehicle(v) && rail(v);
    char line[224];
    std::snprintf(line, sizeof line,
        "SEAT #%u ACTIVITY scenario=%d task=%d type=%08X point=%d ownerIsCar=%d attachedToCar=%d",
        marker, a.active, a.task, a.type, int(a.point), int(train && a.owner == v), int(train && attached == v));
    trace(line);
    if (train && a.point && a.owner == v && railtest::canBoard()) {
        std::snprintf(line, sizeof line, "SEAT #%u BENCH pointType=%08X userIsPlayer=%d", marker,
            vh::invoke<uint32_t>(railtest::pointType, a.handle),
            int(vh::invoke<Entity>(railtest::pointUser, a.handle) == p));
        trace(line);
    }
    if (train && nativeExists(0xD3651963B68394E5ull)) {
        const Vector3 local = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, pos(p));
        std::snprintf(line, sizeof line, "SEAT #%u RAIL relative=%.2f,%.2f,%.2f",
                      marker, local.x, local.y, local.z);
        trace(line);
    }
}

bool atControls(Ped p, Vehicle v) {
    return liveVehicle(v) && rail(v) && !exiting(p, v) &&
           PED::GET_VEHICLE_PED_IS_USING(p, FALSE) == v && occupantOf(v, -1) == p;
}

void logMotion(const char* stage) {
    char line[128];
    std::snprintf(line, sizeof line, "SEAT #%u MOTION %s t=%.2fs speed=%.2fm/s",
                  motion.id, stage, motion.elapsed, ENTITY::GET_ENTITY_SPEED(motion.vehicle));
    trace(line);
}

void sampleMotion(double dt) {
    if (!motion.vehicle.valid()) return;
    motion.elapsed += dt;
    constexpr double times[] = {0.25, 1.0, 3.0, 6.0, 10.0};
    if (motion.elapsed < times[motion.next]) return;
    if (motion.player != PLAYER::PLAYER_PED_ID() || !alive(motion.player) ||
        !atControls(motion.player, motion.vehicle)) { motion = {}; return; }
    logMotion("SAMPLE");
    if (++motion.next == 5) motion = {};
}

void KEROSENE_CALL railStop(void*) {
    const Ped p = PLAYER::PLAYER_PED_ID();
    const Vehicle v = displayed.vehicle;
    if (p != displayed.player || !alive(p) || !atControls(p, v)) return report("Check the rail driver seat");
    if (!nativeExists(0x0833504420459440ull) || !nativeExists(0x5ACC207E04945AEFull))
        return report("Train speed control unavailable");
    motion = {v, p, ++marker};
    logMotion("BEFORE_STOP");
    // A single rail speed request. Do not freeze the train or overwrite its AI cruise setting.
    VEHICLE::SET_TRAIN_SPEED(v, 0.f);
    report("Rail stop requested. Sampling for 10 seconds.");
}

void KEROSENE_CALL mark(void*) {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p)) return;
    ++marker;
    scanIn = 0;
    Vehicle v = rideOf(p, true);
    if (!v.valid()) {
        v = target(p);
        logTarget("OBSERVE");
    }
    logState("OBSERVE", p, v, marker);
    if (passengerHold.ride.player == p && passengerHold.ride.vehicle == v) {
        const int flag = nativeExists(0x376D4AEC811ACEE7ull) ?
            int(PED::GET_PED_CONFIG_FLAG(p, ShuffleGuard::flag) != FALSE) : -1;
        char status[96];
        std::snprintf(status, sizeof status, "SEAT #%u HOLD expected=%d corrections=%d flag51=%d",
                      marker, passengerHold.seat + 2, passengerHold.corrections, flag);
        trace(status);
    }
    if (!v.valid() || !rail(v)) {
        // A nearby train is evidence for the log only. Proximity alone never makes it your ride.
        const Vector3 here = pos(p);
        nearby(p, [&](Vehicle e) {
            if (!rail(e) || distance(here, pos(e)) > 35.f) return false;
            logState("NEARBY_RAIL", p, e, marker);
            if (!v.valid()) v = e;
            return true;
        });
    }
    logActivity(p, v);
    if (atControls(p, v) && nativeExists(0x5ACC207E04945AEFull)) {
        motion = {v, p, marker};
        logMotion("OBSERVE");
    }
    char line[48];
    std::snprintf(line, sizeof line, "Seat marker SEAT #%u", marker);
    host->notify(host->context, line);
}

int firstPassenger(const Ride& r) {
    for (int i = 1; i < r.count; ++i)
        if (stateOf(r, i) == State::Free && !risky(r, i)) return i;
    return -1;
}

bool npc(Ped p) {
    return nativeExists(0x73934974EDACB3CBull) && nativeExists(0xD225B15A307E896Eull) &&
           alive(p) && ENTITY::IS_ENTITY_A_PED(p) && !PED::IS_PED_A_PLAYER(p);
}

void cancelHandoff(const char* reason) {
    releaseDriver();
    report(reason);
}

void clearRailDriver() {
    if (!nativeExists(0x834CDF67555CB075ull)) return cancelHandoff("Cannot clear the driver seat on this build");
    // Same immediate exit as src/vehicles.cpp. The seat may not be released until a later frame.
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

void checkDriver(double dt) {
    if (!driverCheck.vehicle.valid()) return;
    driverCheck.remaining -= dt;
    if (driverCheck.remaining > 0) return;
    const auto check = driverCheck;
    driverCheck = {};
    const char* result = "gone";
    if (liveVehicle(check.vehicle) && exists(check.driver)) {
        if (check.passenger < capacity(check.vehicle) &&
            occupantOf(check.vehicle, check.passenger - 1) == check.driver) result = "seated";
        else result = driving(check.driver, check.vehicle) ? "other-seat" : "outside";
    }
    char line[96];
    std::snprintf(line, sizeof line, "SEAT #%u AFTER_HANDOFF original=%s requested=%d",
                  check.id, result, check.passenger + 1);
    trace(line);
}

bool relocateDriver(int first) {
    const Ride& r = handoff.ride;
    for (int index = first; index < r.count; ++index) {
        if (stateOf(r, index) != State::Free || risky(r, index)) continue;
        handoff.passenger = index;
        handoff.remaining = 1.5;
        handoff.confirmed = false;
        char line[96];
        std::snprintf(line, sizeof line, "SEAT #%u RESEAT original driver to seat %d flag51=%d",
                      handoff.id, index + 1, int(driverGuard.enable(handoff.driver)));
        trace(line);
        PED::SET_PED_INTO_VEHICLE(handoff.driver, r.vehicle, index - 1);
        return true;
    }
    return false;
}

void advanceHandoff(double dt) {
    if (!handoff.driver.valid()) return;
    const Ride r = handoff.ride;
    if (PLAYER::PLAYER_PED_ID() != r.player || !alive(r.player) || !alive(r.vehicle) ||
        rideOf(r.player) != handoff.source || (handoff.source.valid() &&
        (!liveVehicle(handoff.source) || exiting(r.player, handoff.source))) ||
        (handoff.source != r.vehicle && !range().contains(distance(pos(r.player), pos(r.vehicle)))) ||
        capacity(r.vehicle) != r.count || (rail(r.vehicle) && !stopped(r.vehicle)))
        return cancelHandoff("Driver change cancelled. Player or vehicle changed.");
    const Ped occupant = occupantOf(r.vehicle, -1);
    if (occupant.valid() && occupant != handoff.driver)
        return cancelHandoff("A different driver took the seat");
    if (handoff.passenger > 0) {
        // An empty wheel can mean the NPC is between seats, or has vanished.
        // Require two consecutive positive readings before taking the wheel.
        if (!npc(handoff.driver)) return cancelHandoff("Original driver unavailable. Entry cancelled.");
        const bool seated = !occupant.valid() && stateOf(r, 0) == State::Free &&
            occupantOf(r.vehicle, handoff.passenger - 1) == handoff.driver;
        if (seated && handoff.confirmed) {
            driverCheck = {r.vehicle, handoff.driver, handoff.passenger, handoff.id, 2.0};
            handoff = {};
            move(r, 0);
            if (!pending.vehicle.valid()) driverGuard.release();
            return;
        }
        handoff.confirmed = seated;
        handoff.remaining -= dt;
        if (handoff.remaining > 0 || seated) return;
        if (occupant == handoff.driver && driving(occupant, r.vehicle) &&
            relocateDriver(handoff.passenger + 1)) return;
        logState("RESEAT_FAILED", r.player, r.vehicle, handoff.id);
        return cancelHandoff("Could not confirm the driver in a passenger seat. Entry cancelled.");
    }
    if (!occupant.valid() && stateOf(r, 0) == State::Free) {
        releaseDriver();
        return move(r, 0);
    }
    handoff.remaining -= dt;
    if (handoff.remaining > 0) return;
    // Only the original NPC, still driving this vehicle, can receive the fallback exit.
    if (occupant == handoff.driver && npc(occupant) && driving(occupant, r.vehicle)) {
        if (!handoff.shifted && moveRailDriver(r, occupant)) return;
    }
    logState("HANDOFF_FAILED", r.player, r.vehicle, handoff.id);
    cancelHandoff("The driver seat did not become free");
}

// A two-place aircraft has no spare seat. A full swap is experimental. Ask
// twice, keep the NPC on board, and never yield while the player is unseated.
struct Swap {
    Vehicle v;
    Ped p, driver;
    int slot = 0;
    double seconds = 0;
};
Swap swapRequest;

void fullSwap(Ride r, Ped driver, int slot) {
    const Vehicle v = r.vehicle;
    const Ped p = r.player;
    if (!nativeExists(0x44C88ED01F49E127ull) || PED::GET_VEHICLE_PED_IS_USING(p, FALSE) != v ||
        slot <= 0 || slot >= r.count || occupantOf(v, slot - 1) != p || exiting(p, v))
        return report("Cannot confirm your passenger slot for a swap");
    if (swapRequest.v != v || swapRequest.p != p || swapRequest.driver != driver ||
        swapRequest.slot != slot || swapRequest.seconds <= 0) {
        swapRequest = {v, p, driver, slot, 5.0};
        return report("Full swap briefly unseats you. Select Seat 1 again within 5s to try.");
    }
    swapRequest = {};
    if (!driverGuard.enable(driver)) return cancelHandoff("Cannot protect the driver during the swap");
    playerGuard.enable(p);
    trace("SEAT SWAP trying same-frame exchange");
    PED::_WARP_PED_OUT_OF_VEHICLE(p);
    if (stateOf(r, slot) == State::Free && occupantOf(v, -1) == driver && npc(driver))
        PED::SET_PED_INTO_VEHICLE(driver, v, slot - 1);
    if (occupantOf(v, slot - 1) == driver && stateOf(r, 0) == State::Free)
        PED::SET_PED_INTO_VEHICLE(p, v, -1);
    if (occupantOf(v, -1) == p && occupantOf(v, slot - 1) == driver) {
        driverCheck = {v, driver, slot, marker, 2.0};
        releaseDriver();
        releasePassenger();
        refreshIn = 0;
        return report("Swapped seats with the driver");
    }
    // Restore only vacancies. A newly arrived occupant always takes precedence.
    if (stateOf(r, 0) == State::Free && occupantOf(v, slot - 1) == driver && npc(driver))
        PED::SET_PED_INTO_VEHICLE(driver, v, -1);
    if (stateOf(r, slot) == State::Free && occupantOf(v, -1) != p &&
        !PED::GET_VEHICLE_PED_IS_USING(p, FALSE).valid())
        PED::SET_PED_INTO_VEHICLE(p, v, slot - 1);
    const bool restored = occupantOf(v, slot - 1) == p && occupantOf(v, -1) == driver;
    if (!restored || !passengerHold.ride.vehicle.valid()) releasePassenger();
    refreshIn = 0;
    cancelHandoff(restored ? "Swap refused. Seats unchanged." : "Swap incomplete. Check both occupants.");
}

void takeWheel(const Ride& ride, Vehicle source, int current = -1) {
    const Vehicle v = ride.vehicle;
    if (rail(v) && !stopped(v)) return report("Wait for the train to stop");
    const Ped driver = occupantOf(v, -1);
    if (!driver.valid()) return move(ride, 0);
    if (driver == ride.player || !npc(driver) || !driving(driver, v))
        return report("Cannot move this driver");
    handoff = {ride, driver, marker, source};
    if (relocateDriver(1)) return;
    if (source == v && current > 0 && !risky(ride, current)) {
        handoff = {};
        return fullSwap(ride, driver, current);
    }
    if (metroSide && rail(v) && ride.count == 1) return clearRailDriver();
    cancelHandoff(rail(v) && ride.count == 1 ? "Choose a clear platform side in Rail Driver Exit" :
                  "No free passenger seat for the driver. Entry cancelled.");
}

void boardBench(Ped p, Vehicle v) {
    if (!railtest::canBoard()) return report("Bench lookup unavailable. Board manually.");
    if (!stopped(v)) return report("Wait for the train to stop");
    const Entity point = railtest::findBench(v);
    if (!railtest::freeBench(point, v)) {
        trace("SEAT BENCH no verified free point");
        return report("No free bench identified on this carriage. Board manually.");
    }
    boarding = {p, v, point, marker, 4.0};
    trace("SEAT BENCH requesting existing carriage point");
    TASK::TASK_USE_SCENARIO_POINT(p, point, 0, -1, TRUE, FALSE, 0, FALSE, -1.f, FALSE, FALSE);
}

void verifyBench(double dt) {
    if (!boarding.point.valid()) return;
    boarding.remaining -= dt;
    const auto b = boarding;
    const bool valid = PLAYER::PLAYER_PED_ID() == b.player && alive(b.player) && liveVehicle(b.vehicle) &&
        TASK::DOES_SCENARIO_POINT_EXIST(b.point) && TASK::_GET_SCENARIO_POINT_ENTITY(b.point) == b.vehicle;
    const auto a = valid ? railtest::activity(b.player) : railtest::Activity{};
    const bool seated = valid && a.active == 1 && a.type == railtest::benchType &&
        a.handle == b.point && a.owner == b.vehicle && ENTITY::GET_ENTITY_ATTACHED_TO(b.player) == b.vehicle;
    if (!seated && valid && b.remaining > 0) return;
    boarding = {};
    if (seated) {
        releasePassenger();
        railRide = b.vehicle;
        refreshIn = 0;
    }
    char line[80];
    std::snprintf(line, sizeof line, "SEAT #%u BENCH %s", b.id, seated ? "confirmed" : "unconfirmed");
    trace(line);
    report(seated ? "Seated on the metro bench" : "Bench unconfirmed. Try boarding manually.");
}

void enter(bool passenger) {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p) || pending.vehicle.valid() || handoff.driver.valid() || boarding.point.valid()) return;
    if (!nativeExists(0x6C660BB25792A0F9ull)) return report("Targeting unavailable");
    const Vehicle source = rideOf(p, true);
    if (source.valid() && (!liveVehicle(source) || exiting(p, source))) return report("Wait for the current move to finish");
    ++marker;
    const Vehicle v = target(p, source);
    if (!v.valid()) {
        logTarget("MISS");
        return report(snap ? "No loaded vehicle in range" : "No vehicle under the dot in range");
    }
    if (preview.valid() && preview != v) return report("Target changed. Check the marker.");
    const Ride ride{p, v, capacity(v)};
    logTarget("ENTRY");
    logState(passenger ? "PASSENGER" : "DRIVER", p, v, marker);
    if (!ride.count) return report("Vehicle seat count unavailable");
    if (passenger) {
        if (rail(v) && ride.count == 1) {
            logActivity(p, v);
            return boardBench(p, v);
        }
        const int seat = firstPassenger(ride);
        if (seat < 0) return report("No free passenger seat");
        return move(ride, seat);
    }
    takeWheel(ride, source);
}

void KEROSENE_CALL drive(void*) { enter(false); }
void KEROSENE_CALL rideAlong(void*) { enter(true); }

void resetTarget() {
    preview = {};
    previewIn = 0;
    if (handoff.driver.valid()) releaseDriver();
}
void KEROSENE_CALL setMode(void*, int32_t value) { snap = value != 0; resetTarget(); }
void KEROSENE_CALL setRange(void*, int32_t value) {
    if (value >= 0 && value < 3) rangeIndex = value;
    resetTarget();
}
void KEROSENE_CALL setBands(void*, int32_t value) { exactBands = value != 0; resetTarget(); }
void KEROSENE_CALL setSide(void*, int32_t value) { metroSide = value; resetTarget(); }
void stopHolding() { swapRequest = {}; boarding = {}; releasePassenger(); releaseDriver(); }
void KEROSENE_CALL release(void*) { stopHolding(); report("Seat hold released"); }
void KEROSENE_CALL effectsOff(void*, const KeroEventV1*) {
    stopHolding();
    pending = {};
    driverCheck = {};
    motion = {};
}

// The 1.1 API exposes page drawing, not row focus. Keep probes out of the drawing callback.
void KEROSENE_CALL aimDot(void*, char* out, uint32_t size) {
    const uint32_t state = host->get_state(host->context);
    if (!(state & KEROSENE_STATE_MENU_OPEN) || (state & KEROSENE_STATE_CLEAN_MODE)) return;
    pageVisible = true;
    if (!snap) {
        drawRect(0.4975f, 0.4955f, 0.005f, 0.009f, 0x101015EFu);
        drawRect(0.4985f, 0.4973f, 0.003f, 0.0054f, 0xFFFFFFFFu);
    }
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p) || !liveVehicle(preview)) { std::snprintf(out, size, "No target"); return; }
    const float d = distance(pos(p), pos(preview));
    if (!range().contains(d)) { std::snprintf(out, size, "Out of range"); return; }
    const bool shown = project && highlight(preview, snap);
    std::snprintf(out, size, "%.3f mi%s", d / metersPerMile, shown ? "" : " (off screen)");
}

void KEROSENE_CALL switchSeat(void* user) {
    if (handoff.driver.valid() || pending.vehicle.valid() || boarding.point.valid()) return;
    const Ride r = currentRide();
    if (!r.count || r.player != displayed.player || r.vehicle != displayed.vehicle || r.count != displayed.count)
        return report("Vehicle changed. Check the seat list.");
    int current = -1;
    for (int i = 0; i < r.count; ++i)
        if (occupantOf(r.vehicle, i - 1) == r.player) { current = i; break; }
    if (current < 0 && !rail(r.vehicle)) return report("Wait until you are seated");
    if (user && static_cast<Row*>(user)->index == 0 && current != 0) {
        logState("TAKE_WHEEL", r.player, r.vehicle, ++marker);
        return takeWheel(r, r.vehicle, current);
    }
    swapRequest = {};
    // A transport bench may have no car-seat index.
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
        if (stateOf(r, i) == State::Free && !risky(r, i)) return move(r, i);
    }
    report("No other seat is free");
}

void update(Row& row, State state, bool uncertain) {
    if (row.state == state && row.uncertain == uncertain) return;
    row.uncertain = uncertain;
    void* c = host->context;
    row.state = state;
    host->item_set_visible(c, row.item, state != State::Hidden);
    if (state == State::Hidden) return;
    const char* names[] = {" - Driver", " - Front passenger", " - Rear left", " - Rear right"};
    const char* suffix = state == State::Current ? "  [You]" : state == State::Occupied ? "  [Occupied]" : "";
    char label[80];
    const char* location = uncertain ? " - Unstable" : row.index < 4 ? names[row.index] : "";
    std::snprintf(label, sizeof label, "Seat %d%s%s", row.index + 1, location, suffix);
    host->item_set_label(c, row.item, label);
    host->item_set_badge(c, row.item, state == State::Occupied && row.index != 0 ? KEROSENE_BADGE_NA : KEROSENE_BADGE_NONE);
}

void KEROSENE_CALL tick(void*, double dt) {
    if (swapRequest.seconds > 0) {
        swapRequest.seconds -= dt;
        if (swapRequest.seconds <= 0 || !(host->get_state(host->context) & KEROSENE_STATE_MENU_OPEN) ||
            !liveVehicle(swapRequest.v) || PLAYER::PLAYER_PED_ID() != swapRequest.p ||
            occupantOf(swapRequest.v, -1) != swapRequest.driver ||
            capacity(swapRequest.v) <= swapRequest.slot ||
            occupantOf(swapRequest.v, swapRequest.slot - 1) != swapRequest.p)
            swapRequest = {};
    }
    verifyBench(dt);
    verifyMove(dt);
    advanceHandoff(dt);
    checkDriver(dt);
    sampleMotion(dt);
    watchPassenger(dt);
    scanIn -= dt;
    previewIn -= dt;
    if (!pageVisible) { preview = {}; previewIn = 0; }
    else if (previewIn <= 0) {
        previewIn = 0.15;
        const Ped p = PLAYER::PLAYER_PED_ID();
        preview = alive(p) ? target(p, rideOf(p)) : Vehicle{};
    }
    pageVisible = false;
    void* c = host->context;
    if (!(host->get_state(c) & KEROSENE_STATE_MENU_OPEN)) { refreshIn = 0; return; }
    refreshIn -= dt;
    if (refreshIn > 0) return;
    refreshIn = 0.2;
    const Ride r = currentRide();
    if (unstable.vehicle.valid() && unstable.vehicle != r.vehicle) unstable = {};
    const bool driver = atControls(r.player, r.vehicle);
    if (driver != showStop) {
        showStop = driver;
        host->item_set_visible(c, stopButton, driver);
    }
    if (r.vehicle != displayed.vehicle || r.count != displayed.count || r.player != displayed.player) {
        host->item_set_visible(c, nextButton, r.count > 1);
        const bool train = r.vehicle.valid() && rail(r.vehicle);
        host->item_set_visible(c, message, r.count == 0 || train);
        if (train && r.count) host->item_set_label(c, message, r.count == 1 ?
            "Rail transport - bench / cab" : "Rail transport - reported seats only");
        if (!r.count) host->item_set_label(c, message, r.vehicle.valid() ? "Seat count unavailable" : "Get in a vehicle");
        // Allocate new rows only for larger vehicles. A lower page limit still allows cycling through all seats.
        while (allocated < r.count) {
            Row& row = rows[allocated];
            const auto item = host->add_action(c, seats, "Seat", allocated ?
                "Move to this position. Layouts vary by model." :
                "Request control. An NPC needs a spare seat or a confirmed swap.", switchSeat, &row);
            if (!item) break;
            row = {allocated, item, State::Hidden};
            ++allocated;
        }
    }
    for (int i = 0; i < allocated && (i < r.count || i < displayed.count); ++i)
        update(rows[i], i < r.count ? stateOf(r, i) : State::Hidden, risky(r, i));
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
    std::snprintf(out->version, sizeof out->version, "0.5.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!api || api->abi_major != KEROSENE_ADDON_ABI_MAJOR || !KEROSENE_API_HAS(api, get_state))
        return KEROSENE_UNSUPPORTED_ABI;
    host = api;
    metroSide = 0;
    snap = exactBands = pageVisible = false;
    showStop = false;
    unstable = {};
    boarding = {};
    swapRequest = {};
    motion = {};
    driverCheck = {};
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
        "Aim at another vehicle to board it. Use Switch Seat for your current driver.", drive, nullptr);
    const auto passenger = api->add_action(c, page, "Get in Passenger Seat",
        "Board a different vehicle as passenger. The driver stays in control.", rideAlong, nullptr);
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
            !api->add_list(c, page, "Range", "Maximum distance of 100, 500 or 3000 m. Loaded vehicles only.",
                           bandNames, 3, 0, setRange, nullptr) ||
            !api->add_toggle(c, page, "Exact Bands", "Exclude vehicles at or below 100 m in Medium or 500 m in Far.",
                             0, setBands, nullptr) ||
            !api->add_info(c, page, "Target", "Red frame marks the selected vehicle. Check before entering.", aimDot, nullptr) ||
            !api->add_list(c, page, "Rail Driver Exit", "Stopped train only. If normal exit fails, shift the NPC toward the clear platform side.",
                           sides, 3, 0, setSide, nullptr) ||
            !api->add_action(c, page, "Log Seat Marker", "Snapshot the current ride or target in ViceHook.log.", mark, nullptr))
            return KEROSENE_ERROR;
    }
    stopButton = api->add_action(c, page, "Rail Stop", "Request zero train speed once. Leave the controls alone for 10 seconds.", railStop, nullptr);
    if (!stopButton || api->item_set_visible(c, stopButton, 0) != KEROSENE_OK ||
        !api->add_action(c, page, "Release Seat Hold", "Stop passenger correction or cancel an active handoff.", release, nullptr) ||
        !api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, effectsOff, nullptr)) return KEROSENE_ERROR;
    message = api->add_info(c, seats, "Get in a vehicle", "The list follows your current vehicle.", nullptr, nullptr);
    nextButton = api->add_action(c, seats, "Next Available Seat", "Skip occupied seats and wrap around.", switchSeat, nullptr);
    if (!message || !nextButton || api->item_set_visible(c, nextButton, 0) != KEROSENE_OK) return KEROSENE_ERROR;
    return api->register_tick(c, tick, nullptr);
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown() {
    stopHolding();
    driverCheck = {};
    motion = {};
    host = nullptr;
    displayed = {};
    pending = {};
    handoff = {};
}
}
