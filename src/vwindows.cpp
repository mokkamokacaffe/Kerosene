// Vehicle > Windows. One-shot requests, independent of the door slot order.
#include "kerosene.h"

namespace vwindows {
namespace {
constexpr uint64_t kUp = 0xDA11EA31D6B94BA3ull;
constexpr uint64_t kDown = 0x295C2A6C00FD3840ull;
constexpr uint64_t kIntact = 0xC1FA4ED3F186EF59ull;
constexpr const char* kNames[] = {"Front Left", "Front Right", "Rear Left", "Rear Right"};
constexpr int kAll = -1;
constexpr int kReady = 1;
int g_command[4] = {kReady, kReady, kReady, kReady};
int page = -1;
Vehicle displayed;
size_t paneRows[4]{};
void display(Vehicle v) {
    if (displayed == v) return;
    displayed = v;
    if (page >= 0)
        for (auto row : paneRows) ui::get(page).items[row].opts[kReady] = "Unknown";
}
unsigned g_sequence = 0;

struct Sample {
    Ped player;
    Vehicle vehicle;
    unsigned id = 0;
    int slot = kAll;
    double due = 0;
};
Sample g_after;

Vehicle current(Ped p) {
    if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p)) return {};
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (!game::exists(v) || !ENTITY::IS_ENTITY_A_VEHICLE(v) || ENTITY::IS_ENTITY_DEAD(v) ||
        (game::nativeOk(0x9FEA8FB799F9C643ull) && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v))) return {};
    return v;
}

void snapshot(Vehicle v, unsigned id, const char* stage, int slot) {
    const bool canCheck = game::nativeOk(kIntact);
    auto intact = [&](int i) { return canCheck ? int(VEHICLE::IS_VEHICLE_WINDOW_INTACT(v, i) != FALSE) : -1; };
    util::log("WIN #%u %s model=%016llX slot=%d intact[0..3]=%d,%d,%d,%d",
              id, stage, (unsigned long long)game::modelOf(v), slot, intact(0), intact(1), intact(2), intact(3));
}

void command(int slot, bool up) {
    const Ped p = game::me();
    const Vehicle v = current(p);
    if (!v.valid()) return util::notify("Get seated in a vehicle first");
    if (!game::nativeOk(up ? kUp : kDown)) return util::notify("This window control is unavailable in this build");
    const unsigned id = ++g_sequence;
    snapshot(v, id, up ? "REQUEST_UP" : "REQUEST_DOWN", slot);
    display(v);
    const int first = slot == kAll ? 0 : slot, last = slot == kAll ? 3 : slot;
    // A lowered pane and even a manually raised pane can both report intact=0.
    for (int i = first; i <= last; ++i) {
        if (up) VEHICLE::ROLL_UP_WINDOW(v, i);
        else VEHICLE::ROLL_DOWN_WINDOW(v, i);
        ui::get(page).items[paneRows[i]].opts[kReady] = up ? "Up" : "Down";
    }
    util::log("WIN #%u SENT_%s slot=%d count=%d", id, up ? "UP" : "DOWN", slot, last - first + 1);
    util::toast("WIN #%u %s (%s)", id, i18n::tr(slot == kAll ? "All Windows" : kNames[slot]).c_str(),
                i18n::tr(up ? "Up" : "Down").c_str());
    g_after = {p, v, id, slot, util::now() + 1.5};
}
}  // namespace

void logMarker() {
    const Vehicle v = current(game::me());
    if (!v.valid()) return util::notify("Get seated in a vehicle first");
    snapshot(v, ++g_sequence, "OBSERVE", kAll);
    util::notify("Window marker WIN #%u", g_sequence);
}

void tick() {
    if (displayed.valid() && current(game::me()) != displayed) display({});
    if (!g_after.due) return;
    if (game::me() != g_after.player || current(g_after.player) != g_after.vehicle) g_after = {};
    else if (util::now() >= g_after.due) {
        snapshot(g_after.vehicle, g_after.id, "AFTER", g_after.slot);
        g_after = {};
    }
}

void reset() {
    display({});
    g_after = {};
    for (int& value : g_command) value = kReady;
}

int build() {
    if (page >= 0) return page;
    page = ui::create("Windows", "vehicle_windows");
    auto& m = ui::get(page);
    m.action("Roll All Windows Down", "Lower all four window slots where supported.", [] { command(kAll, false); });
    if (!game::nativeOk(kDown)) m.na();
    m.action("Roll All Windows Up", "Raise all four window slots where supported.", [] { command(kAll, true); });
    if (!game::nativeOk(kUp)) m.na();
    for (int i = 0; i < 4; ++i) {
        paneRows[i] = m.items.size();
        m.list(kNames[i], &g_command[i], {"Down", "Unknown", "Up"},
               "Left lowers and right raises. Shows the last request in this vehicle. Glass position is not reported.", [i] {
            const int request = g_command[i];
            g_command[i] = kReady;
            if (request != kReady) command(i, request == 2);
        }).noSave();
        if (!game::nativeOk(kDown) && !game::nativeOk(kUp)) m.na();
    }
    return page;
}
}  // namespace vwindows
