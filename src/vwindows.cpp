// Vehicle > Windows. One-shot requests, independent of the door slot order.
#include "kerosene.h"

namespace vwindows {
namespace {
constexpr uint64_t kUp = 0xDA11EA31D6B94BA3ull;
constexpr uint64_t kDown = 0x295C2A6C00FD3840ull;
constexpr const char* kNames[] = {"Front Left", "Front Right", "Rear Left", "Rear Right"};
constexpr int kAll = -1;
// Each list springs back to its centre option after a request. This avoids
// losing repeated presses and lets either direction work after a manual change.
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

Vehicle current(Ped p) {
    if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p)) return {};
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (!game::exists(v) || !ENTITY::IS_ENTITY_A_VEHICLE(v) || ENTITY::IS_ENTITY_DEAD(v) ||
        (game::nativeOk(0x9FEA8FB799F9C643ull) && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v))) return {};
    return v;
}

void command(int slot, bool up) {
    const Ped p = game::me();
    const Vehicle v = current(p);
    if (!v.valid()) return util::notify("Get seated in a vehicle first");
    if (!game::nativeOk(up ? kUp : kDown)) return util::notify("This window control is unavailable in this build");
    display(v);
    const int first = slot == kAll ? 0 : slot, last = slot == kAll ? 3 : slot;
    // Glass integrity does not tell us whether the window is raised.
    for (int i = first; i <= last; ++i) {
        if (up) VEHICLE::ROLL_UP_WINDOW(v, i);
        else VEHICLE::ROLL_DOWN_WINDOW(v, i);
        ui::get(page).items[paneRows[i]].opts[kReady] = up ? "Up" : "Down";
    }
}
}  // namespace

void tick() {
    if (displayed.valid() && current(game::me()) != displayed) display({});
}

void reset() {
    display({});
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
