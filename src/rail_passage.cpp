// Single-player rail door diagnostics. Read-only casts at a pinned, car-local doorway.
#include "kerosene.h"
#include "rail_passage.h"

namespace railPassage {
namespace {
struct Watch {
    Ped player{};
    Vehicle car{};
    Line line{};
    double start{}, next{};
};
Watch metro, cab;
bool trackingY = false;
unsigned press = 0;

// The same optional scenario observations as the seat marker. They describe
// player activity, not a particular arm animation or a door interaction.
struct Activity {
    int active = -1, task = -1;
    unsigned type{};
};
Activity activity;
void observeActivity(Ped p, double elapsed) {
    Activity a;
    if (game::nativeOk(0x7F07AEBCA854B5CFull)) a.active = PED::IS_PED_USING_ANY_SCENARIO(p, FALSE) != FALSE;
    if (game::nativeOk(0x37863328D6A1C331ull)) a.task = TASK::PED_HAS_USE_SCENARIO_TASK(p) != FALSE;
    if ((a.active == 1 || a.task == 1) && game::nativeOk(0xAA78625DD2FA8E44ull))
        a.type = static_cast<unsigned>(TASK::_GET_SCENARIO_POINT_TYPE_PED_IS_USING(p));
    if (elapsed == 0. || a.active != activity.active || a.task != activity.task || a.type != activity.type)
        util::log("RAIL ACTIVITY press=%u t=%.2f scenario=%d task=%d type=%08X",
                  press, elapsed, a.active, a.task, a.type);
    activity = a;
}

bool supported() {
    return ui::settings.experimental &&
           game::nativeOk(0x6C660BB25792A0F9ull) && game::nativeOk(0xD3651963B68394E5ull) &&
           game::nativeOk(0x4F1ED7B7E7660CD7ull) && game::nativeOk(0x5CE1AA79C886F927ull) &&
           game::nativeOk(0xAEF704E212175383ull);
}

// Read speed as evidence only. A moving or unmeasured car never grants
// input authority, and must not cancel a passenger observation.
bool observable(Vehicle car) {
    const auto model = util::modelKey("metrotrain2");
    return model && railway::train(car) && game::modelOf(car) == model;
}

float speedMetres(Vehicle car) {
    if (!game::nativeOk(0x5ACC207E04945AEFull)) return -1.f;
    const float speed = ENTITY::GET_ENTITY_SPEED(car);
    return std::isfinite(speed) ? std::fabs(speed) : -1.f;
}

bool localPlayer(Ped p, Vehicle v, Vector3& q) {
    const auto here = game::coords(p);
    q = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, here);
    if (!(std::abs(q.x) <= 8.f && std::abs(q.y) <= 18.f && std::abs(q.z) <= 6.f)) return false;
    return game::dist(here, game::offset(v, q.x, q.y, q.z)) < .10f;
}

Reading measure(const char* kind, const Watch& w, bool detail, float spread) {
    const auto car = w.car;
    const auto cast = [&](float a, float b, float y, float z, engine::Handle& owner) {
        const auto start = game::offset(car, a, y, z);
        const auto end = game::offset(car, b, y, z);
        engine::Vec3 hit{};
        const auto result = engine::world::probe(toVec3(start), toVec3(end), toHandle(w.player), &hit, &owner);
        if (detail && result == engine::world::Probe::Hit) {
            const auto local = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, toVector3(hit));
            util::log("RAIL PASSAGE %s sample=%.2f,%.2f hit=%.2f,%.2f,%.2f owner=%s", kind,
                      y, z, local.x, local.y, local.z, !owner.valid() ? "world" : owner == toHandle(car) ? "car" : "other");
        }
        return result;
    };
    return inspect(w.line, toHandle(car), cast, spread);
}

