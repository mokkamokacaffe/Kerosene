// One engine request per formation. Never assemble rolling stock with the
// road spawner or attach a trailer. See docs/RAIL-NATIVE.md.
#include "kerosene.h"
#include "rail_native.h"
#include <algorithm>
#include <cmath>

namespace railtrial {
namespace {
enum class Service { Metro, Passenger, Freight };
const char* actionName(Service service) {
    if (service == Service::Metro) return "Spawn Metro";
    return service == Service::Freight ? "Spawn Freight Train" : "Spawn Passenger Train";
}
struct Plan {
    uint32_t config{};
    std::vector<uint64_t> keys;
    Service service{};
};
struct Spot {
    Vector3 p{};
    float yaw{};
    double seen{};
    bool observed{};
};
struct Receipt {
    Plan plan;
    Vehicle lead{};
    std::vector<Vehicle> before, cars;
    bool checked{};
    std::vector<Vehicle> partial, candidate;
    int consistent{};
    double nextRead{};
    unsigned id{};
};
std::vector<Receipt> fleet;
Receipt pending;
unsigned serial = 0, selected = 0;

Receipt* findTrain(unsigned id) {
    for (auto& rec : fleet) if (rec.id == id) return &rec;
    return nullptr;
}

void forget(unsigned id) {
    fleet.erase(std::remove_if(fleet.begin(), fleet.end(),
        [=](const Receipt& rec) { return rec.id == id; }), fleet.end());
    if (selected == id) selected = 0; // Never silently switch the target of a removal.
}

Receipt& remember(Receipt rec, Vehicle lead) {
    rec.lead = lead;
    selected = rec.id = ++serial;
    util::log("RAIL CREATE assigned train=%u config=%08X", selected, rec.plan.config);
    fleet.push_back(std::move(rec));
    return fleet.back();
}

unsigned generation = 0;
bool busy = false, waiting = false, inside = false;
int page = -1, manager = -1;
double nextScan = 0, retryAt = 0;
std::vector<Spot> samples[2];

bool hint(uint64_t id, Vehicle v) {
    return game::nativeOk(id) && (vh::invoke<uint64_t>(id, v) & 0xff) != 0;
}
bool supported() {
    const uint64_t required[] = {
        railNative::create, railNative::model, railNative::count, railNative::room,
        railNative::remove, railNative::onTrack, 0xB3246CD32F04F6C5ull, 0x5E32AF5A98E5F836ull,
        0x05DEF27D30079634ull, 0x8173B594DC070A03ull, 0x6C660BB25792A0F9ull,
        0x91D0AAF83DCF226Aull, 0x5ACC207E04945AEFull, 0x3E120E8B03F73707ull,
        0x8F49AC9944BF22DDull, 0x8832864DA60C0E9Aull, 0x4F1ED7B7E7660CD7ull
    };
    if (getGameVersion() != 1794606036u) return false;
    for (uint64_t id : required) if (!game::nativeOk(id)) {
        util::log("RAIL CREATE unavailable native=%016llX", (unsigned long long)id);
        return false;
    }
    return true;
}
bool lookup(Plan& plan, Service service, const char* name, const std::vector<const char*>& expected) {
    const uint32_t config = util::joaat(name);
    const auto count = vh::invoke<uint32_t>(railNative::count, config);
    util::log("RAIL CREATE config=%s id=%08X count=%u", name, config, count);
    if (count != expected.size()) return false;
    Plan candidate{config, {}, service};
    for (int i = 0; i < int(count); ++i) {
        // The SDK Hash wrapper truncates the 64-bit model return.
        const auto key = vh::invoke<uint64_t>(railNative::model, config, i);
        const auto required = util::modelKey(expected[i]);
        util::log("RAIL CREATE config slot=%d model=%016llX expected=%016llX", i,
                  (unsigned long long)key, (unsigned long long)required);
        if (!required || key != required) return false;
        candidate.keys.push_back(key);
    }
    plan = std::move(candidate);
    return true;
}

bool readPlan(Plan& plan, Service service) {
    if (service == Service::Metro) {
        const std::vector<const char*> cars(4, "metrotrain2");
        return lookup(plan, service, "metrotrain2_config0", cars) || lookup(plan, service, "metrotrain_config0", cars);
    }
    if (service == Service::Freight) {
        // The ten-car 00:18 formation. The shorter freight_config0 is a different train.
        return lookup(plan, service, "ambient_freight_config0",
                      {"freight", "freightcar", "freightcar", "freightcar", "freightcar",
                       "freightgrain", "freightgrain", "freightgrain", "tankercar", "tankercar"});
    }
    return lookup(plan, service, "passenger_config0", {"train", "traincar2", "traincar2", "traincar2"});
}

bool onFoot(Ped p) {
    return p == game::me() && game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p) &&
           !game::vehicle().valid() && !vseats::currentRail().valid() && !vseats::metroInterior().valid();
}

void observe(Vehicle v, double now) {
    if (!railway::train(v)) return;
    const auto key = game::modelOf(v);
    const bool metro = key == util::modelKey("metrotrain2");
    if (!metro && key != util::modelKey("train") && key != util::modelKey("freight")) return;
    if (!hint(railNative::onTrack, v) || railway::formation(v).size() < 2) return;
    const auto p = game::coords(v);
    const float angle = game::heading(v);
    if (!railNative::valid(p.x, p.y, p.z, angle)) return;
    auto& list = samples[metro];
    for (auto& old : list) if (game::dist(old.p, p) < 2.f) {
        old.seen = now;
        return;
    }
    if (list.size() >= 128) list.erase(list.begin());
    list.push_back({p, angle, now, true});
}

// Use same-model rail observations when available. Otherwise request the
// point the player is facing across the line. Only the engine can resolve
// a track. No ground query from above an elevated railway.
Spot pick(Ped p, bool metro) {
    const auto here = game::coords(p);
    const auto aim = game::offset(p, 0.f, 6.f, 0.f);
    const auto now = util::now();
    const float h = game::heading(p) + 1.570796327f;
    Spot best{aim, std::atan2(std::sin(h), std::cos(h)), now, false};
    float limit = 12.f;
    for (const Spot& spot : samples[metro]) {
        const float d = game::dist(aim, spot.p);
        if (now < spot.seen || now - spot.seen > 300. || d >= limit ||
            std::abs(here.z - spot.p.z) > 3.5f) continue;
        best = spot;
        limit = d;
    }
    return best;
}

bool inWay(const Vector3& p, const Spot& target, bool rail, bool freight) {
    const float x = p.x - target.p.x, y = p.y - target.p.y;
    const float c = std::cos(target.yaw), s = std::sin(target.yaw);
    return railNative::obstructed(y * c - x * s, x * c + y * s, p.z - target.p.z, rail, freight);
}

bool clear(Ped p, const Spot& spot, std::vector<Vehicle>& before, bool freight) {
    if (!onFoot(p) || !railNative::valid(spot.p.x, spot.p.y, spot.p.z, spot.yaw) ||
        inWay(game::coords(p), spot, false, freight)) return false;
    bool ok = false;
    before = game::vehiclesNear(p, 96, &ok);
    if (!ok || before.size() >= 96) return false;
    for (Vehicle v : before)
        if (game::exists(v) && inWay(game::coords(v), spot, railway::train(v), freight)) return false;
    // The nearby list is bounded and can omit an occupied or distant train.
    for (const auto& rec : fleet) {
        auto reserve = [&](Vehicle v) {
            if (!game::exists(v)) return true;
            if (inWay(game::coords(v), spot, true, freight)) return false;
            if (std::find(before.begin(), before.end(), v) == before.end()) before.push_back(v);
            return true;
        };
        if (!reserve(rec.lead)) return false;
        for (Vehicle v : rec.cars) if (!reserve(v)) return false;
        for (Vehicle v : rec.partial) if (!reserve(v)) return false;
        for (Vehicle v : rec.candidate) if (!reserve(v)) return false;
    }
    const auto people = game::pedsNear(p, 96, &ok);
    if (!ok || people.size() >= 96) return false;
    for (Ped rider : people)
        if (game::exists(rider) && inWay(game::coords(rider), spot, false, freight)) return false;
    return true;
}

bool known(const Receipt& owned, Vehicle v) {
    for (const auto& other : fleet) {
        if (other.id == owned.id) continue;
        if (v == other.lead || std::find(other.cars.begin(), other.cars.end(), v) != other.cars.end()) return true;
    }
    return std::find(owned.before.begin(), owned.before.end(), v) != owned.before.end();
}

bool received(const Receipt& owned, Vehicle v) {
    return railway::train(v) && !known(owned, v) && game::modelOf(v) == owned.plan.keys[0];
}

bool complete(const Receipt& owned, const std::vector<Vehicle>& cars) {
    if (cars.empty() || cars.size() != owned.plan.keys.size() || cars.front() != owned.lead) return false;
    for (size_t i = 0; i < cars.size(); ++i) {
        if (!railway::train(cars[i]) || known(owned, cars[i]) || game::modelOf(cars[i]) != owned.plan.keys[i] ||
            std::find(cars.begin(), cars.begin() + i, cars[i]) != cars.begin() + i) return false;
    }
    return true;
}

void prune() {
    // A vanished lead does not transfer ownership. Leave surviving cars alone.
    for (size_t i = fleet.size(); i-- > 0;) {
        auto& rec = fleet[i];
        if (game::exists(rec.lead)) continue;
        auto alive = [](Vehicle v) { return game::exists(v); };
        if (std::any_of(rec.cars.begin(), rec.cars.end(), alive) ||
            std::any_of(rec.partial.begin(), rec.partial.end(), alive) ||
            std::any_of(rec.candidate.begin(), rec.candidate.end(), alive)) continue;
        forget(rec.id);
    }
}

// This handle came from creation. The generic passenger picker may start
// at a linked car instead, particularly when nobody is driving a metro.
std::vector<Vehicle> chain(const Receipt& rec) {
    std::vector<Vehicle> cars;
    if (!railway::train(rec.lead)) return cars;
    cars.push_back(rec.lead);
    bool first = true;
    for (int i = 0; i <= int(rec.plan.keys.size()) + 1; ++i) {
        Vehicle v = VEHICLE::GET_TRAIN_CARRIAGE(rec.lead, i);
        if (!v.valid()) {
            if (i == 0) continue; // Some lists start at one.
            break;
        }
        if (!railway::train(v)) {
            // A stale slot must not establish identity, even if it has a handle.
            if (cars.size() == rec.plan.keys.size()) cars.push_back({});
            break;
        }
        const bool reportsLead = first && v == rec.lead;
        first = false;
        if (reportsLead) continue;
        cars.push_back(v); // Keep duplicates and extras so complete() rejects them.
    }
    return cars;
}

// Keep every witnessed member of an incomplete formation. A later reading
// can fill holes, but cannot replace a previously identified car.
void reconcile(Receipt& rec, const std::vector<Vehicle>& cars, bool initial) {
    if (!rec.cars.empty()) return;
    const auto common = (std::min)(rec.partial.size(), cars.size());
    if (!std::equal(rec.partial.begin(), rec.partial.begin() + common, cars.begin()) ||
        !complete(rec, cars)) {
        rec.candidate.clear();
        rec.consistent = 0;
        // Keep the longest stable prefix, never reassign a slot that changed.
        if (cars.size() > rec.partial.size() &&
            std::equal(rec.partial.begin(), rec.partial.end(), cars.begin())) {
            for (size_t i = rec.partial.size(); i < cars.size() && i < rec.plan.keys.size(); ++i) {
                if (!railway::train(cars[i]) ||
                    std::find(cars.begin(), cars.begin() + i, cars[i]) != cars.begin() + i) break;
                rec.partial.push_back(cars[i]);
            }
        }
        return;
    }
    if (initial && rec.partial.empty()) {
        rec.cars = cars;
        return;
    }
    if (rec.candidate != cars) {
        rec.candidate = cars;
        rec.consistent = 0;
        rec.nextRead = 0;
    }
    const double now = util::now();
    if (now < rec.nextRead) return;
    rec.nextRead = now + .18;
    if (++rec.consistent < 3) return;
    rec.cars = cars;
    util::log("RAIL CREATE reconciled cars=%d consistent=%d train=%u", int(cars.size()), rec.consistent, rec.id);
    if (!initial) util::notify("Train #%u identified. All %d cars linked.", rec.id, int(cars.size()));
    // Delayed recognition never boards the player, changes speed or respawns.
}

// Re-enumerate the engine's actual chain. No attachment is inferred from
// proximity, the advertised count, or a standalone on-track flag.
bool inspect(const Receipt& owned, const std::vector<Vehicle>& cars, const Spot* spot, bool log) {
    if (!complete(owned, cars) || cars != owned.cars) return false;
    bool pass = true;
    for (size_t i = 0; i < cars.size(); ++i) {
        const Vehicle car = cars[i];
        const auto p = game::coords(car);
        const float h = game::heading(car);
        const float speed = ENTITY::GET_ENTITY_SPEED(car);
        const bool track = hint(railNative::onTrack, car);
        if (!railNative::valid(p.x, p.y, p.z, h) || !track || !(std::abs(speed) < .15f)) pass = false;
        if (i == 0 && spot && (!(game::dist(spot->p, p) < 18.f) || !(std::abs(p.z - spot->p.z) < 4.f)))
            pass = false;
        float gap = 0;
        if (i) {
            const auto prev = game::coords(cars[i - 1]);
            gap = game::dist(prev, p);
            const float yaw = h - game::heading(cars[i - 1]);
            if (!railNative::spacing(gap, p.z - prev.z, yaw) ||
                !railNative::axial(p.x - prev.x, p.y - prev.y, h)) pass = false;
            if (i > 1) {
                const auto rearward = game::coords(cars[i - 2]);
                if ((p.x - prev.x) * (prev.x - rearward.x) + (p.y - prev.y) * (prev.y - rearward.y) <= 0)
                    pass = false;
            }
            if (owned.plan.service == Service::Metro && !(std::cos(yaw) < -.80f)) pass = false;
        }
        if (log)
            util::log("RAIL CREATE slot=%d model=%016llX track=%d loadedHint=%d gap=%.2f xyz=%.2f,%.2f,%.2f yaw=%.3f speed=%.3f",
                      int(i), (unsigned long long)game::modelOf(car), track, hint(railNative::loaded, car),
                      gap, p.x, p.y, p.z, h, speed);
    }
    return pass;
}

// Only delete the requested formation. A bystander does not occupy a car.
bool blocked(const char* reason, int car = 0, float value = 0) {
    util::log("RAIL DESPAWN blocked car=%d reading=%.3f reason=%s", car, value, reason);
    if (car) util::notify("Car %d - %s", car, reason);
    else util::notify("%s", reason);
    return false;
}

bool removable(const Receipt& owned, const std::vector<Vehicle>& cars) {
    const auto p = game::me();
    if (!onFoot(p)) return blocked("Step outside the train first.");
    if (owned.cars.empty()) return blocked("Still identifying carriages. Wait and check again.", 0, float(cars.size()));
    if (!complete(owned, cars) || cars != owned.cars) return blocked("Carriages changed or unavailable.");
    bool ok = false;
    const auto people = game::pedsNear(p, 96, &ok);
    if (!ok) return blocked("Could not check train occupants.");
    for (size_t i = 0; i < cars.size(); ++i) {
        const auto car = cars[i];
        const int n = int(i) + 1;
        if (!railway::stopped(car)) return blocked("Stop the train first.", n, ENTITY::GET_ENTITY_SPEED(car));
        if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1).valid()) return blocked("Driver still inside.", n);
        const int riders = VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(car);
        if (riders != 0) return blocked("Passenger count is not zero.", n, float(riders));
        if (vseats::ridingCar(p, car)) return blocked("Step outside the train first.", n);
        for (Ped person : people)
            if (vseats::ridingCar(person, car)) return blocked("Someone is aboard this carriage.", n);
    }
    return true;
}

