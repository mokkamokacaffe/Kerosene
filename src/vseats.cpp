// Vehicle > Seats. Shared seat changes and passenger handling for rail and road.
#include "kerosene.h"
#include "vseats_bench.h"

namespace vseats {
namespace {
using namespace targeting;
int page = -1, seats = -1, targetPage = -1, kicks = -1, railKicks = -1;
int rangeIndex, metroSide, aimMode;
bool showDot = true, showFrame = true, exactBands;
bool snap() { return aimMode != 0; }
TargetInfo targetInfo;
Band range() { return {exactBands ? bands[rangeIndex].low : 0.f, bands[rangeIndex].high}; }
Vehicle preview, railRide;
double previewIn, scanIn, lastTick;
unsigned marker;

// Script indices -1 through 14 (build 1.0.2.1).
constexpr int maxSeats = 16;
enum class State { Free, Occupied, Current };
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
    bool railMenu = false;
};
struct Request {
    Ped player;
    Vehicle vehicle;
    int seat = 0;
    double remaining = 0;
};

bench::Sample motion;
bench::Boarding boarding;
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

void trace(const char* text) { util::log("%s", text); }
void report(const char* line) { util::notify("%s", line); }

void reportSeat(const char* text, int seat) {
    char line[96];
    std::snprintf(line, sizeof line, "%s %d", text, seat + 2);
    report(line);
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
bool alive(Entity e) { return exists(e) && !ENTITY::IS_ENTITY_DEAD(e); }
bool exiting(Ped p, Vehicle v) { return checkExit && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v); }

// PCF_PreventAutoShuffleToDriversSeat on 1.0.2.1. Verified by reads on this game version.
// Keep an existing setting intact, including one owned by another mod.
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

// The host learns camera units over time. Until then, confirm ambiguous
// rotations with a point projected near the center of the screen.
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

Entity underCrosshair(Ped p, float rangeMeters, Vehicle source, bool railOnly) {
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
    if (game::rotUnitsKnown()) unit = game::rotIsDegrees() ? unit : 1.f;
    else if (std::fabs(r.x) <= 3.2f && std::fabs(r.z) <= 6.4f && (r.x != 0 || r.z != 0)) {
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
    return project ? underDot(p, range(), targetInfo, source, railOnly) : Vehicle{};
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
    if (liveVehicle(normal)) return normal;
    // A rider using a metro bench may be attached to transport without a normal car seat.
    if (liveVehicle(railRide) && (aboard(p, railRide) || bench::activityCar(p) == railRide)) return railRide;
    railRide = {};
    if (scan && scanIn <= 0 && nativeExists(0x6C660BB25792A0F9ull)) {
        scanIn = 0.5;
        railRide = bench::activityCar(p);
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

Vehicle target(Ped p, Vehicle source = {}, bool railOnly = false) {
    targetInfo = {};
    const Band band = range();
    if (snap()) return nearest(p, band, targetInfo, source, railOnly);
    Entity v = underCrosshair(p, band.high, source, railOnly);
    if (exists(v) && v != p && nativeExists(0xD225B15A307E896Eull) && ENTITY::IS_ENTITY_A_PED(v))
        v = PED::GET_VEHICLE_PED_IS_USING(v, FALSE);
    if (source.valid() && v == source) { targetInfo.source = "current-ride"; return {}; }
    if (!liveVehicle(v) || (railOnly && !rail(v))) return {};
    targetInfo.distanceM = distance(pos(p), pos(v));
    if (band.contains(targetInfo.distanceM)) return v;
    targetInfo.source = "out-of-range";
    return {};
}

void logTarget(const char* stage) {
    char line[192];
    const Band band = range();
    std::snprintf(line, sizeof line, "SEAT #%u TARGET %s mode=%s min=%.0f max=%.0f source=%s candidates=%d dist=%.2fm",
        marker, stage, snap() ? "nearest" : "aim", band.low, band.high, targetInfo.source,
        targetInfo.candidates, targetInfo.distanceM);
    trace(line);
}

void logState(const char* stage, Ped p, Vehicle v, unsigned id) {
    char line[256];
    if (!liveVehicle(v)) {
        std::snprintf(line, sizeof line, "SEAT #%u %s no vehicle mode=%s band=%d", id, stage,
                      snap() ? "nearest" : "aim", rangeIndex);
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
    const auto a = bench::activity(p);
    const Entity attached = nativeExists(0x75A99B7EA928EC77ull) ? ENTITY::GET_ENTITY_ATTACHED_TO(p) : Entity{};
    const bool train = liveVehicle(v) && rail(v);
    char line[224];
    std::snprintf(line, sizeof line,
        "SEAT #%u ACTIVITY scenario=%d task=%d type=%08X point=%d ownerIsCar=%d attachedToCar=%d",
        marker, a.active, a.task, a.type, int(a.point), int(train && a.owner == v), int(train && attached == v));
    trace(line);
    if (train && a.point && a.owner == v && bench::canBoard()) {
        std::snprintf(line, sizeof line, "SEAT #%u BENCH pointType=%08X userIsPlayer=%d", marker,
            vh::invoke<uint32_t>(bench::pointType, a.handle),
            int(vh::invoke<Entity>(bench::pointUser, a.handle) == p));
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

void mark() {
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
    report(line);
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
        (handoff.source != r.vehicle && !handoff.railMenu && !range().contains(distance(pos(r.player), pos(r.vehicle)))) ||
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

void takeWheel(const Ride& ride, Vehicle source, int current = -1, bool railMenu = false) {
    const Vehicle v = ride.vehicle;
    if (rail(v) && !stopped(v)) return report("Wait for the train to stop");
    const Ped driver = occupantOf(v, -1);
    if (!driver.valid()) return move(ride, 0);
    if (driver == ride.player || !npc(driver) || !driving(driver, v))
        return report("Cannot move this driver");
    handoff = {ride, driver, marker, source};
    handoff.railMenu = railMenu;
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
    if (!bench::canBoard()) return report("Bench lookup unavailable. Board manually.");
    if (!stopped(v)) return report("Wait for the train to stop");
    const Entity point = bench::findBench(v);
    if (!bench::freeBench(point, v)) {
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
    const auto a = valid ? bench::activity(b.player) : bench::Activity{};
    const bool seated = valid && a.active == 1 && a.type == bench::benchType &&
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
        return report(snap() ? "No loaded vehicle in range" : "No vehicle under the dot in range");
    }
    if (preview.valid() && preview != v) return report("Target changed. Check the marker.");
    const Ride ride{p, v, capacity(v)};
    logTarget("ENTRY");
    logState(passenger ? "PASSENGER" : "DRIVER", p, v, marker);
    if (!ride.count) return report("Vehicle seat count unavailable");
    if (passenger) {
        if (rail(v) && !stopped(v)) return report("Wait for the train to stop");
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


void resetTarget() {
    preview = {};
    previewIn = 0;
    if (handoff.driver.valid()) releaseDriver();
}
void stopHolding() { swapRequest = {}; boarding = {}; releasePassenger(); releaseDriver(); }

void switchSeat(Ride displayed, int requested) {
    if (handoff.driver.valid() || pending.vehicle.valid() || boarding.point.valid()) return;
    const Ride r = currentRide();
    if (!r.count || r.player != displayed.player || r.vehicle != displayed.vehicle || r.count != displayed.count)
        return report("Vehicle changed. Check the seat list.");
    int current = -1;
    for (int i = 0; i < r.count; ++i)
        if (occupantOf(r.vehicle, i - 1) == r.player) { current = i; break; }
    if (current < 0 && !rail(r.vehicle)) return report("Wait until you are seated");
    if (requested == 0 && current != 0) {
        logState("TAKE_WHEEL", r.player, r.vehicle, ++marker);
        return takeWheel(r, r.vehicle, current);
    }
    swapRequest = {};
    // A transport bench may have no car-seat index.
    if (current < 0) {
        const int seat = requested >= 0 ? requested : firstPassenger(r);
        if (seat <= 0 || seat >= r.count) return report("No confirmed rail passenger seat");
        return move(r, seat);
    }
    if (requested >= 0) {
        const int i = requested;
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

bool supported() {
    return nativeExists(0x6471F11FF69D8A77ull) && nativeExists(0xD1F0E9882BD42914ull) &&
           nativeExists(0x18AFB44582A4E077ull) && nativeExists(0xA03313B33C26950Bull) &&
           nativeExists(0xE5D157829F6B52FEull) && nativeExists(0xEA19D1F9563AA0E3ull) &&
           nativeExists(0x8F49AC9944BF22DDull) && nativeExists(0x355B131B1FAD3E4Eull) &&
           nativeExists(0x61E3F9C208A4F29Dull);
}

void seatList(ui::Menu& m) {
    const Ride r = currentRide();
    if (!r.count) {
        m.info(r.vehicle.valid() ? "Seat count unavailable" : "Get in a vehicle",
               "The list follows your current vehicle.");
        return;
    }
    if (rail(r.vehicle))
        m.info(r.count == 1 ? "Rail transport - bench / cab" : "Rail transport - reported seats only",
               "Use Trains & Railway for carriage benches.");
    if (r.count > 1)
        m.action("Next Available Seat", "Skip occupied and unstable positions and wrap around.",
                 [r] { switchSeat(r, -1); });
    const char* names[] = {" - Driver", " - Front passenger", " - Rear left", " - Rear right"};
    for (int i = 0; i < r.count; ++i) {
        const State state = stateOf(r, i);
        const char* location = risky(r, i) ? " - Unstable" : i < 4 ? names[i] : "";
        const char* suffix = state == State::Current ? "You" : state == State::Occupied ? "Occupied" : "Free";
        m.action(util::fmt("Seat %d%s  [%s]", i + 1, location, suffix),
                 !i ? "An NPC moves to a spare seat. A full exchange requires a second selection." :
                 state == State::Occupied ? "Occupied or reserved. To remove NPCs use Kick Passengers Out." :
                 "Move to this position. Locations vary by model.", [r, i] { switchSeat(r, i); });
    }
}

bool busy() { return pending.vehicle.valid() || handoff.driver.valid() || boarding.point.valid(); }

bool onCarriageBench(Ped p, Vehicle v) {
    if (!liveVehicle(v) || !rail(v) || !nativeExists(0x75A99B7EA928EC77ull)) return false;
    const auto a = bench::activity(p);
    return a.active == 1 && a.type == bench::benchType && a.point &&
           a.owner == v && ENTITY::GET_ENTITY_ATTACHED_TO(p) == v;
}

// Snapshot identities, never just a seat number. A passenger who becomes
// the driver or leaves before the button is pressed must be left alone.
struct Occupant {
    Vehicle car;
    Ped rider;
    int seat; // zero-based passenger slot, -1 for a verified carriage bench
    bool operator==(const Occupant& o) const { return car == o.car && rider == o.rider && seat == o.seat; }
};
using Manifest = std::vector<Occupant>;
struct Confirmation {
    int menu = -1;
    bool entire = false;
    Manifest people;
    double until = 0;
};
Confirmation confirmation;

bool eligible(Ped p, Vehicle v) {
    return p.valid() && p != PLAYER::PLAYER_PED_ID() && p != game::basePed() && npc(p) &&
           !bodyguards::isBodyguard(p) && occupantOf(v, -1) != p && !exiting(p, v) &&
           nativeExists(0x492847A4521D779Dull) &&
           (game::spawnedByKerosene(p) || ENTITY::GET_ENTITY_POPULATION_TYPE(p) != 7);
}

bool stillRiding(const Occupant& who) {
    if (!liveVehicle(who.car) || !eligible(who.rider, who.car)) return false;
    if (who.seat == -1) return onCarriageBench(who.rider, who.car);
    return who.seat >= 0 && who.seat + 1 < capacity(who.car) &&
        occupantOf(who.car, who.seat) == who.rider && driving(who.rider, who.car);
}

Manifest occupants(const std::vector<Vehicle>& cars) {
    Manifest people;
    auto add = [&](const Occupant& who) {
        for (const auto& other : people) if (other.rider == who.rider) return;
        if (stillRiding(who)) people.push_back(who);
    };
    bool trains = false;
    for (Vehicle car : cars) {
        if (!liveVehicle(car)) continue;
        trains |= rail(car);
        const int count = capacity(car);
        for (int i = 0; i + 1 < count; ++i) {
            const Ped p = occupantOf(car, i);
            if (p.valid()) add({car, p, i});
        }
    }
    // Scenario riders have no passenger slot. Never use proximity as evidence of a ride.
    if (trains) {
        for (Ped p : game::pedsNear(game::me(), 96)) {
            const auto a = bench::activity(p);
            if (a.type == bench::benchType && std::find(cars.begin(), cars.end(), a.owner) != cars.end())
                add({a.owner, p, -1});
        }
    }
    return people;
}

bool canExit(Vehicle v) {
    return liveVehicle(v) && stopped(v) && nativeExists(0xB68DFF497791C813ull) && !ENTITY::IS_ENTITY_IN_AIR(v);
}

void kick(int menu, const Manifest& shown, bool group, bool entire = false) {
    if (busy()) return report("Wait for the seat change to finish");
    if (!ui::isOpen() || ui::currentMenu() != menu) return report("Open Kick Passengers Out to confirm the riders");
    const Vehicle car = menu == railKicks ? railway::selected() : currentRide().vehicle;
    if (!canExit(car)) {
        confirmation = {};
        return report("Stop and land before removing passengers");
    }
    const auto cars = entire ? railway::carriages() : std::vector<Vehicle>{car};
    if (cars.empty() || std::find(cars.begin(), cars.end(), car) == cars.end())
        return report("Check the selected carriage");
    for (Vehicle v : cars) {
        if (!canExit(v) || (menu == railKicks && !rail(v))) {
            confirmation = {};
            return report("Wait for the train to stop");
        }
    }
    Manifest people = group ? occupants(cars) : shown;
    if (people.empty()) return report("No eligible passengers");
    if (people != shown || (!group && (people.front().car != car || !stillRiding(people.front())))) {
        confirmation = {};
        refreshIn = 0;
        return report("Passengers changed. Check the list.");
    }
    if (group && (confirmation.menu != menu || confirmation.entire != entire ||
                  confirmation.people != people || confirmation.until <= util::now())) {
        confirmation = {menu, entire, people, util::now() + 5.0};
        return util::notify("Select again within 5s to remove %d passenger(s)", int(people.size()));
    }
    confirmation = {};
    int sent = 0;
    for (const auto& who : people) {
        if (!canExit(who.car) || !stillRiding(who)) continue;
        if (who.seat < 0) {
            // The game owns the bench interaction. End it before requesting an exit.
            if (!nativeExists(0xE9500D321E10C3EDull) || !nativeExists(0xC090DDB8AFB2AB20ull)) continue;
            TASK::CLEAR_PED_TASKS(who.rider, FALSE, FALSE);
            TASK::TASK_LEAVE_ANY_VEHICLE(who.rider, 0, 0);
        } else {
            if (!nativeExists(0x44C88ED01F49E127ull)) continue;
            PED::_WARP_PED_OUT_OF_VEHICLE(who.rider);
        }
        ++sent;
    }
    refreshIn = 0;
    util::notify("Requested %d of %d passenger exits", sent, int(people.size()));
}

void kickList(ui::Menu& m, int menu) {
    const bool train = menu == railKicks;
    const Vehicle car = train ? railway::selected() : currentRide().vehicle;
    if (!liveVehicle(car) || (train && !rail(car))) {
        m.info(train ? "Select a carriage" : "Get in a vehicle", "The passenger list follows your vehicle.");
        return;
    }
    const auto riders = occupants({car});
    m.action(train ? "Selected Carriage" : "Kick All Passengers",
             "Select twice within five seconds. Leaves the driver, players, bodyguards and mission NPCs alone.",
             [menu, riders] { kick(menu, riders, true); });
    if (train)
        m.action("All Carriages", "Select twice to remove eligible riders on all linked cars. Bench exits are experimental.",
                 [menu, all = occupants(railway::carriages())] { kick(menu, all, true, true); }).exp();
    if (riders.empty()) m.info("No eligible passengers", "Only confirmed NPC passengers are listed.");
    int benchIndex = 0;
    for (auto who : riders) {
        m.action(who.seat < 0 ? util::fmt("Bench rider %d", ++benchIndex) : util::fmt("Seat %d  [Occupied]", who.seat + 2),
                 "Force this passenger to exit while stopped. Bench riders may only stand up.",
                 [menu, who] { kick(menu, {who}, false); });
        if (who.seat < 0) m.exp();
    }
}

bool aiming() {
    if (!ui::isOpen() || ui::settings.cleanMode || ui::textInputActive()) return false;
    return ui::currentMenu() == targetPage || railway::targeting() ||
           (ui::currentMenu() == page && ui::selected() >= 0 && ui::selected() <= 1);
}

std::string distanceText() {
    if (!liveVehicle(preview) || !alive(game::me())) return i18n::tr("No target");
    const float d = distance(pos(game::me()), pos(preview));
    return range().contains(d) ? util::fmt("%.3f mi", d / metersPerMile) : i18n::tr("Out of range");
}
} // namespace

int kickMenu() { return kicks; }
int railKickMenu() { return railKicks; }
int& railExitSide() { return metroSide; }

void logMarker() {
    if (!supported()) return report("Seat controls unavailable");
    mark();
}

Vehicle currentRail() {
    if (!supported()) return {};
    const Ped p = game::me();
    if (!alive(p)) return {};
    const Vehicle v = rideOf(p, true);
    return liveVehicle(v) && rail(v) && !exiting(p, v) ? v : Vehicle{};
}

Vehicle railTarget() {
    const Ped p = game::me();
    if (!supported() || !nativeExists(0x6C660BB25792A0F9ull) || !alive(p)) return {};
    const Vehicle v = target(p, rideOf(p, true), true);
    return preview.valid() && preview != v ? Vehicle{} : v;
}

bool onBench() {
    const Vehicle v = currentRail();
    return v.valid() && onCarriageBench(game::me(), v);
}

void standUp() {
    if (busy() || !onBench() || !nativeExists(0xE9500D321E10C3EDull))
        return report("Sit on a carriage bench first");
    releasePassenger();
    TASK::CLEAR_PED_TASKS(game::me(), FALSE, FALSE);
}

void takeDriver(Vehicle v) {
    const Ped p = game::me();
    if (!supported() || !alive(p) || !liveVehicle(v) || !rail(v) || !capacity(v))
        return report("Select a train with a cab");
    if (busy()) return report("Wait for the seat change to finish");
    if (occupantOf(v, -1) == p) return report("Already in the cab");
    const Vehicle source = rideOf(p, true);
    if (source.valid() && exiting(p, source)) return report("Wait until you have disembarked");
    int slot = -1;
    const Ride r{p, v, capacity(v)};
    for (int i = 1; i < r.count; ++i)
        if (occupantOf(v, i - 1) == p) { slot = i; break; }
    logState("RAIL_DRIVER", p, v, ++marker);
    takeWheel(r, source, slot, true);
}

namespace {
void rideTrain(Vehicle v, bool benchOnly) {
    const Ped p = game::me();
    if (!supported() || !alive(p) || !liveVehicle(v) || !rail(v)) return report("Select a carriage first");
    if (busy()) return report("Wait for the seat change to finish");
    if (!stopped(v)) return report("Wait for the train to stop");
    if (onCarriageBench(p, v)) return report("Already on a bench in this carriage");
    const Ride r{p, v, capacity(v)};
    logState("RAIL_PASSENGER", p, v, ++marker);
    const int free = benchOnly ? -1 : firstPassenger(r);
    if (free > 0) move(r, free);
    else boardBench(p, v);
}
} // namespace

void board(Vehicle v) { rideTrain(v, false); }
void sitOnBench(Vehicle v) { rideTrain(v, true); }

void railStop() {
    const Ped p = game::me();
    const Vehicle v = currentRail();
    if (!atControls(p, v)) return report("Check the rail driver seat");
    if (!nativeExists(0x0833504420459440ull) || !nativeExists(0x5ACC207E04945AEFull))
        return report("Train speed control unavailable");
    motion = {v, p, ++marker};
    logMotion("BEFORE_STOP");
    VEHICLE::SET_TRAIN_SPEED(v, 0.f);
    report("Rail stop requested. Sampling for 10 seconds.");
}

void draw() {
    if (!aiming() || !supported()) return;
    if (!snap() && showDot) {
        drawRect(0.4975f, 0.4955f, 0.005f, 0.009f, 0x101015EFu);
        drawRect(0.4985f, 0.4973f, 0.003f, 0.0054f, 0xFFFFFFFFu);
    }
    if (project && liveVehicle(preview) && alive(game::me()) && range().contains(distance(pos(game::me()), pos(preview))))
        highlight(preview, showFrame, snap() && showDot);
}

void tick() {
    const double now = util::now();
    const double dt = std::clamp(now - lastTick, 0.0, 0.1);
    lastTick = now;
    scanIn -= dt;
    if (confirmation.menu >= 0 && (!ui::isOpen() || ui::currentMenu() != confirmation.menu ||
        ui::selected() != (confirmation.entire ? 1 : 0) || now > confirmation.until)) confirmation = {};
    if (swapRequest.seconds > 0) {
        swapRequest.seconds -= dt;
        if (swapRequest.seconds <= 0 || !ui::isOpen() || !liveVehicle(swapRequest.v) ||
            PLAYER::PLAYER_PED_ID() != swapRequest.p || occupantOf(swapRequest.v, -1) != swapRequest.driver ||
            capacity(swapRequest.v) <= swapRequest.slot || occupantOf(swapRequest.v, swapRequest.slot - 1) != swapRequest.p)
            swapRequest = {};
    }
    verifyBench(dt);
    verifyMove(dt);
    advanceHandoff(dt);
    checkDriver(dt);
    sampleMotion(dt);
    watchPassenger(dt);
    previewIn -= dt;
    if (!aiming()) { preview = {}; previewIn = 0; }
    else if (previewIn <= 0 && supported() && nativeExists(0x6C660BB25792A0F9ull)) {
        previewIn = 0.15;
        const Ped p = game::me();
        preview = alive(p) ? target(p, rideOf(p, true), railway::targeting()) : Vehicle{};
    }
    if (!ui::isOpen()) return;
    const int cur = ui::currentMenu();
    if (cur != seats && cur != kicks && cur != railKicks) return;
    refreshIn -= dt;
    if (refreshIn <= 0) {
        refreshIn = cur == seats ? 0.2 : 0.8;
        if (unstable.vehicle.valid() && unstable.vehicle != rideOf(game::me())) unstable = {};
        ui::refresh();
    }
}

void reset() {
    stopHolding();
    pending = {};
    motion = {};
    driverCheck = {};
    unstable = {};
    confirmation = {};
    preview = railRide = {};
    previewIn = scanIn = refreshIn = 0;
    metroSide = 0;
    aimMode = rangeIndex = 0;
    showDot = showFrame = true;
    exactBands = false;
}

int build() {
    page = ui::create("Seats", "vehicle_seats");
    seats = ui::create("Switch Seat");
    kicks = ui::create("Kick Passengers Out");
    railKicks = ui::create("Kick Passengers Out", "rail_passengers");
    targetPage = ui::create("Targeting", "seat_targeting");
    if (!supported()) {
        for (int id : {page, seats, kicks, railKicks, targetPage})
            ui::get(id).info("Seat controls unavailable", "Check your game build and ViceHook version.");
        return page;
    }
    checkExit = nativeExists(0x9FEA8FB799F9C643ull) != FALSE;
    freeAim = nativeExists(0xF47CF152597E83EEull) && nativeExists(0x26A8372BB81C7A4Full);
    camera = nativeExists(0xB7CB1BED799F158Eull) && nativeExists(0xF467A691A6ACDFDFull) &&
             nativeExists(0xA7D6A859FDAD2D4Aull) && nativeExists(0x5CE1AA79C886F927ull) && nativeExists(0xAEF704E212175383ull);
    project = nativeExists(0x3374F13934AF2850ull) != FALSE;
    ui::get(seats).rebuild = seatList;
    ui::get(kicks).rebuild = [](ui::Menu& m) { kickList(m, kicks); };
    ui::get(railKicks).rebuild = [](ui::Menu& m) { kickList(m, railKicks); };
    for (int id : {seats, kicks, railKicks}) {
        ui::get(id).noSearch = true;
        ui::get(id).remember = false;
    }
    ui::get(targetPage)
        .list("Targeting Method", &aimMode, {"Free Aim", "Nearest"},
              "Free Aim follows the camera. Nearest also considers loaded vehicles behind you.", resetTarget)
        .list("Range", &rangeIndex, {bandNames[0], bandNames[1], bandNames[2]},
              "Maximum distance of 100, 500 or 3000 m. Loaded vehicles only.", resetTarget)
        .toggle("Exact Distance Bands", &exactBands, "Exclude vehicles at or below 100 m in Medium or 500 m in Far.", resetTarget)
        .toggle("Show Targeting Dot", &showDot, "Center dot for Free Aim or a dot on the nearest vehicle.")
        .toggle("Highlight Target", &showFrame, "Draw a red frame over the target without changing its paint.")
        .info("Target Distance", "Measured from the player.", distanceText);
    ui::get(page)
        .action("Get in Driver Seat", "Target a different vehicle. Use Switch Seat for your current driver.",
                [] { enter(false); }).val([] { return ui::selected() == 0 ? distanceText() : ""; })
        .action("Get in Passenger Seat", "Board a different vehicle as passenger. The driver stays in control.",
                [] { enter(true); }).val([] { return ui::selected() == 1 ? distanceText() : ""; })
        .link("Switch Seat", seats, "Choose a seat in the current vehicle.")
        .link("Kick Passengers Out", kicks, "Remove one or more NPC passengers while stopped.")
        .link("Targeting", targetPage, "Choose aim method, distance and markers.")
        .action("Release Seat Hold", "Stop passenger correction or cancel an active handoff.", [] {
            stopHolding();
            pending = {};
            report("Seat hold released");
        });
    return page;
}
} // namespace vseats
