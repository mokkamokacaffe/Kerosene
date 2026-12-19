// Vehicle > Seats. Shared seat changes and passenger handling for rail and road.
#include "kerosene.h"
#include "vseats_bench.h"
#include "vseats_exit.h"
#include "vehicle_input.h"
#include <cstring>

namespace vseats {
namespace {
using namespace targeting;
int page = -1, seats = -1, targetPage = -1, kicks = -1, railKicks = -1;
int rangeIndex, metroSide = 1, aimMode, metroMode = 1;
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
    Vehicle destination{};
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
    bool extra = false;
    double settle = 0;
};
Passenger passengerHold;
vehicleInput::Road road;
vehicleInput::RailTap railTap;
Vehicle roadRide, roadTrailer;
Ped roadPlayer, roadDriver;
WORD turnSignal;
bool railPress;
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

Entity underCrosshair(Ped p, float rangeMeters, Vehicle source, bool railOnly, bool shortRail = false) {
    const Band search = shortRail ? Band{0, 20} : range();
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
    // Never advance through a hit. If the ray just misses a roof and ends on
    // background terrain, allow only visible candidates in front of that hit.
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
            if (!entity[0] && !entity[1] && project) {
                float point[3]{};
                std::memcpy(point, end, sizeof point);
                const float limit = distance(from, {point[0], point[1], point[2]});
                if ((point[0] || point[1] || point[2]) && std::isfinite(limit) &&
                    limit > segment.low && limit <= segment.high + .1f)
                    return underDot(p, search, targetInfo, source, railOnly, from, limit);
            }
            return {entity[0], entity[1]};
        }
        start = to;
    }
    targetInfo.source = "clear-ray";
    return project ? underDot(p, search, targetInfo, source, railOnly) : Vehicle{};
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

bool metro(Vehicle v) {
    static const auto key = util::modelKey("metrotrain2");
    return key && model(v) == key;
}

