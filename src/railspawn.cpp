// Saved stations share trains_saved.ini with the development planner.
// Keep unrelated points and plan records when updating station markers.
#include "kerosene.h"

#include <cstdlib>
#include <sstream>

namespace railspawn {
namespace {
constexpr uint64_t kIsTrain = 0x3E120E8B03F73707ull;
constexpr uint64_t kOnTrack = 0x4B42F2AA7A8534F5ull;
constexpr int kMaxPoints = 32;
// vehicles.txt includes road trailers in the same category. Only the eight
// rail models from VISE's vehicle_catalog.hpp (68b4315) are fallback matches.
const char* const kModels[] = {"metrotrain2", "metromule", "train", "freight",
                               "traincar2", "freightcar", "freightgrain", "tankercar"};
const std::vector<std::string> kLeads = {"Metrotrain", "Metromule", "AML 205", "Freight"};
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

enum Place { Track, Station, Depot };
const char* const kPlaceNames[] = {"Track", "Station", "Depot"};
struct Point {
    int lead = -1, kind = Track, side = 0;
    Vector3 pos{};
    float heading = 0.f;
};

std::vector<Point> points;
bool loaded = false;
int platform = 0;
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
}

void clearCache() {
    loaded = false;
    points.clear();
    confirm = 0;
}

void persist(const char* success) {
    confirm = 0;
    util::Ini ini;
    ini.load(path());
    for (int i = int(points.size()); i < kMaxPoints; ++i) ini.set(key("point", i), "");
    for (int i = 0; i < int(points.size()); ++i) {
        const Point& p = points[i];
        ini.set(key("point", i), util::fmt("%d %d %d %.4f %.4f %.4f %.6f", p.lead, p.kind, p.side,
                                         p.pos.x, p.pos.y, p.pos.z, p.heading));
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
    persist("Station saved");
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
            persist("Station removed");
        }, "Remove");
    }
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

void despawn() { railtrial::despawn(); }
void tick() {
    railtrial::tick();
    if (confirm && (util::now() >= confirmUntil || !ui::isOpen() || ui::currentMenu() != stationsPage)) confirm = 0;
}
void reset() {
    railtrial::reset();
    clearCache();
    platform = 0;
}
} // namespace railspawn