void observe(const char* kind, const Watch& w, double elapsed, bool detail) {
    if (!w.line.valid()) return;
    const auto r = measure(kind, w, detail, .21f);
    util::log("RAIL PASSAGE %s t=%.2f x=%.2f..%.2f y=%.2f z=%.2f clear=%02X car=%02X other=%02X world=%02X unknown=%02X",
              kind, elapsed, w.line.from, w.line.to, w.line.y, w.line.z, r.clear, r.car, r.other, r.world, r.unknown);
}
bool seated(const Watch& w) {
    return game::vehicle().valid() ||
           (game::nativeOk(0x86DCF03D57F755E2ull) && PED::IS_PED_SITTING_IN_VEHICLE(w.player, w.car));
}

// Compare actual passage width, independently of the eight readable slots.
// A clear ray is not permission to move the player or command a panel.
void width(const Watch& w, unsigned id, int side, int door, const char* source, double elapsed) {
    Watch sample = w;
    sample.line = doorCentre(side, door);
    if (!sample.line.valid()) return;
    const auto r = measure("paired", sample, false, .40f);
    util::log("RAIL PAIR source=%s spawnId=%u local=%d y=%.2f t=%.2f clear=%02X car=%02X other=%02X world=%02X unknown=%02X seated=%d",
              source, id, side, sample.line.y, elapsed, r.clear, r.car, r.other, r.world, r.unknown, int(seated(w)));
}

struct Scan {
    Watch watch{};
    unsigned id{};
    int side{}, door{};
    bool open{};
};
Scan scans[2]{};
struct OperatorScan {
    Watch watch{};
    unsigned id{}, clear{}, carHit{}, unknown{};
    int side{}, step{};
    bool open{}, inAisle{};
    double last{};
};
OperatorScan op;
unsigned observedId = 0;
int observedDoor = -1, observedSide = 0;

// Seated casts have returned clear even against closed doors. Compare only
// matching on-foot samples, pinned to the same car, end, side and Y press.
struct Profile {
    int step{};
    double next{};
    Reading before[2]{};
    unsigned initial{}, finalClear{}, opened{};
    bool paired{}, verify{}, tail{}, overlay{}, held{};
    bool baselineKnown = true, resolved = true;
    // A passed-through press on a local spawn can never arm the partner
    // controller, including when the game itself opens the door in motion.
    bool passive() const { return observedId && !overlay; }
    double last{};
};
Profile profile;

// Preserve the wider diagnostic trace, but never associate a profile with a
// passenger who changed sides, crossed the sill, sat down or left this door.
bool atEndDoor(const Vector3& q) {
    return std::abs(q.x) <= 1.15f && q.x * observedSide >= 0.f &&
           metroExit::doorway(q.y) == observedDoor && q.z >= 1.2f && q.z <= 2.6f;
}

bool stillAtDoor() {
    Vector3 q{};
    const auto p = metro.player;
    return supported() && game::me() == p && game::exists(p) && game::nativeOk(0x18AFB44582A4E077ull) &&
           !ENTITY::IS_ENTITY_DEAD(p) && observable(metro.car) && !seated(metro) &&
           localPlayer(p, metro.car, q) && atEndDoor(q) &&
           (!profile.verify || railway::stopped(metro.car));
}

