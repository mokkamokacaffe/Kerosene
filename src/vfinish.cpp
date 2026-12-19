// Trains & Railway > Carriage Management. The regular Mod Shop always works
// on the occupied vehicle. These rows bind a specific set of carriage handles
// at page entry and recheck the set, each kit and each part before fitting.
#include "kerosene.h"

namespace vfinish {
namespace {
constexpr uint64_t kFit = 0xF8D9720AB9633C40ull;  // vehcustom.cpp: vehicle, item, false

// data/vehicle_parts.txt and the secondary paint alternative in vehcustom.cpp.
struct Slot { uint32_t hash; const char* name; bool colour = false; };
constexpr Slot kFinish[] = {
    {0xFDB508CBu, "Primary Colour", true}, {0x96853611u, "Secondary Colour", true},
    {0x32A87BF6u, "Secondary Colour (Alternate)", true}, {0x805D8F10u, "Livery"},
    {0x46268FEEu, "Livery Layer 2"}, {0xAC89920Du, "Interior Props"}
};
constexpr Slot kWheels[] = {
    {0x70CC453Cu, "Wheel Size"}, {0x011A656Du, "Wheel Size (Front)"}, {0xF58F0E57u, "Wheel Size (Rear)"},
    {0xAFF34718u, "Wheel Width"}, {0x5B3D6626u, "Wheel Width (Front)"}, {0x3E67C803u, "Wheel Width (Rear)"},
    {0x892F1B11u, "Tire Tread"}
};

struct Scope {
    Vehicle ride;
    std::vector<Vehicle> cars;
    bool current() const {
        return ride.valid() && ride == vseats::currentRail() && !cars.empty() && cars == railway::targets();
    }
};
struct Target { Vehicle car; uint64_t model; uint32_t previous; };
struct Check {
    Vehicle ride;
    std::vector<Target> sent;
    uint32_t slot = 0, item = 0;
    double at = 0;
};
int g_paint = -1, g_wheels = -1, g_parts = -1;
Scope g_scope;
Slot g_slot{};
Check g_check;

bool slotsOf(Vehicle car, vmods::Info& info, std::vector<uint32_t>& slots) {
    return railway::train(car) && vmods::inspect(car, &info) && info.ecs && vmods::slotList(info, &slots);
}

bool listParts(Vehicle car, uint32_t slot, std::vector<uint32_t>& parts) {
    vmods::Info info;
    std::vector<uint32_t> slots;
    return slotsOf(car, info, slots) && std::find(slots.begin(), slots.end(), slot) != slots.end() &&
           vmods::slotParts(info, slot, &parts);
}

void apply(const Scope& scope, uint32_t slot, uint32_t item, const std::vector<Target>& eligible, bool copy) {
    if (!g_check.sent.empty()) return util::notify("Wait for the carriage check");
    if (!scope.current() || !game::nativeOk(kFit) || !item || vshop::slotOf(item) != slot ||
        (copy && vshop::readSlot(scope.ride, slot) != item))
        return util::notify("Train or part changed. Reopen the parts list.");

    Check check{scope.ride, {}, slot, item, util::now() + 1.0};
    for (const Target& t : eligible) {
        std::vector<uint32_t> parts;
        if (t.previous == item || !listParts(t.car, slot, parts) || game::modelOf(t.car) != t.model ||
            std::find(parts.begin(), parts.end(), item) == parts.end() || vshop::readSlot(t.car, slot) != t.previous)
            continue;
        // A rejected fit must leave the previous part alone. Never remove
        // first and never follow a refusal with the shop's unrestricted add.
        vh::invoke<void>(kFit, t.car, uint64_t(item), uint64_t(0));
        check.sent.push_back(t);
    }
    if (check.sent.empty()) return util::notify("No compatible changes");
    g_check = std::move(check);
}

std::string partName(const Slot& slot, uint32_t item) {
    std::string name = vshop::partName(item);
    uint8_t r, g, b;
    if (slot.colour && vmods::itemColour(item, &r, &g, &b))
        name += util::fmt(" #%02X%02X%02X", unsigned(r), unsigned(g), unsigned(b));
    return name;
}

void buildParts(ui::Menu& m) {
    const Slot slot = g_slot;
    if (!slot.hash || !g_scope.current()) {
        m.info("Train changed", "Select the carriage again.");
        return;
    }
    m.title = i18n::tr(slot.name);
    const auto scope = std::make_shared<const Scope>(g_scope);
    // Preserve kit order. A mixed consist can offer different choices per
    // carriage, so each item has its own set of compatible targets.
    std::map<uint32_t, std::vector<Target>> offers;
    std::vector<uint32_t> order;
    for (Vehicle car : scope->cars) {
        std::vector<uint32_t> parts;
        if (!listParts(car, slot.hash, parts)) continue;
        const int64_t previous = vshop::readSlot(car, slot.hash);
        if (previous < 0) continue;
        const Target t{car, game::modelOf(car), uint32_t(previous)};
        for (uint32_t item : parts) {
            if (!item) continue;
            auto& targets = offers[item];
            if (targets.empty()) order.push_back(item);
            if (targets.empty() || targets.back().car != car) targets.push_back(t);
        }
    }
    if (order.empty()) {
        m.info("No compatible parts", "The selected carriages do not list any readable parts in this slot.");
        return;
    }

    const int64_t source = vshop::readSlot(scope->ride, slot.hash);
    if (source > 0 && offers.count(uint32_t(source))) {
        const uint32_t item = uint32_t(source);
        const auto& targets = offers.at(item);
        if (std::any_of(targets.begin(), targets.end(), [item](const Target& t) { return t.previous != item; }))
            m.action("Copy From Your Carriage", "Match this part on the compatible carriages in your selection.",
                     [=] { apply(*scope, slot.hash, item, targets, true); })
                .val([name = partName(slot, item)] { return name; });
    }
    for (uint32_t item : order) {
        const auto& targets = offers.at(item);
        const bool fitted = std::all_of(targets.begin(), targets.end(), [item](const Target& t) { return t.previous == item; });
        const std::string value = fitted ? i18n::tr("Fitted") : scope->cars.size() > 1 ?
            util::fmt("%zu / %zu", targets.size(), scope->cars.size()) : std::string();
        m.action(partName(slot, item), "Fit once. The count shows how many carriages accept this part.",
                 [=] { apply(*scope, slot.hash, item, targets, false); })
            .val([value] { return value; });
    }
}

template <size_t N>
void buildSlots(ui::Menu& m, const Slot (&catalog)[N]) {
    const Scope scope{vseats::currentRail(), railway::targets()};
    if (!scope.ride.valid() || scope.cars.empty()) {
        m.info("Get in a train", "Select the carriage under Carriage Management.");
        return;
    }
    std::set<uint32_t> available;
    if (game::nativeOk(kFit) && game::nativeOk(0xAC7E989CA0303B7Aull)) {
        for (Vehicle car : scope.cars) {
            vmods::Info info;
            std::vector<uint32_t> slots;
            if (slotsOf(car, info, slots)) available.insert(slots.begin(), slots.end());
        }
    }
    for (const Slot slot : catalog) {
        if (!available.count(slot.hash)) continue;
        m.link(slot.name, g_parts, "Choose a part listed for the selected carriages.",
               [scope, slot] { g_scope = scope; g_slot = slot; });
    }
    if (m.items.empty())
        m.info("No compatible slots", "No matching slots or the mod kit reader is unavailable on this build.");
}
}  // namespace

int build() {
    if (g_paint >= 0) return g_paint;
    g_paint = ui::create("Paint & Appearance", "rail_paint");
    g_wheels = ui::create("Wheels & Tires", "rail_wheels");
    g_parts = ui::create("Carriage Parts", "rail_parts");
    for (int id : {g_paint, g_wheels, g_parts}) {
        ui::get(id).remember = false;
        ui::get(id).noSearch = true;
    }
    ui::get(g_paint).rebuild = [](ui::Menu& m) { buildSlots(m, kFinish); };
    ui::get(g_wheels).rebuild = [](ui::Menu& m) { buildSlots(m, kWheels); };
    ui::get(g_parts).rebuild = buildParts;
    return g_paint;
}

int wheelsMenu() { build(); return g_wheels; }

void tick() {
    if (g_check.sent.empty() || util::now() < g_check.at) return;
    const Check p = std::move(g_check);
    g_check = {};
    if (p.ride != vseats::currentRail()) return util::notify("Train changed before readback");
    const auto cars = railway::carriages();
    size_t confirmed = 0;
    for (const Target& t : p.sent) {
        const auto found = std::find(cars.begin(), cars.end(), t.car);
        if (found == cars.end() || !railway::train(t.car) || game::modelOf(t.car) != t.model) {
            util::log("carriage finish: carriage changed before readback slot=%08X requested=%08X", p.slot, p.item);
            continue;
        }
        const int64_t got = vshop::readSlot(t.car, p.slot);
        if (got == p.item) ++confirmed;
        util::log("carriage finish: car=%zu slot=%08X requested=%08X read=%lld",
                  size_t(found - cars.begin()) + 1, p.slot, p.item, (long long)got);
    }
    util::notify(i18n::tr("Carriage parts confirmed: %zu of %zu").c_str(), confirmed, p.sent.size());
    if (ui::currentMenu() == g_parts) ui::refresh();
}

void reset() {
    g_check = {};
    g_scope = {};
    g_slot = {};
}
}  // namespace vfinish