struct Stream {
    std::vector<uint64_t> keys;
    ~Stream() { for (auto key : keys) game::releaseModel(key); }
    bool load(const Plan& plan) {
        for (auto key : plan.keys) {
            if (std::find(keys.begin(), keys.end(), key) != keys.end()) continue;
            keys.push_back(key);
            if (!game::loadModel(key, 5000)) return false;
        }
        return true;
    }
};

struct Job {
    ~Job() { busy = false; retryAt = util::now() + 3.; }
};

void run(Service service, Ped p, Spot requested, bool board, unsigned session) {
    Job job;
    if (session != generation || !onFoot(p)) return;
    Plan plan;
    if (!readPlan(plan, service)) return util::notify("Train configuration does not match. See ViceHook.log.");
    const bool freight = service == Service::Freight;
    Stream assets;
    std::vector<Vehicle> before;
    if (!clear(p, requested, before, freight)) return util::notify("Stand beside a clear line and face across the track.");
    if (!assets.load(plan)) return util::notify("Could not load all required train models.");
    if (session != generation || !onFoot(p)) return;
    // Streaming can yield. Confirm the same rail target is still aimed at
    // before checking traffic again. Never dispatch at an abandoned spot.
    const Spot spot = pick(p, service == Service::Metro);
    if (spot.observed != requested.observed || !(game::dist(spot.p, requested.p) < 1.f) ||
        !(std::cos(spot.yaw - requested.yaw) > .98f))
        return util::notify("Rail request cancelled. Aim changed.");
    if (!clear(p, spot, before, freight))
        return util::notify("Rail request cancelled. Clearance changed.");
    if (!(vh::invoke<uint64_t>(railNative::room, plan.config) & 0xff))
        return util::notify("No room for this formation in the train pool.");
    util::log("RAIL CREATE request=%08X source=%s xyz=%.2f,%.2f,%.2f heading=%.3f", plan.config,
              spot.observed ? "observed" : "facing", spot.p.x, spot.p.y, spot.p.z, spot.yaw);
    Vehicle result{};
    std::string why;
    const bool made = vspawn::missionTrain(plan.config, spot.p, spot.yaw, &result, &why);
    Receipt issued{};
    issued.plan = plan;
    issued.before = std::move(before);
    if (!made) {
        waiting = vspawn::lastTimedOut();
        if (waiting) pending = std::move(issued);
        util::log("RAIL CREATE failed waiting=%d reason=%s", waiting, why.c_str());
        return util::notify(waiting ? "Train result pending or unknown. Do not retry." :
                                     "Native train request failed. See ViceHook.log.");
    }
    for (int i = 0; i < 10 && result.valid() && !game::exists(result); ++i) {
        WAIT(100);
    }
    if (!received(issued, result)) {
        util::log("RAIL CREATE result unverified valid=%d existing=%d", result.valid(), known(issued, result));
        waiting = true; // A successful native call returned an unidentifiable object.
        return util::notify("Unexpected train result. Reload before retrying.");
    }
    // Only this worker can change fleet membership until its job finishes.
    auto& owned = remember(std::move(issued), result);
    int stable = 0;
    std::vector<Vector3> previous(plan.keys.size());
    for (int frame = 0; frame < (freight ? 65 : 40); ++frame) {
        WAIT(200);
        if (!received(owned, result)) {
            return util::notify("Train lost while settling. Reload before retrying.");
        }
        const auto cars = chain(owned);
        reconcile(owned, cars, true);
        if ((frame == 0 || frame % 10 == 9) && !complete(owned, cars)) {
            for (size_t i = 0; i < cars.size(); ++i)
                util::log("RAIL CREATE unsettled slot=%d model=%016llX existing=%d", int(i),
                          (unsigned long long)(game::exists(cars[i]) ? game::modelOf(cars[i]) : 0), known(owned, cars[i]));
        }
        bool valid = inspect(owned, cars, &spot, frame == 0 || frame % 10 == 9);
        if (valid) {
            for (size_t i = 0; i < cars.size(); ++i) {
                const auto pos = game::coords(cars[i]);
                if (stable && !(game::dist(pos, previous[i]) < .15f)) valid = false;
                previous[i] = pos;
            }
        }
        stable = valid ? stable + 1 : 0;
        if (frame == 0 || frame % 10 == 9)
            util::log("RAIL CREATE sample=%d cars=%d stable=%d", frame + 1, int(cars.size()), stable);
        if (stable < 10) continue;
        owned.checked = true;
        for (Vehicle v : cars) ENTITY::SET_ENTITY_VISIBLE(v, TRUE);
        util::log("RAIL CREATE train=%u stable cars=%d", owned.id, int(cars.size()));
        if (board && inside && session == generation && onFoot(p) &&
            !VEHICLE::GET_PED_IN_VEHICLE_SEAT(result, -1).valid()) {
            vseats::takeDriver(result);
            return;
        }
        return util::notify("Train #%u ready. Check all %d cars before boarding.", owned.id, int(cars.size()));
    }
    util::notify(owned.cars.empty() ? "Still checking carriages. Stay clear while the train loads." :
                                      "Formation unconfirmed. Stay out and use Despawn Selected Train.");
}
} // namespace

