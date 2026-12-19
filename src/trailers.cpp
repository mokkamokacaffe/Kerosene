// Kerosene - Vehicle > Trailer Management. Only the first vehicle returned by the hitch query.
// Never substitute the cab, a nearby vehicle or the last trailer when the query fails.
#include "kerosene.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

namespace trailers {
namespace {
constexpr uint64_t kHitch = 0x613CF8BE307985DCull;
constexpr uint32_t kCargo = 0xD450D996;  // data/vehicle_parts.txt
int root, groups, parts, doors, cargo;
std::string group;
uint32_t slot;

struct Hitch {
    Ped driver;
    Vehicle cab, trailer;
};
Hitch target;
unsigned session = 0;
double nextPoll = 0;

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
    if (!v.valid()) return {};
    Vehicle t{};
    const bool found = VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(v, reinterpret_cast<Any>(&t)) != FALSE;
    const bool valid = found && t != v && game::exists(t) && ENTITY::IS_ENTITY_A_VEHICLE(t);
    if (report) util::log("trailer: cab=%016llX found=%d valid=%d trailer=%016llX",
                          (unsigned long long)game::modelOf(v), int(found), int(valid),
                          valid ? (unsigned long long)game::modelOf(t) : 0ull);
    if (!valid) return {};
    return {game::me(), v, t};
}

bool matches(const Hitch& h) {
    return h.trailer.valid() && h.trailer == target.trailer && h.driver == target.driver && h.cab == target.cab;
}

bool live(unsigned id) { return session == id && target.trailer.valid() && matches(current()); }

bool ready(ui::Menu& m) {
    m.remember = false;
    if (live(session)) return true;
    if (!game::nativeOk(kHitch)) m.info("Trailer query unavailable", "This build cannot identify the attached trailer.");
    else m.info("No trailer selected", "Drive a vehicle with a trailer attached, then reopen Trailer Management.");
    return false;
}

// Hitch changes are explicit. The SDK has no trailer-specific detach function, so only
// attempt a generic detach when the game independently identifies the cab as the parent.
struct HitchChange {
    Vehicle cab, trailer;
    bool attach = false;
    double checkAt = 0;
};
HitchChange change;

bool parked(Vehicle v) {
    if (!game::exists(v) || !game::nativeOk(0x5ACC207E04945AEFull)) return false;
    const float speed = ENTITY::GET_ENTITY_SPEED(v);
    return speed >= 0.f && speed < 0.2f && !ENTITY::IS_ENTITY_IN_AIR(v);
}

Vehicle candidate(Vehicle v) {
    Vehicle hitched{};
    if (!parked(v) || !game::nativeOk(0x7423906E9A963923ull) || !game::nativeOk(0x40A63F48119529C5ull) ||
        !game::nativeOk(0x8832864DA60C0E9Aull) ||
        VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(v, reinterpret_cast<Any>(&hitched))) return {};
    const auto* tow = models::find(models::VEHICLES, game::modelOf(v));
    if (!tow || (tow->category != "Industrial & Utility" && tow->category != "SUVs & Pickups" &&
                 tow->category != "Off-Road" && tow->category != "Vans & Buses")) return {};
    const auto nearby = game::vehiclesNear(game::me(), 64);
    const Vector3 origin = game::coords(v);
    const float angle = game::heading(v);
    Vehicle best{};
    float nearest = 15.f;
    for (Vehicle t : nearby) {
        const auto* m = models::find(models::VEHICLES, game::modelOf(t));
        if (!m || (m->name.compare(0, 7, "trailer") != 0 && m->name != "quadtrailer" &&
                   m->name != "baletrailer" && m->name != "graintrailer")) continue;
        const Vector3 pos = game::coords(t);
        const float d = game::dist(pos, origin);
        // Heading is in radians. Require the trailer behind the cab and roughly aligned.
        const float x = pos.x - origin.x, y = pos.y - origin.y;
        if (!(d < nearest && std::abs(pos.z - origin.z) < 3.f &&
              x * std::sin(angle) - y * std::cos(angle) > 1.f &&
              std::abs(x * std::cos(angle) + y * std::sin(angle)) < 2.f &&
              std::cos(angle - game::heading(t)) > 0.85f)) continue;
        if (!parked(t) || ENTITY::IS_ENTITY_ATTACHED(t) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(t, -1).valid() ||
            VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(t) != 0) continue;
        const auto pop = ENTITY::GET_ENTITY_POPULATION_TYPE(t);
        if (!game::spawnedByKerosene(t) && (pop < 1 || pop > 5)) continue;
        bool taken = false;
        for (Vehicle other : nearby) {
            Vehicle owned{};
            if (other != t && VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(other, reinterpret_cast<Any>(&owned)) &&
                owned == t) { taken = true; break; }
        }
        if (!taken) { best = t; nearest = d; }
    }
    return best;
}

void attachRow(ui::Menu& m) {
    const Vehicle v = cab();
    if (!v.valid()) return;
    const Vehicle t = candidate(v);
    if (!t.valid()) {
        m.action("Find Trailer", "Stop, line up a tow vehicle in front of a free road trailer and rescan.", [] {
            selectHitch();
            ui::refresh();
        });
        return;
    }
    const unsigned id = session;
    const auto label = models::vehicleName(game::modelOf(t));
    m.action("Attach Trailer", "Try the nearest aligned trailer behind you. Park with the hitches close together.", [=] {
        if (change.cab.valid() || id != session || cab() != v || candidate(v) != t)
            return util::notify("Hitch or trailer changed. Reopen Trailer Management.");
        VEHICLE::ATTACH_VEHICLE_TO_TRAILER(v, t, 1.5f);
        change = {v, t, true, util::now() + 0.5};
    }).val([label] { return label; }).exp();
}

void detach(unsigned id) {
    if (change.cab.valid() || !live(id) || !parked(target.cab) || !parked(target.trailer))
        return util::notify("Stop the tow vehicle and trailer first");
    if (!game::nativeOk(0x4071352C9B321629ull) || !game::nativeOk(0x6B68FAC1EAB5C3ADull) ||
        !ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(target.trailer, target.cab))
        return util::notify("Use the game's unhitch control for this coupling");
    ENTITY::DETACH_ENTITY(target.trailer, TRUE, TRUE);
    change = {target.cab, target.trailer, false, util::now() + 0.5};
}

// Use the Mod Shop's labels and fit/readback. Never offer its unrestricted catalog or retry a fit after detachment.
bool contains(const std::vector<uint32_t>& values, uint32_t key) {
    return std::find(values.begin(), values.end(), key) != values.end();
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
        if (!live(id) || (item ? !contains(choices(s), item) : s != kCargo || !contains(slots, s))) return false;
        if (!game::nativeOk(0xBAF45734DD937C4Eull) || (item && !game::nativeOk(0xF8D9720AB9633C40ull)) ||
            vshop::readSlot(target.trailer, s) < 0) {
            util::notify("Cannot change this trailer part");
            return false;
        }
        vshop::fit(target.trailer, s, item, false, false);
        return true;
    }
};

