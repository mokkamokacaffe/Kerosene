// Kerosene - Vehicle > Trailer Management. Only the first vehicle returned by the hitch query.
// Never substitute the cab, a nearby vehicle or the last trailer when the query fails.
#include "kerosene.h"
#include "cargo_inspect.h"
#include "vehicle_input.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
#include <random>
#include <set>

namespace trailers {
namespace {
constexpr uint64_t kHitch = 0x613CF8BE307985DCull;
constexpr uint32_t kCargo = 0xD450D996;  // data/vehicle_parts.txt
int root, selector, spawnPage, nearbyPage, design, overwrite, groups, parts, everyPart, doors, cargo;
std::string group;
uint32_t slot;

struct Hitch {
    Ped driver;
    Vehicle cab, trailer;
};
Hitch target;
// The nearby list belongs to the driver's AI and can omit the trailer just released.
// This is only another scan candidate, never a target for edits.
struct Recent {
    Hitch hitch;
    uint64_t model = 0;
    double seen = 0;
};
Recent lastTow, lastSpawn;
Vehicle shownCab{}, shownCandidate{};
double nextScan = 0;
unsigned session = 0;
double nextPoll = 0;
bool locked = false, showEvery = false, bulletproof = false;
constexpr uint64_t kReadBurst = 0x04A118052839F2CCull, kSetBurst = 0xCAEF901A142F5B16ull;
constexpr uint64_t kReadDamage = 0x0D0FFA028A20618Cull, kSetDamage = 0x46F179E0F2F92ADDull;
struct Protection {
    uint64_t cabModel = 0, trailerModel = 0;
    bool changedDamage = false, changedBurst = false;
    double manualUntil = 0;
};
Protection protection;
struct Reconnect {
    double expires = 0, scanAt = 0, verifyBy = 0;
};
Reconnect reconnect;

Vehicle cab() {
    if (!game::nativeOk(kHitch)) return {};
    const Ped p = game::me();
    if (!game::exists(p)) return {};
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != p) return {};
    if (game::nativeOk(0x9FEA8FB799F9C643ull) && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v)) return {};
    const auto* m = models::find(models::VEHICLES, game::modelOf(v));
    if (!m || m->category == "Trailers & Trains" || m->category == "Boats" ||
        m->category == "Planes" || m->category == "Helicopters") return {};
    return v;
}

Hitch current(bool report = false) {
    const Vehicle v = cab();
    if (lastTow.hitch.cab.valid() && (v != lastTow.hitch.cab || lastTow.hitch.driver != game::me())) lastTow = {};
    if (!v.valid()) return {};
    Vehicle t{};
    const bool found = VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(v, reinterpret_cast<Any>(&t)) != FALSE;
    const bool valid = found && t != v && game::exists(t) && ENTITY::IS_ENTITY_A_VEHICLE(t);
    if (report) util::log("trailer: cab=%016llX found=%d valid=%d trailer=%016llX",
                          (unsigned long long)game::modelOf(v), int(found), int(valid),
                          valid ? (unsigned long long)game::modelOf(t) : 0ull);
    if (!valid) return {};
    const Hitch h{game::me(), v, t};
    if (lastTow.hitch.trailer != t) lastTow.model = game::modelOf(t);
    lastTow.hitch = h;
    lastTow.seen = util::now();
    return h;
}

bool matches(const Hitch& h) {
    return h.trailer.valid() && h.trailer == target.trailer && h.driver == target.driver && h.cab == target.cab;
}

bool live(unsigned id) { return session == id && target.trailer.valid() && matches(current()); }

bool ready(ui::Menu& m) {
    m.remember = false;
    if (live(session)) return true;
    if (!game::nativeOk(kHitch)) m.info("Trailer query unavailable", "This build cannot identify the attached trailer.");
    else m.info("No trailer selected", "Stop with a free trailer aligned behind the tow vehicle, then choose Attach Trailer.");
    return false;
}

// Check the game's actual hitch after each operation. A road coupling can exist
// even when neither entity is the other's generic attachment parent.
struct HitchChange {
    Vehicle cab, trailer;
    bool attach = false;
    double checkAt = 0;
};
HitchChange change;
struct Unhitch {
    bool pending = false;
    double started = 0, neutralAt = 0, until = 0;
};
Unhitch release;

bool parked(Vehicle v) {
    if (!game::exists(v) || !game::nativeOk(0x5ACC207E04945AEFull) || !game::nativeOk(0xB68DFF497791C813ull)) return false;
    const float speed = ENTITY::GET_ENTITY_SPEED(v);
    return speed >= 0.f && speed < 0.2f && !ENTITY::IS_ENTITY_IN_AIR(v);
}

bool roadTrailerName(const std::string& name) {
    return name.compare(0, 7, "trailer") == 0 || name == "quadtrailer" ||
           name == "baletrailer" || name == "graintrailer" || name == "freighttrailer";
}

bool roadTrailer(uint64_t key) {
    const auto* m = models::find(models::VEHICLES, key);
    return m && roadTrailerName(m->name);
}

bool freeHitch(Vehicle v) {
    if (!parked(v)) return false;
    const auto* tow = models::find(models::VEHICLES, game::modelOf(v));
    if (!tow || (tow->category != "Industrial & Utility" && tow->category != "SUVs & Pickups" &&
                 tow->category != "Off-Road" && tow->category != "Vans & Buses")) return false;
    Vehicle hitched{};
    return !VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(v, reinterpret_cast<Any>(&hitched));
}

struct Choice {
    Vehicle trailer;
    float distance;
    bool aligned;
};

Vehicle candidate(Vehicle v, bool report = false, Vehicle only = {}, std::vector<Choice>* choices = nullptr) {
    if (!freeHitch(v) || !game::nativeOk(0x7423906E9A963923ull) || !game::nativeOk(0x40A63F48119529C5ull) ||
        !game::nativeOk(0x8832864DA60C0E9Aull)) return {};
    bool scanned = false;
    const int limit = only.valid() || choices || report ? 512 : 64;
    auto nearby = game::vehiclesNear(game::me(), limit, &scanned);
    if (!scanned || int(nearby.size()) >= limit) return {};  // Cannot rule out another owner.
    const auto count = nearby.size();
    for (const auto& recent : {lastTow, lastSpawn}) {
        const Vehicle last = recent.hitch.trailer;
        const double age = util::now() - recent.seen;
        if (v == recent.hitch.cab && game::me() == recent.hitch.driver && age >= 0 && age < 90 &&
            game::exists(last) && ENTITY::IS_ENTITY_A_VEHICLE(last) && game::modelOf(last) == recent.model &&
            std::find(nearby.begin(), nearby.end(), last) == nearby.end()) nearby.push_back(last);
    }
    if (report) util::log("trailer: scan nearby=%zu added=%zu", count, nearby.size() - count);
    const Vector3 origin = game::coords(v);
    const float angle = game::heading(v);
    Vehicle best{};
    float nearest = 15.f;
    for (Vehicle t : nearby) {
        if ((only.valid() && t != only) || t == v || !game::exists(t) || !roadTrailer(game::modelOf(t))) continue;
        const Vector3 pos = game::coords(t);
        const float d = game::dist(pos, origin);
        // Heading is in radians. Require the trailer behind the cab and roughly aligned.
        const float x = pos.x - origin.x, y = pos.y - origin.y;
        const float behind = x * std::sin(angle) - y * std::cos(angle);
        const float across = std::abs(x * std::cos(angle) + y * std::sin(angle));
        const float alignment = std::cos(angle - game::heading(t));
        const bool aligned = d < 15.f && std::abs(pos.z - origin.z) < 3.f && behind > 1.f &&
                             across < 2.f && alignment > .85f;
        if (!std::isfinite(d) || (choices ? d > 50.f : !aligned || d >= nearest)) {
            if (report && !aligned) util::log("trailer: outside hitch area behind=%.1f across=%.1f alignment=%.2f", behind, across, alignment);
            continue;
        }
        if (!parked(t) || ENTITY::IS_ENTITY_ATTACHED(t) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(t, -1).valid() ||
            VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(t) != 0) {
            if (report) util::log("trailer: candidate moving, attached or occupied");
            continue;
        }
        const auto pop = ENTITY::GET_ENTITY_POPULATION_TYPE(t);
        if (!game::spawnedByKerosene(t) && (pop < 1 || pop > 5)) {
            if (report) util::log("trailer: protected population %d", int(pop));
            continue;
        }
        bool taken = false;
        for (Vehicle other : nearby) {
            Vehicle owned{};
            if (other != t && VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(other, reinterpret_cast<Any>(&owned)) &&
                owned == t) { taken = true; break; }
        }
        if (taken) {
            if (report) util::log("trailer: already hitched to another vehicle");
        } else if (choices) {
            choices->push_back({t, d, aligned});
        } else {
            best = t;
            nearest = d;
        }
    }
    return best;
}