// Zero means unverified. A missing receipt does not establish NPC ownership.
// Check the whole live formation, never just a cached lead handle or model.
unsigned metroReceipt(Vehicle car, bool cabOnly, bool requireStop) {
    if (busy || waiting || !car.valid()) return 0;
    for (const auto& rec : fleet) {
        if (!rec.checked || rec.plan.service != Service::Metro || (cabOnly && car != rec.lead) ||
            std::find(rec.cars.begin(), rec.cars.end(), car) == rec.cars.end()) continue;
        const auto cars = chain(rec);
        if (cars != rec.cars || !complete(rec, cars)) return 0;
        if ((requireStop || cabOnly) && !std::all_of(cars.begin(), cars.end(), railway::stopped)) return 0;
        return rec.id;
    }
    return 0;
}

static void spawn(Service service) {
    if (busy || jobs::busy() || util::now() < retryAt) return util::notify("Wait for the current rail job.");
    prune();
    if (waiting) return util::notify("Rail request unresolved. Reload before retrying.");
    if (!supported()) return util::notify("Native train controls unavailable on this build.");
    for (const auto& rec : fleet) {
        if (rec.cars.empty() && std::any_of(rec.partial.begin(), rec.partial.end(),
                [&](Vehicle car) { return game::exists(car) && known(rec, car); }))
            return util::notify("A train includes an unrelated vehicle. Reload before retrying.");
    }
    const Ped p = game::me();
    if (!onFoot(p)) return util::notify("Stand beside a clear line and face across the track.");
    const auto spot = pick(p, service == Service::Metro);
    const bool board = inside;
    const unsigned session = generation;
    busy = jobs::post(actionName(service), [=] { run(service, p, spot, board, session); });
}