// A player can walk or sit in a metro with no transport seat, attachment
// or scenario. Use the observed aisle (markers 10-12, z 2.13-2.14) and
// bench search envelope only as a passenger target, never as rideOf().
Vehicle interiorTarget(Ped p, bool observe = false, bool* passengerArea = nullptr) {
    if (passengerArea) *passengerArea = false;
    if (!nativeExists(0x6C660BB25792A0F9ull) || !nativeExists(0xD3651963B68394E5ull) ||
        PED::GET_VEHICLE_PED_IS_USING(p, FALSE).valid()) return {};
    const Entity attached = nativeExists(0x75A99B7EA928EC77ull) ? ENTITY::GET_ENTITY_ATTACHED_TO(p) : Entity{};
    const Vector3 here = pos(p);
    Vehicle result{};
    nearby(p, [&](Vehicle v) {
        if (!metro(v) || !rail(v) || (!observe && exiting(p, v))) return false;
        const auto q = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, here);
        // A platform press beside a door, or ambiguous overlapping cars,
        // must not redirect passenger Y into the crosshair cab shortcut.
        // This veto never grants permission to place or move the player.
        if (passengerArea && q.z >= 1.2f && q.z <= 2.6f &&
            ((std::fabs(q.x) <= 1.50f && std::fabs(q.y) <= 10.f) ||
             (std::fabs(q.x) <= 3.f && metroExit::doorway(q.y) >= 0))) *passengerArea = true;
        if (attached.valid() && attached != v) return false;
        if (!(std::fabs(q.x) <= (observe ? 1.50f : 1.1f) && std::fabs(q.y) <= 10.f && q.z >= 1.2f && q.z <= 2.6f)) return false;
        if (result.valid() && result != v) {
            result = {}; // Overlapping cars are ambiguous.
            return true;
        }
        result = v;
        return false;
    });
    return result;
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
    hold.checkIn = hold.extra ? .08 : .15;
    const Ride& r = hold.ride;
    if (PLAYER::PLAYER_PED_ID() != r.player || !alive(r.player) || !alive(r.vehicle) ||
        exiting(r.player, r.vehicle) || capacity(r.vehicle) != r.count) return releasePassenger();
    const Vehicle current = rideOf(r.player);
    if (current.valid() && current != r.vehicle) return releasePassenger();
    const bool seated = current == r.vehicle;
    const Ped atTarget = occupantOf(r.vehicle, hold.seat);
    if (seated && playerGuard.changed == r.player && hold.rearms < 3 &&
        !PED::GET_PED_CONFIG_FLAG(r.player, ShuffleGuard::flag)) {
        ++hold.rearms;
        trace(playerGuard.enable(r.player) ? "SEAT HOLD rearmed flag51" : "SEAT HOLD rearm refused");
    }
    if (seated && atTarget == r.player) {
        hold.missing = 0;
        return;
    }
    // On the Contender the game can seat the rider in the front passenger
    // position on the way to the wheel. Verify occupancy, not the raw seat hint.
    int actual = -2;
    if (seated) {
        if (occupantOf(r.vehicle, -1) == r.player) actual = -1;
        else if (hold.extra) {
            for (int i = 0; i < r.count - 1; ++i)
                if (occupantOf(r.vehicle, i) == r.player) { actual = i; break; }
        }
    }
    using vehicleInput::SeatDrift;
    const bool free = actual != -2 && !atTarget.valid() && stateOf(r, hold.seat + 1) == State::Free;
    const auto drift = vehicleInput::seatDrift(actual, hold.extra, hold.driver.valid(), free,
                                                util::now() >= hold.settle, hold.corrections);
    if (drift == SeatDrift::Release) {
        trace("SEAT driver changed, releasing passenger hold");
        return releasePassenger();
    }
    // Never reseat from outside the vehicle, during an exit or over another occupant.
    if (!free) {
        if (++hold.missing >= (hold.extra ? 12 : 4)) {
            util::log("SEAT HOLD lost model=%016llX expected=%d actual=%d occupied=%d aboard=%d",
                      (unsigned long long)model(r.vehicle), hold.seat, actual, atTarget.valid(), seated);
            releasePassenger();
        }
        return;
    }
    if (drift == SeatDrift::Wait) return;
    util::log("SEAT HOLD drift model=%016llX expected=%d actual=%d corrections=%d",
              (unsigned long long)model(r.vehicle), hold.seat, actual, hold.corrections);
    if (drift == SeatDrift::Fallback) {
        if (unstable.vehicle != r.vehicle) unstable = {r.vehicle};
        unstable.mask |= 1u << (hold.seat + 1);
        const Ride ride = r;
        // A return to the previous seat is already a successful fallback.
        // Keep the shuffle guard in place through the delayed move to the wheel.
        if (hold.extra && actual >= 0 && actual < 3 && !risky(ride, actual + 1) &&
            occupantOf(ride.vehicle, actual) == ride.player) {
            hold.seat = actual;
            hold.extra = false;
            hold.corrections = hold.missing = 0;
            hold.settle = 0;
            playerGuard.enable(ride.player);
            trace("SEAT recovered cabin passenger hold");
            return report("Exterior position rejected. Holding the cabin seat.");
        }
        // Only a rejected exterior position may start a new cabin hold.
        // Chaining cabin fallbacks would restart the correction budget at each seat.
        int fallback = hold.extra ? hold.previous : -1;
        if (hold.extra && (fallback <= 0 || fallback >= r.count ||
                           risky(r, fallback) || stateOf(r, fallback) != State::Free))
            fallback = firstPassenger(ride);
        releasePassenger();
        if (fallback > 0) {
            report("Position rejected. Returning to a passenger seat.");
            return move(ride, fallback);
        }
        return report("Game keeps moving you. Passenger hold released.");
    }
    ++hold.corrections;
    if (hold.extra) hold.settle = util::now() + .5;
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
    } else if (q.seat >= 0 && passengerHold.extra && rideOf(q.player) == q.vehicle &&
               pending.remaining <= 0) {
        trace("SEAT extra not confirmed, checking cabin occupancy");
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
    if (pending.vehicle.valid()) return;
    if (stateOf(ride, index) != State::Free) return report("That seat is unavailable");
    if (index > 0) {
        const Ped driver = occupantOf(ride.vehicle, -1);
        if (driver.valid() && driver != ride.player && risky(ride, index))
            return report("Unstable position. Keeping the driver in place.");
        passengerHold = {ride, index - 1};
        passengerHold.extra = !rail(ride.vehicle) && (index >= 4 || risky(ride, index));
        if (passengerHold.extra) {
            passengerHold.settle = util::now() + .35;
            util::log("SEAT extra model=%016llX requested=%d", (unsigned long long)model(ride.vehicle), index - 1);
        }
        if (driver != ride.player) passengerHold.driver = driver;
        for (int i = 1; i < ride.count; ++i)
            if (occupantOf(ride.vehicle, i - 1) == ride.player) { passengerHold.previous = i; break; }
        trace(playerGuard.enable(ride.player) ? "SEAT PASSENGER flag51=1" : "SEAT PASSENGER flag51 unavailable");
    } else releasePassenger();
    pending = {ride.player, ride.vehicle, index - 1, 1.0};
    if (index > 0 && passengerHold.extra && nativeExists(0xEE3A097B6582F6EBull))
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
        v = interiorTarget(p);
        if (v.valid()) util::log("SEAT #%u metro interior passenger candidate only", marker);
    }
    if (!v.valid()) {
        v = target(p);
        logTarget("OBSERVE");
    }
    logState("OBSERVE", p, v, marker);
    if (liveVehicle(v)) {
        const int count = capacity(v);
        for (int i = -1; i < count - 1; ++i)
            if (occupantOf(v, i) == p) util::log("SEAT #%u verified occupant index=%d menu=%d", marker, i, i + 2);
    }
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
    // Road vehicles can advertise running boards and roof holds beyond
    // the normal passenger row. Leave those to explicit seat selection.
    const int end = rail(r.vehicle) ? r.count : std::min(r.count, 4);
    for (int i = 1; i < end; ++i)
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