// The list is a snapshot. Recheck the exact choice against the current driver,
// model, hitch, alignment, ownership and passengers before requesting a link.
void attach(unsigned id, Vehicle v, Vehicle shown, uint64_t model, bool exact) {
    if (id != session || !canSpawn(v)) return util::notify("Stop with a free hitch first.");
    const Vehicle t = candidate(v, true, exact ? shown : Vehicle{});
    if (!t.valid() || (shown.valid() && (t != shown || game::modelOf(t) != model))) {
        util::log("trailer: attach scan %s", t.valid() ? "target changed" : "no eligible trailer");
        if (exact) util::notify("Check that this trailer is free, stopped and aligned behind you.");
        else util::notify(t.valid() ? "Trailer changed. Check the new target." : "No free trailer aligned behind you");
        ui::refresh();
        return;
    }
    util::log("trailer: attach requested cab=%016llX trailer=%016llX",
              (unsigned long long)game::modelOf(v), (unsigned long long)game::modelOf(t));
    VEHICLE::ATTACH_VEHICLE_TO_TRAILER(v, t, 1.5f);
    change = {v, t, true, util::now() + 0.75};
    if (exact && ui::currentMenu() == nearbyPage) {
        ui::pop();
        if (ui::currentMenu() == selector) ui::pop();
    }
}

void attachRow(ui::Menu& m) {
    const Vehicle v = shownCab = cab();
    shownCandidate = {};
    if (!v.valid()) return;
    const unsigned id = session;
    const Vehicle shown = shownCandidate = candidate(v);
    nextScan = util::now() + .25;
    const auto model = shown.valid() ? game::modelOf(shown) : 0;
    const auto label = model ? models::vehicleName(model) : std::string();
    m.action("Attach Trailer", "Stop with a free road trailer aligned behind the hitch. Select to scan and couple it.",
             [=] { attach(id, v, shown, model, false); })
     .val([label] { return label.empty() ? i18n::tr("Scan") : label; });
    if (!game::nativeOk(0x7423906E9A963923ull)) m.na();
}

void buildSpawn(ui::Menu& m) {
    const Vehicle v = cab();
    const unsigned id = session;
    std::set<uint64_t> listed;
    for (const auto& model : models::list(models::VEHICLES)) {
        if (model.state < 0 || !model.setup.empty() || !roadTrailerName(model.name) || !listed.insert(model.key).second) continue;
        const auto key = model.key;
        const auto name = models::vehicleName(model);
        m.action(name, "Place one trailer behind your stopped vehicle. Use Attach Trailer to couple it.", [=] {
            if (id != session || !canSpawn(v))
                return util::notify("Stop a tow vehicle with a free hitch first.");
            vehicles::spawnTrailer(key, name);
        }).val([code = model.name] { return code; }).saveAs("spawn_" + model.name);
    }
    if (m.items.empty()) m.info("No trailers available", "No supported road trailers were found.");
}

void buildNearby(ui::Menu& m) {
    const Vehicle v = cab();
    const unsigned id = session;
    m.action("Rescan", "Check again after moving into position.", [] { ui::refresh(); });
    if (!canSpawn(v)) {
        m.info("Hitch unavailable", "Stop a tow vehicle with a free hitch first.");
        return;
    }
    std::vector<Choice> choices;
    candidate(v, false, {}, &choices);
    std::sort(choices.begin(), choices.end(), [](const Choice& a, const Choice& b) { return a.distance < b.distance; });
    if (choices.empty()) m.info("No free trailers nearby", "Look for a parked road trailer within 50 m.");
    for (const auto& row : choices) {
        const auto key = game::modelOf(row.trailer);
        m.action(models::vehicleName(key), "Attach this trailer. It must be free, stopped and lined up behind you.",
                 [=] { attach(id, v, row.trailer, key, true); })
         .val([row] { return util::fmt("%.1f m  %s", row.distance, i18n::tr(row.aligned ? "Ready" : "Align").c_str()); });
    }
}

void detach(unsigned id) {
    if (release.pending || change.cab.valid() || !live(id)) return;
    if (!parked(target.cab) || !parked(target.trailer))
        return util::notify("Stop the tow vehicle and trailer first");
    const bool direct = game::nativeOk(0x4071352C9B321629ull) && game::nativeOk(0x6B68FAC1EAB5C3ADull) &&
                        ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(target.trailer, target.cab);
    if (direct) {
        util::log("trailer: detach confirmed entity parent");
        manualRelease(target.cab, target.trailer, util::now());
        ENTITY::DETACH_ENTITY(target.trailer, TRUE, TRUE);
        change = {target.cab, target.trailer, false, util::now() + 0.5};
        return;
    }
    if (!pads::cameraPadKept()) return util::notify("Use the game's unhitch control for this coupling");
    // Road hitches such as the Dorado and Quad Trailer use the game's own D-pad action.
    // Keep this page visible while the player releases the confirm button.
    release = {true, util::now()};
    util::log("trailer: menu release queued for the current road hitch");
}

void cancelRelease() {
    release = {};
    util::log("trailer: menu release cancelled before completion");
    util::notify("Unhitch cancelled. Stay stopped and release the controls.");
}

bool contains(const std::vector<uint32_t>& values, uint32_t key) {
    return std::find(values.begin(), values.end(), key) != values.end();
}

constexpr uint32_t kWheelSlot = 0x975AC445, kFactoryRims = 0x9377C44B;
constexpr uint32_t kTires = 0x90C4FF07, kRearTires = 0x113E14BB, kRemoval = 0xBCBDA116;
constexpr uint32_t kRestoreWheels = 0x94B4B4BC, kRestoreTires = 0x94DD81F3;
constexpr const char* designGroups[] = {"Wheels & Tires", "Paint & Wraps", "Body", "Plates"};

bool designSlot(uint32_t s) {
    const auto label = vshop::slotGroup(s);
    return s == kCargo || std::find(std::begin(designGroups), std::end(designGroups), label) != std::end(designGroups);
}

// Unlike a saved preset (per model), the original belongs to this exact trailer.
// Keep only IDs, never component pointers. Detaching does not erase the baseline.
struct Original {
    Vehicle trailer;
    uint64_t model = 0;
    std::map<uint32_t, uint32_t> parts;
    std::map<uint32_t, uint32_t> previousWheels;
    std::set<uint32_t> changed;
    bool requestedBase = false;
    uint64_t wheelReset = 0;
};
std::vector<Original> originals;
uint64_t nextWheelReset = 0;

Original* findOriginal(Vehicle t) {
    for (auto& o : originals)
        if (o.trailer == t && o.model == game::modelOf(t)) return &o;
    return nullptr;
}

Original& capture(Vehicle t, bool spawned) {
    originals.erase(std::remove_if(originals.begin(), originals.end(), [t](const Original& o) {
        return o.trailer == t || !game::exists(o.trailer);
    }), originals.end());
    auto& o = originals.emplace_back();
    o.trailer = t;
    o.model = game::modelOf(t);
    for (auto s : vshop::knownSlots()) {
        if (!designSlot(s)) continue;
        const auto item = vshop::readSlot(t, s);
        if (item >= 0) o.parts[s] = uint32_t(item);
    }
    // A stock wheel can be present in the fitted parts list even when its
    // customisation slot reads as empty.
    vmods::Info info{};
    std::vector<vmods::Part> fitted;
    if (vmods::inspect(t, &info) && vmods::parts(info, &fitted)) {
        for (const auto& p : fitted) {
            const auto s = vshop::slotOf(p.hash);
            if (s && designSlot(s) && !o.parts[s]) o.parts[s] = p.hash;
        }
    }
    util::log("trailer: original from %s model=%016llX slots=%zu fitted=%zu",
              spawned ? "spawn" : "first edit", (unsigned long long)o.model, o.parts.size(), fitted.size());
    return o;
}

uint32_t recoverySlot(uint64_t model, uint32_t item) {
    // Restore commands can live in slots that have no user-facing wheel group.
    // Only allow these two commands, and only from this trailer's own kit.
    if (item != kRestoreWheels && item != kRestoreTires) return 0;
    const uint32_t s = vshop::slotOf(item);
    const bool supported = vshop::trailerKitHas(model, s, item);
    util::log("trailer: recovery item=%08X slot=%08X kit=%d", item, s, int(supported));
    return supported ? s : 0;
}