// One band per spare tick, four bands plus an optional final pair. Never catch up after a
// stall: the baseline must precede a possible hold action at 0.60 seconds.
bool profileTick(double now, double elapsed) {
    if (!profile.next || now < profile.next) return false;
    const bool before = profile.step < 2;
    const bool result = profile.step >= 4;
    const int band = profile.step % 2;
    Vector3 q{};
    const auto car = metro.car;
    if ((before ? elapsed >= .60 : result ? elapsed > 4.65 : elapsed > 3.20) || !supported() ||
        game::me() != metro.player || !game::exists(metro.player) || !observable(car) ||
        seated(metro) || !localPlayer(metro.player, car, q) || std::abs(q.x) > 1.50f ||
        std::abs(q.y) > 10.f || q.z < 1.2f || q.z > 2.6f ||
        railtrial::metroReceipt(car) != observedId) {
        util::log("RAIL PROFILE skipped press=%u step=%d t=%.3f width=inconclusive", press, profile.step, elapsed);
        profile = {};
        return false;
    }
    Watch sample = metro;
    sample.line = endBand(observedSide, observedDoor, band);
    const float spread = (1 - observedDoor) * .25f;
    const auto r = measure("profile", sample, false, spread);
    util::log("RAIL PROFILE press=%u spawnId=%u local=%d phase=%s t=%.3f y=%.2f,%.2f,%.2f clear=%02X car=%02X other=%02X world=%02X unknown=%02X",
              press, observedId, observedSide, before ? "before" : result ? "result" : "after", elapsed,
              sample.line.y, sample.line.y - spread, sample.line.y + spread, r.clear, r.car, r.other, r.world, r.unknown);
    // Another entity or an incomplete ray cannot establish a blocked leaf.
    if (r.unknown || r.other || r.world) {
        if (before) profile.baselineKnown = false;
        profile.resolved = false;
    }
    if (before) {
        profile.before[band] = r;
        profile.initial |= clearColumns(r, band);
    } else {
        profile.finalClear |= clearColumns(r, band);
        profile.opened |= openedColumns(profile.before[band], r, band);
    }
    const bool reliable = profile.paired && profile.resolved && profile.baselineKnown;
    if (++profile.step == 4) {
        util::log("RAIL PROFILE compare press=%u spawnId=%u local=%d y0=%.2f dy=%.2f before=%02X after=%02X carToClear=%02X door=%d overlay=%d width=%s",
                  press, observedId, observedSide, (1 - observedDoor) * 7.20f, spread,
                  profile.initial, profile.finalClear, profile.opened, observedDoor, int(profile.overlay),
                  profileWidth(profile.finalClear, reliable));
        if (reliable && !profile.passive())
            vdoors::pairProfile(car, metro.start, profile.initial, profile.finalClear, profile.opened);
        if ((reliable && profile.verify) || (profile.passive() && profile.held && profile.paired && profile.baselineKnown)) {
            profile.finalClear = profile.opened = 0;
            profile.resolved = true;
            profile.next = metro.start + 3.80;
        } else profile = {};
    } else if (profile.step == 6) {
        util::log("RAIL PROFILE result press=%u spawnId=%u local=%d clear=%02X carToClear=%02X door=%d overlay=%d width=%s before=%02X t=%.3f speedMps=%.2f",
                  press, observedId, observedSide, profile.finalClear, profile.opened, observedDoor, int(profile.overlay),
                  profileWidth(profile.finalClear, reliable), profile.initial, elapsed, speedMetres(car));
        if (reliable && profile.verify) vdoors::pairResult(car, metro.start, profile.finalClear, profile.opened);
        profile = {};
    } else profile.next = profile.step == 2 ? metro.start + 2.20 : now + .08;
    return true;
}

// Remember one driver request until a confirmed cab-to-aisle placement.
// Seated snapshots never supply a baseline or evidence of leaf movement.
bool operatorContext(double now) {
    const auto& w = op.watch;
    return now >= op.last && now - w.start <= 30. && supported() &&
           game::me() == w.player && game::exists(w.player) && game::nativeOk(0x18AFB44582A4E077ull) &&
           !ENTITY::IS_ENTITY_DEAD(w.player) && railway::stopped(w.car);
}