bool relocateDriver(int first, Vehicle destination = {}) {
    Ride r = handoff.ride;
    if (destination.valid()) r = {r.player, destination, capacity(destination)};
    for (int index = first; index < r.count; ++index) {
        if (stateOf(r, index) != State::Free || risky(r, index)) continue;
        handoff.destination = r.vehicle;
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
        capacity(r.vehicle) != r.count || (rail(r.vehicle) && handoff.passenger < 0 && !stopped(r.vehicle)))
        return cancelHandoff("Driver change cancelled. Player or vehicle changed.");
    const Ped occupant = occupantOf(r.vehicle, -1);
    if (occupant.valid() && occupant != handoff.driver)
        return cancelHandoff("A different driver took the seat");
    if (handoff.passenger > 0) {
        // An empty wheel can mean the NPC is between seats, or has vanished.
        // Require two consecutive positive readings before taking the wheel.
        if (!npc(handoff.driver)) return cancelHandoff("Original driver unavailable. Entry cancelled.");
        const Vehicle destination = handoff.destination;
        if (destination != r.vehicle) {
            const auto cars = railway::formation(r.vehicle);
            if (std::find(cars.begin(), cars.end(), destination) == cars.end() ||
                capacity(destination) <= handoff.passenger)
                return cancelHandoff("Driver carriage changed. Entry cancelled.");
        }
        const bool seated = !occupant.valid() && stateOf(r, 0) == State::Free &&
            occupantOf(destination, handoff.passenger - 1) == handoff.driver;
        if (seated && handoff.confirmed) {
            driverCheck = {destination, handoff.driver, handoff.passenger, handoff.id, 2.0};
            handoff = {};
            move(r, 0);
            if (!pending.vehicle.valid()) driverGuard.release();
            return;
        }
        handoff.confirmed = seated;
        handoff.remaining -= dt;
        if (handoff.remaining > 0 || seated) return;
        if (destination == r.vehicle && occupant == handoff.driver && driving(occupant, r.vehicle) &&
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
    const Ped driver = occupantOf(v, -1);
    if (!driver.valid()) return move(ride, 0);
    if (driver == ride.player || !npc(driver) || !driving(driver, v))
        return report("Cannot move this driver");
    handoff = {ride, driver, marker, source};
    handoff.railMenu = railMenu;
    if (relocateDriver(1)) return;
    if (rail(v) && !stopped(v)) {
        // No platform ejection or unseated exchange on a moving train.
        for (Vehicle car : railway::formation(v))
            if (car != v && relocateDriver(1, car)) return;
        return cancelHandoff("No safe passenger seat for the moving train driver");
    }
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
    const Entity point = bench::findBench(p, v);
    if (!bench::freeBench(point, v)) {
        trace("SEAT BENCH no verified free point");
        return report("No free bench identified on this carriage. Board manually.");
    }
    boarding = {p, v, point, marker, 4.0};
    util::log("SEAT #%u BENCH requesting existing carriage point type=%08X", marker,
              vh::invoke<uint32_t>(bench::pointType, point));
    TASK::TASK_USE_SCENARIO_POINT(p, point, 0, -1, TRUE, FALSE, 0, FALSE, -1.f, FALSE, FALSE);
}

void verifyBench(double dt) {
    if (!boarding.point.valid()) return;
    boarding.remaining -= dt;
    const auto b = boarding;
    const bool valid = PLAYER::PLAYER_PED_ID() == b.player && alive(b.player) && liveVehicle(b.vehicle) &&
        TASK::DOES_SCENARIO_POINT_EXIST(b.point) && TASK::_GET_SCENARIO_POINT_ENTITY(b.point) == b.vehicle;
    const auto a = valid ? bench::activity(b.player) : bench::Activity{};
    const bool seated = valid && a.handle == b.point && bench::seated(b.player, b.vehicle, a);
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
    if (passenger && rail(v) && (ride.count <= 1 || metro(v))) {
        logActivity(p, v);
        return boardBench(p, v);
    }
    if (!ride.count) return report("No usable seats on this target. Aim at the cab.");
    if (passenger) {
        const int seat = firstPassenger(ride);
        if (seat < 0) return report("No safe passenger seat available");
        util::log("SEAT entry model=%016llX passenger index=%d", (unsigned long long)model(v), seat - 1);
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
    return liveVehicle(v) && rail(v) && bench::seated(p, v, bench::activity(p));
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
            if (bench::isBench(a.type) && std::find(cars.begin(), cars.end(), a.owner) != cars.end())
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

struct AisleExit {
    Ped player{};
    Vehicle cab{}, car{};
    bool subway = false;
    cabExit::Gesture gesture{};
};
AisleExit aisle;

// A Metrotrain has its own passenger aisle. The AML locomotive needs an
// actual first passenger coach. Never infer a link from nearby vehicles.
Vehicle passengerCar(Vehicle cab) {
    if (metro(cab)) return cab;
    const auto train = util::modelKey("train"), coach = util::modelKey("traincar2");
    if (!train || !coach || model(cab) != train) return {};
    const auto cars = railway::formation(cab);
    return cars.size() >= 2 && cars.front() == cab && model(cars[1]) == coach ? cars[1] : Vehicle{};
}

void enterAisle(const AisleExit& a) {
    const Ped p = a.player;
    const Vehicle car = a.car;
    if (passengerCar(a.cab) != car || !(distance(pos(p), pos(a.cab)) < 20.f) ||
        !(distance(pos(a.cab), pos(car)) < 36.f)) return trace("RAIL EXIT cancelled: formation or position changed");
    bool scanned = false;
    const auto people = game::pedsNear(p, 96, &scanned);
    if (!scanned || people.size() >= 96) return trace("RAIL EXIT cancelled: passenger scan incomplete");
    auto cast = [p](engine::Vec3 from, engine::Vec3 to, engine::Vec3* hit, engine::Handle* what) {
        return engine::world::probe(from, to, toHandle(p), hit, what);
    };
    const char* why = "invalid offset";
    for (float y : {a.subway ? 7.71f : 0.f, 2.5f, -2.5f}) {
        const Vector3 q{a.subway ? -.22f : 0.f, y, 2.14f};
        const auto start = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(car, q);
        if (!(distance(ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, start), q) < .1f)) continue;
        engine::Vec3 root{};
        why = cabExit::landing(toVec3(start), toHandle(car), cast, root);
        if (why) continue;
        const auto target = toVector3(root);
        const auto local = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, target);
        if (!(std::abs(local.x) < .6f && std::abs(local.y) < 9.f && local.z > 1.2f && local.z < 2.6f)) {
            why = "floor outside aisle bounds";
            continue;
        }
        if (std::any_of(people.begin(), people.end(), [&](Ped other) {
                return exists(other) && !(distance(pos(other), target) > .8f);
            })) {
            why = "aisle occupied";
            continue;
        }
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, target, FALSE, FALSE, FALSE, -1.f);
        if (a.subway) {
            if (ui::settings.experimental) railPassage::enteredAisle(p, car);
            if (railtrial::metroReceipt(car)) {
                if (metroMode == 1) util::notify("Face a side door or the cab for Y controls.");
                else util::notify("Native Y at doors. Change mode in Railway Research.");
            }
        }
        util::log("RAIL EXIT %s standing requested local=%.2f,%.2f,%.2f residual=%.2fm",
                  a.subway ? "metro" : "coach", local.x, local.y, local.z, distance(pos(p), target));
        return;
    }
    util::log("RAIL EXIT %s kept native exit: %s", a.subway ? "metro" : "coach", why);
}

void observeCabExit(Ped p, Vehicle v, bool down, bool fresh, bool allowed, double now) {
    if (!allowed || !alive(p)) { aisle = {}; return; }
    if (fresh && down && atControls(p, v) && stopped(v)) {
        aisle = {};
        const auto car = passengerCar(v);
        if (!car.valid() || !stopped(car)) return trace("RAIL EXIT native: no stopped passenger car");
        if (!checkExit || !nativeExists(0x5CE1AA79C886F927ull) || !nativeExists(0xAEF704E212175383ull) ||
            !nativeExists(0x4F1ED7B7E7660CD7ull) || !nativeExists(0xD3651963B68394E5ull) ||
            !nativeExists(0x53E25C7ADC65CCAEull) || !nativeExists(0x75A99B7EA928EC77ull))
            return trace("RAIL EXIT native: missing clearance or exit checks");
        aisle = {p, v, car, metro(v), {}};
        aisle.gesture.button.update(true, true, true, now);
        return trace("RAIL EXIT watching stopped cab");
    }
    if (!aisle.cab.valid()) return;
    if (p != aisle.player || (v.valid() && v != aisle.cab) || !railway::train(aisle.cab) ||
        !railway::train(aisle.car) || !stopped(aisle.cab) || !stopped(aisle.car)) {
        aisle = {};
        return trace("RAIL EXIT cancelled: driver, train or speed changed");
    }
    const bool clear = !v.valid() && !exiting(p, aisle.cab) && occupantOf(aisle.cab, -1) != p &&
                       !aboard(p, aisle.cab) && !ENTITY::GET_ENTITY_ATTACHED_TO(p).valid() &&
                       !bench::activity(p).point;
    const auto step = aisle.gesture.update(now, down, fresh, clear);
    if (step == cabExit::Step::Wait) return;
    const auto saved = aisle;
    aisle = {};
    if (step == cabExit::Step::Place) enterAisle(saved);
    else trace("RAIL EXIT cancelled: hold, second press or exit timeout");
}

// The driver exit is finished before this interaction starts. Use the
// occupied metro and its own local axes, never the spawner selection.
struct MetroDoor {
    Ped player{};
    Vehicle car{};
    int side = 0;
    float y = 0;
    Vector3 label{};
    unsigned receipt{}; // Pin both side-door gestures to the original local spawn.
    int index = -1;
    bool opening{};
};
struct CabTarget {
    Ped player{};
    Vehicle car{};
    unsigned id{};
    int side{};
    float y{};
    bool matches(const CabTarget& prior) const {
        return id && id == prior.id && player == prior.player && car == prior.car &&
               side == prior.side && std::abs(y - prior.y) <= .50f;
    }
};
struct ExitPrompt {
    CabTarget cab{}, pinnedCab{};
    vehicleInput::Button cabTap;
    MetroDoor shown{}, pinned{}, nativeAim{};
    vehicleInput::Button hold;
    double scanAt = 0;
    bool consumed = false;
};
ExitPrompt prompt;
bool cabCaptured = false;

MetroDoor findDoor(Ped p) {
    prompt.cab = {};
    prompt.nativeAim = {};
    if (!project || !camera || !game::rotUnitsKnown() || !CAM::IS_GAMEPLAY_CAM_RENDERING() ||
        !nativeExists(0x4F1ED7B7E7660CD7ull) || !nativeExists(0x53E25C7ADC65CCAEull) ||
        !nativeExists(0x75A99B7EA928EC77ull)) return {};
    const Vehicle car = interiorTarget(p);
    if (!car.valid() || !stopped(car) || ENTITY::GET_ENTITY_ATTACHED_TO(p).valid()) return {};
    const auto act = bench::activity(p);
    if (act.active == 1 || act.task == 1 || act.point ||
        (nativeExists(0x86DCF03D57F755E2ull) && PED::IS_PED_SITTING_IN_VEHICLE(p, car))) return {};
    const Vector3 here = pos(p);
    const auto q = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, here);
    const auto dir = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    const auto facing = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car,
        game::vec(here.x + dir.x, here.y + dir.y, here.z + dir.z));
    if (metroExit::cabFacing(q.x, q.y, q.z, facing.x - q.x, facing.y - q.y)) {
        const auto id = railtrial::metroReceipt(car, true);
        if (id) {
            const Ride ride{p, car, capacity(car)};
            const int side = metroSide == 1 ? -1 : metroSide == 2 ? 1 : 0;
            if (ride.count > 0 && stateOf(ride, 0) == State::Free) prompt.cab = {p, car, id, side, q.y};
        }
        return {};
    }
    const int side = metroExit::direction(q.x, facing.x - q.x, facing.y - q.y);
    if (!side) return {};
    auto miss = [&](const char* reason) -> MetroDoor {
        static double nextMessage = 0;
        const double now = util::now();
        if (now >= nextMessage || now + 4. < nextMessage) {
            util::log("RAIL EXIT door scan side=%d player=%.2f,%.2f,%.2f reason=%s",
                      side, q.x, q.y, q.z, reason);
            nextMessage = now + 4.;
        }
        return {};
    };
    // Intersect the player's view direction with the wall at door height.
    const float wall = float(side) * 1.42f;
    const float y = q.y + (wall - q.x) * (facing.y - q.y) / (facing.x - q.x);
    if (!(std::abs(q.y - y) < .96f)) return {};
    const int index = metroExit::doorway(y);
    // Keep NPC service doors native. Only assist a verified local metro
    // with its complete formation at rest, including for an already open door.
    const unsigned id = metroMode == 1 ? railtrial::metroReceipt(car, false, true) : 0;
    if (!id) {
        if (index >= 0 && metroExit::doorway(q.y) == index)
            prompt.nativeAim = {p, car, side, y, {}, 0, index};
        return {};
    }
    const auto anchor = game::offset(car, wall, y, q.z + .30f);
    float x{}, sy{};
    if (!projectPoint(anchor, x, sy)) return miss("door off screen");
    if (index >= 0 && metroExit::doorway(q.y) == index && vdoors::canOpenMetroDoor(car, side, index))
        return {p, car, side, y, anchor, id, index, true};
    if (!vdoors::openPanel(car, side)) return miss("no open panel");
    auto clear = [&](float x1, float x2, float along, float height) {
        const auto from = game::offset(car, x1, along, height);
        const auto to = game::offset(car, x2, along, height);
        return engine::world::probe(toVec3(from), toVec3(to), toHandle(p), nullptr, nullptr) ==
               engine::world::Probe::Clear;
    };
    float through{};
    if (!metroExit::passage(side, y, q.z, q.y, through, clear)) return miss("no clear doorway");
    const auto label = game::offset(car, wall, through, q.z + .30f);
    if (!projectPoint(label, x, sy)) return miss("passage off screen");
    return {p, car, side, through, label, id, metroExit::doorway(through), false};
}

