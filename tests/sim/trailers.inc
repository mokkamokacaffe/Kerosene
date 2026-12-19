// Simulated hitch and panels. These are menu and targeting checks, not claims about a real model's layout.
namespace trailerTest {
static std::map<uint64_t, uint64_t> parent;
static float angle = 0.f;
static int writes = 0, retries = 0;
static int hooks = 0, unhooks = 0;
static bool direct = false;
static bool stuck = false, reject = false, refuseFit = false;
static uint64_t lastDoor = 0, repaired = 0, fixedTire = 0;

bool native(const std::string& n) {
    const auto& c = g_cells;
    if (n == "GET_VEHICLE_TRAILER_VEHICLE") {
        if (c.size() == 3 && c[0] == g_playerVeh && attached) {
            auto* out = reinterpret_cast<Vehicle*>(c[2]);
            out->a = attached;
            out->b = 0xBEEF;
            g_ret[0] = 1;
        }
    } else if (n == "ATTACH_VEHICLE_TO_TRAILER") {
        if (c.size() == 5 && c[0] == g_playerVeh && !attached) { ++hooks; attached = c[2]; }
    } else if (n == "DETACH_ENTITY") {
        if (c.size() == 4 && c[0] == attached) { ++unhooks; attached = 0; }
    } else if (n == "_0x668E1BDBC2DA5019") g_ret[0] = c[2] == 1 || c[2] == 3 || c[2] == 5;
    else if (n == "_0x1CCF9BB8A9653CFA") g_ret[0] = c[2] == 3;
    else if (n == "_0x098A5D55219FEBD4") {
        const float a = c[2] == 5 ? NAN : angle;
        memcpy(g_ret, &a, sizeof(a));
    } else if (n == "SET_VEHICLE_DOOR_OPEN" || n == "SET_VEHICLE_DOOR_SHUT") {
        ++writes;
        lastDoor = c[0];
        if (!stuck && c[2] == 1) angle = n == "SET_VEHICLE_DOOR_OPEN" ? 1.f : 0.f;
    } else if (n == "SET_VEHICLE_FIXED") repaired = c[0];
    else if (n == "SET_VEHICLE_TYRE_FIXED") fixedTire = c[0];
    else if (n == "ATTACH_ENTITY_TO_ENTITY") {
        if (!reject) parent[c[0]] = c[2];
    } else if (n == "IS_ENTITY_ATTACHED_TO_ENTITY") {
        g_ret[0] = c[0] == attached ? direct && c[2] == g_playerVeh : parent[c[0]] == c[2];
    }
    else if (n == "_0xF8D9720AB9633C40" && refuseFit) return true;
    else return false;
    return true;
}

static int run() {
    active = true;
    Ent player;
    player.model = PLAYER_KEY;
    W[PLAYER] = player;
    g_pedOk.insert(PLAYER_KEY);
    for (const char* model : {"hauler", "baletrailer", "trailerbox"}) g_vehKeys.insert(mkey(model));
    for (const char* model : {"prop_am_haybale_01a", "prop_am_rub_rubble_01a", "prop_am_sandbag_01b"})
        g_objKeys.insert(mkey(model));
    simGetPadState() = reinterpret_cast<FARPROC>(&simGetPadStateFn);
    const uint32_t rims = 0x975AC445, brakes = 0x3A25339A, cargo = 0xD450D996;
    const uint32_t rim = 0x8E878567, brake = 0xCC77E5BB, load = 0x3FBCCE02;
    g_simShop = true;
    vmods::simReset(true, 0x1234);
    vmods::simSlot(rims, {rim});
    vmods::simSlot(brakes, {brake});
    vmods::simSlot(cargo, {load});
    g_simItemSlot = {{rim, rims}, {brake, brakes}, {load, cargo}};
    vmods::simHooks([](uint64_t, uint32_t) { ++retries; }, nullptr);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    tap(VK_F7); frames(8);
    auto press = [](const char* label) {
        if (!selectRow(label, 35)) return false;
        tap(VK_RETURN); frames(4); return true;
    };
    auto back = [] { tap(VK_BACK); frames(3); };
    auto empty = [&] {
        const bool result = press("Trailer Management") && selectRow("No trailer selected", 4);
        back();
        return result;
    };
    CHECK(press("Vehicle") && empty(), "trailer: no target on foot");
    const uint64_t cab = g_playerVeh = newEnt(1, mkey("hauler"), 100, 200, 30, 0);
    const uint64_t bed = newEnt(1, mkey("baletrailer"), 100, 195, 30, 0);
    const uint64_t box = newEnt(1, mkey("trailerbox"), 100, 190, 30, 0);
    const uint64_t other = newEnt(2, mkey("prop_am_haybale_01a"), 100, 192, 30, 0);
    g_simSeat = true;
    attached = other;
    CHECK(empty(), "trailer: reject an object");
    attached = cab;
    CHECK(empty(), "trailer: reject the cab itself");
    attached = bed;
    g_simRiderSeat = 0;
    CHECK(empty(), "trailer: reject a passenger");
    g_simRiderSeat = -1;
    attached = 0;
    W[bed].pop = 7;
    W[box].y = 210;
    CHECK(press("Trailer Management") && !selectRow("Attach Trailer", 5), "trailer: skip mission trailer and the one ahead");
    W[bed].pop = 5;
    CHECK(press("Find Trailer") && selectRow("Attach Trailer", 5), "trailer: find the parked, aligned road trailer");
    g_simCarSpeed = 3.f;
    CHECK(press("Attach Trailer") && !hooks && !attached, "trailer: recheck speed at activation");
    g_simCarSpeed = 0.f;
    CHECK(press("Attach Trailer") && hooks == 1 && attached == bed, "trailer: hitch to the selected model");
    frames(45);
    CHECK(press("Detach Trailer") && !unhooks && attached == bed, "trailer: no generic detach on an unconfirmed parent");
    direct = true;
    g_simCarSpeed = 4.f;
    CHECK(press("Detach Trailer") && !unhooks && attached == bed, "trailer: cannot unhitch in motion");
    g_simCarSpeed = 0.f;
    CHECK(press("Detach Trailer") && unhooks == 1 && !attached, "trailer: release a confirmed direct attachment");
    frames(45);
    CHECK(selectRow("No trailer selected", 5), "trailer: clear selection after detaching");
    back();
    attached = bed;
    CHECK(press("Trailer Management") && selectRow("Wheels & Tires", 10), "trailer: hitched vehicle");
    shot("trailers");
    CHECK(press("Repair Trailer") && repaired == bed, "trailer: repair only the trailer");
    CHECK(press("Wheels & Tires") && press("Fix Trailer Tires") && fixedTire == bed, "trailer: repair tires");
    CHECK(press("Rims") && press("Rim Truck 5") && g_simFitted[bed][rims] == rim, "trailer: fit a listed rim");
    back(); back();
    CHECK(press("Performance") && press("Brakes") && press("Brake Preset 12") && g_simFitted[bed][brakes] == brake,
          "trailer: performance uses the trailer's parts");
    back(); back();
    CHECK(press("Doors") && selectRow("Slot 1", 6) && !selectRow("Slot 3", 4) && !selectRow("Slot 5", 4),
          "trailer: omit absent, damaged and invalid-angle panels");
    selectRow("Slot 1", 6); tap(VK_RIGHT); frames(15);
    CHECK(angle == 1.f && lastDoor == bed && writes == 1, "trailer: open one door");
    shot("trailer_doors");
    tap(VK_RIGHT); frames(15);
    CHECK(angle == 0.f && writes == 2, "trailer: force closed");
    stuck = true;
    tap(VK_LEFT); frames(300);
    CHECK(writes == 5, "trailer: stop after three unsuccessful attempts (%d writes)", writes);
    stuck = false;
    selectRow("Slot 1", 6); tap(VK_RIGHT); frames(12);
    CHECK(press("Release All"), "trailer: release door control");
    const int before = writes;
    angle = 0; frames(95);
    CHECK(angle == 0 && writes == before, "trailer: no more corrections");
    back();
    CHECK(press("Cargo") && press("Cargo Parts") && press("Cargo 34") && g_simFitted[bed][cargo] == load,
          "trailer: the real Cargo slot");
    back();
    auto objects = [&](uint64_t key) {
        int count = 0;
        for (auto& [i, e] : W) if (i != other && e.kind == 2 && !e.deleted && (!key || e.model == key)) ++count;
        return count;
    };
    auto apply = [&] { const bool ok = press("Apply Load"); frames(55); return ok; };
    CHECK(selectRow("Quantity", 12), "trailer: an open bed supports visual loads");
    tap(VK_RIGHT); frames(4);
    CHECK(apply() && objects(mkey("prop_am_haybale_01a")) == 2, "trailer: two bales on the bed");
    shot("trailer_cargo");
    CHECK(parent.size() == 2 && parent.begin()->second == bed && !W[parent.begin()->first].collision,
          "trailer: visual cargo attached without collision");
    selectRow("Visual Load", 12); tap(VK_RIGHT); frames(4);
    CHECK(apply() && objects(mkey("prop_am_rub_rubble_01a")) == 2 && objects(0) == 2, "trailer: replace, do not pile up");
    reject = true;
    CHECK(apply() && objects(mkey("prop_am_rub_rubble_01a")) == 2 && objects(0) == 2,
          "trailer: failed replacement preserves the old load");
    reject = false;
    CHECK(press("Empty Bed") && objects(0) == 0 && alive(other) && g_simFitted[bed][cargo] == load,
          "trailer: leave ambient objects and real cargo alone");
    CHECK(press("Cargo Parts") && press("Empty Cargo Slot") && !g_simFitted[bed][cargo], "trailer: empty real cargo separately");
    back();
    reject = true;
    CHECK(apply() && objects(0) == 0, "trailer: failed attachment cleaned up");
    reject = false;
    selectRow("Visual Load", 12); tap(VK_RIGHT); frames(4);
    CHECK(apply() && objects(mkey("prop_am_sandbag_01b")) == 2, "trailer: sandbag props");
    back();
    CHECK(press("Save Trailer Configuration"), "trailer: save the current model's listed parts and load");
    CHECK(press("Cargo") && press("Empty Bed") && objects(0) == 0, "trailer: empty the saved load");
    back();
    g_simFitted[bed][rims] = 0;
    CHECK(press("Load Trailer Configuration"), "trailer: restore configuration through the same hitch");
    frames(55);
    CHECK(objects(mkey("prop_am_sandbag_01b")) == 2 && g_simFitted[bed][rims] == rim,
          "trailer: matching parts and visual layout restored");
    CHECK(press("Cargo"), "trailer: revisit cargo");
    attached = box; frames(18);
    CHECK(objects(0) == 0 && alive(other) && selectRow("No trailer selected", 5), "trailer: changing hitches clears the old page and load");
    back(); back();
    CHECK(press("Trailer Management") && press("Cargo") && !selectRow("Visual Load", 5), "trailer: no visual loads on a closed model");
    back();
    CHECK(!selectRow("Load Trailer Configuration", 14), "trailer: saved configuration is scoped to the exact model");
    refuseFit = true;
    CHECK(press("Wheels & Tires") && press("Rims") && press("Rim Truck 5"), "trailer: refused part");
    attached = 0; frames(60);
    CHECK(retries == 0 && !g_simFitted[box][rims], "trailer: no deferred fit after detach");
    back(); back(); back();
    attached = bed;
    CHECK(press("Trailer Management") && press("Cargo"), "trailer: return to the first trailer");
    detachOnSpawn = true;
    CHECK(apply() && !attached && objects(0) == 0 && alive(other), "trailer: detach during a worker yield leaves no orphan");
    CHECK(g_simFitted[cab].empty() && alive(cab) && alive(bed) && alive(box), "trailer: no cab fits or deleted vehicles");
    // As in the Spawn by Hash scenario, the existing Mod Shop deliberately adds a trailing false.
    int fits = 0;
    bool fitArgs = true;
    for (const auto& call : g_calls) if (call.name == "_0xF8D9720AB9633C40") {
        ++fits;
        fitArgs &= call.cells.size() == 4 && call.cells[3] == 0 && (call.cells[0] == bed || call.cells[0] == box);
    }
    CHECK(fits == 5 && fitArgs, "trailer: Mod Shop fit uses the existing vehicle, item, false convention");
    for (auto& [name, pe] : g_argMismatch) {
        if (name == "_0xF8D9720AB9633C40" && pe.first == 4 && pe.second == 3) continue;
        CHECK(false, "trailer: %s pushed %d cells, expected %d", name.c_str(), pe.first, pe.second);
    }
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
}  // namespace trailerTest