bool operatorTick(double now) {
    if (!op.id) return false;
    auto& w = op.watch;
    if (!operatorContext(now)) { op = {}; return false; }
    op.last = now;
    if (!op.inAisle) {
        const auto ride = game::vehicle();
        if (ride.valid() && ride != w.car) op = {};
        return false;
    }
    if (seated(w)) { op = {}; return false; }
    if (now < w.next) return true;
    Vector3 q{};
    if (!observable(w.car) || railtrial::metroReceipt(w.car, true) != op.id ||
        !localPlayer(w.player, w.car, q) || std::abs(q.x) > 1.15f || std::abs(q.y) > 10.f ||
        q.z < 1.2f || q.z > 2.6f) { op = {}; return false; }
    const int door = op.step < 2 ? 0 : 2;
    const int band = op.step % 2;
    w.line = endBand(op.side, door, band);
    const auto r = measure("operator", w, false, (1 - door) * .25f);
    // Both heights must be resolved on this car or clear. Other owners and
    // world geometry make that column inconclusive even if one ray hit us.
    const unsigned unknown = r.other | r.world | r.unknown;
    op.unknown |= columns(unknown | (unknown >> 3), band);
    op.carHit |= columns(r.car | (r.car >> 3), band) & ~op.unknown;
    op.clear |= clearColumns(r, band);
    if (band == 1) {
        util::log("RAIL OPERATOR source=dpad open=%d door=%d spawnId=%u local=%d t=%.2f clear=%02X car=%02X unknown=%02X width=%s",
                  int(op.open), door, op.id, op.side, now - w.start, op.clear, op.carHit, op.unknown,
                  profileWidth(op.clear, !op.unknown));
        op.clear = op.carHit = op.unknown = 0;
    }
    w.next = now + .08;
    if (++op.step == 4) op = {};
    return true;
}

void scanPairs(double now) {
    if (operatorTick(now)) return;
    for (auto& s : scans) {
        if (!s.id) continue;
        const auto& w = s.watch;
        const double elapsed = now - w.start;
        if (!ui::settings.experimental || !(elapsed >= 0. && elapsed < 4.)) { s = {}; continue; }
        if (now < w.next) continue;
        Vector3 q{};
        if (!supported() || game::me() != w.player || !game::exists(w.player) || !observable(w.car) ||
            !railway::stopped(w.car) || railtrial::metroReceipt(w.car) != s.id || !localPlayer(w.player, w.car, q)) {
            util::log("RAIL PAIR cancelled spawnId=%u local=%d", s.id, s.side);
            s = {};
            continue;
        }
        width(w, s.id, s.side, s.door, s.open ? "open-request" : "close-request", elapsed);
        s.watch.next = now + .08;
        if (++s.door == 3) s = {};
        return; // At most one extra doorway per tick, even on All.
    }
}
} // namespace

void watchPairs(Vehicle car, int side, bool open, bool fromPad) {
    op = {};
    if (!supported() || !observable(car) || !railway::stopped(car)) return;
    const auto id = railtrial::metroReceipt(car, fromPad);
    if (!id) return;
    const auto now = util::now();
    if (fromPad && (side == -1 || side == 1) && vseats::drivingRail(car)) {
        op.watch = {game::me(), car, {}, now, 0.};
        op.id = id;
        op.side = side;
        op.open = open;
        op.last = now;
    }
    for (int local : {-1, 1}) {
        if (side && local != side) continue;
        auto& scan = scans[local > 0];
        scan = {{game::me(), car, {}, now, now + 1.6}, id, local, 0, open};
    }
}

void enteredAisle(Ped p, Vehicle car) {
    if (!op.id) return;
    const double now = util::now();
    if (op.inAisle || p != op.watch.player || car != op.watch.car || !operatorContext(now) ||
        !observable(car) || railtrial::metroReceipt(car, true) != op.id) { op = {}; return; }
    for (auto& s : scans) if (s.watch.car == car) s = {};
    op.inAisle = true;
    op.last = now;
    op.watch.next = std::max(now + .35, op.watch.start + 1.60);
}

// The observer sees a physical button, not the game's prompt or its result.
// Loss of a valid controller sample is not a button release.
void observeY(bool enabled, bool down, double now) {
    if (!trackingY) return;
    const double elapsed = now - metro.start;
    const bool valid = enabled && elapsed >= 0. && elapsed <= 3.5;
    if (valid && elapsed >= vehicleInput::holdSeconds) profile.held = true;
    if (valid && down) return;
    util::log("RAIL PASSAGE Y press=%u %s t=%.3f", press, valid ? "release" : "interrupted", elapsed);
    trackingY = false;
}