void late(Vehicle v) {
    if (!waiting || !pending.plan.config) return;
    waiting = false;
    Receipt issued = std::move(pending);
    pending = {};
    if (!received(issued, v)) {
        waiting = v.valid();
        util::log("RAIL CREATE late request no verified train waiting=%d", waiting);
        return;
    }
    auto& owned = remember(std::move(issued), v);
    reconcile(owned, chain(owned), true);
    util::notify("Late train arrival. Inspect it in Manage Spawned Trains.");
}

void despawn() {
    if (busy || jobs::busy() || waiting) return util::notify("Wait for the current rail job.");
    const unsigned id = selected;
    auto* target = findTrain(id);
    if (!target || !received(*target, target->lead)) return util::notify("Select an available train you spawned first.");
    const auto cars = chain(*target);
    reconcile(*target, cars, false);
    util::log("RAIL DESPAWN request train=%u cars=%d", id, int(cars.size()));
    if (!removable(*target, cars)) return;
    const auto session = generation;
    busy = jobs::post("Despawn Selected Train", [=] {
        Job job;
        const auto* rec = findTrain(id);
        if (session != generation || selected != id || !rec || !received(*rec, rec->lead) || chain(*rec) != cars)
            return util::notify("Train changed. Removal cancelled.");
        if (!removable(*rec, cars)) return;
        Vehicle lead = rec->lead;
        VEHICLE::DELETE_MISSION_TRAIN(reinterpret_cast<Any>(&lead));
        for (int i = 0; i < 15; ++i) {
            WAIT(100);
            if (session != generation) return;
            if (std::none_of(cars.begin(), cars.end(), [](Vehicle v) { return game::exists(v); })) {
                forget(id);
                util::log("RAIL DESPAWN removed train=%u", id);
                return util::notify("Train removed.");
            }
        }
        util::notify("Removal unconfirmed. Check the track before continuing.");
    });
}