bool leaveDoor(const MetroDoor& door) {
    const auto p = door.player;
    const auto car = door.car;
    const auto q = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, pos(p));
    auto cast = [p](engine::Vec3 a, engine::Vec3 b, engine::Vec3* at, engine::Handle* obj) {
        return engine::world::probe(a, b, toHandle(p), at, obj);
    };
    auto stable = [](engine::Handle owner) {
        if (!owner.valid()) return true;
        const auto e = toEntity(owner);
        return nativeExists(0x5C8A0210F5D85AB9ull) && nativeExists(0x5F09479E79B97520ull) &&
               exists(e) && ENTITY::IS_ENTITY_AN_OBJECT(e) && ENTITY::IS_ENTITY_STATIC(e);
    };
    bool ok = false;
    const auto people = game::pedsNear(p, 96, &ok);
    if (!ok || people.size() >= 96) return false;
    const auto vehicles = game::vehiclesNear(p, 96, &ok);
    if (!ok || vehicles.size() >= 96) return false;
    for (float across : {2.35f, 2.8f}) {
        const auto start = game::offset(car, door.side * across, door.y, q.z);
        if (!(distance(pos(p), start) < 3.5f)) continue;
        engine::Vec3 root{};
        if (!metroExit::landing(toVec3(start), cast, stable, root)) continue;
        const auto target = toVector3(root);
        const auto local = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, target);
        if (!(door.side * local.x > 2.f && std::abs(local.y - door.y) < .3f)) continue;
        if (std::any_of(people.begin(), people.end(), [&](Ped other) {
            return exists(other) && !(distance(pos(other), target) > .95f);
        })) continue;
        if (std::any_of(vehicles.begin(), vehicles.end(), [&](Vehicle other) {
            if (other == car || !liveVehicle(other)) return false;
            if (!rail(other)) return !(distance(pos(other), target) > 3.2f);
            const auto at = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(other, target);
            return std::abs(at.x) < 2.2f && std::abs(at.y) < 14.f && std::abs(at.z) < 5.f;
        })) continue;
        if (!stopped(car) || interiorTarget(p) != car) return false;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, target, FALSE, FALSE, FALSE, -1.f);
        util::log("RAIL EXIT doorway side=%d y=%.2f residual=%.2fm", door.side, door.y, distance(pos(p), target));
        return true;
    }
    return false;
}