bool primaryWheel(uint32_t s) {
    return s == kWheelSlot || s == kFactoryRims || s == kTires || s == kRearTires;
}

// Resolve the mod component once per menu build or action. No component pointers survive a frame.
struct Catalog {
    vmods::Info info;
    std::vector<uint32_t> slots;
    Catalog() {
        if (vmods::inspect(target.trailer, &info) && info.ecs && !vmods::slotList(info, &slots)) slots.clear();
    }
    std::vector<uint32_t> choices(uint32_t s) const {
        std::vector<uint32_t> out;
        if (!contains(slots, s) || !vmods::slotParts(info, s, &out)) return {};
        return out;
    }
    bool fit(unsigned id, uint32_t s, uint32_t item) const {
        if (!live(id)) return false;
        const bool wheel = vshop::slotGroup(s) == "Wheels & Tires";
        const bool listed = contains(slots, s);
        const bool nativePart = item && contains(choices(s), item);
        auto* original = findOriginal(target.trailer);
        const bool stock = original && original->changed.count(s) && original->parts.at(s) == item;
        if (!item) {
            if (!(s == kCargo && listed) && !(wheel && (listed || showEvery || stock))) return false;
        } else if (!nativePart && !stock) {
            // A preset cannot supply arbitrary parts. The item must belong to this
            // wheel slot and either this model's kits or the opted-in catalogue.
            if (!wheel || vshop::slotOf(item) != s) return false;
            const bool own = listed && contains(vshop::modelWheelParts(game::modelOf(target.trailer), s), item);
            if (!own && !(showEvery && contains(vshop::wheelParts(s), item))) return false;
        }
        const auto before = vshop::readSlot(target.trailer, s);
        if (!game::nativeOk(0xBAF45734DD937C4Eull) || (item && !game::nativeOk(0xF8D9720AB9633C40ull)) || before < 0) {
            util::notify("Cannot change this trailer part");
            return false;
        }
        if (!original) original = &capture(target.trailer, false);
        auto& o = *original;
        o.parts.emplace(s, uint32_t(before));
        if (wheel || s == kRemoval) o.wheelReset = 0;
        // An empty factory slot is common on the Quad Trailer. Keep the last
        // actual wheel too, so Recover Wheels can undo Remove without guessing a rim.
        // Removing a rim can also displace the tire. Remember the whole set
        // before touching any one of them, including changes made since spawn.
        if (primaryWheel(s) || s == kRemoval) {
            for (auto other : {kWheelSlot, kFactoryRims, kTires, kRearTires}) {
                const auto was = other == s ? before : vshop::readSlot(target.trailer, other);
                if (was > 0) o.previousWheels[other] = uint32_t(was);
            }
        }
        o.changed.insert(s);
        // Reuse the car shop's fit and delayed readback, never its cab selection or retry.
        vshop::fit(target.trailer, s, item, !nativePart || s == kTires || s == kRearTires, false);
        return true;
    }
};

void addPart(ui::Menu& m, unsigned id, uint32_t s, uint32_t item) {
    m.action(vshop::partName(item), "Fit this part to the trailer.", [=] {
        if (!live(id)) return;
        if (Catalog{}.fit(id, s, item)) ui::refresh();
        else util::notify("Cannot change this trailer part");
    }).saveAs(util::fmt("trailer_%08X_%08X", s, item));
}

void buildEveryPart(ui::Menu& m) {
    if (!ready(m) || !showEvery || vshop::slotGroup(slot) != "Wheels & Tires") return;
    const unsigned id = session;
    const auto s = slot;
    m.title = vshop::slotName(s);
    m.action("Search...", "Filter trailer parts by name.", [=] {
        if (!live(id)) return;
        ui::textInput(i18n::tr("Search parts:"), ui::get(everyPart).filter, [=](const std::string& text) {
            if (!live(id) || s != slot) return;
            ui::get(everyPart).filter = util::trim(text);
            ui::refresh();
        });
    }).val([] { const auto& f = ui::get(everyPart).filter; return f.empty() ? i18n::tr("(type)") : f; });
    const auto& items = vshop::wheelParts(s, everyPart);
    if (vshop::wheelCatalogLoading()) {
        m.info("Reading the game's catalog...", "Once, a moment the first time.");
        return;
    }
    const std::string filter = util::lower(m.filter);
    std::vector<std::pair<std::string, uint32_t>> rows;
    for (auto item : items) {
        if (!item) continue;
        const auto name = vshop::partName(item);
        if (filter.empty() || util::lower(name).find(filter) != std::string::npos) rows.emplace_back(name, item);
    }
    std::sort(rows.begin(), rows.end());
    if (rows.empty()) m.info("No parts", "No matching parts for this trailer slot.");
    constexpr size_t limit = 800;
    for (size_t i = 0; i < std::min(limit, rows.size()); ++i) addPart(m, id, s, rows[i].second);
    if (rows.size() > limit) m.info("More", "Search to narrow the list.");
}

void buildParts(ui::Menu& m) {
    if (!ready(m)) return;
    const unsigned id = session;
    const uint32_t s = slot;
    m.title = vshop::slotName(s);
    const Catalog catalog;
    const bool wheel = vshop::slotGroup(s) == "Wheels & Tires";
    if (!contains(catalog.slots, s) && !(wheel && showEvery)) return;
    const auto items = catalog.choices(s);
    m.info("Fitted", "The current part on the attached trailer.", [id, s] {
        const auto cur = live(id) ? vshop::readSlot(target.trailer, s) : -1;
        return cur > 0 ? vshop::partName(uint32_t(cur)) : i18n::tr(cur == 0 ? "Empty" : "Unavailable");
    });
    if (s == kCargo) m.action("Empty Cargo Slot", "Remove the trailer's fitted cargo part.", [=] { if (live(id)) Catalog{}.fit(id, s, 0); });
    if (wheel) {
        const auto* original = findOriginal(target.trailer);
        if (original && original->changed.count(s)) {
            const auto item = original->parts.at(s);
            if (item || !primaryWheel(s)) {
                m.action("Restore Original", "Restore the part fitted before editing this trailer.", [=] {
                    if (live(id) && Catalog{}.fit(id, s, item)) ui::refresh();
                });
            }
        }
        m.action("Remove", "Remove the part from this trailer slot.", [=] {
            if (live(id) && Catalog{}.fit(id, s, 0)) ui::refresh();
        });
        if (showEvery)
            m.link("Every Part in the Game", everyPart, "Try parts from other vehicles. Some will not fit or appear.",
                   [] { ui::get(everyPart).filter.clear(); }).exp();
    }
    for (uint32_t item : items) if (item) addPart(m, id, s, item);
    if (wheel && contains(catalog.slots, s)) {
        for (auto item : vshop::modelWheelParts(game::modelOf(target.trailer), s))
            if (item && !contains(items, item)) addPart(m, id, s, item);
    }
}

// Share the puncture flag with Bulletproof Tires. Only undo flags we actually changed.
// The SDK has no getters for part breakage or visible damage, so leave those alone.
void syncProtection(bool connected) {
    const Vehicle t = target.trailer;
    const bool guard = connected && locked;
    const bool tires = guard || (connected && bulletproof);
    auto& p = protection;
    if (!tires && !p.changedBurst && !p.changedDamage) return;
    if (!game::exists(t)) return;
    if (!p.trailerModel) {
        p.trailerModel = game::modelOf(t);
        p.cabModel = game::modelOf(target.cab);
    }
    if (!p.trailerModel || game::modelOf(t) != p.trailerModel) return;
    if (game::nativeOk(kSetDamage) && game::nativeOk(kReadDamage)) {
        if (guard && ENTITY::GET_ENTITY_CAN_BE_DAMAGED(t)) {
            ENTITY::SET_ENTITY_CAN_BE_DAMAGED(t, FALSE);
            p.changedDamage = true;
        } else if (!guard && p.changedDamage) {
            ENTITY::SET_ENTITY_CAN_BE_DAMAGED(t, TRUE);
            p.changedDamage = false;
        }
    }
    if (game::nativeOk(kSetBurst) && game::nativeOk(kReadBurst)) {
        if (tires && VEHICLE::GET_VEHICLE_TYRES_CAN_BURST(t)) {
            VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(t, FALSE);
            p.changedBurst = true;
        } else if (!tires && p.changedBurst) {
            VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(t, TRUE);
            p.changedBurst = false;
        }
    }
}

void releaseTires() {
    bulletproof = false;
    syncProtection(true);
}