void beginMetro(Ped p, Vehicle car, bool overlay, double now) {
    op = {};
    observeY(false, false, now);
    metro = {};
    profile = {};
    if (!supported() || game::me() != p || !game::exists(p) || !observable(car)) return;
    Vector3 q{};
    if (!localPlayer(p, car, q)) return;
    Line line{};
    observedDoor = -1;
    observedSide = 0;
    observedId = railtrial::metroReceipt(car);
    if (game::rotUnitsKnown() && game::nativeOk(0xA7D6A859FDAD2D4Aull) &&
        game::nativeOk(0xB7CB1BED799F158Eull) && CAM::IS_GAMEPLAY_CAM_RENDERING()) {
        const auto here = game::coords(p);
        const auto dir = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
        const auto aim = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car,
            game::vec(here.x + dir.x, here.y + dir.y, here.z + dir.z));
        const float across = aim.x - q.x;
        line = metroLine(toVec3(q), {across, aim.y - q.y, aim.z - q.z});
        // A slightly oblique camera can miss the exact ray through the seam.
        // Select a nearby comparison point only with an unambiguous side.
        if (std::abs(across) >= .55f && q.x * across >= -.15f) {
            observedSide = across < 0 ? -1 : 1;
            for (int i = 0; i < 3; ++i)
                if (std::abs(doorCentre(observedSide, i).y - (line.valid() ? line.y : q.y)) <= 1.2f)
                    observedDoor = i;
        }
    }
    metro = {p, car, line, now, 0.};
    trackingY = true;
    ++press;
    profile.overlay = overlay;
    if (observedDoor == 0 || observedDoor == 2) {
        profile.next = now + .06;
        profile.last = now;
        profile.verify = observedId && overlay;
        if (line.valid() && metroExit::doorway(line.y) == observedDoor && atEndDoor(q) && stillAtDoor()) {
            profile.paired = true;
            if (!profile.passive()) vdoors::beginPair(p, car, observedSide, observedDoor, observedId, overlay, now);
        }
    }
    const int lock = game::nativeOk(0xB0DB962C379802EBull) ? VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(car) : -1;
    const int driver = game::nativeOk(0x8F49AC9944BF22DDull) ? int(VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1).valid()) : -1;
    util::log("RAIL PASSAGE metro start overlay=%d aimed=%d press=%u spawnId=%u speedMps=%.2f lock=%d driver=%d",
              int(overlay), int(line.valid()), press, observedId, speedMetres(car), lock, driver);
    tick(metro.start);
}

