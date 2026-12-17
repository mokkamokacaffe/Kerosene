// Standalone prototype for #234. Uses the public addon ABI and ViceHook SDK.
#define NOMINMAX
#include "kerosene_addon.h"
#include "natives.h"
#include <cmath>
#include <cstdio>

namespace {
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
double refreshIn;
bool freeAim, camera, project, checkExit;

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
Vector3 ahead(Vector3 from, Vector3 r, float unit) {
    const float pitch = r.x * unit, yaw = r.z * unit;
    const float horizontal = 150.f * std::cos(pitch);
    return {from.x - horizontal * std::sin(yaw), from.y + horizontal * std::cos(yaw),
            from.z + 150.f * std::sin(pitch)};
}

bool centered(Vector3 point) {
    alignas(16) float x[4]{}, y[4]{};
    return project && GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(point, reinterpret_cast<Any>(x), reinterpret_cast<Any>(y))
        && std::fabs(x[0] - 0.5f) < 0.005f && std::fabs(y[0] - 0.5f) < 0.005f;
}

Entity underCrosshair(Ped p) {
    // A positive free-aim hit on a person or object also ends the search. Never pick a nearby car.
    Entity e{};
    if (freeAim && PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(PLAYER::GET_PLAYER_INDEX(), reinterpret_cast<Any>(&e)))
        return e;
    if (!camera || !CAM::IS_GAMEPLAY_CAM_RENDERING()) return {};
    const Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD(), r = CAM::GET_GAMEPLAY_CAM_ROT(2);
    if (!std::isfinite(r.x) || !std::isfinite(r.z)) return {};
    Vector3 to = ahead(from, r, 0.01745329252f);
    if (std::fabs(r.x) <= 3.2f && std::fabs(r.z) <= 6.4f && (r.x != 0 || r.z != 0)) {
        const Vector3 radians = ahead(from, r, 1.f);
        const bool deg = centered(to), rad = centered(radians);
        if (deg == rad) return {};
        if (rad) to = radians;
    }
    // Same first-hit probe as src/sandbox.cpp. Include the world and props so walls block selection.
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, p, 7);
    alignas(16) uint64_t hit[2]{}, end[2]{}, normal[2]{}, entity[2]{};
    const auto status = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, entity, FALSE);
    if (status != 2 || !(hit[0] & 0xff)) return {};
    return {entity[0], entity[1]};
}

int capacity(Vehicle v) {
    const int passengers = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v);
    return passengers >= 0 && passengers < maxSeats ? passengers + 1 : 0;
}

Ride currentRide() {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p)) return {};
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (!alive(v) || exiting(p, v)) return {};
    return {p, v, capacity(v)};
}

// Menu row 0 is script seat -1 (driver). An empty seat can still be reserved.
State stateOf(const Ride& r, int index) {
    const Ped occupant = VEHICLE::GET_PED_IN_VEHICLE_SEAT(r.vehicle, index - 1);
    if (occupant == r.player) return State::Current;
    if (occupant.valid() || !VEHICLE::IS_VEHICLE_SEAT_FREE(r.vehicle, index - 1)) return State::Occupied;
    return State::Free;
}

void verifyMove(double dt) {
    if (!pending.vehicle.valid()) return;
    const Request q = pending;
    pending.remaining -= dt;
    if (q.player != PLAYER::PLAYER_PED_ID() || !alive(q.player) || !alive(q.vehicle)) {
        report("Seat change cancelled. Player or vehicle changed.");
    } else if (PED::GET_VEHICLE_PED_IS_USING(q.player, FALSE) == q.vehicle &&
               VEHICLE::GET_PED_IN_VEHICLE_SEAT(q.vehicle, q.seat) == q.player) {
        reportSeat("Now in seat", q.seat);
    } else if (pending.remaining > 0) return;
    else reportSeat("Could not confirm seat", q.seat);
    pending = {};
    refreshIn = 0;
}

void move(const Ride& ride, int index) {
    if (pending.vehicle.valid()) return;
    if (stateOf(ride, index) != State::Free) return report("That seat is unavailable");
    pending = {ride.player, ride.vehicle, index - 1, 1.0};
    PED::SET_PED_INTO_VEHICLE(ride.player, ride.vehicle, index - 1);
    verifyMove(0);  // subsequent ticks only read the result, never repeat a move
}

void KEROSENE_CALL drive(void*) {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (!alive(p) || pending.vehicle.valid()) return;
    if (exists(PED::GET_VEHICLE_PED_IS_USING(p, FALSE))) return report("Exit first or use Switch Seat");
    const Entity v = underCrosshair(p);
    if (!exists(v) || !ENTITY::IS_ENTITY_A_VEHICLE(v) || !alive(v)) return report("Aim directly at a vehicle");
    const int count = capacity(v);
    if (!count) return report("Vehicle seat count unavailable");
    move({p, v, count}, 0);
}

void KEROSENE_CALL switchSeat(void* user) {
    const Ride r = currentRide();
    if (!r.count || r.player != displayed.player || r.vehicle != displayed.vehicle || r.count != displayed.count)
        return report("Vehicle changed. Check the seat list.");
    int current = -1;
    for (int i = 0; i < r.count; ++i)
        if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(r.vehicle, i - 1) == r.player) { current = i; break; }
    if (current < 0) return report("Wait until you are seated");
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
    void* c = host->context;
    if (!(host->get_state(c) & KEROSENE_STATE_MENU_OPEN)) { refreshIn = 0; return; }
    refreshIn -= dt;
    if (refreshIn > 0) return;
    refreshIn = 0.2;
    const Ride r = currentRide();
    if (r.vehicle != displayed.vehicle || r.count != displayed.count || r.player != displayed.player) {
        host->item_set_visible(c, nextButton, r.count != 0);
        host->item_set_visible(c, message, r.count == 0);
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
    std::snprintf(out->version, sizeof out->version, "0.1.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!api || api->abi_major != KEROSENE_ADDON_ABI_MAJOR || !KEROSENE_API_HAS(api, get_state))
        return KEROSENE_UNSUPPORTED_ABI;
    host = api;
    displayed = {};
    pending = {};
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
    const auto button = api->add_action(c, page, "Drive That Vehicle", "On foot, aim at a vehicle with a free driver seat.", drive, nullptr);
    if (!button || !api->add_link(c, page, "Switch Seat", "Choose a free seat without leaving your vehicle.", seats))
        return KEROSENE_ERROR;
    if (!freeAim && !camera) api->item_set_badge(c, button, KEROSENE_BADGE_NA);
    message = api->add_info(c, seats, "Get in a vehicle", "The list follows your current vehicle.", nullptr, nullptr);
    nextButton = api->add_action(c, seats, "Next Available Seat", "Skip occupied seats and wrap around.", switchSeat, nullptr);
    if (!message || !nextButton || api->item_set_visible(c, nextButton, 0) != KEROSENE_OK) return KEROSENE_ERROR;
    return api->register_tick(c, tick, nullptr);
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown() {
    host = nullptr;
    displayed = {};
    pending = {};
}
}