// The engine keeps the stock assembly on some trailers even with zero in
// every rim and tire slot. Only a known kit command can stand in for that
// assembly. Never discard a working custom part to try an unknown default.
struct Repair {
    unsigned id;
    Vehicle trailer;
    int requests = 0, unavailable = 0;

    // On the Quad Trailer both ordinary wheel slots can be empty while
    // two separate kit slots hold Style 7 and Style 14. Only accept the
    // observed pairings after a wheel edit on this particular trailer.
    bool quadStyle(uint32_t s, int64_t current, uint32_t item) const {
        if (!((s == 0x369585AA && current == 0xE04DB9F2 && item == kRestoreWheels) ||
              (s == 0x2C29EA96 && current == 0x312FCC96 && item == kRestoreTires))) return false;
        const auto* o = findOriginal(trailer);
        if (!o || o->model != util::modelKey("quadtrailer")) return false;
        const bool rims = o->changed.count(kWheelSlot) || o->changed.count(kFactoryRims) || o->changed.count(kRemoval);
        const bool tires = o->changed.count(kTires) || o->changed.count(kRearTires);
        return (rims || (tires && item == kRestoreTires)) &&
               vshop::trailerKitHas(o->model, s, uint32_t(current)) && vshop::trailerKitHas(o->model, s, item);
    }

    bool set(uint32_t s, uint32_t item) {
        const auto current = s && live(id) ? vshop::readSlot(trailer, s) : -1;
        if (current < 0) {
            ++unavailable;
            util::log("trailer: unavailable slot=%08X part=%08X", s, item);
            return false;
        }
        if (current != item) {
            if ((item == kRestoreWheels || item == kRestoreTires) && current && s != kRemoval && !primaryWheel(s)) {
                if (!quadStyle(s, current, item) || !vshop::restoreOverStyle(trailer, s, uint32_t(current), item)) {
                    ++unavailable;
                    return false;
                }
            } else vshop::fit(trailer, s, item, true, false);
            ++requests;
        }
        return true;
    }

    // A restore item may occupy an independent slot. Avoid replacing a
    // fitted wheel or another unrelated part during a puncture repair.
    uint32_t stock(uint64_t model, uint32_t item, bool reset) {
        const auto s = recoverySlot(model, item);
        const auto current = s && live(id) ? vshop::readSlot(trailer, s) : -1;
        util::log("trailer: stock item=%08X current=%08X reset=%d", item, uint32_t(current), int(reset));
        if (current < 0 || (current && current != item && s != kRemoval && !(reset && primaryWheel(s)) &&
                            !quadStyle(s, current, item))) {
            ++unavailable;
            return 0;
        }
        return s;
    }
};

void recoverWheels(unsigned id) {
    if (!live(id)) return;
    const auto t = target.trailer;
    auto* o = findOriginal(t);
    if (!o) o = &capture(t, false);
    o->wheelReset = 0;
    const auto rim = vshop::readSlot(t, kWheelSlot), factory = vshop::readSlot(t, kFactoryRims);
    const auto tire = vshop::readSlot(t, kTires), rear = vshop::readSlot(t, kRearTires);
    const auto removal = vshop::readSlot(t, kRemoval);
    Repair repair{id, t};
    vshop::beginBatch(i18n::tr("Recover Wheels"));
    auto missing = [&](uint32_t s) {
        const auto prev = o->previousWheels.find(s);
        const auto orig = o->parts.find(s);
        const auto item = prev != o->previousWheels.end() ? prev->second : orig != o->parts.end() ? orig->second : 0u;
        if (!item) return false;
        o->parts.emplace(s, 0);
        o->changed.insert(s);
        return repair.set(s, item);
    };
    auto stock = [&](uint32_t item) {
        if (const auto s = repair.stock(o->model, item, false)) repair.set(s, item);
    };
    if (rim < 0 || factory < 0 || tire < 0 || rear < 0 || removal < 0) ++repair.unavailable;
    // The game can accept a custom rim while declining its underlying assembly.
    // Allow a manual retry on that same rim. Never retry from the delayed check.
    const bool bare = rim == 0 && factory == 0;
    const auto prev = o->previousWheels.find(kWheelSlot);
    const bool retry = o->requestedBase && factory == 0 && prev != o->previousWheels.end() && rim == prev->second;
    if (bare || retry) {
        const auto s = vshop::slotOf(kRestoreWheels);
        o->requestedBase = s && repair.quadStyle(s, vshop::readSlot(t, s), kRestoreWheels);
        if (o->requestedBase) repair.set(s, kRestoreWheels);
        if (bare && !missing(kWheelSlot) && !missing(kFactoryRims) && !o->requestedBase) stock(kRestoreWheels);
    }
    // A rim fit can also change the tire slots. Recheck before applying defaults.
    const auto frontNow = vshop::readSlot(t, kTires), rearNow = vshop::readSlot(t, kRearTires);
    const bool restoredTire = frontNow == 0 && missing(kTires);
    const bool restoredRear = rearNow == 0 && missing(kRearTires);
    if ((frontNow == 0 && rearNow == 0 && !restoredTire && !restoredRear) || (removal > 0 && removal != kRestoreTires))
        stock(kRestoreTires);
    vshop::endRepairBatch(repair.unavailable);
    util::log("trailer: wheel recovery rim=%08X factory=%08X tires=%08X rear=%08X removal=%08X refits=%d unavailable=%d",
              uint32_t(rim), uint32_t(factory), uint32_t(tire), uint32_t(rear), uint32_t(removal),
              repair.requests, repair.unavailable);
    if (!repair.requests) {
        if (repair.unavailable) util::notify("Some wheel parts could not be restored. Check the trailer.");
        else util::notify("Wheel slots unchanged. Check wheels visually.");
    }
    ui::refresh();
}

void fixTires(unsigned id) {
    if (!live(id)) return;
    const Vehicle t = target.trailer;
    const bool inspect = game::nativeOk(0x0522993D57192214ull);
    const bool fix = game::nativeOk(0xE96DF8FD94B93678ull);
    int before = 0, after = 0;
    for (int i = 0; i < 8; ++i) {
        if (inspect && VEHICLE::IS_VEHICLE_TYRE_BURST(t, i, FALSE)) ++before;
        if (fix) VEHICLE::SET_VEHICLE_TYRE_FIXED(t, i);
        if (inspect && VEHICLE::IS_VEHICLE_TYRE_BURST(t, i, FALSE)) ++after;
    }
    util::log("trailer: puncture repair burst=%d->%d", inspect ? before : -1, inspect ? after : -1);
    if (!fix) util::notify("Trailer puncture repair unavailable.");
    else if (after) util::notify("The trailer still reports a puncture.");
    else if (before) util::notify("Trailer punctures repaired.");
    else util::notify(inspect ? "No punctures detected. Wheel parts unchanged." : "Trailer tire repair requested.");
    ui::refresh();
}

void buildGroup(ui::Menu& m) {
    if (!ready(m)) return;
    const unsigned id = session;
    m.title = group == "Paint & Wraps" ? "Paint & Appearance" : group;
    const bool wheels = group == "Wheels & Tires";
    const Catalog catalog;
    if (wheels) {
        m.toggle("Show Every Slot", &showEvery, "Include unlisted wheel slots and parts from other vehicles on this trailer.",
                 [] { ui::refresh(); }).noSave().exp();
        if (game::nativeOk(kReadBurst) && game::nativeOk(kSetBurst)) {
            m.toggle("Bulletproof Tires", &bulletproof, "Protect only this trailer's tires until you switch it off or unhitch.", [id] {
                if (!live(id)) return;
                if (!bulletproof) return releaseTires();
                syncProtection(true);
            }).noSave();
        }
        if (game::nativeOk(0xE96DF8FD94B93678ull)) {
            m.action("Fix Tires", "Repair trailer punctures. For missing rims or tires, try Recover Wheels.", [id] { fixTires(id); });
        }
        m.action("Recover Wheels", "Try to refit missing rims and tires. Some trailers still hide the wheels after a part fits.",
                 [id] { recoverWheels(id); }).exp();
    }
    const auto slots = wheels && showEvery ? vshop::wheelSlots() : catalog.slots;
    for (uint32_t s : slots) {
        if (s == kCargo || vshop::slotGroup(s) != group || (!wheels && catalog.choices(s).empty())) continue;
        m.link(vshop::slotName(s), parts, "Choose a part for the attached trailer.", [s] { slot = s; });
        if (wheels) m.val([s, id] {
            const auto item = live(id) ? vshop::readSlot(target.trailer, s) : -1;
            return item > 0 ? vshop::partName(uint32_t(item)) : i18n::tr(item == 0 ? "None" : "Unavailable");
        });
    }
    if (m.items.empty()) m.info("No compatible parts", "This trailer has no listed parts in this group.");
}