void marker() {
    if (busy) return util::notify("Wait for the current rail job.");
    auto* target = findTrain(selected);
    if (!target || !received(*target, target->lead)) return util::notify("Select an available train you spawned first.");
    auto& owned = *target;
    const auto cars = chain(owned);
    reconcile(owned, cars, false);
    const bool stationary = inspect(owned, cars, nullptr, true);
    util::log("RAIL CREATE marker cars=%d unchanged=%d stoppedAligned=%d initialCheck=%d train=%u",
              int(cars.size()), cars == owned.cars, stationary, owned.checked, owned.id);
    util::notify("Train observation sent to ViceHook.log");
}

void tick() {
    if (busy || waiting || page < 0) return;
    const auto now = util::now();
    if (now < nextScan) return;
    nextScan = now + .4;
    prune();
    if (manager >= 0 && ui::isOpen() && ui::currentMenu() == manager) ui::refresh();
    if (getGameVersion() != 1794606036u) return;
    for (auto& rec : fleet)
        if (rec.cars.empty() && received(rec, rec.lead)) reconcile(rec, chain(rec), false);
    if (!ui::isOpen() || ui::currentMenu() != page) return;
    const auto p = game::me();
    if (!onFoot(p)) return;
    for (Vehicle v : game::vehiclesNear(p, 96)) observe(v, now);
}