// Only consume an initial press on a displayed doorway. Never take over
// a hold that started at a bench, in another vehicle or in a menu.
bool exitPad(Ped p, bool allowed, bool down, bool fresh, double now) {
    if (!allowed || ui::hidden() || !alive(p)) {
        const bool held = prompt.consumed;
        prompt = {};
        prompt.consumed = held && down;
        return held;
    }
    if (prompt.consumed && !prompt.hold.armed) {
        prompt.consumed = down;
        return true;
    }
    const auto prior = prompt.shown;
    const bool finishing = prompt.hold.armed && now - prompt.hold.since >= vehicleInput::holdSeconds;
    const bool cabFinish = prompt.cabTap.armed && (!down || now - prompt.cabTap.since >= vehicleInput::holdSeconds);
    if (fresh || finishing || cabFinish || now >= prompt.scanAt || now < prompt.scanAt - .25) {
        prompt.shown = findDoor(p);
        prompt.scanAt = now + .15;
        if (prompt.shown.side && (!prior.side || prompt.shown.receipt != prior.receipt ||
                                  prompt.shown.opening != prior.opening || prompt.shown.index != prior.index ||
                                  prompt.shown.side != prior.side))
            util::log("RAIL %s prompt side=%d y=%.2f spawnId=%u", prompt.shown.opening ? "OPEN" : "EXIT",
                      prompt.shown.side, prompt.shown.y, prompt.shown.receipt);
    }
    const auto& seen = prompt.shown;
    auto matches = [&](const MetroDoor& d) {
        return d.player == p && seen.player == p && seen.car == d.car &&
               seen.receipt == d.receipt && seen.opening == d.opening && seen.index == d.index &&
               metroExit::sameDoor(seen.side, seen.y, d.side, d.y);
    };
    if (fresh && down && !prompt.consumed && matches(prior)) {
        prompt.consumed = true;
        prompt.pinned = seen;
        prompt.hold.update(true, true, true, now);
        return true;
    }
    if (!prompt.consumed) return false;
    if (!down || !matches(prompt.pinned) || fresh || !(now >= prompt.hold.since)) {
        prompt.hold = {};
        prompt.consumed = down;
        return true;
    }
    if (prompt.hold.update(true, false, true, now) == vehicleInput::Action::Hold) {
        if (seen.opening) {
            // One gesture requests only the facing doorway. Even if it
            // opens immediately, the user must release Y before exiting.
            if (!vdoors::openMetroDoor(seen.car, seen.side, seen.index, seen.receipt))
                util::notify("Door unavailable. Check the train and try again.");
        } else if (!leaveDoor(seen)) {
            trace("RAIL EXIT doorway cancelled: landing unavailable");
            util::notify("No clear landing. Try a different door.");
        }
        prompt.shown = {};
    }
    return true;
}