// Script slots 0..5, as in #243. Trailer layouts vary. Do not infer passenger-door names.
enum Mode { Auto, ForceOpen, ForceClosed };
struct Door {
    int mode = Auto, attempts = 0;
    double retryAt = 0;
    std::string state;
};
Door panels[6];

bool doorSupport() {
    return game::nativeOk(0x668E1BDBC2DA5019ull) && game::nativeOk(0x1CCF9BB8A9653CFAull) &&
           game::nativeOk(0x098A5D55219FEBD4ull) && game::nativeOk(0x5B98DBEDAAF31C6Dull) &&
           game::nativeOk(0xE02F15F695C3DB46ull);
}

std::string position(int i) {
    const Vehicle t = target.trailer;
    if (!_UNNAMED::_0x668E1BDBC2DA5019(t, i) || VEHICLE::_0x1CCF9BB8A9653CFA(t, i)) return {};
    const float a = VEHICLE::_0x098A5D55219FEBD4(t, i);
    if (!(a >= 0.f && a <= 1.f)) return {};
    return a <= 0.01f ? "Closed" : a >= 0.99f ? "Open" : "Ajar";
}

void control(int i, double now) {
    Door& d = panels[i];
    if (d.state.empty()) d.mode = Auto;
    if (d.mode == Auto || now < d.retryAt) return;
    if (d.state == (d.mode == ForceOpen ? "Open" : "Closed")) {
        d.attempts = 0;
        return;
    }
    if (d.attempts >= 3) {
        d.mode = Auto;
        return util::notify("Trailer door %d did not respond. Control released.", i);
    }
    ++d.attempts;
    d.retryAt = now + 1.25;
    if (d.mode == ForceOpen) VEHICLE::SET_VEHICLE_DOOR_OPEN(target.trailer, i, FALSE, FALSE);
    else VEHICLE::SET_VEHICLE_DOOR_SHUT(target.trailer, i, FALSE);
}

void releaseDoors() {
    for (auto& d : panels) d = Door{};
}

void buildDoors(ui::Menu& m) {
    if (!ready(m)) return;
    const unsigned id = session;
    if (doorSupport()) for (int i = 0; i < 6; ++i) {
        Door& d = panels[i];
        d.state = position(i);
        if (d.state.empty()) { d.mode = Auto; continue; }
        m.list(util::fmt(i18n::tr("Slot %d  [%s]").c_str(), i, i18n::tr(d.state).c_str()), &d.mode,
               {"Auto", "Force Open", "Force Closed"}, "Brackets show the actual position. Auto releases this door.", [id, i] {
            Door& panel = panels[i];
            if (!live(id)) { panel.mode = Auto; return; }
            panel.state = position(i);
            panel.retryAt = 0;
            panel.attempts = 0;
            control(i, util::now());
        }).saveAs(util::fmt("trailer_door_%d", i));
    }
    if (m.items.empty()) m.info("No usable doors", "No intact trailer door reported a valid position.");
    else m.action("Release All", "Return all trailer doors to normal game control.", [id] { if (live(id)) releaseDoors(); });
}

// Visual loads are separate from the real Cargo mod slot. Only objects created here can be removed here.
struct Load { const char* label; const char* model; };
constexpr Load loads[] = {{"Hay Bales", "prop_am_haybale_01a"}, {"Rubble", "prop_am_rub_rubble_01a"},
                          {"Sandbags", "prop_am_sandbag_01b"}};
struct Layout { int type = 0, count = 1; float height = 1.f, forward = 0.f, spacing = 1.5f; };
Layout layout, applied;
struct Prop { Object handle; uint64_t key; };
// Failed removals belong to the addon, even after the player changes hitches.
// Keep them separate from the active load and from the next job's staging list.
std::vector<Prop> props, pending, cleanup, individual;
unsigned request = 0;
double cleanupCheck = 0;

bool gone(const Prop& p) {
    return !game::exists(p.handle) || game::modelOf(p.handle) != p.key;
}

void checkRemovals() {
    cleanup.erase(std::remove_if(cleanup.begin(), cleanup.end(), gone), cleanup.end());
}

bool visualBed() {
    const auto* model = models::find(models::VEHICLES, game::modelOf(target.trailer));
    if (!model) return false;
    const auto& name = model->name;
    return name == "trailers" || name == "trailersmall" || name == "quadtrailer" || name == "baletrailer" ||
           name == "graintrailer" || name == "trailertip" || name == "trailergooseneck";
}

bool removeProp(Prop prop) {
    return gone(prop) || game::deleteEntity(prop.handle);
}

void retryCleanup() {
    cleanup.erase(std::remove_if(cleanup.begin(), cleanup.end(), removeProp), cleanup.end());
}

void removeAll(std::vector<Prop>& objects) {
    for (auto p : objects) if (!removeProp(p)) {
        util::log("TRAILER CARGO CLEANUP pending=%016llX", (unsigned long long)p.key);
        cleanup.push_back(p);
    }
    objects.clear();
}

void emptyBed() {
    cleanupCheck = 0;
    ++request;  // invalidate any in-flight spawn, including one for this same trailer
    retryCleanup();
    removeAll(pending);
    removeAll(props);
    removeAll(individual);
}

void unloadNow() {
    cargoInspect::reset();
    syncProtection(false);
    emptyBed();
    // There is no next tick on unload. Let the game reclaim any owned props
    // it refused to delete rather than persisting handles across sessions.
    if (!cleanup.empty() && game::nativeOk(0xE9D4698BB68E2D07ull)) {
        for (auto p : cleanup) {
            if (!game::exists(p.handle) || game::modelOf(p.handle) != p.key) continue;
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&p.handle));
        }
    }
}

void applyLoad(unsigned id, bool randomize = false) {
    if (!live(id) || !visualBed()) return;
    Layout l = layout;
    if (randomize) {
        if (!parked(target.cab) || !parked(target.trailer)) return util::notify("Stop the tow vehicle and trailer first");
        static std::mt19937 rng{static_cast<unsigned>(GetTickCount())};
        const int previous = props.empty() ? layout.type : applied.type;
        l = Layout{};
        l.type = (previous + std::uniform_int_distribution<int>(1, int(std::size(loads)) - 1)(rng)) % int(std::size(loads));
        Vector3 lo{}, hi{};
        l.spacing = 2.f;
        const auto model = game::modelOf(target.trailer);
        if (model == util::modelKey("trailers")) l.height = .4f;
        if (model == util::modelKey("trailersmall") || model == util::modelKey("quadtrailer")) l.height = .3f;
        else if (vehicles::bodyBounds(target.trailer, lo, hi)) {
            l.forward = std::clamp((lo.y + hi.y) * .5f, -6.f, 6.f);
            const int limit = std::clamp(int((hi.y - lo.y) / l.spacing), 1, 4);
            l.count = std::uniform_int_distribution<int>(1, limit)(rng);
        }
    }
    retryCleanup();
    if (!cleanup.empty()) return util::notify("Previous cargo still present. Try Empty Bed again.");
    const uint64_t key = util::modelKey(loads[l.type].model);
    if (!game::modelValid(key)) return util::notify("Cargo model unavailable");
    const unsigned token = request + 1;
    const Vehicle t = target.trailer;
    if (jobs::post("Loading trailer", [=]() mutable {
        if (token != request || !live(id)) return;
        std::vector<Vector3> positions;
        const auto bed = game::modelOf(t);
        if (randomize && (bed == util::modelKey("trailers") || bed == util::modelKey("trailersmall") ||
                          bed == util::modelKey("quadtrailer"))) {
            if (!cargoInspect::placeLoad(t, key, l.count, positions))
                return util::notify("No clear space found on this trailer.");
            if (token != request || !live(id)) return;
        }
        for (int i = 0; i < l.count; ++i) {
            const float y = l.forward + (i - (l.count - 1) * 0.5f) * l.spacing;
            const Vector3 p = positions.empty() ? game::vec(0.f, y, l.height) : positions[i];
            Object obj{};
            const bool created = game::createObject(key, game::offset(t, p.x, p.y, p.z), &obj);
            game::releaseModel(key);
            // The worker may have yielded while the model was loading.
            if (token != request || !live(id)) {
                if (created && !removeProp({obj, key})) cleanup.push_back({obj, key});
                if (token == request) removeAll(pending);
                return;
            }
            if (created && game::exists(obj) && game::modelOf(obj) == key) {
                pending.push_back({obj, key});
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(obj, TRUE, TRUE);
                ENTITY::SET_ENTITY_COLLISION(obj, FALSE, FALSE, FALSE);
                ENTITY::ATTACH_ENTITY_TO_ENTITY(obj, t, 0, p, game::vec(0, 0, 0),
                                                FALSE, FALSE, FALSE, FALSE, 2);
                if (ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(obj, t)) continue;
            }
            removeAll(pending);
            return util::notify("Could not attach visual cargo");
        }
        // Keep the previous load until the entire replacement is attached.
        removeAll(props);
        // A successful deletion can take several frames to become visible.
        for (int i = 0; i < 24 && !cleanup.empty(); ++i) {
            WAIT(0);
            if (token != request) return;
            if (!live(id)) { removeAll(pending); return; }
            checkRemovals();
            if (cleanup.empty()) util::log("TRAILER CARGO CLEANUP settled frames=%d", i + 1);
        }
        if (!cleanup.empty()) {
            removeAll(pending);
            return util::notify("Could not remove previous cargo. Try Empty Bed again.");
        }
        props.swap(pending);
        applied = l;
        if (randomize) {
            layout = l;
            util::log("TRAILER CARGO RANDOM model=%s count=%d planned=%d",
                      loads[l.type].model, l.count, int(!positions.empty()));
        }
    })) {
        request = token;
        removeAll(pending);
    }
}

