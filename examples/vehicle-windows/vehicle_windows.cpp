// One-shot commands. The intact signal is diagnostic only.
#define NOMINMAX
#include "kerosene_addon.h"
#include "natives.h"
#include <cstdio>

namespace {
const KeroseneApiV1* api;
struct Slot {
    int index;
    const char* label;
    KeroItem item;
};
// Windows are ordered by row on the tested four-door vehicle, unlike door slots.
Slot slots[] = {{0, "Front Left", 0}, {1, "Front Right", 0},
                {2, "Rear Left", 0}, {3, "Rear Right", 0},
                {-1, "All Windows", 0}};
Ped player;
Vehicle shown;
double refresh;
struct Sample {
    unsigned id;
    int slot;
    double remaining;
};
Sample followUp;
unsigned sequence;
bool canCheck, canExit;

Vehicle current(Ped p) {
    if (!p.valid() || !ENTITY::DOES_ENTITY_EXIST(p) || ENTITY::IS_ENTITY_DEAD(p)) return {};
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    if (!v.valid() || !ENTITY::DOES_ENTITY_EXIST(v) || ENTITY::IS_ENTITY_DEAD(v) ||
        (canExit && AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v))) return {};
    return v;
}

int intact(int index) {
    return canCheck ? int(VEHICLE::IS_VEHICLE_WINDOW_INTACT(shown, index) != FALSE) : -1;
}

bool ready() {
    const Ped p = PLAYER::PLAYER_PED_ID();
    if (shown.valid() && player == p && current(p) == shown) return true;
    api->notify(api->context, "Get seated and wait for the window list");
    return false;
}

void snapshot(unsigned id, const char* stage, int index) {
    char line[160];
    const auto model = nativeExists(0x6DEF2C9A2589560Cull) ? vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, shown) : 0;
    std::snprintf(line, sizeof line, "WIN #%u %s model=%016llX slot=%d intact[0..3]=%d,%d,%d,%d",
        id, stage, static_cast<unsigned long long>(model), index, intact(0), intact(1), intact(2), intact(3));
    api->log(api->context, KEROSENE_LOG_INFO, line);
}

void KEROSENE_CALL mark(void*) {
    if (!ready()) return;
    ++sequence;
    snapshot(sequence, "OBSERVE", -1);
    char text[48];
    std::snprintf(text, sizeof text, "Window marker WIN #%u", sequence);
    api->notify(api->context, text);
}

void KEROSENE_CALL command(void* data, int32_t value) {
    auto& slot = *static_cast<Slot*>(data);
    if (value != 0 && value != 2) return;
    api->item_set_list(api->context, slot.item, 1);
    if (!ready()) return;
    const bool up = value == 2;
    ++sequence;
    snapshot(sequence, up ? "REQUEST_UP" : "REQUEST_DOWN", slot.index);
    const int first = slot.index < 0 ? 0 : slot.index;
    const int last = slot.index < 0 ? 3 : slot.index;
    int sent = 0;
    for (int i = first; i <= last; ++i) {
        // Even after manually raising a pane the intact query can read zero.
        // Gating on it would prevent both raising and lowering that pane.
        if (up) VEHICLE::ROLL_UP_WINDOW(shown, i);
        else VEHICLE::ROLL_DOWN_WINDOW(shown, i);
        ++sent;
    }
    char text[96];
    std::snprintf(text, sizeof text, "WIN #%u SENT_%s slot=%d count=%d", sequence, up ? "UP" : "DOWN", slot.index, sent);
    api->log(api->context, KEROSENE_LOG_INFO, text);
    std::snprintf(text, sizeof text, "WIN #%u %s %s (%d sent)", sequence, slot.label, up ? "up" : "down", sent);
    api->notify(api->context, text);
    followUp = {sequence, slot.index, 1.5};  // sample the latest action only, never reapply it
}

void KEROSENE_CALL tick(void*, double dt) {
    refresh -= dt;
    if (followUp.remaining > 0) {
        followUp.remaining -= dt;
        if (followUp.remaining <= 0 && PLAYER::PLAYER_PED_ID() == player && current(player) == shown)
            snapshot(followUp.id, "AFTER", followUp.slot);
    }
    if (!(api->get_state(api->context) & KEROSENE_STATE_MENU_OPEN) || refresh > 0) return;
    refresh = 0.2;
    const Ped p = PLAYER::PLAYER_PED_ID();
    const Vehicle v = current(p);
    if (player != p || shown != v) followUp = {};
    player = p;
    shown = v;
}
} // namespace

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    if (!out) return KEROSENE_BAD_ARG;
    out->abi_major = 1;
    out->abi_minor = 1;
    std::snprintf(out->id, sizeof out->id, "vehicle-windows");
    std::snprintf(out->name, sizeof out->name, "Vehicle Windows");
    std::snprintf(out->version, sizeof out->version, "0.2.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* host) {
    if (!host || host->abi_major != 1 || !KEROSENE_API_HAS(host, get_state)) return KEROSENE_UNSUPPORTED_ABI;
    api = host;
    void* c = api->context;
    const KeroMenu page = api->menu_create(c, "Vehicle Windows");
    if (!page) return KEROSENE_ERROR;
    if (!nativeExists(0x295C2A6C00FD3840ull) || !nativeExists(0xDA11EA31D6B94BA3ull) ||
        !nativeExists(0x6471F11FF69D8A77ull) || !nativeExists(0xD1F0E9882BD42914ull) ||
        !nativeExists(0x18AFB44582A4E077ull) || !nativeExists(0xE5D157829F6B52FEull))
        return api->add_info(c, page, "Windows unavailable", "Check your game build.", nullptr, nullptr)
            ? KEROSENE_OK : KEROSENE_ERROR;
    canCheck = nativeExists(0xC1FA4ED3F186EF59ull) != FALSE;
    canExit = nativeExists(0x9FEA8FB799F9C643ull) != FALSE;
    static const char* const options[] = {"Down", "Ready", "Up"};
    for (auto& slot : slots) {
        slot.item = api->add_list(c, page, slot.label,
            "Left lowers, right raises. One request per press. Positions may vary by vehicle.",
            options, 3, 1, command, &slot);
        if (!slot.item) return KEROSENE_ERROR;
    }
    if (!api->add_action(c, page, "Log Window Marker",
        "Mark what you see in ViceHook.log. Glass readings do not confirm window position.", mark, nullptr))
        return KEROSENE_ERROR;
    return api->register_tick(c, tick, nullptr);
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown() {
    player = {};
    shown = {};
    refresh = 0;
    followUp = {};
    api = nullptr;
}
}