// Only a visible, confirmed lead-cab cue owns a fresh Y press. Keep it
// through release, even if the view changes or the user opens the menu.
bool cabPad(Ped p, const CabTarget& prior, bool allowed, bool down, bool fresh, double now) {
    auto& button = prompt.cabTap;
    const bool ready = allowed && prompt.cab.id && prompt.cab.player == p && !prompt.shown.side && !prompt.consumed;
    if (!cabCaptured) {
        if (!ready || !fresh || !down || !prompt.cab.matches(prior)) return false;
        cabCaptured = true;
        prompt.pinnedCab = prompt.cab;
        button.update(true, true, true, now);
        util::log("RAIL CAB armed spawnId=%u side=%d", prompt.cab.id, prompt.cab.side);
        return true;
    }
    cabCaptured = down;
    if (!ready || fresh || !button.armed || !(now >= button.since) || !prompt.cab.matches(prompt.pinnedCab)) {
        button = {};
        return true;
    }
    const auto action = button.update(down, false, true, now);
    if (action == vehicleInput::Action::None) return true;
    const auto target = prompt.cab;
    const Ride ride{p, target.car, capacity(target.car)};
    if (ride.count <= 0 || stateOf(ride, 0) != State::Free || busy()) return true;
    const double elapsed = now - button.since;
    prompt = {};
    if (action == vehicleInput::Action::Tap) {
        util::log("RAIL CAB tap spawnId=%u t=%.3f", target.id, elapsed);
        move(ride, 0);
    } else if (down && target.side) {
        // Assisted placement beside the cab. Reuse the side-exit checks
        // for floor, headroom, obstructions and a still-stopped carriage.
        // Never eject a driver, change the doors or try the other side.
        const bool placed = leaveDoor({p, target.car, target.side, target.y, {}});
        util::log("RAIL CAB hold spawnId=%u t=%.3f side=%d placed=%d", target.id, elapsed, target.side, int(placed));
        if (!placed) util::notify("No clear landing on that side. Check Rail Driver Exit.");
    }
    return true;
}

void drawExit() {
    if (ui::hidden() || ui::isOpen() || util::now() > prompt.scanAt + .15) return;
    if (prompt.cab.id && !prompt.shown.side && (!cabCaptured || prompt.cabTap.armed)) {
        const float w = ui::PX(224), h = ui::PY(prompt.cab.side ? 52.f : 28.f);
        ui::rect(.5f - w * .5f, .78f - h * .5f, w, h, 0x0A0713E8);
        ui::rect(.5f - w * .5f, .78f + h * .5f, w, ui::PY(2), 0xFF409E90);
        ui::text(i18n::tr("Tap Y to enter cab"), .5f, .78f - (prompt.cab.side ? ui::PY(11) : 0.f), .014f, 0xFFFFFFFF, 1);
        if (prompt.cab.side) {
            ui::text(prompt.cab.side < 0 ? i18n::tr("Hold Y to exit left") : i18n::tr("Hold Y to exit right"),
                     .5f, .78f + ui::PY(11), .014f, 0xFFFFFFFF, 1);
            if (prompt.cabTap.armed) {
                const auto progress = float(std::clamp((util::now() - prompt.cabTap.since) / vehicleInput::holdSeconds, 0., 1.));
                ui::rect(.5f - w * .5f, .78f + h * .5f, w * progress, ui::PY(3), 0xFF409EFF);
            }
        }
        return;
    }
    if (!prompt.shown.side) return;
    float x{}, y{};
    if (!projectPoint(prompt.shown.label, x, y)) return;
    const auto text = prompt.shown.opening ? i18n::tr("Hold Y to open") : i18n::tr("Hold Y to exit");
    const float w = ui::PX(144), h = ui::PY(28);
    x = std::clamp(x, w * .5f, 1.f - w * .5f);
    y = std::clamp(y, h, 1.f - h);
    ui::rect(x - w * .5f, y - h * .5f, w, h, 0x0A0713E8);
    const float progress = prompt.hold.armed ?
        float(std::clamp((util::now() - prompt.hold.since) / vehicleInput::holdSeconds, 0., 1.)) : 0.f;
    ui::rect(x - w * .5f, y + h * .5f, w, ui::PY(2), 0xFF409E90);
    if (progress > 0.f) ui::rect(x - w * .5f, y + h * .5f, w * progress, ui::PY(3), 0xFF409EFF);
    ui::text(text, x, y, .014f, 0xFFFFFFFF, 1);
}
} // namespace