bool supportsLoad() {
    return visualBed() && game::nativeOk(0x54F86920946442C7ull) && game::nativeOk(0x6B68FAC1EAB5C3ADull) &&
           game::nativeOk(0xF6BAC47309907DF6ull) && game::nativeOk(0x42E65B68B32C7387ull);
}

void buildCargo(ui::Menu& m) {
    m.remember = false;
    if (!live(session)) {
        m.info("No trailer selected", "Inspect a nearby trailer without hitching it. Return to Trailer Management to change the selection.");
        cargoInspect::existingLink(m, {});
        cargoInspect::addActions(m, {});
        return;
    }
    cargoInspect::existingLink(m, target.trailer);
    const unsigned id = session;
    if (contains(Catalog{}.slots, kCargo))
        m.link("Cargo Parts", parts, "Change or empty the game's Cargo slot.", [] { slot = kCargo; });
    if (supportsLoad()) {
        cargoInspect::addLink(m, target.trailer);
        m.action("Randomize Cargo Load", "Park first. Replace the generated load and keep individual items.",
                 [id] { applyLoad(id, true); });
        m.list("Visual Load", &layout.type, {loads[0].label, loads[1].label, loads[2].label},
               "Decorative objects only. Adjust placement, then select Apply Load.")
            .integer("Quantity", &layout.count, 1, 4, 1, "%d", "Number of objects along the bed.")
            .real("Height", &layout.height, -2.f, 4.f, 0.1f, "%.1f m", "Height above the trailer origin.")
            .real("Fore / Aft", &layout.forward, -6.f, 6.f, 0.1f, "%.1f m", "Shift the load along the bed.")
            .real("Spacing", &layout.spacing, 0.5f, 4.f, 0.1f, "%.1f m", "Distance between objects.")
            .action("Apply Load", "Replace the visual load on this trailer.", [id] { applyLoad(id); })
            .action("Empty Bed", "Remove only the objects added here. The game's Cargo slot stays as it is.",
                    [id] {
                        if (!live(id)) return;
                        emptyBed();
                        if (!cleanup.empty()) cleanupCheck = util::now() + .8;
                    });
    }
    cargoInspect::addActions(m, target.trailer);
}

// Older presets can contain slots no longer offered for trailers.
std::vector<uint32_t> presetSlots(const Catalog& catalog, bool saving) {
    std::vector<uint32_t> slots;
    for (uint32_t s : catalog.slots) {
        if (designSlot(s)) slots.push_back(s);
    }
    const auto* original = findOriginal(target.trailer);
    for (uint32_t s : vshop::wheelSlots())
        if (!contains(slots, s) && (!saving || (original && original->changed.count(s)))) slots.push_back(s);
    return slots;
}

std::wstring presetPath() {
    return util::dataDir() + L"trailer_" + util::toWide(util::fmt("%016llX.ini", (unsigned long long)game::modelOf(target.trailer)));
}

void savePreset(unsigned id, bool replace = false) {
    if (!live(id)) return;
    if (!replace && util::fileExists(presetPath())) {
        ui::push(overwrite);
        return;
    }
    util::Ini ini;
    const Catalog catalog;
    for (const uint32_t s : presetSlots(catalog, true)) {
        const auto item = vshop::readSlot(target.trailer, s);
        // A readable empty wheel slot is a deliberate removal. An unreadable one is not.
        if (item > 0 || (item == 0 && (s == kCargo || vshop::slotGroup(s) == "Wheels & Tires")))
            ini.set(util::fmt("slot.%08X", s), util::fmt("%08X", uint32_t(item)));
    }
    if (ini.kv.empty() && !supportsLoad()) return util::notify("No trailer configuration to save");
    if (supportsLoad()) {
        const Layout& l = props.empty() ? layout : applied;
        ini.seti("loaded", !props.empty());
        ini.seti("type", l.type);
        ini.seti("count", l.count);
        ini.setf("height", l.height);
        ini.setf("forward", l.forward);
        ini.setf("spacing", l.spacing);
    }
    if (!ini.save(presetPath(), "# Kerosene trailer configuration. Slot and part IDs in hex.\n"))
        return util::notify("Could not save trailer configuration");
    util::notify("Trailer configuration saved");
    ui::refresh();
}

void buildOverwrite(ui::Menu& m) {
    if (!ready(m)) return;
    const unsigned id = session;
    const auto model = game::modelOf(target.trailer);
    m.action("Cancel", "Keep the existing trailer configuration.", [] {
        if (ui::currentMenu() == overwrite) ui::pop();
    }).action("Replace Configuration", "Overwrite the saved design and load for this trailer model.", [=] {
        if (ui::currentMenu() != overwrite || !live(id) || game::modelOf(target.trailer) != model) return;
        ui::pop();
        savePreset(id, true);
    }).val([model] { return models::vehicleName(model); });
}

void restorePreset(unsigned id) {
    if (!live(id)) return;
    util::Ini ini;
    if (!ini.load(presetPath())) return util::notify("No configuration saved for this trailer");
    const Catalog catalog;
    std::vector<std::pair<uint32_t, uint32_t>> saved;
    for (const uint32_t s : presetSlots(catalog, false)) {
        const auto value = ini.get(util::fmt("slot.%08X", s));
        if (value.size() != 8 || value.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos) continue;
        const auto item = uint32_t(std::strtoul(value.c_str(), nullptr, 16));
        if (item && vshop::slotGroup(s) == "Wheels & Tires" && !contains(catalog.choices(s), item) &&
            !(contains(catalog.slots, s) && contains(vshop::modelWheelParts(game::modelOf(target.trailer), s), item))) {
            if (!showEvery) return util::notify("Enable Show Every Slot to load this trailer's custom wheels.");
            vshop::wheelParts(s);
            if (vshop::wheelCatalogLoading()) return util::notify("Reading wheel parts. Try loading again in a moment.");
        }
        saved.emplace_back(s, item);
    }
    int count = 0;
    vshop::beginBatch(i18n::tr("Trailer configuration"));
    for (const auto& [s, item] : saved) if (catalog.fit(id, s, item)) ++count;
    vshop::endBatch();
    const auto loaded = ini.get("loaded");
    if (supportsLoad() && (loaded == "1" || loaded == "0")) {
        layout.type = std::clamp(ini.geti("type", 0), 0, int(std::size(loads)) - 1);
        layout.count = std::clamp(ini.geti("count", 1), 1, 4);
        layout.height = std::clamp(ini.getf("height", 1.f), -2.f, 4.f);
        layout.forward = std::clamp(ini.getf("forward", 0.f), -6.f, 6.f);
        layout.spacing = std::clamp(ini.getf("spacing", 1.5f), 0.5f, 4.f);
        if (loaded == "1") applyLoad(id);
        else emptyBed();
    }
    util::notify("Trailer configuration read. %d matching parts.", count);
}

void protectionRow(ui::Menu& m) {
    const unsigned id = session;
    m.toggle("Unhookable Trailer", &locked, "Reduces damage and tries to reconnect a lost hitch. Stop in line within 12 seconds. Manual unhitch still works.", [id] {
        if (id != session) return;
        const bool connected = live(id);
        if (!connected) locked = false;
        reconnect = {};
        syncProtection(connected);
        if (locked && !(game::nativeOk(kReadDamage) && game::nativeOk(kSetDamage) &&
                        game::nativeOk(kReadBurst) && game::nativeOk(kSetBurst) && game::nativeOk(0x7423906E9A963923ull)))
            util::notify("Some trailer protection features are unavailable.");
        util::log("trailer: protection=%d damageChanged=%d burstChanged=%d", int(locked),
                  int(protection.changedDamage), int(protection.changedBurst));
        ui::refresh();
    }).noSave().exp();
}

