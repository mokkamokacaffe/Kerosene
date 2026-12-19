// Trains & Railway: observed track points and ordered formation plans.
//
// Keep saved drafts separate from railtrial.cpp. Only the three catalogued
// configurations are eligible for one-click mission train creation.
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
std::vector<int> draftTail; // Session-only, never serialized as part of the shortened draft.
std::vector<Plan> saved, observed;
std::vector<Point> points;
bool loaded = false;
int page = -1, composition = -1, savedPage = -1, marks = -1;
int yard = -1;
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

void record(int place) {
    load();
    if (int(points.size()) >= kMaxPoints) return util::notify("Delete a track point first");
    auto cars = railway::orderedCars();
    if (cars.empty()) return util::notify("Board a train before marking a point");
    Vehicle v = cars.front();
    if (!railway::stopped(v)) return util::notify("Stop the train before marking a point");
    if (!onTrack(v)) {
        for (auto car : cars)
            util::log("RAIL POINT rejected model=%016llX lead=%d driver=%d track=%d stopped=%d",
                      (unsigned long long)game::modelOf(car), car == v, vseats::drivingRail(car),
                      onTrack(car), railway::stopped(car));
        return util::notify("Stop with the lead car on the rails.");
    }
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

int stationsPage = -1;

void stationRows(ui::Menu& m) {
    load();
    m.list("Platform Side", &platform, {"Unknown", "Left", "Right"},
           "Choose the side facing the platform as you look toward the front of the train.").noSave()
     .action("Save Station", "Stop at the platform to save this position for trains of the same type.",
             [] { record(Station); });
    int number = 0;
    for (int i = 0; i < int(points.size()); ++i) {
        const Point p = points[i];
        if (p.kind != Station) continue;
        const auto label = util::fmt("%d. %s", ++number, kLeads[p.lead].c_str());
        m.info(label, "Press Right twice to remove this stop.", [p] {
            return util::fmt("%.2f mi", game::dist(game::coords(game::me()), p.pos) / 1609.344f);
        }).right([i] {
            if (i >= int(points.size()) || points[i].kind != Station || !confirmed(-i - 1)) return;
            points.erase(points.begin() + i);
            source = 0;
            persist("Station removed");
        }, "Remove");
    }
}

void trackRows(ui::Menu& m) {
    load();
    m.list("Point Type", &place, {"Track", "Station", "Depot"}, "What is at the stopped lead car?", ui::refresh);
    if (place == Station)
        m.list("Platform Side", &platform, {"Unknown", "Left", "Right"}, "Face the front of the lead car. Unknown keeps automatic doors shut.");
    m.action("Mark Current Track", "Record the stopped lead car's on-track position and heading.", [] { record(place); });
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
    util::notify("Copied one lead and %d other rail vehicles", int(cars.size()) - 1);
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

void splitDraft() {
    if (!draftTail.empty()) return util::notify("Rejoin the previous draft tail first");
    if (editCar < 0 || editCar >= int(draft.cars.size())) return;
    const auto cut = draft.cars.begin() + editCar;
    draftTail.assign(cut, draft.cars.end());
    draft.cars.erase(cut, draft.cars.end());
    if (editCar) --editCar;
    util::notify("Set aside %d draft cars for this session", int(draftTail.size()));
    ui::refresh();
}

void rejoinDraft() {
    if (draftTail.empty()) return;
    if (draft.cars.size() + draftTail.size() >= size_t(kMaxCars))
        return util::notify("Make room in the draft first. Tail kept.");
    editCar = int(draft.cars.size());
    draft.cars.insert(draft.cars.end(), draftTail.begin(), draftTail.end());
    draftTail.clear();
    util::notify("Rejoined the draft only");
    ui::refresh();
}

// The reported order may be truncated or include a carriage added by fallback.
// Compare only observed identities and centre distances. No hitch state is inferred.
struct YardCar {
    Vehicle vehicle;
    uint64_t model;
    Vector3 position;
};
std::vector<YardCar> baseline;
std::string yardResult;

void observeYard(bool compare) {
    if (compare && baseline.empty()) return util::notify("Record a formation first");
    const Vehicle selected = railway::selected();
    const auto cars = railway::orderedCars();
    if (!selected.valid() || cars.empty()) return util::notify("Board a train or metro first");
    if (std::find(cars.begin(), cars.end(), selected) == cars.end())
        return util::notify("Selected car unavailable. Select another carriage.");
    std::vector<YardCar> sample;
    for (Vehicle v : cars) {
        if (!railway::train(v)) return util::notify("Formation changed. Try again.");
        sample.push_back({v, game::modelOf(v), game::coords(v)});
    }
    auto indexOf = [](const std::vector<YardCar>& list, const YardCar& car) {
        for (int i = 0; i < int(list.size()); ++i)
            if (list[i].vehicle == car.vehicle && list[i].model == car.model) return i;
        return -1;
    };
    int added = 0, shifted = 0;
    if (compare) {
        for (int i = 0; i < int(sample.size()); ++i) {
            const int before = indexOf(baseline, sample[i]);
            if (before < 0) ++added;
            else if (before != i) ++shifted;
        }
        if (added == int(sample.size())) return util::notify("No shared cars. Record this train separately.");
    }
    const int missing = compare ? int(baseline.size()) - int(sample.size()) + added : 0;
    util::log("RAIL YARD %s reported=%d added=%d missing=%d shifted=%d",
              compare ? "compare" : "record", int(sample.size()), added, missing, shifted);
    for (int i = 0; i < int(sample.size()); ++i) {
        const auto& car = sample[i];
        const float spacing = i ? game::dist(car.position, sample[i - 1].position) : -1.f;
        util::log("RAIL YARD index=%d car=%016llX model=%016llX selected=%d previousCentreM=%.2f",
                  i + 1, (unsigned long long)car.vehicle.a, (unsigned long long)car.model,
                  car.vehicle == selected, spacing);
    }
    if (compare) {
        for (int i = 0; i < int(baseline.size()); ++i) {
            const int current = indexOf(sample, baseline[i]);
            // Compare the same pair even if another car now appears between them.
            const int prior = i ? indexOf(sample, baseline[i - 1]) : -1;
            if (current >= 0 && prior >= 0) {
                const float was = game::dist(baseline[i].position, baseline[i - 1].position);
                const float now = game::dist(sample[current].position, sample[prior].position);
                util::log("RAIL YARD originalPair=%d/%d now=%d/%d centreM=%.2f deltaM=%+.2f",
                          i, i + 1, prior + 1, current + 1, now, now - was);
            } else {
                util::log("RAIL YARD original=%d now=%d (0 means absent)", i + 1, current + 1);
            }
        }
        yardResult = util::fmt("+%d / -%d / %d shifted", added, missing, shifted);
    } else {
        baseline = std::move(sample);
        yardResult = util::fmt("%d cars recorded", int(baseline.size()));
    }
    util::notify("%s. See ViceHook.log", yardResult.c_str());
    ui::refresh();
}

void yardRows(ui::Menu& m) {
    m.action("Record Formation", "Replace the baseline with the train you are riding. Logs car order and spacing.", [] { observeYard(false); })
     .action("Compare Formation", "Compare after shunting. Logs centre distances for the same pairs, including the selected car when reported.", [] { observeYard(true); })
     .info("Last Observation", "Added, missing and shifted entries can reflect streaming. These readings cannot confirm a physical coupling.",
           [] { return yardResult.empty() ? i18n::tr("Unavailable") : yardResult; });
}

void planRows(ui::Menu& m) {
    m.info("Formation Draft", "Edit the plan only. Native train configurations still need verification.", [] { return summary(draft); })
     .link("Coupling Diagnostics", yard, "Observe live cars before and after shunting. No physical coupling changes.")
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
    if (!draftTail.empty())
        m.action("Rejoin Draft Tail", "Append the set-aside cars in order to the current plan. Saved plans exclude the tail until rejoined.", rejoinDraft)
         .val([] { return util::fmt("%d cars", int(draftTail.size())); });
    else if (!draft.cars.empty())
        m.action("Split Draft Here", "Set aside the selected carriage and all following cars for this session. The live train stays intact.", splitDraft);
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
    m.info("Formation Planner", "Use Spawner > Train Spawner for standard formations.")
     .list("Train Type", &draft.lead, kLeads, "Choose the lead model.", [] { source = 0; })
     .link("Configuration", composition, "Arrange an ordered formation draft.").val([] { return summary(draft); })
     .list("Spawn Location", &source, sources, "Preview recorded points for this lead model. A waypoint only ranks saved points.")
     .link("Track Points", marks, "Mark a real track, depot or station from a stopped train.")
     .info("Track Distance", "Distance from you, or from the waypoint when selected. Clearance is unverified.", distanceText)
     .list("Travel Direction", &draft.direction, {"Forward", "Reverse"}, "Keep this preference with the plan.")
     .toggle("Spawn Inside", &draft.inside, "Keep the desired boarding choice with the plan.", ui::refresh);
    if (draft.inside) m.list("Spawn As", &draft.role, {"Driver", "Passenger"}, "Keep the requested role in the saved plan.");
    m.action("Save Configuration", "Save the ordered models and boarding preferences.", saveDraft)
     .info("Spawn Coupled Draft", "Custom plans cannot be spawned. Use a standard formation instead.").na();
}
} // namespace

bool isLead(uint64_t key) {
    const int index = modelIndex(key);
    return index >= 0 && index < int(kLeads.size());
}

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

int stationsMenu() {
    if (stationsPage >= 0) return stationsPage;
    stationsPage = ui::create("Stations");
    auto& m = ui::get(stationsPage);
    m.remember = false;
    m.noSearch = true;
    m.rebuild = stationRows;
    return stationsPage;
}

int build() {
    if (page >= 0) return page;
    page = ui::create("Formation Planner");
    marks = ui::create("Track Points");
    composition = ui::create("Train Composition");
    yard = ui::create("Coupling Diagnostics");
    savedPage = ui::create("Saved Trains");
    for (int id : {page, marks, composition, savedPage, yard}) {
        ui::get(id).remember = false;
        ui::get(id).noSearch = true;
    }
    ui::get(page).rebuild = spawnRows;
    ui::get(marks).rebuild = trackRows;
    ui::get(composition).rebuild = planRows;
    ui::get(yard).rebuild = yardRows;
    ui::get(savedPage).rebuild = savedRows;
    return page;
}

int compositionMenu() { build(); return composition; }
int savedMenu() { build(); return savedPage; }
void despawn() { railtrial::despawn(); }
void tick() {
    railtrial::tick();
    if (confirm && (util::now() >= confirmUntil || !ui::isOpen() ||
                    (ui::currentMenu() != (confirm > 0 ? savedPage : marks) && ui::currentMenu() != stationsPage))) confirm = 0;
}
void reset() {
    railtrial::reset();
    clearCache();
    draft = {};
    draftTail.clear();
    baseline.clear();
    yardResult.clear();
    observed.clear();
    place = platform = source = editCar = addCar = 0;
}
} // namespace railspawn