int kickMenu() { return kicks; }
int railKickMenu() { return railKicks; }
int& railExitSide() { return metroSide; }
int& metroDoorInput() { return metroMode; }

void logMarker() {
    if (!supported()) return report("Seat controls unavailable");
    mark();
}

bool drivingRail(Vehicle v) { return supported() && atControls(game::me(), v); }

WORD roadPad(WORD down, WORD fresh, WORD blocked, double now, bool enabled, bool pedals, WORD& hide, WORD& pass) {
    using namespace vehicleInput;
    WORD scope = 0;
    Ped p{}, driver{};
    Vehicle v{}, t{};
    bool nearMetro = false, assistedMetro = false;
    const bool suppressY = railPress;
    railPress = railPress && (down & y);
    if (enabled && supported() && pads::cameraPadKept() && !busy()) {
        p = game::me();
        if (alive(p)) v = game::vehicle();
    }
    railPassage::observeY(p.valid() && !(blocked & y) && !ui::hidden() && ui::settings.experimental,
                          (down & y) != 0, now);
    // A cue hidden after a stall cannot arm a new tap. Never reuse an
    // earlier press across a time discontinuity either.
    const bool cueCurrent = now >= prompt.scanAt - .16 && now <= prompt.scanAt + .15;
    if (!cueCurrent) {
        prompt.cabTap = {};
        prompt.hold = {};
        prompt.shown = {};
    }
    const auto priorCab = cueCurrent ? prompt.cab : CabTarget{};
    const bool solo = !pedals && !(down & ~y) && !(fresh & ~y);
    const bool doorInput = exitPad(p, solo && p.valid() && !v.valid() && !(blocked & y) && !suppressY &&
                        !aisle.cab.valid(), (down & y) != 0, (fresh & y) != 0, now);
    const bool cabInput = cabPad(p, priorCab, !doorInput && solo,
                              (down & y) != 0, (fresh & y) != 0, now);
    if (p.valid() && !cabInput) {
        // Observe a real aisle press without requesting, hiding or replaying Y.
        const bool onFootY = !v.valid() && (fresh & ~blocked & y) && alive(p);
        // Include the sill for observation and to veto a crosshair takeover.
        // Never grant an exit or a seat move via this wider query.
        bool passengerArea = false;
        const Vehicle interior = onFootY ? interiorTarget(p, true, &passengerArea) : Vehicle{};
        nearMetro = passengerArea;
        if (interior.valid() && !suppressY && !prompt.cabTap.armed && ui::settings.experimental) {
            const auto& aim = prompt.nativeAim;
            assistedMetro = metroMode == 1 && railtrial::metroReceipt(interior, false, true);
            if (!doorInput && !assistedMetro && aim.player == p && aim.car == interior && aim.side)
                vdoors::yieldMetroDoor(interior, aim.side, aim.index);
            vdoors::watchMetroExit(interior, doorInput);
            railPassage::beginMetro(p, interior, doorInput, now);
        }
        // On foot, Y follows the camera independently of the menu's targeting mode.
        if (!passengerArea && !doorInput && !prompt.cabTap.armed && onFootY && !rideOf(p, true).valid() &&
            nativeExists(0x6C660BB25792A0F9ull)) {
            const Vehicle hit = underCrosshair(p, 100.f, {}, true, true);
            // Leave the normal hold-Y bench interaction alone in the metro aisle.
            if (liveVehicle(hit) && rail(hit) && !interior.valid() &&
                boardCab(railspawn::isLead(model(hit)), capacity(hit), distance(pos(p), pos(hit)))) {
                railPress = true;
                trace("RAIL Y driver request");
                takeDriver(hit);
            }
        }
        if (liveVehicle(v) && !rail(v) && !exiting(p, v)) {
            driver = occupantOf(v, -1);
            if (driver == p) {
                t = trailers::attachedTrailer();
                if (t.valid()) scope = right;
            } else if (occupantOf(v, 0) == p) {
                const auto* m = models::find(models::VEHICLES, game::modelOf(v));
                if (m && m->category != "Boats" && m->category != "Planes" &&
                    m->category != "Helicopters" && m->category != "Trailers & Trains") {
                    scope = left;
                    if (npc(driver)) scope |= y;
                }
            }
        }
    }
    // Observe the real exit without eating or replaying the driver's Y.
    if (aisle.cab.valid() || (fresh & y))
        observeCabExit(p, v, (down & y) != 0, (fresh & y) != 0,
                       p.valid() && !(blocked & y) && !railPress && !suppressY, now);
    // An explicit exit always wins over stabilising an exterior seat.
    if (enabled && (fresh & ~blocked & y) && passengerHold.extra && !(scope & y)) releasePassenger();
    if (v != roadRide || t != roadTrailer || driver != roadDriver || p != roadPlayer) {
        const WORD held = road.consumed;
        road = {};
        road.consumed = held;
        if (v != roadRide || p != roadPlayer) {
            turnSignal = 0;
            railTap.button = {};
        }
        roadRide = v; roadPlayer = p; roadDriver = driver; roadTrailer = t;
    }
    const bool checkingRail = railTap.captured || (fresh & (left | right));
    const bool ready = checkingRail && !pedals && p.valid() && v.valid() && !suppressY && !railPress && !aisle.cab.valid() &&
                       atControls(p, v) && railspawn::isLead(model(v)) && railway::stopped(v) && vdoors::canToggleRailSide();
    const auto tap = railTap.update(ready, down, fresh, blocked, now);
    if (tap.side) vdoors::toggleRailSide(v, tap.side);
    const auto input = road.update(scope, down, fresh, blocked, now);
    hide |= input.hide;
    pass = WORD((pass & ~input.hide) | input.pass);
    if (doorInput || railPress || suppressY) { hide |= y; pass &= WORD(~y); }
    if (input.releaseSeat) {
        trace(input.pass == left ? "SEAT hold Y: takeover requested" : "SEAT tap Y: exit requested");
        releasePassenger();
    }
    if (input.indicator && game::nativeOk(0x1561A233A564614Aull)) {
        const BOOL side = input.indicator == left;
        turnSignal = turnSignal == input.indicator ? 0 : input.indicator;
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, !side, FALSE);
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, side, turnSignal != 0);
    }
    const WORD consumed = WORD(tap.hide | (cabInput || doorInput ? y : 0));
    hide |= consumed;
    pass &= WORD(~consumed);
    if (nearMetro && ui::settings.experimental)
        util::log("RAIL INPUT mode=%s overlay=%d hidden=%d replay=%d", assistedMetro ? "assisted" : "native",
                  int(doorInput), int((hide & y) != 0), int((pass & y) != 0));
    return consumed;
}