void buildRoot(ui::Menu& m) {
    m.link("Select Trailer", selector, "Spawn a road trailer or attach a nearby one. Unhitch your current trailer first.");
    if (reconnect.expires) {
        m.remember = false;
        m.info("Hitch separated", "Stop with this trailer aligned behind you within 12 seconds. Switch off to cancel.");
        protectionRow(m);
        return;
    }
    if (!ready(m)) {
        attachRow(m);
        m.link("Cargo", cargo, "Inspect nearby trailers without changing their loads.").exp();
        return;
    }
    const unsigned id = session;
    const uint64_t key = game::modelOf(target.trailer);
    const std::string name = models::vehicleName(key);
    m.info("Attached Trailer", "Only this trailer receives changes.", [=] {
        return name.empty() ? util::fmt("%016llX", (unsigned long long)key) : name;
    });
    m.action("Detach Trailer", "Stop, select Detach Trailer and release the controls. Keep this page open until the hitch releases.", [id] { detach(id); });
    protectionRow(m);
    if (game::nativeOk(0x562E51A9867EED7Dull))
        m.action("Repair Trailer", "Repair the trailer without repairing the tow vehicle.", [id] {
            if (!live(id)) return;
            util::log("trailer: body repair requested model=%016llX", (unsigned long long)game::modelOf(target.trailer));
            VEHICLE::SET_VEHICLE_FIXED(target.trailer);
        });
    m.link("Doors", doors, "Control individual trailer doors by slot.");
    m.link("Cargo", cargo, "Inspect the load and manage supported cargo parts or visual loads.").exp();
    m.link("Design", design, "Customize this trailer and manage its saved configuration.");
}

// Never use the preset file to reset a vehicle. It can describe a different
// instance of the same model, and saving a design must not replace its baseline.
void resetConfiguration(unsigned id) {
    if (!live(id) || change.cab.valid() || release.pending) return;
    const Vehicle t = target.trailer;
    if (!parked(target.cab) || !parked(t)) return util::notify("Stop the tow vehicle and trailer first");
    emptyBed();
    applied = layout = {};
    releaseTires();
    releaseDoors();
    auto* o = findOriginal(t);
    if (!o || o->changed.empty()) {
        ui::refresh();
        return util::notify("Trailer controls reset. No edited parts to restore.");
    }

    // Restore just our edits and the original wheel parts a rim or tire edit
    // may have displaced. Clear additional slots before fitting originals.
    auto slots = o->changed;
    const bool rims = slots.count(kWheelSlot) || slots.count(kFactoryRims) || slots.count(kRemoval);
    const bool tires = rims || slots.count(kTires) || slots.count(kRearTires);
    const auto saved = [o](uint32_t s) {
        const auto it = o->parts.find(s);
        return it == o->parts.end() ? 0u : it->second;
    };
    const bool haveRim = saved(kWheelSlot) || saved(kFactoryRims);
    const bool haveTire = saved(kTires) || saved(kRearTires);
    if (rims) for (auto s : {kFactoryRims, kWheelSlot}) if (saved(s)) slots.insert(s);
    if (tires) for (auto s : {kTires, kRearTires}) if (saved(s)) slots.insert(s);

    Repair repair{id, t};
    // Resolve both stock commands before removing anything. Some trailers
    // keep their factory wheels outside the ordinary customization slots.
    const auto wheelSlot = rims && !haveRim ? repair.stock(o->model, kRestoreWheels, true) : 0u;
    const auto tireSlot = tires && !haveTire ? repair.stock(o->model, kRestoreTires, true) : 0u;
    vshop::beginBatch(i18n::tr("Reset Trailer Configuration"));
    for (auto s : slots) {
        if (saved(s) || s == wheelSlot || s == tireSlot) continue;
        if ((s == kWheelSlot || s == kFactoryRims) && !haveRim && !wheelSlot) continue;
        if ((s == kTires || s == kRearTires) && !haveTire && !tireSlot) continue;
        repair.set(s, 0);
    }
    if (wheelSlot) repair.set(wheelSlot, kRestoreWheels);
    if (tireSlot) repair.set(tireSlot, kRestoreTires);
    for (auto s : slots) if (saved(s)) repair.set(s, saved(s));
    // Keep the last fitted rim available if the game rejects a reset. The
    // delayed check must not discard a newer edit or another trailer's history.
    const auto token = o->wheelReset = ++nextWheelReset;
    vshop::endRepairBatch(repair.unavailable, [t, token] {
        auto* saved = game::exists(t) ? findOriginal(t) : nullptr;
        if (!saved || saved->wheelReset != token) return;
        saved->previousWheels.clear();
        saved->requestedBase = false;
        saved->wheelReset = 0;
    });
    util::log("trailer: reset model=%016llX requests=%d unavailable=%d",
              (unsigned long long)o->model, repair.requests, repair.unavailable);
    if (!repair.requests && repair.unavailable && tires) util::notify("Wheel recovery incomplete. Check the trailer.");
    else if (!repair.requests && repair.unavailable) util::notify("Some original trailer parts could not be verified.");
    else if (!repair.requests && tires) util::notify("Wheel slots unchanged. Check wheels visually.");
    else if (!repair.requests) util::notify("Original trailer parts already fitted.");
    ui::refresh();
}

void buildDesign(ui::Menu& m) {
    if (!ready(m)) return;
    const unsigned id = session;
    for (const std::string label : designGroups)
        m.link(label == "Paint & Wraps" ? "Paint & Appearance" : label, groups,
               "Browse parts for the attached trailer.", [label] { group = label; });
    m.action("Save Trailer Configuration", "Save this model's fitted parts and load. Confirm before replacing an existing design.",
             [id] { savePreset(id); });
    if (util::fileExists(presetPath()))
        m.action("Load Trailer Configuration", "Apply compatible saved parts and the visual load to this trailer.",
                 [id] { restorePreset(id); });
    m.action("Reset Trailer Configuration", "Undo supported edits and clear visual cargo. Missing wheels may need Recover Wheels. Your saved design stays available.",
             [id] { resetConfiguration(id); });
}
}  // namespace

bool canEditCargo(Vehicle trailer) {
    return trailer == target.trailer && live(session) && parked(target.cab) && parked(trailer) &&
           supportsLoad() && individual.size() < 64;
}

bool inVisualLoad(Entity e) {
    return std::any_of(props.begin(), props.end(), [&](const Prop& p) { return p.handle == e && !gone(p); });
}

void adoptCargo(Object previous, Object replacement, uint64_t model) {
    for (auto* list : {&props, &individual}) {
        list->erase(std::remove_if(list->begin(), list->end(), [&](const Prop& p) {
            return p.handle == previous || gone(p);
        }), list->end());
    }
    individual.push_back({replacement, model});
}

void discardCargo(Object object, uint64_t model) {
    Prop p{object, model};
    if (!removeProp(p)) cleanup.push_back(p);
}

Vehicle attachedTrailer() { return current().trailer; }

bool canSpawn(Vehicle v) {
    return v.valid() && !change.cab.valid() && !release.pending && !reconnect.expires && v == cab() && freeHitch(v);
}

void rememberSpawn(const Vehicle& t, uint64_t model) {
    if (!roadTrailer(model) || !game::exists(t) || game::modelOf(t) != model) return;
    capture(t, true);
    const Vehicle v = cab();
    if (v.valid() && game::spawnedByKerosene(t)) lastSpawn = {{game::me(), v, t}, model, util::now()};
}

int doorMenu() { return doors; }

void manualRelease(Vehicle v, Vehicle t, double now) {
    if (t.valid() && t == target.trailer && v == target.cab)
        protection.manualUntil = now + 2.;
}

bool menuRelease(bool enabled, WORD down, WORD blocked, bool pedals, double now) {
    if (!release.pending) return false;
    if (release.until > 0 && (now >= release.until || !live(session))) {
        release = {};
        return false;  // tick() confirms the result even when the game lets go early.
    }
    if (!enabled || ui::currentMenu() != root || now < release.started ||
        now - release.started > 2.0 || !live(session) || !parked(target.cab) || !parked(target.trailer) || pedals) {
        cancelRelease();
        return false;
    }
    if (down || (blocked & vehicleInput::right)) {
        if (release.until > 0 || release.neutralAt > 0) cancelRelease();
        return false;
    }
    if (!release.neutralAt) release.neutralAt = now;
    if (now - release.neutralAt < .48) return false;
    if (!release.until) {
        manualRelease(target.cab, target.trailer, now);
        release.until = now + vehicleInput::pulseSeconds;
        change = {target.cab, target.trailer, false, now + .65};
        util::log("trailer: menu release right pulse (menu open)");
    }
    return true;
}

