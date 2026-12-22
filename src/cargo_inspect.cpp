// Read-only observations of a particular trailer. A nearby object is not proof of ownership.
// The report is a snapshot, never a list of handles for subsequent edits.
#include "cargo_inspect.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

namespace cargoInspect {
namespace {
int reportPage, nearbyPage;
unsigned generation = 0;
struct Target {
    Vehicle trailer;
    uint64_t model;
    bool hitched;
};
struct Observation {
    std::string name;
    Vector3 offset;
    int depth;  // 0: spatial candidate only
};
struct Report {
    unsigned id = 0;
    std::string model, reason;
    int total = -1, examined = 0, attached = 0, nearby = 0;
    bool pending = false, partial = false, parents = false;
    std::vector<std::pair<std::string, std::string>> slots;
    std::vector<Observation> objects;
};
Report report;
using Enumerate = int (*)(int, Entity*, int);

Enumerate pool() {
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<Enumerate>(reinterpret_cast<void*>(GetProcAddress(vh, "worldGetAll"))) : nullptr;
}

std::string modelLabel(uint64_t key) {
    const auto* m = models::find(models::VEHICLES, key);
    return m ? m->name : util::fmt("%016llX", (unsigned long long)key);
}

// Resolve names only when the user requests a report. Keep the full VI model key.
std::string objectLabel(uint64_t key) {
    static const auto names = [] {
        std::unordered_map<uint64_t, std::string> result;
        for (const auto& line : util::readLines(util::dataDir() + L"objects.txt")) {
            if (line.empty() || line[0] == '#') continue;
            const auto fields = util::split(line, '|');
            if (fields.size() < 2) continue;
            const auto name = util::trim(fields[1]);
            if (name.empty()) continue;
            uint64_t id = fields.size() > 2 ? std::strtoull(fields[2].c_str(), nullptr, 16) : 0;
            result.emplace(id ? id : util::modelKey(name), name);
        }
        return result;
    }();
    const auto it = names.find(key);
    return it == names.end() ? util::fmt("%016llX", (unsigned long long)key) : it->second;
}

bool inRange(Vehicle v) {
    const auto p = game::me();
    return game::exists(p) && game::dist(game::coords(v), game::coords(p)) <= 50.f;
}

bool valid(const Target& t) {
    if (!game::exists(t.trailer) || !ENTITY::IS_ENTITY_A_VEHICLE(t.trailer) ||
        game::modelOf(t.trailer) != t.model || !t.model) return false;
    if (!game::nativeOk(0x5ACC207E04945AEFull)) return false;
    const float speed = ENTITY::GET_ENTITY_SPEED(t.trailer);
    return speed >= 0.f && speed < .2f &&
           (t.hitched ? trailers::attachedTrailer() == t.trailer : inRange(t.trailer));
}

void inspectParts(Vehicle v, Report& out) {
    // The list of offered parts and what is actually fitted can disagree.
    vmods::Info info{};
    std::vector<uint32_t> slots;
    std::vector<vmods::Part> parts;
    const bool found = vmods::inspect(v, &info);
    const bool listed = found && vmods::slotList(info, &slots);
    const bool fitted = found && vmods::parts(info, &parts);
    util::log("TRAILER CARGO #%u kit listed=%d slots=%zu fitted_read=%d parts=%zu",
              out.id, int(listed), slots.size(), int(fitted), parts.size());
    for (auto slot : {0xD450D996u, 0x232D2B5Fu, 0x1C9DD6FEu, 0x5A6D7716u}) {
        const auto value = vshop::readSlot(v, slot);
        const auto name = vshop::slotName(slot);
        const int offered = listed ? int(std::find(slots.begin(), slots.end(), slot) != slots.end()) : -1;
        const auto label = value < 0 ? i18n::tr("Unavailable") : !value ? i18n::tr("None") : vshop::partName(uint32_t(value));
        out.slots.emplace_back(name, label);
        util::log("TRAILER CARGO #%u slot=%08X (%s) listed=%d read=%d item=%08X label=%s",
                  out.id, slot, name.c_str(), offered, int(value >= 0), value > 0 ? uint32_t(value) : 0, label.c_str());
    }
    for (const auto& part : parts) {
        if (!part.hash) continue;
        const auto name = vshop::partName(part.hash);
        if (name.find("Cargo") != std::string::npos || name.find("Propset") != std::string::npos)
            util::log("TRAILER CARGO #%u fitted candidate=%08X slot=%08X name=%s",
                      out.id, part.hash, vshop::slotOf(part.hash), name.c_str());
    }
}

bool finitePoint(Vector3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

int carrierDepth(Entity e, Vehicle trailer) {
    // Nested props can be attached to another prop. Never follow a cycle indefinitely.
    for (int depth = 1; depth <= 8 && ENTITY::IS_ENTITY_ATTACHED(e); ++depth) {
        const auto parent = ENTITY::GET_ENTITY_ATTACHED_TO(e);
        if (parent == trailer) return depth;
        if (parent == e || !game::exists(parent)) break;
        e = parent;
    }
    return 0;
}

void inspectObject(const Target& t, Object obj, Vector3 lo, Vector3 hi, bool parents, Report& out) {
    if (!game::exists(obj) || !ENTITY::IS_ENTITY_AN_OBJECT(obj)) return;
    const auto pos = game::coords(obj);
    const auto center = game::coords(t.trailer);
    if (!finitePoint(pos) || !finitePoint(center) || game::dist(pos, center) > 30.f) return;
    const auto local = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(t.trailer, pos);
    if (!finitePoint(local)) return;
    const int depth = parents ? carrierDepth(obj, t.trailer) : 0;
    // The model box is not a bed surface. Objects within this margin are clues only.
    if (!depth && (local.x < lo.x - .4f || local.x > hi.x + .4f || local.y < lo.y - .4f ||
                   local.y > hi.y + .4f || local.z < lo.z || local.z > hi.z + 3.f)) return;
    if (depth) ++out.attached;
    else ++out.nearby;
    // Bound both log and UI volume even beside a dense pile of scenery.
    if (out.objects.size() >= 64) { out.partial = true; return; }
    const auto key = game::modelOf(obj);
    const auto name = objectLabel(key);
    out.objects.push_back({name, local, depth});
    const auto rotation = ENTITY::GET_ENTITY_ROTATION(obj, 2);
    util::log("TRAILER CARGO #%u %s model=%016llX name=%s depth=%d local=(%.2f,%.2f,%.2f) world_rot=(%.3f,%.3f,%.3f)",
              out.id, depth ? "attached" : "nearby", (unsigned long long)key, name.c_str(), depth,
              local.x, local.y, local.z, rotation.x, rotation.y, rotation.z);
}

bool scanning(unsigned id, const Target& t) {
    return id == generation && ui::isOpen() && ui::currentMenu() == reportPage && valid(t);
}

void scan(const Target& t, Report& out) {
    util::log("TRAILER CARGO #%u begin source=%s model=%016llX name=%s", out.id,
              t.hitched ? "hitch" : "nearby", (unsigned long long)t.model, out.model.c_str());
    cargoTrace::mark(t.trailer, out.id);
    inspectParts(t.trailer, out);
    auto get = pool();
    if (!get || !game::nativeOk(0xD3651963B68394E5ull) || !game::nativeOk(0x5C8A0210F5D85AB9ull)) {
        out.reason = "Object inspection unavailable. Check ViceHook and the game build.";
        return;
    }
    out.parents = game::nativeOk(0x40A63F48119529C5ull) && game::nativeOk(0x75A99B7EA928EC77ull);
    Vector3 lo{}, hi{};
    const bool measured = vehicles::bodyBounds(t.trailer, lo, hi);
    if (!measured) {
        // The default passenger car box would hide unparented props at either end of a flatbed.
        lo = game::vec(-1.8f, -12.f, -1.5f);
        hi = game::vec(1.8f, 12.f, 2.5f);
    }
    const auto rotation = ENTITY::GET_ENTITY_ROTATION(t.trailer, 2);
    util::log("TRAILER CARGO #%u parent_check=%d measured=%d bounds=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) world_rot=(%.3f,%.3f,%.3f)",
              out.id, int(out.parents), int(measured), lo.x, lo.y, lo.z, hi.x, hi.y, hi.z, rotation.x, rotation.y, rotation.z);
    // Request one snapshot, then process in bounded slices on the script worker.
    std::vector<Entity> objects(8192);
    out.total = get(VH_WORLD_OBJECTS, objects.data(), int(objects.size()));
    if (out.total < 0) {
        out.reason = "ViceHook could not read the object pool. Fitted parts are shown below.";
        return;
    }
    out.partial = !out.parents || !measured || out.total > int(objects.size());
    std::set<std::pair<uint64_t,uint64_t>> seen;
    for (int i = 0; i < out.total && i < int(objects.size()); ++i) {
        if (i && i % 96 == 0) {
            WAIT(0);
            if (!scanning(out.id, t)) return;
        }
        const auto obj = objects[i];
        if (!obj.valid() || !seen.emplace(obj.a, obj.b).second) continue;
        ++out.examined;
        inspectObject(t, obj, lo, hi, out.parents, out);
    }
    std::stable_sort(out.objects.begin(), out.objects.end(), [](const Observation& a, const Observation& b) {
        return (a.depth > 0) > (b.depth > 0);
    });
}

void inspect(Target t) {
    if (jobs::busy()) return util::notify("Wait for the current job to finish.");
    if (!valid(t)) return util::notify("Stop near the selected trailer and try again.");
    const unsigned id = ++generation;
    if (!jobs::post("Inspect Cargo", [id, t] {
        Report result;
        result.id = id;
        result.model = modelLabel(t.model);
        if (scanning(id, t)) scan(t, result);
        if (!scanning(id, t)) {
            util::log("TRAILER CARGO #%u cancelled: selection, movement or menu changed", id);
            if (id != generation) return;
            result = {};
            result.reason = "Scan cancelled. Stop beside the same trailer and try again.";
        } else {
            util::log("TRAILER CARGO #%u end pool=%d checked=%d attached=%d nearby=%d partial=%d %s", id,
                      result.total, result.examined, result.attached, result.nearby, int(result.partial), result.reason.c_str());
        }
        report = std::move(result);
        if (ui::isOpen() && ui::currentMenu() == reportPage) ui::refresh();
    })) return;
    report = {};
    report.pending = true;
    ui::push(reportPage);
}

void buildReport(ui::Menu& m) {
    if (report.pending) {
        m.info("Inspecting Cargo", "Keep the trailer stopped. Back cancels the scan.");
        return;
    }
    if (!report.reason.empty()) m.info("Scan Unavailable", report.reason);
    if (!report.id) return;
    m.info("Trailer Model", "Snapshot only. Return to Cargo for a new scan.", [] { return report.model; });
    if (report.total >= 0) {
        if (report.partial) m.info("Partial Scan", "The scan used estimated bounds or could not check all objects and attachments.");
        m.info("Attached Objects", "Objects linked directly or through another object. These can include vehicle accessories.",
               [] { return report.parents ? std::to_string(report.attached) : std::string(i18n::tr("Unavailable")); });
        m.info("Nearby Objects", "Object centres near the trailer body. Proximity alone does not confirm cargo.",
               [] { return std::to_string(report.nearby); });
    }
    for (const auto& s : report.slots)
        m.info(s.first, "Fitted part at scan time. A vacant slot does not mean the trailer is empty.", [v = s.second] { return v; });
    for (const auto& o : report.objects) {
        const auto p = o.offset;
        m.info(o.name, util::fmt("Offset from trailer in metres (right, forward, up)  %.2f, %.2f, %.2f. Attachment depth %d.",
                                p.x, p.y, p.z, o.depth),
               [a = o.depth] { return i18n::tr(a ? "Attached" : "Nearby"); });
    }
    m.info("ViceHook.log", "Search for TRAILER CARGO and TRAILER PROPSET.", [] { return util::fmt("#%u", report.id); });
}

void buildNearby(ui::Menu& m) {
    m.action("Rescan", "Refresh the list of nearby trailers.", [] { ui::refresh(); });
    const auto player = game::me();
    if (!game::exists(player)) return;
    std::vector<Vehicle> list;
    if (auto get = pool()) {
        list.resize(1024);
        const int n = get(VH_WORLD_VEHICLES, list.data(), int(list.size()));
        list.resize(std::clamp(n, 0, int(list.size())));
    }
    if (list.empty()) list = game::vehiclesNear(player, 512);
    const auto here = game::coords(player);
    std::vector<std::pair<float,Target>> options;
    for (const auto t : list) {
        if (!game::exists(t) || !ENTITY::IS_ENTITY_A_VEHICLE(t)) continue;
        const auto distance = game::dist(here, game::coords(t));
        if (!std::isfinite(distance) || distance > 50.f) continue;
        const auto key = game::modelOf(t);
        const auto* model = models::find(models::VEHICLES, key);
        if (!model || model->name.find("trailer") == std::string::npos) continue;
        options.push_back({distance, {t, key, false}});
    }
    std::sort(options.begin(), options.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& option : options) {
        const auto t = option.second;
        m.action(modelLabel(t.model), "Inspect this trailer in place. No hitch or cargo changes.", [t] { inspect(t); })
            .val([d = option.first] { return util::fmt("%.1f m", d); });
    }
    if (options.empty()) m.info("No nearby trailers", "Move within 50 m of a trailer and rescan.");
}
}  // namespace

void build() {
    reportPage = ui::create("Cargo Report", "trailer_cargo_report");
    nearbyPage = ui::create("Inspect Nearby Trailer", "trailer_cargo_nearby");
    for (const int page : {reportPage, nearbyPage}) {
        ui::get(page).remember = false;
        ui::get(page).noSearch = true;
    }
    ui::get(reportPage).rebuild = buildReport;
    ui::get(nearbyPage).rebuild = buildNearby;
}

void addActions(ui::Menu& m, Vehicle attached) {
    if (attached.valid()) {
        const Target t{attached, game::modelOf(attached), true};
        m.action("Inspect Cargo", "Check the stopped trailer's fitted parts, attachments and nearby objects without changing them.",
                 [t] { inspect(t); });
    }
    m.link("Inspect Nearby Trailer", nearbyPage, "Choose a nearby trailer to inspect without hitching it.");
    cargoTrace::addAction(m);
}

void reset() {
    ++generation;
    report = {};
    cargoTrace::reset();
}
}  // namespace cargoInspect