Vehicle currentRail() {
    if (!supported()) return {};
    const Ped p = game::me();
    if (!alive(p)) return {};
    const Vehicle v = rideOf(p, true);
    return liveVehicle(v) && rail(v) && !exiting(p, v) ? v : Vehicle{};
}

// Despawning cares about the selected car, never the distance of someone
// on the platform. A bench, handrail or standing aisle has no vehicle seat.
bool ridingCar(Ped person, Vehicle car) {
    if (!exists(person) || !liveVehicle(car)) return false;
    const auto where = pos(person);
    if (distance(where, pos(car)) > 24.f) return false;
    const auto normal = PED::GET_VEHICLE_PED_IS_USING(person, FALSE);
    if (normal.valid()) return normal == car;
    if (aboard(person, car)) return true;
    const auto attached = nativeExists(0x75A99B7EA928EC77ull) ? ENTITY::GET_ENTITY_ATTACHED_TO(person) : Entity{};
    if (attached.valid()) return attached == car;
    const auto activity = bench::activity(person);
    if (activity.point && activity.owner.valid()) return activity.owner == car;
    if (!nativeExists(0xD3651963B68394E5ull)) return false;
    const auto q = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, where);
    if (!(std::abs(q.x) <= 1.55f && std::abs(q.y) <= 13.f && q.z > .15f && q.z < 6.f)) return false;
    if (nativeExists(0x5CE1AA79C886F927ull) && nativeExists(0xAEF704E212175383ull)) {
        const auto start = toVec3(where);
        engine::Handle floor{};
        if (engine::world::probe(start, {start.x, start.y, start.z - 1.55f}, toHandle(person), nullptr, &floor)
            == engine::world::Probe::Hit) return floor == toHandle(car);
    }
    return (metro(car) || model(car) == util::modelKey("traincar2")) &&
           std::abs(q.x) <= 1.1f && std::abs(q.y) <= 10.f && q.z >= 1.2f && q.z <= 2.6f;
}

Vehicle metroInterior() {
    if (!supported()) return {};
    const Ped p = game::me();
    return alive(p) ? interiorTarget(p) : Vehicle{};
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
    if (!supported() || !alive(p) || !liveVehicle(v) || !rail(v))
        return report("Aim at a train or choose a carriage while aboard");
    if (busy()) return report("Wait for the seat change to finish");
    if (onCarriageBench(p, v)) return report("Already on a bench in this carriage");
    const Ride r{p, v, capacity(v)};
    logState("RAIL_PASSENGER", p, v, ++marker);
    const int free = benchOnly || metro(v) ? -1 : firstPassenger(r);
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
    drawExit();
    if (!aiming() || !supported()) return;
    if (!snap() && showDot) {
        drawRect(0.4975f, 0.4955f, 0.005f, 0.009f, 0x101015EFu);
        drawRect(0.4985f, 0.4973f, 0.003f, 0.0054f, 0xFF409EFFu);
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
        previewIn = snap() ? 0.15 : 0.05;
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
    prompt = {};
    cabCaptured = false;
    aisle = {};
    road = {};
    railTap = {};
    roadRide = roadTrailer = {};
    roadPlayer = roadDriver = {};
    turnSignal = 0;
    railPress = false;
    stopHolding();
    pending = {};
    motion = {};
    driverCheck = {};
    unstable = {};
    confirmation = {};
    preview = railRide = {};
    previewIn = scanIn = refreshIn = 0;
    metroSide = 1;
    metroMode = 1;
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
        .toggle("Highlight Target", &showFrame, "Draw a pink frame over the target without changing its paint.")
        .info("Target Distance", "Measured from the player.", distanceText);
    ui::get(page)
        .action("Get in Driver Seat", "Target a different vehicle. Use Switch Seat for your current driver.",
                [] { enter(false); }).val([] { return ui::selected() == 0 ? distanceText() : ""; })
        .action("Get in Passenger Seat", "In the front passenger seat, tap Y to exit or hold Y to take over from an NPC. D-pad left signals.",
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