void logMarker() {
    const auto h = current(true);
    if (!h.trailer.valid()) {
        util::log("trailer: no valid trailer on the player's cab");
        return util::notify("No trailer selected");
    }
    util::notify("Trailer details sent to ViceHook.log");
    if (!matches(h)) return util::log("trailer: open Trailer Management for a detailed snapshot");
    util::log("trailer: model=%016llX slots=%zu visual_objects=%zu", (unsigned long long)game::modelOf(target.trailer),
              Catalog{}.slots.size(), props.size());
    if (doorSupport()) for (int i = 0; i < 6; ++i) {
        const auto state = position(i);
        if (!state.empty()) util::log("trailer: door=%d position=%s", i, state.c_str());
    }
}

static void clearHitch() {
    ++session;
    locked = showEvery = false;
    releaseTires();
    protection = {};
    reconnect = {};
    release = {};
    change = {};
    target = {};
    nextPoll = 0;
    emptyBed();
    layout = applied = {};
    releaseDoors();
}

void reset() {
    cargoInspect::reset();
    clearHitch();
    lastTow = lastSpawn = {};
    originals.clear();
    shownCab = shownCandidate = {};
    nextScan = 0;
}

void selectHitch() {
    const Hitch h = current(true);
    if (matches(h) || (reconnect.expires && !h.trailer.valid() && target.cab == cab())) return;
    clearHitch();
    target = h;
}

int buildMenu() {
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    root = ui::create("Trailer Management", "vehicle_trailer");
    selector = ui::create("Select Trailer", "trailer_select");
    spawnPage = ui::create("Spawn Trailer", "trailer_spawn");
    nearbyPage = ui::create("Nearby Trailers", "trailer_nearby");
    design = ui::create("Design", "trailer_design");
    overwrite = ui::create("Replace Configuration?", "trailer_replace");
    everyPart = ui::create("Every Part in the Game", "trailer_every_part");
    groups = ui::create("Trailer Parts", "trailer_groups");
    parts = ui::create("Compatible Parts", "trailer_parts");
    doors = ui::create("Doors", "trailer_doors");
    cargo = ui::create("Cargo", "trailer_cargo");
    cargoInspect::build();
    ui::get(root).rebuild = buildRoot;
    ui::get(selector).link("Spawn Trailer", spawnPage, "Place a trailer behind you without changing your tow vehicle.")
                     .link("Nearby Trailers", nearbyPage, "Choose a parked trailer by name and distance to attach it.");
    for (const int page : {spawnPage, nearbyPage, overwrite}) {
        ui::get(page).noSearch = true;
        ui::get(page).remember = false;
    }
    ui::get(spawnPage).rebuild = buildSpawn;
    ui::get(nearbyPage).rebuild = buildNearby;
    ui::get(overwrite).rebuild = buildOverwrite;
    ui::get(design).rebuild = buildDesign;
    ui::get(everyPart).rebuild = buildEveryPart;
    ui::get(groups).rebuild = buildGroup;
    ui::get(parts).rebuild = buildParts;
    ui::get(doors).rebuild = buildDoors;
    ui::get(cargo).rebuild = buildCargo;
    return root;
}

// There is no hitch-strength native. After a genuine separation allow one
// normal coupling attempt for this exact pair. Never pull a moving trailer
// back to the cab, and never substitute a better-aligned neighbour.
static bool waitForHitch(double now) {
    const Vehicle v = target.cab, t = target.trailer;
    if (!locked || now < protection.manualUntil || target.driver != game::me() ||
        cab() != v || !game::exists(t) || !ENTITY::IS_ENTITY_A_VEHICLE(t) ||
        game::modelOf(v) != protection.cabModel || game::modelOf(t) != protection.trailerModel ||
        !game::nativeOk(0x7423906E9A963923ull)) return false;
    if (!reconnect.expires) {
        syncProtection(false);
        reconnect = {now + 12., now + .25};
        util::log("trailer: protected hitch lost, checking for safe reconnect");
        return true;
    }
    if (reconnect.verifyBy) {
        if (now < reconnect.verifyBy) return true;
        util::log("trailer: reconnect verified=0");
        util::notify("Hitch did not engage");
        return false;
    }
    if (now >= reconnect.expires) {
        util::notify("Trailer reconnect timed out");
        return false;
    }
    if (now >= reconnect.scanAt) {
        reconnect.scanAt = now + .25;
        if (candidate(v, false, t) == t) {
            util::log("trailer: reconnect requested for the same stopped pair");
            VEHICLE::ATTACH_VEHICLE_TO_TRAILER(v, t, 1.5f);
            reconnect.verifyBy = now + .75;
        }
    }
    return true;
}

void tick(double now) {
    cargoInspect::tick();
    if (cleanupCheck && now >= cleanupCheck) {
        cleanupCheck = 0;
        checkRemovals();
        util::log("TRAILER CARGO CLEANUP remaining=%zu", cleanup.size());
        if (!cleanup.empty()) util::notify("Some cargo remains. Try Empty Bed again.");
    }
    cargoTrace::tick(now);
    if (release.pending && now - release.started > 2.0) cancelRelease();
    if (change.cab.valid()) {
        if (now < change.checkAt) return;
        const auto result = change;
        change = {};
        const auto h = current(true);
        const bool sameCab = cab() == result.cab;
        const bool success = sameCab && (result.attach ? h.trailer == result.trailer : !h.trailer.valid());
        util::log("trailer: %s verified=%d sameCab=%d", result.attach ? "attach" : "detach", int(success), int(sameCab));
        if (sameCab) {
            if (result.attach) util::notify(h.trailer == result.trailer ? "Trailer attached" : "Hitch did not engage");
            else util::notify(!h.trailer.valid() ? "Trailer detached" : "Hitch still engaged");
        }
        if (!matches(h)) {
            clearHitch();
            target = h;
        }
        if (ui::isOpen() && ui::currentMenu() == root) ui::refresh();
    }
    const int page = ui::currentMenu();
    const bool onRoot = ui::isOpen() && page == root;
    if ((!onRoot && !target.trailer.valid()) || now < nextPoll) return;
    nextPoll = now + .1;
    const auto h = current();
    const bool onTrailerPage = ui::isOpen() && (onRoot || page == design || page == everyPart || page == doors ||
                                               page == groups || page == parts || page == cargo || page == overwrite);
    if (locked && !ui::settings.experimental) {
        locked = false;
        reconnect = {};
        syncProtection(matches(h));
    }
    if (locked && matches(h)) {
        if (game::modelOf(h.cab) != protection.cabModel || game::modelOf(h.trailer) != protection.trailerModel) {
            clearHitch();
            if (onTrailerPage) ui::refresh();
            return;
        }
        syncProtection(true);
        if (reconnect.expires) {
            if (reconnect.verifyBy) {
                util::log("trailer: reconnect verified=1");
                util::notify("Trailer reconnected");
            }
            reconnect = {};
            if (onTrailerPage) ui::refresh();
        }
    }
    if (!matches(h) && (target.trailer.valid() || h.trailer.valid())) {
        const bool waiting = reconnect.expires != 0;
        if (!h.trailer.valid() && waitForHitch(now)) {
            if (!waiting && onTrailerPage) ui::refresh();
            return;
        }
        // Only the root may adopt a different trailer. Do not retarget an open
        // parts page or its callbacks when the player changes vehicles.
        clearHitch();
        if (onRoot) target = h;
        if (onTrailerPage) ui::refresh();
        return;
    }
    if (!target.trailer.valid()) {
        if (onRoot && now >= nextScan) {
            nextScan = now + .25;
            const Vehicle v = cab();
            if (v != shownCab || (v.valid() && candidate(v) != shownCandidate)) ui::refresh();
        }
        return;
    }
    const bool visible = ui::isOpen() && page == doors;
    bool changed = false;
    for (int i = 0; i < 6; ++i) {
        Door& d = panels[i];
        if (!visible && d.mode == Auto) continue;
        const auto old = d.state;
        d.state = doorSupport() ? position(i) : std::string();
        changed |= d.state != old;
        control(i, now);
    }
    if (visible && changed) ui::refresh();
}
}  // namespace trailers