void tick(double now) {
    if (!metro.car.valid()) return scanPairs(now);
    const double elapsed = now - metro.start;
    if (!(elapsed >= 0. && elapsed <= 4.65) || !ui::settings.experimental) {
        observeY(false, false, now); metro = {}; profile = {}; return;
    }
    if (profile.paired) {
        if (now < profile.last || !stillAtDoor()) {
            profile.paired = false;
            util::log("RAIL PROFILE unpaired press=%u t=%.3f width=inconclusive", press, elapsed);
        }
        profile.last = now;
    }
    if (profile.step >= 4 && !profile.paired) {
        if (profile.tail) metro = {};
        profile = {};
        if (!metro.car.valid()) return;
    }
    if (profile.tail || elapsed >= 3.5) {
        observeY(false, false, now);
        if (profile.step >= 4 && !profileTick(now, elapsed)) scanPairs(now);
        if (profile.step < 4) { metro = {}; profile = {}; }
        return;
    }
    if (now < metro.next) {
        if (!profileTick(now, elapsed)) scanPairs(now);
        return;
    }
    const auto v = metro.car;
    const auto p = metro.player;
    Vector3 q{};
    if (game::me() != p || !game::exists(p) || !observable(v) || !localPlayer(p, v, q)) {
        observeY(false, false, now);
        util::log("RAIL PASSAGE metro cutoff press=%u t=%.2f", press, elapsed);
        metro = {};
        return;
    }
    const int exitTask = game::nativeOk(0x9FEA8FB799F9C643ull) ? int(AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v) != FALSE) : -1;
    const int onBoard = game::nativeOk(0x1231FF17EA610A49ull) ? int(AITRANSPORT::_IS_PED_ON_TRANSPORT_ENTITY(p, v) != FALSE) : -1;
    util::log("RAIL PASSAGE metro t=%.2f player=%.2f,%.2f,%.2f exitTask=%d transport=%d speedMps=%.2f",
              elapsed, q.x, q.y, q.z, exitTask, onBoard, speedMetres(v));
    observeActivity(p, elapsed);
    observe("metro", metro, elapsed, false);
    if (observedDoor >= 0 && (!metro.next || elapsed >= 1.2))
        width(metro, observedId, observedSide, observedDoor, "Y", elapsed);
    // At most eight sets per press, never run a backlog of synchronous casts.
    metro.next = now + .45;
    if (elapsed >= 3.) {
        observeY(false, false, now);
        if (profile.step >= 4) profile.tail = true;
        else metro = {};
    }
}

// The first reading comes from the platform. Recheck from inside the same
// stopped cab within three minutes, using the same car-local sample points.
void logCabDoorway() {
    const auto p = game::me();
    const auto model = util::modelKey("train");
    if (!supported() || !model || !game::exists(p) || ENTITY::IS_ENTITY_DEAD(p) || !game::nativeOk(0xE5D157829F6B52FEull))
        return util::notify("Cab check needs Experimental Options and a supported build.");
    const auto vehicle = game::vehicle();
    const double now = util::now();
    if (!vehicle.valid()) {
        if (vseats::currentRail().valid() || vseats::metroInterior().valid() ||
            !game::nativeOk(0x75A99B7EA928EC77ull) || ENTITY::GET_ENTITY_ATTACHED_TO(p).valid())
            return util::notify("Stand on the platform beside a stopped AML cab door.");
        Watch candidate;
        bool scanned = false;
        const auto vehicles = game::vehiclesNear(p, 96, &scanned);
        if (!scanned || vehicles.size() >= 96) return util::notify("Vehicle scan incomplete. Try again.");
        for (const auto car : vehicles) {
            if (!game::exists(car) || game::modelOf(car) != model || !railway::stopped(car)) continue;
            Vector3 q{};
            if (!localPlayer(p, car, q)) continue;
            const auto line = cabLine(toVec3(q));
            if (!line.valid()) continue;
            if (candidate.car == car) continue;
            if (candidate.car.valid()) return util::notify("Two cabs in reach. Stand beside just one.");
            candidate = {p, car, line, now, 0.};
        }
        if (!candidate.car.valid()) return util::notify("Stand on the platform beside a stopped AML cab door.");
        cab = candidate;
    } else if (vehicle != cab.car || p != cab.player || !(now >= cab.start && now - cab.start <= 180.) ||
               !railway::stopped(vehicle) || game::modelOf(vehicle) != model || !vseats::drivingRail(vehicle)) {
        return util::notify("Mark the doorway on foot first. Recheck in the same stopped cab within 3 minutes.");
    }
    util::log("RAIL PASSAGE cab source=%s", vehicle.valid() ? "cab" : "platform");
    vdoors::logCabPanels(cab.car);
    observe("cab", cab, now - cab.start, true);
    Watch raised = cab;
    raised.line.z += .75f;
    observe("cab-raised", raised, now - cab.start, true);
    util::notify("Cab doorway logged. Compare closed and open from the same cab.");
}

void reset() {
    metro = {}; cab = {}; profile = {}; op = {}; trackingY = false;
    for (auto& s : scans) s = {};
}
} // namespace railPassage