void buildParts(ui::Menu& m) {
    if (!ready(m)) return;
    const unsigned id = session;
    const uint32_t s = slot;
    m.title = vshop::slotName(s);
    const Catalog catalog;
    if (!contains(catalog.slots, s)) return;
    const auto items = catalog.choices(s);
    m.info("Fitted", "The current part on the attached trailer.", [id, s] {
        const auto cur = live(id) ? vshop::readSlot(target.trailer, s) : -1;
        return cur > 0 ? vshop::partName(uint32_t(cur)) : i18n::tr(cur == 0 ? "Empty" : "Unavailable");
    });
    if (s == kCargo) m.action("Empty Cargo Slot", "Remove the trailer's fitted cargo part.", [=] { if (live(id)) Catalog{}.fit(id, s, 0); });
    for (uint32_t item : items) {
        if (!item) continue;
        m.action(vshop::partName(item), "Fit this part to the trailer.", [=] { if (live(id)) Catalog{}.fit(id, s, item); })
            .saveAs(util::fmt("trailer_%08X_%08X", s, item));
    }
}

void buildGroup(ui::Menu& m) {
    if (!ready(m)) return;
    const unsigned id = session;
    m.title = group == "Paint & Wraps" ? "Paint & Appearance" : group;
    if (group == "Wheels & Tires" && game::nativeOk(0xE96DF8FD94B93678ull)) {
        m.action("Fix Trailer Tires", "Repair the tires on the trailer only.", [id] {
            if (live(id)) for (int t = 0; t < 8; ++t) VEHICLE::SET_VEHICLE_TYRE_FIXED(target.trailer, t);
        });
    }
    const Catalog catalog;
    for (uint32_t s : catalog.slots) {
        if (s == kCargo || vshop::slotGroup(s) != group || catalog.choices(s).empty()) continue;
        m.link(vshop::slotName(s), parts, "Choose from this trailer's compatible parts.", [s] { slot = s; });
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
std::vector<Prop> props, pending;
unsigned request = 0;

bool visualBed() {
    const auto* model = models::find(models::VEHICLES, game::modelOf(target.trailer));
    if (!model) return false;
    const auto& name = model->name;
    return name == "baletrailer" || name == "graintrailer" || name == "trailertip" || name == "trailergooseneck";
}

void removeProp(Prop prop) {
    if (game::exists(prop.handle) && game::modelOf(prop.handle) == prop.key && !game::deleteEntity(prop.handle))
        util::log("trailer: failed to remove visual cargo %016llX", (unsigned long long)prop.key);
}

void removeAll(std::vector<Prop>& objects) {
    for (auto p : objects) removeProp(p);
    objects.clear();
}

void emptyBed() {
    ++request;  // invalidate any in-flight spawn, including one for this same trailer
    removeAll(pending);
    removeAll(props);
}

void applyLoad(unsigned id) {
    if (!live(id) || !visualBed()) return;
    const Layout l = layout;
    const uint64_t key = util::modelKey(loads[l.type].model);
    if (!game::modelValid(key)) return util::notify("Cargo model unavailable");
    const unsigned token = request + 1;
    const Vehicle t = target.trailer;
    if (jobs::post("Loading trailer", [=] {
        if (token != request || !live(id)) return;
        for (int i = 0; i < l.count; ++i) {
            const float y = l.forward + (i - (l.count - 1) * 0.5f) * l.spacing;
            Object obj{};
            const bool created = game::createObject(key, game::offset(t, 0.f, y, l.height), &obj);
            game::releaseModel(key);
            // The worker may have yielded while the model was loading.
            if (token != request || !live(id)) {
                if (created) removeProp({obj, key});
                if (token == request) removeAll(pending);
                return;
            }
            if (created && game::exists(obj) && game::modelOf(obj) == key) {
                pending.push_back({obj, key});
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(obj, TRUE, TRUE);
                ENTITY::SET_ENTITY_COLLISION(obj, FALSE, FALSE, FALSE);
                ENTITY::ATTACH_ENTITY_TO_ENTITY(obj, t, 0, game::vec(0.f, y, l.height), game::vec(0, 0, 0),
                                                FALSE, FALSE, FALSE, FALSE, 2);
                if (ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(obj, t)) continue;
            }
            removeAll(pending);
            return util::notify("Could not attach visual cargo");
        }
        // Keep the previous load until the entire replacement is attached.
        removeAll(props);
        props.swap(pending);
        applied = l;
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
    if (!ready(m)) return;
    const unsigned id = session;
    if (contains(Catalog{}.slots, kCargo))
        m.link("Cargo Parts", parts, "Change or empty the game's Cargo slot.", [] { slot = kCargo; });
    if (supportsLoad()) {
        m.list("Visual Load", &layout.type, {loads[0].label, loads[1].label, loads[2].label},
               "Decorative objects only. Adjust placement, then select Apply Load.")
            .integer("Quantity", &layout.count, 1, 4, 1, "%d", "Number of objects along the bed.")
            .real("Height", &layout.height, -2.f, 4.f, 0.1f, "%.1f m", "Height above the trailer origin.")
            .real("Fore / Aft", &layout.forward, -6.f, 6.f, 0.1f, "%.1f m", "Shift the load along the bed.")
            .real("Spacing", &layout.spacing, 0.5f, 4.f, 0.1f, "%.1f m", "Distance between objects.")
            .action("Apply Load", "Replace the visual load on this trailer.", [id] { applyLoad(id); })
            .action("Empty Bed", "Remove only the objects added here. The game's Cargo slot stays as it is.",
                    [id] { if (live(id)) emptyBed(); });
    }
    if (m.items.empty()) m.info("No cargo options", "No Cargo slot or supported visual load for this trailer.");
}

// One preset per trailer model. Store item IDs only. On restore, iterate the current
// trailer's own slots and require each saved item to be in its current parts list.
std::wstring presetPath() {
    return util::dataDir() + L"trailer_" + util::toWide(util::fmt("%016llX.ini", (unsigned long long)game::modelOf(target.trailer)));
}

void savePreset(unsigned id) {
    if (!live(id)) return;
    util::Ini ini;
    const Catalog catalog;
    for (const uint32_t s : catalog.slots) {
        const auto item = vshop::readSlot(target.trailer, s);
        if (item > 0 || (s == kCargo && item == 0))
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

void restorePreset(unsigned id) {
    if (!live(id)) return;
    util::Ini ini;
    if (!ini.load(presetPath())) return util::notify("No configuration saved for this trailer");
    int count = 0;
    vshop::beginBatch(i18n::tr("Trailer configuration"));
    const Catalog catalog;
    for (const uint32_t s : catalog.slots) {
        const auto value = ini.get(util::fmt("slot.%08X", s));
        if (value.size() != 8 || value.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos) continue;
        const auto item = uint32_t(std::strtoul(value.c_str(), nullptr, 16));
        if (catalog.fit(id, s, item)) ++count;
    }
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

void buildRoot(ui::Menu& m) {
    if (!ready(m)) { attachRow(m); return; }
    const unsigned id = session;
    const uint64_t key = game::modelOf(target.trailer);
    const std::string name = models::vehicleName(key);
    m.info("Attached Trailer", "Only this trailer receives changes.", [=] {
        return name.empty() ? util::fmt("%016llX", (unsigned long long)key) : name;
    });
    m.action("Detach Trailer", "Release a stationary trailer here. With the menu closed, tap D-pad right to signal or hold to request detachment.", [id] { detach(id); }).exp();
    if (game::nativeOk(0x562E51A9867EED7Dull))
        m.action("Repair Trailer", "Repair the trailer without repairing the tow vehicle.", [id] {
            if (live(id)) VEHICLE::SET_VEHICLE_FIXED(target.trailer);
        });
    m.link("Doors", doors, "Control individual trailer doors by slot.");
    std::vector<std::string> labels{"Wheels & Tires", "Paint & Wraps", "Performance"};
    const Catalog catalog;
    for (uint32_t s : catalog.slots) {
        const auto label = vshop::slotGroup(s);
        if (s != kCargo && std::find(labels.begin(), labels.end(), label) == labels.end()) labels.push_back(label);
    }
    for (const auto& label : labels)
        m.link(label == "Paint & Wraps" ? "Paint & Appearance" : label, groups,
               "Browse parts for the attached trailer.", [label] { group = label; });
    m.link("Cargo", cargo, "Manage supported cargo parts or add a visual load.").exp();
    m.action("Save Trailer Configuration", "Replace the preset for this trailer model with its fitted parts and load.",
             [id] { savePreset(id); });
    if (util::fileExists(presetPath()))
        m.action("Load Trailer Configuration", "Apply compatible saved parts and the visual load to this trailer.",
                 [id] { restorePreset(id); });
}
}  // namespace

Vehicle attachedTrailer() { return current().trailer; }
int doorMenu() { return doors; }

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

void reset() {
    ++session;
    change = {};
    target = {};
    nextPoll = 0;
    emptyBed();
    layout = applied = {};
    releaseDoors();
}

void selectHitch() {
    const Hitch h = current(true);
    if (matches(h)) return;
    reset();
    target = h;
}

int buildMenu() {
    root = ui::create("Trailer Management", "vehicle_trailer");
    groups = ui::create("Trailer Parts", "trailer_groups");
    parts = ui::create("Compatible Parts", "trailer_parts");
    doors = ui::create("Doors", "trailer_doors");
    cargo = ui::create("Cargo", "trailer_cargo");
    ui::get(root).rebuild = buildRoot;
    ui::get(groups).rebuild = buildGroup;
    ui::get(parts).rebuild = buildParts;
    ui::get(doors).rebuild = buildDoors;
    ui::get(cargo).rebuild = buildCargo;
    return root;
}

void tick(double now) {
    if (change.cab.valid()) {
        if (now < change.checkAt) return;
        const auto result = change;
        change = {};
        const auto h = current(true);
        if (cab() == result.cab) {
            if (result.attach) util::notify(h.trailer == result.trailer ? "Trailer attached" : "Hitch did not engage");
            else util::notify(!h.trailer.valid() ? "Trailer detached" : "Hitch still engaged");
        }
        if (!matches(h)) reset();
        if (h.cab == result.cab && h.trailer == result.trailer) target = h;
        if (ui::isOpen() && ui::currentMenu() == root) ui::refresh();
    }
    if (!target.trailer.valid() || now < nextPoll) return;
    nextPoll = now + 0.10;
    const int page = ui::currentMenu();
    if (!live(session)) {
        reset();
        if (ui::isOpen() && (page == root || page == doors || page == groups || page == parts || page == cargo)) ui::refresh();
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
