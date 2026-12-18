// Trains & Railway: observed track points and ordered formation plans.
//
// A train config is a separate asset, not the model of the front car. The async
// train call (0xD726B338CE1546BF) is unnamed in the bundled SDK. Its 8 cells
// include a program-specific task token. No verified train token, flag defaults
// or safe coupling/rollback path are available here. Never substitute a road
// vehicle, loose cars or a GTA V configuration number for a train.
// See ragetools/vi-natives, natives/VEHICLE/_CreateTrainAsync.md and
// 0x000NULL/vicehook, docs/SPAWNING.md (why type tokens are not portable).
#include "kerosene.h"

#include <cstdlib>
#include <sstream>

namespace railspawn {
namespace {
constexpr uint64_t kIsTrain = 0x3E120E8B03F73707ull;
constexpr uint64_t kOnTrack = 0x4B42F2AA7A8534F5ull;
constexpr int kMaxPoints = 32, kMaxPlans = 16, kMaxCars = 16;
// vehicles.txt includes road trailers in the same category. Only the eight
// rail models from VISE's vehicle_catalog.hpp (68b4315) are fallback matches.
const char* const kModels[] = {"metrotrain2", "metromule", "train", "freight",
                               "traincar2", "freightcar", "freightgrain", "tankercar"};
const std::vector<std::string> kLeads = {"Metrotrain", "Metromule", "AML 205", "Freight"};
const std::vector<std::string> kCars = {"Metrotrain", "Metromule", "AML C2", "Freight Car", "Freight Grain", "Tanker"};
const int kCarModel[] = {0, 1, 4, 5, 6, 7};

int modelIndex(uint64_t key) {
    static const auto keys = [] {
        std::vector<uint64_t> v;
        for (auto name : kModels) v.push_back(util::modelKey(name));
        return v;
    }();
    for (int i = 0; i < int(keys.size()); ++i)
        if (key == keys[i]) return i;
    return -1;
}

bool onTrack(Vehicle v) {
    return railway::train(v) && game::nativeOk(0x6C660BB25792A0F9ull) && game::nativeOk(0x91D0AAF83DCF226Aull) &&
           game::nativeOk(kOnTrack) && (vh::invoke<uint64_t>(kOnTrack, v) & 0xff);
}

struct Plan {
    int lead = 0, direction = 0, role = 0;
    bool inside = true;
    std::vector<int> cars; // indices into kCars, excluding the lead
};

enum Place { Track, Station, Depot };
const char* const kPlaceNames[] = {"Track", "Station", "Depot"};
struct Point {
    int lead = -1, kind = Track, side = 0;
    Vector3 pos{};
    float heading = 0.f;
};

Plan draft;
std::vector<Plan> saved, observed;
std::vector<Point> points;
bool loaded = false;
int page = -1, composition = -1, savedPage = -1, marks = -1;
int place = Track, platform = 0, source = 0, addCar = 0, editCar = 0;
int confirm = 0;
double confirmUntil = 0;
std::wstring path() { return util::dataDir() + L"trains_saved.ini"; }

bool validPoint(const Point& p) {
    return p.lead >= 0 && p.lead < int(kLeads.size()) && p.kind >= Track && p.kind <= Depot &&
           p.side >= -1 && p.side <= 1 && (p.kind == Station || !p.side) &&
           std::fabs(p.pos.x) < 1e5f && std::fabs(p.pos.y) < 1e5f && std::fabs(p.pos.z) < 1e5f &&
           std::fabs(p.heading) <= 6.29f;
}

std::string key(const char* prefix, int i) { return util::fmt("%s.%d", prefix, i + 1); }

void load() {
    if (loaded) return;
    loaded = true;
    util::Ini ini;
    if (!ini.load(path())) return;
    for (int i = 0; i < kMaxPoints; ++i) {
        std::istringstream in(ini.get(key("point", i)));
        Point p;
        std::string extra;
        if (in >> p.lead >> p.kind >> p.side >> p.pos.x >> p.pos.y >> p.pos.z >> p.heading &&
            !(in >> extra) && validPoint(p)) points.push_back(p);
    }
    for (int i = 0; i < kMaxPlans; ++i) {
        std::istringstream in(ini.get(key("plan", i)));
        Plan p;
        int count;
        if (!(in >> p.lead >> p.direction >> p.inside >> p.role >> count) || count < 0 || count >= kMaxCars ||
            p.lead < 0 || p.lead >= int(kLeads.size()) || p.direction < 0 || p.direction > 1 || p.role < 0 || p.role > 1)
            continue;
        int car;
        while (int(p.cars.size()) < count && in >> car && car >= 0 && car < int(kCars.size())) p.cars.push_back(car);
        std::string extra;
        if (int(p.cars.size()) == count && !(in >> extra)) saved.push_back(p);
    }
}

void clearCache() {
    loaded = false;
    points.clear();
    saved.clear();
    confirm = 0;
}

void persist(const char* success) {
    confirm = 0;
    util::Ini ini;
    for (int i = 0; i < int(points.size()); ++i) {
        const Point& p = points[i];
        ini.set(key("point", i), util::fmt("%d %d %d %.4f %.4f %.4f %.6f", p.lead, p.kind, p.side,
                                         p.pos.x, p.pos.y, p.pos.z, p.heading));
    }
    for (int i = 0; i < int(saved.size()); ++i) {
        const Plan& p = saved[i];
        std::string line = util::fmt("%d %d %d %d %d", p.lead, p.direction, int(p.inside), p.role, int(p.cars.size()));
        for (int car : p.cars) line += util::fmt(" %d", car);
        ini.set(key("plan", i), line);
    }
    if (!ini.save(path(), "# Kerosene train drafts and observed track points (v1)\n")) {
        clearCache();
        util::notify("Couldn't write trains_saved.ini");
    } else util::notify("%s", i18n::tr(success).c_str());
    ui::refresh();
}

bool confirmed(int id) {
    if (confirm == id && util::now() < confirmUntil) { confirm = 0; return true; }
    confirm = id;
    confirmUntil = util::now() + 4.0;
    util::notify("Press Right again within four seconds to delete");
    return false;
}

// A nearby parallel track, overpass or crossing is not the same platform.
// Heading is radians. Positive local X is to the right of the recorded cab.
bool atPoint(const Point& p, int lead, Vector3 pos, float heading, int& side) {
    if (p.lead != lead) return false;
    const float facing = std::cos(heading - p.heading);
    const float dx = pos.x - p.pos.x, dy = pos.y - p.pos.y;
    const float c = std::cos(p.heading), s = std::sin(p.heading);
    if (!(std::fabs(facing) >= 0.966f && std::fabs(pos.z - p.pos.z) <= 1.25f &&
          std::fabs(dx * c + dy * s) <= 1.25f && std::fabs(-dx * s + dy * c) <= 5.f)) return false;
    side = facing < 0.f ? -p.side : p.side;
    return true;
}

void record() {
    load();
    if (int(points.size()) >= kMaxPoints) return util::notify("Delete a track point first");
    auto cars = railway::orderedCars();
    if (cars.empty() || !onTrack(cars.front())) return util::notify("Use a stopped train on a confirmed track");
    Vehicle v = cars.front();
    if (!railway::stopped(v)) return util::notify("Stop the train before marking a point");
    Point p;
    p.lead = modelIndex(game::modelOf(v));
    p.pos = game::coords(v);
    p.heading = game::heading(v);
    p.kind = place;
    p.side = place != Station || !platform ? 0 : platform == 1 ? -1 : 1;
    if (!validPoint(p)) return util::notify("Unknown lead car or invalid train position");
    for (const auto& existing : points) {
        int side;
        if (atPoint(existing, p.lead, p.pos, p.heading, side))
            return util::notify("Track point already saved here. Remove it first to change it.");
    }
    points.push_back(p);
    util::log("RAIL POINT %d model=%s kind=%s side=%d xyz=%.3f,%.3f,%.3f heading=%.5f",
              int(points.size()), kModels[p.lead], kPlaceNames[p.kind], p.side, p.pos.x, p.pos.y, p.pos.z, p.heading);
    persist("Track point saved");
}

void trackRows(ui::Menu& m) {
    load();
    m.list("Point Type", &place, {"Track", "Station", "Depot"}, "What is at the stopped lead car?", ui::refresh);
    if (place == Station)
        m.list("Platform Side", &platform, {"Unknown", "Left", "Right"}, "Face the front of the lead car. Unknown keeps automatic doors shut.");
    m.action("Mark Current Track", "Record the stopped lead car's on-track position and heading.", record);
    for (int i = 0; i < int(points.size()); ++i) {
        const Point p = points[i];
        const std::string title = util::fmt("%d. %s - %s", i + 1, kPlaceNames[p.kind], kLeads[p.lead].c_str());
        m.action(title, util::fmt("Use this point in the plan. %.1f, %.1f, %.1f. Platform %s.", p.pos.x, p.pos.y, p.pos.z,
                                p.side < 0 ? "left" : p.side > 0 ? "right" : "unspecified"), [i, p] {
            if (draft.lead != p.lead) return util::notify("Choose the matching lead model first");
            source = 4 + i;
            ui::pop();
        }).right([i] {
            if (i >= int(points.size()) || !confirmed(-i - 1)) return;
            points.erase(points.begin() + i);
            source = 0;
            persist("Track point removed");
        }, "Delete");
    }
}

std::string summary(const Plan& p) {
    return util::fmt("%s + %d", kLeads[p.lead].c_str(), int(p.cars.size()));
}
void saveDraft() {
    load();
    if (int(saved.size()) >= kMaxPlans) return util::notify("Delete a train plan first");
    saved.push_back(draft);
    persist("Train plan saved");
}

void apply(Plan p) {
    draft = std::move(p);
    editCar = source = confirm = 0;
    ui::refresh();
}

void captureTrain() {
    const auto cars = railway::orderedCars();
    if (cars.empty() || int(cars.size()) > kMaxCars) return util::notify("No supported train in view");
    Plan p;
    for (int i = 0; i < int(cars.size()); ++i) {
        if (!game::exists(cars[i])) return util::notify("Carriage no longer loaded");
        const int model = modelIndex(game::modelOf(cars[i]));
        if (!i) {
            if (model < 0 || model >= int(kLeads.size())) return util::notify("Unrecognized lead model");
            p.lead = model;
        } else {
            int car = 0;
            while (car < int(kCars.size()) && kCarModel[car] != model) ++car;
            if (car >= int(kCars.size())) return util::notify("Unsupported carriage. Existing draft kept.");
            p.cars.push_back(car);
        }
    }
    // Keep complete observed orders distinct from edited or file-loaded plans.
    if (observed.size() < kMaxPoints && !p.cars.empty() &&
        std::none_of(observed.begin(), observed.end(), [&](const Plan& old) {
            return old.lead == p.lead && old.cars == p.cars;
        })) observed.push_back(p);
    apply(p);
    util::notify("Copied %d reported rail vehicles to draft", int(cars.size()));
}

void randomFormation() {
    std::vector<const Plan*> matches;
    for (const auto& p : observed)
        if (p.lead == draft.lead) matches.push_back(&p);
    if (matches.empty()) return util::notify("Copy a train with this locomotive and carriages first");
    draft.cars = matches[size_t(std::rand()) % matches.size()]->cars;
    editCar = 0;
    ui::refresh();
}

void planRows(ui::Menu& m) {
    m.info("Formation Draft", "Edit the plan only. Native train configurations still need verification.", [] { return summary(draft); })
     .action("Copy Current Train", "Copy the models of the reported carriages in order.", captureTrain)
     .list("Lead Locomotive", &draft.lead, kLeads, "The lead model determines which track points appear.", [] { source = 0; })
     .list("New Carriage", &addCar, kCars, "Choose the next car to append to the draft.")
     .action("Add Carriage", "Append the selected car to the plan.", [] {
         if (int(draft.cars.size()) + 1 >= kMaxCars) return util::notify("Plan limit reached");
         draft.cars.push_back(addCar);
         editCar = int(draft.cars.size()) - 1;
         ui::refresh();
     });
    if (!draft.cars.empty()) {
        std::vector<std::string> list;
        for (int i = 0; i < int(draft.cars.size()); ++i)
            list.push_back(util::fmt("%d. %s", i + 1, kCars[draft.cars[i]].c_str()));
        m.list("Carriage", &editCar, list, "Choose which carriage to move or remove.")
         .action("Move Forward", "Move the selected car one place toward the locomotive.", [] {
             if (editCar > 0) {
                 std::swap(draft.cars[editCar - 1], draft.cars[editCar]);
                 --editCar; ui::refresh();
             }
         })
         .action("Move Back", "Move the selected car one place toward the rear.", [] {
             if (editCar + 1 < int(draft.cars.size())) {
                 std::swap(draft.cars[editCar + 1], draft.cars[editCar]);
                 ++editCar; ui::refresh();
             }
         })
         .action("Remove Carriage", "Remove the selected carriage from the plan.", [] {
             if (editCar < 0 || editCar >= int(draft.cars.size())) return;
             draft.cars.erase(draft.cars.begin() + editCar);
             if (editCar) --editCar;
             ui::refresh();
         })
         .action("Reverse Composition", "Reverse the carriage order while keeping the lead.", [] {
             std::reverse(draft.cars.begin(), draft.cars.end());
             editCar = int(draft.cars.size()) - editCar - 1;
             ui::refresh();
         });
    }
    m.action("Random Observed Composition", "Pick a carriage order copied this session with the same lead model.", randomFormation)
     .action("Save Configuration", "Save this plan to Saved Trains.", saveDraft);
}

void savedRows(ui::Menu& m) {
    load();
    m.action("Save Configuration", "Keep the current draft in trains_saved.ini.", saveDraft);
    for (int i = 0; i < int(saved.size()); ++i) {
        const std::string title = util::fmt("%d. %s", i + 1, summary(saved[i]).c_str());
        m.action(title, "Load this draft into Train Composition.", [i] {
            if (i >= int(saved.size())) return;
            apply(saved[i]);
            ui::push(composition);
        }).right([i] {
            if (i >= int(saved.size()) || !confirmed(i + 1)) return;
            saved.erase(saved.begin() + i);
            persist("Train plan removed");
        }, "Delete");
    }
}

std::string distanceText() {
    Vector3 pos = game::coords(game::me());
    if (source == 1) {
        engine::Vec3 w;
        if (!engine::world::waypoint(&w)) return i18n::tr("Set a waypoint");
        pos = toVector3(w);
    }
    float best = 1e6f;
    int index = -1;
    for (int i = 0; i < int(points.size()); ++i) {
        const Point& p = points[i];
        if (p.lead != draft.lead || (source == 2 && p.kind != Station) ||
            (source == 3 && p.kind != Depot) || (source >= 4 && source != 4 + i)) continue;
        const float distance = source == 1 ? std::hypot(p.pos.x - pos.x, p.pos.y - pos.y) : game::dist(p.pos, pos);
        if (distance < best) { best = distance; index = i; }
    }
    return index < 0 ? i18n::tr("No matching point") : util::fmt("#%d   %.2f mi", index + 1, best / 1609.344f);
}

void spawnRows(ui::Menu& m) {
    load();
    std::vector<std::string> sources = {"Nearest Mark", "Near Waypoint", "Station", "Depot"};
    for (int i = 0; i < int(points.size()); ++i)
        sources.push_back(util::fmt("#%d %s", i + 1, kPlaceNames[points[i].kind]));
    if (source >= int(sources.size())) source = 0;
    m.info("Planning Only", "This build cannot safely create a coupled train. No road fallback.")
     .list("Train Type", &draft.lead, kLeads, "Choose the lead model.", [] { source = 0; })
     .link("Configuration", composition, "Arrange an ordered formation draft.").val([] { return summary(draft); })
     .list("Spawn Location", &source, sources, "Preview recorded points for this lead model. A waypoint only ranks saved points.")
     .link("Track Points", marks, "Mark a real track, depot or station from a stopped train.")
     .info("Track Distance", "Distance from you, or from the waypoint when selected. Clearance is unverified.", distanceText)
     .list("Travel Direction", &draft.direction, {"Forward", "Reverse"}, "Keep this preference with the plan.")
     .toggle("Spawn Inside", &draft.inside, "Keep the desired boarding choice with the plan.", ui::refresh);
    if (draft.inside) m.list("Spawn As", &draft.role, {"Driver", "Passenger"}, "Keep the requested role in the saved plan.");
    m.action("Save Configuration", "Save the ordered models and boarding preferences.", saveDraft)
     .info("Spawn on Track", "Unavailable until train creation, coupling and full track clearance are verified.").na();
}
} // namespace

bool isRail(uint64_t model) {
    // IS_THIS_MODEL_A_TRAIN takes the full model cell in VI (the SDK Hash is 32-bit).
    return model && (modelIndex(model) >= 0 || (game::nativeOk(kIsTrain) && (vh::invoke<uint64_t>(kIsTrain, model) & 0xff)));
}

bool station(Vehicle v, int& side) {
    side = 0;
    load();
    if (points.empty() || !onTrack(v)) return false;
    const int lead = modelIndex(game::modelOf(v));
    const auto pos = game::coords(v);
    const float heading = game::heading(v);
    bool found = false;
    for (const Point& p : points) {
        int candidate;
        if (p.kind != Station || !atPoint(p, lead, pos, heading, candidate)) continue;
        if (found) { side = 0; return false; } // ambiguous saved points
        side = candidate;
        found = true;
    }
    return found;
}

int build() {
    if (page >= 0) return page;
    page = ui::create("Spawn Train");
    marks = ui::create("Track Points");
    composition = ui::create("Train Composition");
    savedPage = ui::create("Saved Trains");
    for (int id : {page, marks, composition, savedPage}) {
        ui::get(id).remember = false;
        ui::get(id).noSearch = true;
    }
    ui::get(page).rebuild = spawnRows;
    ui::get(marks).rebuild = trackRows;
    ui::get(composition).rebuild = planRows;
    ui::get(savedPage).rebuild = savedRows;
    return page;
}

int compositionMenu() { build(); return composition; }
int savedMenu() { build(); return savedPage; }
void despawn() { util::notify("No train created by Kerosene. Existing trains are untouched."); }
void tick() {
    if (confirm && (util::now() >= confirmUntil || !ui::isOpen() ||
                    ui::currentMenu() != (confirm > 0 ? savedPage : marks))) confirm = 0;
}
void reset() {
    clearCache();
    draft = {};
    observed.clear();
    place = platform = source = editCar = addCar = 0;
}
} // namespace railspawn