namespace {
std::string trainLabel(const Receipt& rec) {
    const char* name = rec.plan.service == Service::Freight ? "Freight Train" :
                       rec.plan.service == Service::Passenger ? "Passenger Train" : "Metro";
    return util::fmt("#%u %s", rec.id, i18n::tr(name).c_str());
}

std::string status(const Receipt& rec) {
    if (!received(rec, rec.lead)) return i18n::tr("Unavailable");
    const auto cars = chain(rec);
    if (cars != rec.cars || !complete(rec, cars))
        return util::fmt("%d/%d - %s", int(cars.size()), int(rec.plan.keys.size()), i18n::tr("Checking").c_str());
    const auto here = game::coords(game::me());
    float distance = game::dist(here, game::coords(rec.lead));
    bool moving = false, occupied = false;
    for (auto v : cars) {
        distance = (std::min)(distance, game::dist(here, game::coords(v)));
        moving |= !railway::stopped(v);
        occupied |= VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1).valid() ||
                    VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v) != 0;
    }
    const char* state = occupied ? "Occupied" : moving ? "Moving" : "Stopped";
    return util::fmt("%.0f m - %s", distance, i18n::tr(state).c_str());
}

void manage(ui::Menu& m) {
    if (fleet.empty()) {
        m.info("No spawned trains", "Create a train from Train Spawner.");
        return;
    }
    for (const auto& rec : fleet) {
        const unsigned id = rec.id;
        const auto summary = status(rec);
        m.action((id == selected ? "* " : "") + trainLabel(rec),
                 "Select the train to remove. You stay where you are.", [id] {
            if (busy) return util::notify("Wait for the current rail job.");
            auto* target = findTrain(id);
            if (!target || !received(*target, target->lead)) return util::notify("Train unavailable.");
            selected = id;
            util::log("RAIL SELECT train=%u", id);
            ui::pop();
        }).val([summary] { return summary; });
    }
}
} // namespace

int build() {
    if (page >= 0) return page;
    page = ui::create("Train Spawner", "trains_railway");
    manager = ui::create("Manage Spawned Trains", "trains_railway");
    ui::get(manager).rebuild = manage;
    ui::get(manager).remember = false;
    ui::get(manager).noSearch = true;
    ui::get(page)
        .action("Spawn Metro", "Four metro cars. Stand beside a clear metro line facing across the rails, about 6 m away.", [] { spawn(Service::Metro); })
        .action("Spawn Passenger Train", "AML 205 with three coaches. Face across a clear railway line from about 6 m away.", [] { spawn(Service::Passenger); })
        .action("Spawn Freight Train", "Locomotive and nine wagons. Check 210 m of straight empty railway in both directions.", [] { spawn(Service::Freight); })
        .toggle("Spawn Inside", &inside, "Take the empty driver seat once the whole train settles on the rails.").noSave()
        .link("Manage Spawned Trains", manager, "Select a train by number. The star marks your selection.")
        .val([] { return util::fmt("%d", int(fleet.size())); })
        .action("Despawn Selected Train", "Stop and empty the selected train. Step outside. People on the platform can stay.", despawn)
        .val([] { const auto* rec = findTrain(selected); return rec ? trainLabel(*rec) : i18n::tr("None"); });
    return page;
}

void reset() {
    ++generation;
    samples[0].clear();
    samples[1].clear();
    inside = false;
    nextScan = 0;
    // Reset is also Settings > Turn Everything Off. Cancel pre-dispatch
    // work and boarding but keep the receipt for explicit safe removal.
    // A submitted task must still be collected, even across this reset.
}
} // namespace railtrial
