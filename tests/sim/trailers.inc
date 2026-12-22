// Simulated hitch and panels. These are menu and targeting checks, not claims about a real model's layout.
namespace vseats {
WORD roadPad(WORD, WORD, WORD, double, bool, bool, WORD&, WORD&);
void reset();
}
namespace trailers { void rememberSpawn(const Vehicle&, uint64_t); }
namespace trailerTest {
static std::map<uint64_t, uint64_t> parent;
static float angle = 0.f;
static int writes = 0, retries = 0;
static int hooks = 0, unhooks = 0;
static bool direct = false;
static bool refuseHook = false;
static std::map<uint64_t, bool> protectedBody, protectedTires;
static bool emptyNearby = false;
static uint64_t rolling = 0;
static uint64_t otherTow = 0, takenTrailer = 0;
static bool stuck = false, reject = false, refuseFit = false;
static uint64_t lastDoor = 0, repaired = 0, fixedTire = 0;
static bool puncture = false, refuseStock = false;
static uint64_t refuseDelete = 0, releasedProp = 0;
static int poolReads = 0;
static bool unavailable = false;
static uint64_t rayOnly = 0, lateObject = 0;
static int probes = 0, initialReads = 0;
static bool ignoredPlayer = true;
static std::map<uint64_t, NativeWatcher> watchers;

static int worldObjects(int kind, Entity* out, int cap) {
    if (kind != VH_WORLD_OBJECTS && kind != VH_WORLD_VEHICLES) return -1;
    if (kind == VH_WORLD_OBJECTS) ++poolReads;
    if (unavailable) return -1;
    int n = 0;
    for (const auto& [id, e] : W) {
        if (id == rayOnly || (id == lateObject && poolReads == initialReads + 1)) continue;
        if (e.kind != (kind == VH_WORLD_OBJECTS ? 2 : 1) || e.deleted) continue;
        if (out && n < cap) out[n] = Entity{id, 0xBEEF};
        ++n;
    }
    return n;  // ViceHook returns the full count even if the output buffer was smaller.
}

static BOOL watchNative(uint64_t id, NativeWatcher fn) {
    if (!fn || !nativeExists(id)) return FALSE;
    watchers[id] = fn;
    return TRUE;
}

bool native(const std::string& n) {
    const auto& c = g_cells;
    if (rayOnly && n == "START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") {
        ++probes;
        ignoredPlayer &= c.size() == 8 && c[5] == PLAYER;
        g_ret[0] = 7;
        return true;
    }
    if (rayOnly && n == "GET_SHAPE_TEST_RESULT" && c.size() == 6 && c[0] == 7) {
        *reinterpret_cast<uint64_t*>(c[1]) = 1;
        auto* entity = reinterpret_cast<uint64_t*>(c[4]);
        entity[0] = probes % 5 == 4 ? rayOnly : 0;
        entity[1] = 0xBEEF;
        g_ret[0] = 2;
        return true;
    }
    if (refuseDelete && (n == "DELETE_ENTITY" || n == "SET_ENTITY_AS_NO_LONGER_NEEDED") &&
        c[0] && *reinterpret_cast<const uint64_t*>(c[0]) == refuseDelete) {
        if (n == "SET_ENTITY_AS_NO_LONGER_NEEDED") releasedProp = refuseDelete;
        return true;
    }
    if (n == "GET_PED_NEARBY_VEHICLES" && emptyNearby) {
        // A valid managed array with a count of zero, as when the detached trailer
        // no longer appears in the nearby list but the entity is still live.
        static uint64_t emptyArray[6] = {0x7FFB10294750ull};
        *reinterpret_cast<uint64_t*>(c[2]) = reinterpret_cast<uint64_t>(emptyArray);
    } else if (n == "GET_ENTITY_SPEED" && rolling && c[0] == rolling) {
        const float speed = 1.f;
        memcpy(g_ret, &speed, sizeof(speed));
    } else if (n == "GET_VEHICLE_TRAILER_VEHICLE") {
        if (c.size() == 3 && ((c[0] == g_playerVeh && attached) || (otherTow && c[0] == otherTow))) {
            auto* out = reinterpret_cast<Vehicle*>(c[2]);
            out->a = c[0] == otherTow ? takenTrailer : attached;
            out->b = 0xBEEF;
            g_ret[0] = 1;
        }
    } else if (n == "ATTACH_VEHICLE_TO_TRAILER") {
        if (c.size() == 5 && c[0] == g_playerVeh && !attached) {
            ++hooks;
            if (!refuseHook) attached = c[2];
        }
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
    else if (n == "IS_VEHICLE_TYRE_BURST") g_ret[0] = c[0] == attached && c[2] == 0 && puncture;
    else if (n == "SET_VEHICLE_TYRE_FIXED") {
        fixedTire = c[0];
        if (c[0] == attached && c[2] == 0) puncture = false;
    }
    else if (n == "GET_ENTITY_CAN_BE_DAMAGED" || n == "SET_ENTITY_CAN_BE_DAMAGED") {
        if (n == "GET_ENTITY_CAN_BE_DAMAGED") g_ret[0] = !protectedBody[c[0]];
        else if (c.size() == 3) protectedBody[c[0]] = !c[2];
    } else if (n == "GET_VEHICLE_TYRES_CAN_BURST" || n == "SET_VEHICLE_TYRES_CAN_BURST") {
        if (n == "GET_VEHICLE_TYRES_CAN_BURST") g_ret[0] = !protectedTires[c[0]];
        else if (c.size() == 3) protectedTires[c[0]] = !c[2];
    } else if (n == "ATTACH_ENTITY_TO_ENTITY") {
        if (!reject) parent[c[0]] = c[2];
    } else if (n == "IS_ENTITY_AN_OBJECT") {
        g_ret[0] = alive(c[0]) && W.at(c[0]).kind == 2;
    } else if (n == "GET_ENTITY_ATTACHED_TO" || n == "IS_ENTITY_ATTACHED" || n == "IS_ENTITY_ATTACHED_TO_ENTITY") {
        const auto it = parent.find(c[0]);
        const uint64_t carrier = c[0] == attached && direct ? g_playerVeh : it != parent.end() ? it->second : 0;
        if (n == "GET_ENTITY_ATTACHED_TO") retEnt(carrier);
        else g_ret[0] = carrier && (n == "IS_ENTITY_ATTACHED" || carrier == c[2]);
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
    for (const char* model : {"hauler", "baletrailer", "trailerbox", "dorado", "quadtrailer", "metrotrain2", "freightgrain"})
        g_vehKeys.insert(mkey(model));
    for (const char* model : {"prop_am_haybale_01a", "prop_am_rub_rubble_01a", "prop_am_sandbag_01b"}) {
        g_objKeys.insert(mkey(model));
        g_simDims[mkey(model)] = {{-.3f,-.3f,0.f},{.3f,.3f,.55f}};
    }
    g_simDims[mkey("baletrailer")] = {{-1.f,-3.f,-.7f},{1.f,3.f,.4f}};
    simGetPadState() = reinterpret_cast<FARPROC>(&simGetPadStateFn);
    const uint32_t rims = 0x975AC445, brakes = 0x3A25339A, cargo = 0xD450D996;
    const uint32_t rim = 0x8E878567, brake = 0xCC77E5BB, load = 0x3FBCCE02;
    g_simShop = true;
    vmods::simReset(true, 0x1234);
    vmods::simSlot(rims, {rim});
    vmods::simSlot(brakes, {brake});
    vmods::simSlot(cargo, {load});
    vmods::simSlot(0x8C570222, {});  // Police & Emergency
    vmods::simSlot(0x18824E6B, {});  // Advanced
    // The model has no Wheel Size slot. Only the game's wider catalog has this option.
    static constexpr uint32_t sizeSlot = 0x70CC453C, oversized = 0x069513B4;
    static constexpr uint32_t originalRim = 0x7AA9E314, originalTire = 0x3597EFBE, tires = 0x90C4FF07;
    // The Quad Trailer's real kit has these two items. Simulate the game
    // assigning them slots outside the user-facing Wheels & Tires group.
    static constexpr uint32_t wheelCmd = 0x94B4B4BC, tireCmd = 0x94DD81F3;
    static constexpr uint32_t stockRimSlot = 0x369585AA, stockTireSlot = 0x2C29EA96;
    static constexpr uint32_t wheelStyle = 0xE04DB9F2, tireStyle = 0x312FCC96;
    static uint64_t stockVehicle = 0;
    static int oversizedAdds = 0;
    vmods::simCatalogItem(oversized, sizeSlot);
    g_simItemSlot = {{rim, rims}, {brake, brakes}, {load, cargo}, {oversized, sizeSlot},
                     {originalRim, rims}, {originalTire, tires}, {wheelCmd, stockRimSlot}, {tireCmd, stockTireSlot},
                     {wheelStyle, stockRimSlot}, {tireStyle, stockTireSlot}};
    vmods::simHooks([](uint64_t vehicle, uint32_t item) {
        if (item == wheelCmd || item == tireCmd) {
            if (refuseStock) return;
        } else if (item == oversized) ++oversizedAdds;
        else if (item != originalRim && item != originalTire && item != 0x8E878567) { ++retries; return; }
        g_simFitted[vehicle][g_simItemSlot.at(item)] = item;
    }, [](uint64_t vehicle) {
        // The tire is present only in the full fitted list, not in the mod slot.
        if (stockVehicle && vehicle == stockVehicle) return std::vector<uint32_t>{originalTire};
        return std::vector<uint32_t>{};
    });
    simVhExports()["unloadHandlerRegister"] = reinterpret_cast<FARPROC>(&simUnloadRegister);
    simVhExports()["worldGetAll"] = reinterpret_cast<FARPROC>(&worldObjects);
    simVhExports()["nativeWatch"] = reinterpret_cast<FARPROC>(&watchNative);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    const char* layer = getenv("KEROSENE_SIM_LAYER");
    const int menuKey = layer && !strcmp(layer, "larp") ? VK_F4 : VK_F7;
    tap(menuKey); frames(8);
    auto press = [](const char* label) {
        if (!selectRow(label, 64)) return false; // 43 wheel slots plus the controls, including wraparound
        tap(VK_RETURN); frames(4); return true;
    };
    auto back = [] { tap(VK_BACK); frames(3); };
    auto hasRow = [](const char* label) {
        const auto rows = ui::testRowLabels();
        return std::find(rows.begin(), rows.end(), label) != rows.end();
    };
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
    // Reproduce the road coupling used in the player report, then return to the cargo fixture.
    W[cab].model = mkey("dorado");
    W[bed].model = mkey("quadtrailer");
    W[bed].pop = 7;
    W[box].y = 210;
    CHECK(press("Trailer Management") && press("Attach Trailer") && !hooks && !attached,
          "trailer: attach is visible but skips a mission trailer and the one ahead");
    CHECK(press("Select Trailer") && press("Nearby Trailers") && !hasRow("Quad Trailer"),
          "trailer: mission trailers are not offered for attachment");
    back();
    CHECK(press("Spawn Trailer") && hasRow("Quad Trailer") && hasRow("Bale Trailer") &&
          !hasRow("Metrotrain") && !hasRow("Freight Container") && !hasRow("Dorado"),
          "trailer: only road trailers appear, including farm trailers from Industrial & Utility");
    W[bed].pop = 5;
    g_simCarSpeed = 3.f;
    CHECK(press("Quad Trailer") && !countCalls("<spawnVehicle>"), "trailer: cannot spawn while rolling");
    back(); back();
    CHECK(press("Attach Trailer") && !hooks && !attached, "trailer: recheck speed at activation");
    g_simCarSpeed = 0.f;
    CHECK(press("Attach Trailer") && hooks == 1 && attached == bed, "trailer: rescan and hitch to the aligned model");
    frames(55);
    g_simInCar = true;
    // Observe the guard output that reaches the game, including the entire hold and release.
    auto rightFrames = [](int n) {
        int passed = 0;
        while (n-- > 0) {
            frames(1);
            if (pads::g_simGuardPass & 8) ++passed;
        }
        return passed;
    };
    auto protectedHitch = [&] {
        return ui::testRowToggle(ui::currentMenu(), "Unhookable Trailer") == 1 &&
               protectedBody[bed] && protectedTires[bed] && !protectedBody[cab] && !protectedTires[cab];
    };
    protectedTires[bed] = true;  // Already protected by the game before the toggle.
    CHECK(press("Unhookable Trailer") && protectedHitch() && press("Unhookable Trailer") &&
          !protectedBody[bed] && protectedTires[bed], "trailer: switching off preserves previous puncture protection");
    protectedTires[bed] = false;
    CHECK(press("Unhookable Trailer") && protectedHitch(), "trailer: protect only the trailer body and tires");
    CHECK(press("Detach Trailer") && ui::isOpen() && !unhooks && attached == bed,
          "trailer: protected road hitch still permits a menu release without generic detach");
    g_simCarSpeed = 2.f;
    const int moving = rightFrames(12);
    g_simCarSpeed = 0.f;
    CHECK(!moving && !rightFrames(60) && ui::isOpen() && ui::testSelectedLabel() == "Detach Trailer",
          "trailer: moving cancels the request and leaves the menu on detach");
    CHECK(press("Detach Trailer") && ui::isOpen() && !rightFrames(15), "trailer: wait for menu input to clear");
    const int releaseFrames = rightFrames(36);
    CHECK(releaseFrames >= 5 && releaseFrames <= 7 && !unhooks && !rightFrames(50) &&
          ui::isOpen() && ui::testSelectedLabel() == "Detach Trailer",
          "trailer: a single brief release pulse leaves navigation unchanged (%d frames)", releaseFrames);
    CHECK(press("Detach Trailer") && ui::isOpen(), "trailer: a declined release allows another attempt");
    emptyNearby = true;
    for (int i = 0; i < 45 && attached; ++i)
        if (rightFrames(1)) attached = 0;  // the game accepted the native control
    CHECK(!attached && !rightFrames(50) && ui::isOpen() && selectRow("Attach Trailer", 5) &&
          !protectedBody[bed] && !protectedTires[bed], "trailer: release restores damage settings and offers attach");
    rolling = bed;
    CHECK(press("Attach Trailer") && hooks == 1 && !attached, "trailer: refuse a rolling former trailer");
    rolling = 0;
    W[bed].x = 104;
    CHECK(press("Attach Trailer") && hooks == 1 && !attached, "trailer: refuse a misaligned former trailer");
    W[bed].x = 100;
    W[bed].model = mkey("trailerbox");
    CHECK(press("Attach Trailer") && hooks == 1 && !attached, "trailer: reject a reused handle with a different model");
    W[bed].model = mkey("quadtrailer");
    emptyNearby = false;
    otherTow = box;
    takenTrailer = bed;
    CHECK(press("Attach Trailer") && hooks == 1 && !attached, "trailer: refuse a previous trailer taken by another tow vehicle");
    otherTow = takenTrailer = 0;
    emptyNearby = true;
    frames(18);
    CHECK(press("Attach Trailer") && hooks == 2 && attached == bed,
          "trailer: reconnect the same parked trailer even if the nearby list is empty");
    frames(50);
    CHECK(ui::isOpen() && selectRow("Detach Trailer", 8), "trailer: show attached controls after confirmation");
    attached = 0; frames(18);
    CHECK(ui::isOpen() && selectRow("Attach Trailer", 5), "trailer: detect a manual unhitch on the open page");
    g_simCarSpeed = 1.f;
    attached = bed; frames(18);  // game coupled it while reversing
    g_simCarSpeed = 0.f;
    CHECK(ui::isOpen() && selectRow("Detach Trailer", 8) && hooks == 2,
          "trailer: show an automatic pickup without requesting a second attachment");
    emptyNearby = false;
    CHECK(press("Unhookable Trailer") && protectedHitch(), "trailer: protect the new hitch");
    attached = 0; frames(10);
    attached = bed; frames(20);
    CHECK(hooks == 2 && protectedHitch(), "trailer: ignore a brief hitch query failure");
    g_simCarSpeed = 3.f;
    attached = 0; frames(60);
    CHECK(hooks == 2, "trailer: wait for the cab to stop before attempting an automatic reconnect");
    g_simCarSpeed = 0.f;
    frames(85);
    CHECK(hooks == 3 && attached == bed && protectedHitch(), "trailer: recover one accidental separation and keep protection");
    tap(menuKey); frames(35);
    g_simPadButtons = 8;
    const int earlyRight = rightFrames(20);
    for (int i = 0; i < 35 && attached; ++i)
        if (rightFrames(1)) attached = 0;  // The game accepted a deliberate hold.
    g_simPadButtons = 0;
    frames(240);
    CHECK(!earlyRight && !attached && hooks == 3 && !protectedBody[bed] && !protectedTires[bed],
          "trailer: hold right intentionally releases the protected hitch without reconnecting");
    attached = bed;
    tap(menuKey); frames(18);
    CHECK(press("Unhookable Trailer") && protectedHitch(), "trailer: protect again after manual pickup");
    refuseHook = true;
    attached = 0; frames(240);
    refuseHook = false;
    CHECK(!attached && hooks == 4 && !protectedBody[bed] && !protectedTires[bed],
          "trailer: one declined reconnect releases the guard without spamming the game");
    attached = bed; frames(18);
    CHECK(press("Unhookable Trailer") && protectedHitch(), "trailer: guard a specific trailer only");
    W[bed].x = 107;
    const auto previousPop = W[box].pop;
    W[box].pop = 5;
    W[box].y = 195;
    attached = 0; frames(13 * 60);  // Let the 12-second recovery window expire.
    CHECK(!attached && hooks == 4 && !protectedBody[bed] && !protectedTires[bed] && !protectedBody[box],
          "trailer: expire protection rather than substitute a different aligned trailer");
    W[box].y = 210;
    W[box].pop = previousPop;
    W[bed].x = 170;
    g_simGround = 29.f;
    g_simDims[mkey("dorado")] = {{-1.f, -2.5f, -1.f}, {1.f, 2.5f, 1.5f}};
    g_simDims[mkey("quadtrailer")] = {{-1.f, -2.f, -.7f}, {1.f, 2.f, 1.f}};
    CHECK(press("Select Trailer") && press("Spawn Trailer") && press("Quad Trailer"),
          "trailer: spawn behind a parked tow vehicle from Trailer Management");
    frames(90);
    uint64_t spawned = 0;
    for (const auto& [id, ent] : W)
        if (id != bed && ent.model == mkey("quadtrailer") && !ent.deleted) spawned = id;
    CHECK(spawned && countCalls("<spawnVehicle>") == 1 && W[spawned].y < W[cab].y &&
          !attached && g_playerVeh == cab && alive(cab) && alive(bed) && alive(box),
          "trailer: place exactly one behind the cab, preserving the driver and all existing vehicles");
    back();
    CHECK(press("Nearby Trailers") && hasRow("Quad Trailer"), "trailer: pick a spawned trailer from the nearby list");
    W[bed].x = 100;
    if (spawned) W[spawned].x = 120;
    CHECK(press("Quad Trailer") && !attached && hooks == 4,
          "trailer: refuse a stale selection without silently attaching a different aligned trailer");
    W[bed].x = 170;
    if (spawned) W[spawned].x = 100;
    CHECK(press("Rescan") && press("Quad Trailer") && spawned && attached == spawned && hooks == 5,
          "trailer: verify the exact parked model again on selection");
    frames(55);
    CHECK(hasRow("Detach Trailer") && press("Select Trailer") && press("Spawn Trailer") && press("Bale Trailer") &&
          attached == spawned && countCalls("<spawnVehicle>") == 1, "trailer: never replace an existing hitch");
    back(); back();
    attached = 0;
    if (spawned) W[spawned].x = 170;
    W[bed].x = 100;
    frames(18);
    back();
    // Reproduce the playtest with all four ordinary wheel slots empty at spawn.
    attached = bed;
    trailers::rememberSpawn(Vehicle{bed, 0xBEEF}, W[bed].model);
    CHECK(press("Trailer Management") && press("Design") && press("Wheels & Tires") &&
          press("Wheels") && press("Rim Truck 5") && press("Remove") && !g_simFitted[bed][rims],
          "trailer: remove a custom rim on the zero-stock Quad Trailer");
    back();
    const auto repairNote = g_notes.size();
    CHECK(press("Recover Wheels") && g_simFitted[bed][rims] == rim && g_simFitted[bed][stockTireSlot] == tireCmd &&
          !g_simFitted[bed][stockRimSlot], "trailer: recover the last rim and request the missing stock tire separately");
    frames(40);
    CHECK(notedSince("Recover Wheels: 2 of 2 part slots verified. Check wheels visually.", repairNote),
          "trailer: distinguish slot readback from visible wheel recovery");
    puncture = true;
    const auto burstNote = g_notes.size();
    CHECK(press("Fix Tires") && !puncture && notedSince("Trailer punctures repaired", burstNote) &&
          g_simFitted[bed][rims] == rim, "trailer: puncture repair succeeds without changing the fitted rim");
    const auto repeatNote = g_notes.size();
    CHECK(press("Fix Tires") && notedSince("No punctures detected", repeatNote),
          "trailer: repeating Fix Tires reports the healthy state");
    back();
    CHECK(press("Reset Trailer Configuration") && !g_simFitted[bed][rims] &&
          g_simFitted[bed][stockRimSlot] == wheelCmd && g_simFitted[bed][stockTireSlot] == tireCmd,
          "trailer: reset clears a custom rim and restores both ungrouped stock parts");
    frames(40);
    CHECK(press("Wheels & Tires") && press("Recover Wheels") && !g_simFitted[bed][rims],
          "trailer: a repair after reset cannot resurrect the discarded custom rim");
    CHECK(press("Wheels") && press("Rim Truck 5") && press("Remove"), "trailer: remove the rim before a stock reset");
    back(); back();
    g_simFitted[bed].clear();
    refuseStock = true;
    const auto failedNote = g_notes.size();
    CHECK(press("Reset Trailer Configuration"), "trailer: attempt a stock reset that the game rejects");
    frames(40);
    CHECK(notedSince("0 of 2 part slots verified", failedNote), "trailer: report rejected recovery commands");
    CHECK(press("Wheels & Tires") && press("Recover Wheels") && g_simFitted[bed][rims] == rim,
          "trailer: a refused reset preserves the last custom rim for recovery");
    frames(40);
    CHECK(press("Wheels") && press("Remove"), "trailer: remove the recovered rim before retrying reset");
    back(); back();
    refuseStock = false;
    CHECK(press("Reset Trailer Configuration") && g_simFitted[bed][stockRimSlot] == wheelCmd &&
          g_simFitted[bed][stockTireSlot] == tireCmd && g_simFitted[cab].empty(),
          "trailer: restore both stock parts when the custom rim was already removed");
    frames(40);
    // Live Quad Trailer: stock restore slots are occupied even when all the
    // ordinary wheel slots are empty. A declined command must leave its style intact.
    auto styles = [&] {
        g_simFitted[bed] = {{stockRimSlot, wheelStyle}, {stockTireSlot, tireStyle}};
        trailers::rememberSpawn(Vehicle{bed, 0xBEEF}, W[bed].model);
    };
    styles();
    CHECK(press("Wheels & Tires") && press("Recover Wheels") && g_simFitted[bed][stockRimSlot] == wheelStyle &&
          g_simFitted[bed][stockTireSlot] == tireStyle, "trailer: no changes to untouched factory styles");
    CHECK(press("Wheels") && press("Rim Truck 5") && press("Remove"), "trailer: remove a rim above occupied factory slots");
    back(); back();
    refuseStock = true;
    CHECK(press("Reset Trailer Configuration") && g_simFitted[bed][stockRimSlot] == wheelStyle &&
          g_simFitted[bed][stockTireSlot] == tireStyle, "trailer: rejected stock requests preserve both styles");
    frames(40);
    refuseStock = false;
    CHECK(press("Reset Trailer Configuration") && g_simFitted[bed][stockRimSlot] == wheelCmd &&
          g_simFitted[bed][stockTireSlot] == tireCmd && !g_simFitted[bed][rims],
          "trailer: reset requests both stock commands over the observed Quad styles");
    frames(40);
    styles();
    CHECK(press("Wheels & Tires") && press("Wheels") && press("Rim Truck 5") && press("Remove"),
          "trailer: reproduce the missing assembly before Recover Wheels");
    back();
    refuseStock = true;
    CHECK(press("Recover Wheels") && g_simFitted[bed][stockRimSlot] == wheelStyle &&
          g_simFitted[bed][stockTireSlot] == tireStyle && g_simFitted[bed][rims] == rim,
          "trailer: a custom rim alone does not mean the wheel assembly came back");
    frames(40);
    refuseStock = false;
    CHECK(press("Recover Wheels") && g_simFitted[bed][stockRimSlot] == wheelCmd &&
          g_simFitted[bed][stockTireSlot] == tireCmd && g_simFitted[bed][rims] == rim && g_simFitted[cab].empty(),
          "trailer: manual retry restores the stock assembly under the last custom rim");
    frames(40);
    g_simFitted[bed][stockTireSlot] = 0xFEEDBABE;
    back();
    CHECK(press("Reset Trailer Configuration") && g_simFitted[bed][stockTireSlot] == 0xFEEDBABE,
          "trailer: preserve an unknown item in a restoration slot");
    frames(40);
    back(); back();
    g_simFitted[bed].clear();
    W[cab].model = mkey("hauler");
    W[bed].model = mkey("baletrailer");
    g_simFitted[bed][rims] = originalRim;
    stockVehicle = bed;
    trailers::rememberSpawn(Vehicle{bed, 0xBEEF}, W[bed].model);
    stockVehicle = 0;
    g_simFitted[bed][rims] = 0;
    attached = bed;
    CHECK(press("Trailer Management") && ui::testRowToggle(ui::currentMenu(), "Unhookable Trailer") == 0,
          "trailer: another hitch starts unprotected");
    direct = true;
    CHECK(press("Unhookable Trailer") && protectedHitch(), "trailer: direct hitch protection");
    g_simCarSpeed = 4.f;
    CHECK(press("Detach Trailer") && !unhooks && attached == bed, "trailer: cannot unhitch in motion");
    g_simCarSpeed = 0.f;
    CHECK(press("Detach Trailer") && unhooks == 1 && !attached, "trailer: release a confirmed direct attachment");
    frames(45);
    CHECK(selectRow("No trailer selected", 5) && !protectedBody[bed] && !protectedTires[bed],
          "trailer: clear selection and protection after detaching a direct hitch");
    back();
    attached = bed;
    auto designOnly = [&] { return !hasRow("Performance") && !hasRow("Advanced") && !hasRow("Police & Emergency"); };
    CHECK(press("Trailer Management") && hasRow("Design") && hasRow("Doors") && hasRow("Cargo") &&
          !hasRow("Wheels & Tires") && !hasRow("Save Trailer Configuration") && designOnly(),
          "trailer: hitched vehicle keeps doors and cargo at the top level");
    shot("trailers");
    CHECK(press("Repair Trailer") && repaired == bed, "trailer: repair only the trailer");
    CHECK(press("Design") && hasRow("Wheels & Tires") && hasRow("Paint & Appearance") && hasRow("Body") &&
          hasRow("Plates") && hasRow("Save Trailer Configuration") && designOnly(),
          "trailer: design groups only the trailer customization options");
    CHECK(press("Wheels & Tires") && !hasRow("Wheel Size") && press("Fix Tires") && fixedTire == bed &&
          !g_simFitted[bed][rims] && press("Recover Wheels") &&
          g_simFitted[bed][rims] == originalRim && g_simFitted[bed][tires] == originalTire,
          "trailer: puncture repair leaves rims alone and recovery refits the original wheel parts");
    auto tireProtection = [&](bool on) {
        const char* setBurst = "SET_VEHICLE_TYRES_CAN_BURST";
        const int start = countCalls(setBurst);
        if (!press("Bulletproof Tires")) return false;
        frames(35);
        const auto* call = lastCall(setBurst);
        return countCalls(setBurst) > start && call && call->cells.size() == 3 && call->cells[0] == bed &&
               bool(call->cells[2]) == !on && ui::testRowToggle(ui::currentMenu(), "Bulletproof Tires") == int(on);
    };
    CHECK(tireProtection(true) && tireProtection(false), "trailer: bulletproof tires switch on and off on the bed");
    CHECK(press("Wheels") && !hasRow("Every Part in the Game") && press("Rim Truck 5") && g_simFitted[bed][rims] == rim,
          "trailer: fit a listed rim without enabling the wider catalog");
    back();
    CHECK(press("Show Every Slot") && hasRow("Wheel Size") && hasRow("Caliper Angle (Rear)") &&
          open("Wheel Size") && press("Every Part in the Game") && press("Wheel Size +13 in") &&
          oversizedAdds == 1 && g_simFitted[bed][sizeSlot] == oversized && g_simFitted[cab].empty(),
          "trailer: explicitly opt in to oversized wheels on an unlisted slot");
    back(); back(); back(); back();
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
    auto firstProp = [&]() -> uint64_t {
        for (const auto& [i, e] : W) if (i != other && e.kind == 2 && !e.deleted) return i;
        return 0;
    };
    CHECK(selectRow("Quantity", 12), "trailer: an open bed supports visual loads");
    tap(VK_RIGHT); frames(4);
    CHECK(apply() && objects(mkey("prop_am_haybale_01a")) == 2, "trailer: two bales on the bed");
    shot("trailer_cargo");
    CHECK(parent.size() == 2 && parent.begin()->second == bed && !W[parent.begin()->first].collision,
          "trailer: visual cargo attached without collision");
    {
        // A barrel rides on a bale. A loose bale at the same spot belongs to neither.
        const uint64_t bale = firstProp();
        const uint64_t barrel = newEnt(2, mkey("prop_am_barrel_plastic_01a"), 100, 195, 31, 0);
        parent[barrel] = bale;
        const Ent ambient = W.at(other);
        W.at(other).y = 195;
        W.at(other).z = 31;
        const auto parents = parent;
        const auto fitted = g_simFitted.at(bed);
        const double scanTime = g_simTime;
        CHECK(poolReads == 0 && watchers.empty(), "cargo: no background scan or watch before the user asks");
        CHECK(press("Inspect Cargo"), "cargo: inspect the hitched trailer");
        frames(30);
        const int report = ui::currentMenu();
        CHECK(poolReads && ui::testCurrentTitle() == "Cargo Report" &&
              ui::testRowValue(report, "Attached Objects") == "3" &&
              ui::testRowValue(report, "Nearby Objects") == "1",
              "cargo: two direct objects and a nested barrel are separate from a loose bale");
        const int reads = poolReads;
        frames(60);
        CHECK(reads == poolReads, "cargo: displaying the report does not repeat the object scan");
        back();
        unavailable = true;
        CHECK(press("Inspect Cargo"), "cargo: request a report without the pool API");
        frames(35);
        CHECK(hasRow("Scan Unavailable") && hasRow("Trailer Model") && !hasRow("Attached Objects"),
              "cargo: an unavailable pool never reports zero objects");
        unavailable = false;
        back();
        const Ent beforeNearby = W.at(PLAYER);
        W[PLAYER].x = 100; W[PLAYER].y = 200; W[PLAYER].z = 30;
        CHECK(press("Inspect Nearby Trailer") && press("trailerbox"), "cargo: inspect a second trailer without hitching it");
        frames(35);
        CHECK(ui::testRowValue(report, "Trailer Model") == "trailerbox" && attached == bed &&
              ui::testRowValue(report, "Attached Objects") == "0",
              "cargo: inspecting a nearby trailer preserves the original hitch and isolates its objects");
        back(); back();
        W[PLAYER] = beforeNearby;
        CHECK(press("Trace Prop Sets") && hasRow("Stop Prop Trace"), "cargo: start a passive trace");
        constexpr uint64_t query = 0x9FD7FC1A31D53290ull;
        const auto watch = watchers.find(query);
        CHECK(watch != watchers.end(), "cargo: watches the game's vehicle prop set query");
        if (watch != watchers.end()) {
            const uint64_t args[] = {bed, 0xBEEF, 0};
            const uint64_t result[] = {1234, 0xBEEF};
            const auto beforeWatch = g_calls.size();
            watch->second(query, args, 3, result);
            CHECK(g_calls.size() == beforeWatch, "cargo: native callback makes no game calls");
        }
        frames(30);
        CHECK(press("Stop Prop Trace") && hasRow("Trace Prop Sets"), "cargo: stop listening on request");
        auto logged = [](const char* wanted) {
            std::lock_guard<std::mutex> lock(g_logMutex);
            return std::any_of(g_logs.begin(), g_logs.end(), [wanted](const std::string& line) {
                return line.find(wanted) != std::string::npos;
            });
        };
        CHECK(logged("TRAILER CARGO #1 begin source=hitch") && logged("TRAILER PROPSET scan=1 vehicle=1 ") &&
              logged("TRAILER PROPSET run=1 GET vehicle=1 selector=0 ") && logged("END reason=manual get=1 "),
              "cargo: scan and trace log a common vehicle alias and the exact selector");
        CHECK(press("Trace Prop Sets") && hasRow("Stop Prop Trace"), "cargo: restart the trace");
        g_simTime += 91.0;
        frames(5);
        CHECK(hasRow("Trace Prop Sets") && logged("TRAILER PROPSET run=2 END reason=timeout get=0 "),
              "cargo: quiet trace stops at its deadline without reusing old samples");
        CHECK(!countCalls("_GET_VEHICLE_PROP_SET", scanTime) && !countCalls("_GET_ENTITIES_FROM_PROP_SET", scanTime) &&
              !countCalls("_ADD_PROP_SET_FOR_VEHICLE", scanTime) && !countCalls("_DELETE_PROP_SET", scanTime) &&
              !countCalls("_REQUEST_PROP_SET_2", scanTime) && !countCalls("_HAS_PROP_SET_LOADED_2", scanTime),
              "cargo: diagnostics never invoke unverified PROPSET natives");
        CHECK(alive(other) && alive(barrel) && objects(0) == 3 && parent == parents && g_simFitted.at(bed) == fitted &&
              !countCalls("ATTACH_ENTITY_TO_ENTITY", scanTime) && !countCalls("DETACH_ENTITY", scanTime) &&
              !countCalls("DELETE_ENTITY", scanTime), "cargo: inspection leaves objects, attachments and parts unchanged");
        W.at(other) = ambient;
        parent.erase(barrel);
        W.erase(barrel);
    }
    {
        // Loaded flatbed in Larp: two identical rolls, one pallet and one loose lookalike.
        const auto original = parent;
        const auto saved = W.at(other);
        const auto left = parent.begin()->first, right = parent.rbegin()->first;
        const auto oldLeft = W.at(left), oldRight = W.at(right);
        W[left].model = W[right].model = 0xBCAD93BF2C8F80F4ull;
        W[left].x = 99.2f; W[right].x = 100.73f;
        W[left].y = 198.27f; W[right].y = 198.31f;
        W[left].z = W[right].z = 30.39f;
        W[other].model = mkey("prop_am_pallet_bag_02a");
        W[other].y = 196.28f;
        const auto bags = newEnt(2, W[other].model, 100, 196.21f, 30.4f, 0);
        parent[bags] = bed;
        rayOnly = left; lateObject = right; initialReads = poolReads;
        CHECK(press("Existing Cargo"), "cargo: open the attached load");
        frames(30);
        CHECK(ui::testCurrentTitle() == "Existing Cargo" && probes == 50 && ignoredPlayer && poolReads == initialReads + 2,
              "cargo: bounded probes between two pool reads");
        CHECK(hasRow("1. Cylindrical Roll") && hasRow("2. Cylindrical Roll") && hasRow("3. Pallet Bags") &&
              !hasRow("4. Pallet Bags"), "cargo: recover ray-only and late rolls while excluding the loose bag");
        CHECK(press("2. Cylindrical Roll") && ui::testCurrentTitle() == "Cargo Details" &&
              ui::testRowValue(ui::currentMenu(), "Model") == "BCAD93BF2C8F80F4", "cargo: inspect the exact roll model");
        back();
        parent.erase(bags);
        W[left].model = W[right].model = 0xD9C76F524F223BE7ull;
        CHECK(press("Rescan"), "cargo: rescan in place");
        frames(30);
        CHECK(!hasRow("3. Pallet Bags") && hasRow("1. Wrapped Bundle") && hasRow("2. Wrapped Bundle") && probes == 100,
              "cargo: repeated hits are deduplicated and detached items disappear");
        CHECK(press("Cargo Report") && ui::testRowValue(ui::currentMenu(), "Attached Objects") == "2",
              "cargo: details and report share one snapshot");
        back(); back();
        CHECK(ui::testCurrentTitle() == "Cargo" && original == parent && attached == bed,
              "cargo: inspecting leaves the hitch and its load intact");
        rayOnly = lateObject = 0;
        W.erase(bags); W[left] = oldLeft; W[right] = oldRight; W[other] = saved;
    }
    selectRow("Visual Load", 12); tap(VK_RIGHT); frames(4);
    CHECK(apply() && objects(mkey("prop_am_rub_rubble_01a")) == 2 && objects(0) == 2, "trailer: replace, do not pile up");
    reject = true;
    CHECK(apply() && objects(mkey("prop_am_rub_rubble_01a")) == 2 && objects(0) == 2,
          "trailer: failed replacement preserves the old load");
    reject = false;
    refuseDelete = firstProp();
    CHECK(refuseDelete && apply() && objects(0) == 1 && alive(refuseDelete),
          "trailer: roll back a replacement if a previous prop cannot be removed");
    CHECK(press("Empty Bed") && alive(refuseDelete) && apply() && objects(0) == 1,
          "trailer: repeated failed cleanup cannot accumulate loads");
    refuseDelete = 0;
    CHECK(press("Empty Bed") && objects(0) == 0 && alive(other) && g_simFitted[bed][cargo] == load,
          "trailer: retry surviving cargo and leave ambient objects and real cargo alone");
    CHECK(press("Cargo Parts") && press("Empty Cargo Slot") && !g_simFitted[bed][cargo], "trailer: empty real cargo separately");
    back();
    reject = true;
    CHECK(apply() && objects(0) == 0, "trailer: failed attachment cleaned up");
    reject = false;
    selectRow("Visual Load", 12); tap(VK_RIGHT); frames(4);
    CHECK(apply() && objects(mkey("prop_am_sandbag_01b")) == 2, "trailer: sandbag props");
    back();
    CHECK(press("Design") && press("Save Trailer Configuration") && hasRow("Load Trailer Configuration"),
          "trailer: first save needs no overwrite confirmation");
    CHECK(press("Save Trailer Configuration") && ui::testSelectedLabel() == "Cancel" && press("Cancel") &&
          hasRow("Load Trailer Configuration"), "trailer: repeat save defaults to keeping the existing design");
    CHECK(press("Save Trailer Configuration") && press("Replace Configuration") && hasRow("Wheels & Tires"),
          "trailer: explicitly confirm a replacement and return to Design");
    CHECK(press("Wheels & Tires") && press("Wheels") && press("Remove") && !g_simFitted[bed][rims],
          "trailer: remove the rim on a trailer with a known original wheel");
    back();
    CHECK(press("Recover Wheels") && g_simFitted[bed][rims] == rim && g_simFitted[bed][sizeSlot] == oversized,
          "trailer: Recover Wheels undoes Remove using the last fitted custom rim without changing its size");
    frames(32); // Let the shop verify the repair before removing the rim again.
    CHECK(press("Fix Tires") && g_simFitted[bed][rims] == rim && g_simFitted[cab].empty(),
          "trailer: Fix Tires preserves an existing custom rim and the tow vehicle");
    CHECK(press("Wheels") && press("Remove") && !g_simFitted[bed][rims], "trailer: remove again before a full reset");
    back(); back();
    CHECK(press("Reset Trailer Configuration") && objects(0) == 0 && !g_simFitted[bed][sizeSlot] &&
          g_simFitted[bed][rims] == originalRim && g_simFitted[bed][tires] == originalTire && !g_simFitted[bed][cargo] &&
          g_simFitted[cab].empty(), "trailer: reset reinstates original spawn rim and fitted tire after a re-hitch");
    frames(35);
    CHECK(press("Load Trailer Configuration"), "trailer: reset leaves the saved design intact");
    frames(55);
    CHECK(objects(mkey("prop_am_sandbag_01b")) == 2 && g_simFitted[bed][rims] == rim &&
          g_simFitted[bed][sizeSlot] == oversized && oversizedAdds == 2,
          "trailer: matching parts, opted-in oversized wheels and visual layout restored");
    CHECK(press("Wheels & Tires") && open("Wheel Size") && press("Remove") && !g_simFitted[bed][sizeSlot],
          "trailer: empty an edited opt-in wheel slot");
    back(); back();
    CHECK(press("Save Trailer Configuration") && press("Replace Configuration"),
          "trailer: save the empty wheel size");
    g_simFitted[bed][sizeSlot] = oversized;
    CHECK(press("Load Trailer Configuration") && !g_simFitted[bed][sizeSlot] && g_simFitted[bed][rims] == rim,
          "trailer: load explicitly clears a later wheel size and preserves the saved rim");
    frames(55);
    back();
    CHECK(press("Cargo"), "trailer: revisit cargo");
    refuseDelete = firstProp();
    attached = box; frames(18);
    CHECK(objects(0) == 1 && alive(refuseDelete) && alive(other) && selectRow("No trailer selected", 5),
          "trailer: changing hitches clears the old page while a deletion is refused");
    refuseDelete = 0;
    back(); back();
    CHECK(press("Trailer Management") && press("Cargo") && !selectRow("Visual Load", 5), "trailer: no visual loads on a closed model");
    CHECK(objects(0) == 0 && alive(other), "trailer: a new hitch can retry old visual cargo cleanup");
    back();
    CHECK(press("Design") && !hasRow("Load Trailer Configuration"), "trailer: saved configuration is scoped to the exact model");
    CHECK(press("Wheels & Tires") && ui::testRowToggle(ui::currentMenu(), "Show Every Slot") == 0 &&
          ui::testRowToggle(ui::currentMenu(), "Bulletproof Tires") == 0 && !hasRow("Wheel Size"),
          "trailer: a different hitch starts with its own tire controls and listed slots only");
    refuseFit = true;
    CHECK(press("Wheels") && press("Rim Truck 5"), "trailer: refused part");
    attached = 0; frames(60);
    CHECK(retries == 0 && oversizedAdds == 2 && !g_simFitted[box][rims], "trailer: no deferred fit after detach");
    back(); back(); back(); back();
    attached = bed;
    CHECK(press("Trailer Management") && press("Cargo"), "trailer: return to the first trailer");
    CHECK(apply() && objects(0) == 1, "trailer: create owned cargo before a simulated unload");
    refuseDelete = firstProp();
    for (auto unload : g_simUnloadHandlers) unload();
    CHECK(refuseDelete && releasedProp == refuseDelete && alive(other),
          "trailer: unload releases cargo that still refuses deletion");
    refuseDelete = 0;
    CHECK(press("Empty Bed") && !objects(0), "trailer: retry cleanup after the simulated release");
    rolling = bed;
    CHECK(press("Randomize Cargo Load") && !objects(0), "cargo: no random loads while moving");
    rolling = 0;
    CHECK(press("Randomize Cargo Load"), "cargo: randomize parked trailer");
    frames(70);
    CHECK(objects(0) >= 1 && objects(0) <= 4 && alive(other), "cargo: bounded random load");
    const auto firstLoad = W.at(firstProp()).model;
    CHECK(press("Randomize Cargo Load"), "cargo: reroll");
    frames(70);
    CHECK(objects(0) && !objects(firstLoad) && alive(other), "cargo: replace with a different load");
    CHECK(press("Empty Bed") && !objects(0) && alive(other), "cargo: remove only generated props");
    {
        const auto hay = mkey("prop_am_haybale_01a"), sand = mkey("prop_am_sandbag_01b");
        const auto one = newEnt(2, hay, 100, 195, 30.44f, 0);
        const auto two = newEnt(2, hay, 100, 194, 30.44f, 0);
        parent[one] = parent[two] = bed;
        CHECK(press("Existing Cargo"), "cargo: scan matching bales for editing");
        frames(40);
        CHECK(press("1. Hay Bale") && hasRow("Highlight Object") && press("Replace With") &&
              press("Construction") && hasRow("Sandbags"), "cargo: select a specific bale and category");
        reject = true;
        CHECK(press("Sandbags"), "cargo: exercise rejected attachment");
        frames(50);
        reject = false;
        CHECK(alive(one) && alive(two) && !objects(sand), "cargo: failed staging preserves both originals");
        refuseDelete = one;
        CHECK(press("Sandbags"), "cargo: exercise rejected original removal");
        frames(65);
        refuseDelete = 0;
        CHECK(alive(one) && alive(two) && !objects(sand), "cargo: failed removal rolls back the staged replacement");
        CHECK(press("Sandbags"), "cargo: apply individual replacement");
        frames(60);
        CHECK(!alive(one) && alive(two) && objects(sand) == 1 && ui::testCurrentTitle() == "Cargo Details",
              "cargo: replace only the selected object");
        back(); back();
        CHECK(press("Add Cargo") && press("Agricultural") && press("Hay Bale"), "cargo: exercise incomplete scan");
        frames(50);
        CHECK(objects(hay) == 1 && alive(two) && ui::testCurrentTitle() == "Compatible Cargo",
              "cargo: refuse auto-placement without complete probes");
        rayOnly = two;
        CHECK(press("Hay Bale"), "cargo: append an item with a complete scan");
        frames(70);
        rayOnly = 0;
        CHECK(objects(hay) == 2 && objects(sand) == 1 && alive(two), "cargo: place around attached cargo");
        CHECK(press("Empty Bed") && objects(0) == 1 && alive(two), "cargo: empty keeps untouched natural bale");
        parent.erase(one); parent.erase(two); W.erase(one); W.erase(two);
    }
    detachOnSpawn = true;
    CHECK(apply() && !attached && objects(0) == 0 && alive(other), "trailer: detach during a worker yield leaves no orphan");
    bool tiresOnBed = true;
    for (const auto& call : g_calls)
        if (call.name == "SET_VEHICLE_TYRE_FIXED" || call.name == "SET_VEHICLE_TYRES_CAN_BURST")
            tiresOnBed &= call.cells.size() == 3 && call.cells[0] == bed;
    CHECK(tiresOnBed && g_simFitted[cab].empty() && alive(cab) && alive(bed) && alive(box),
          "trailer: no cab tire changes, cab fits or deleted vehicles");
    // Exercise the driver's actual hitch detection and input routing, including a
    // solo tap replayed by the menu's combo guard on release.
    tap(menuKey); frames(8);
    g_simInCar = true;
    attached = bed;
    constexpr WORD left = 4, right = 8;
    const char* indicator = "SET_VEHICLE_INDICATOR_LIGHTS";
    double now = g_simTime;
    auto pad = [&](WORD down, WORD fresh, WORD blocked = 0, WORD replay = 0) {
        WORD hide = 0;
        vseats::roadPad(down, fresh, blocked, now, true, false, hide, replay);
        now += .12;
        return std::make_pair(hide, replay);
    };
    auto signal = [&](WORD bit, bool on) {
        const size_t start = g_calls.size();
        const auto press = pad(bit, bit);
        const auto release = pad(0, 0, 0, bit);
        int writes = 0;
        for (size_t i = start; i < g_calls.size(); ++i) {
            const auto& call = g_calls[i];
            if (call.name != indicator) continue;
            const auto& c = call.cells;
            const bool side = writes == 0 ? bit == right : bit == left;
            if (c.size() != 4 || c[0] != cab || c[2] != side || c[3] != (writes == 1 && on)) return false;
            ++writes;
        }
        return writes == 2 && (press.first & bit) && !press.second && !release.second && attached == bed;
    };
    CHECK(signal(left, true), "trailer: tap left signals left");
    CHECK(signal(right, true), "trailer: tap right switches from left to right");
    CHECK(signal(left, true), "trailer: tap left switches from right to left");
    CHECK(signal(left, false), "trailer: tap left again cancels");
    auto suspendPad = [&] {
        WORD hide = 0, pass = 0;
        vseats::roadPad(0, 0, 0, now, false, false, hide, pass);
        now += .12;
    };
    CHECK(signal(left, true), "trailer: turn left before opening the menu");
    suspendPad();
    CHECK(signal(left, false), "trailer: tap after closing the menu cancels the same signal");
    CHECK(signal(right, true), "trailer: turn right before reset");
    suspendPad();
    const size_t resetAt = g_calls.size();
    vseats::reset();
    vseats::reset();
    int offWrites = 0, offSides = 0;
    for (size_t i = resetAt; i < g_calls.size(); ++i) if (g_calls[i].name == indicator) {
        const auto& c = g_calls[i].cells;
        ++offWrites;
        if (c.size() == 4 && c[0] == cab && !c[3]) offSides |= c[2] ? 2 : 1;
    }
    CHECK(offWrites == 2 && offSides == 3, "trailer: reset clears both indicators once on the towing vehicle");
    const int signals = countCalls(indicator);
    pad(left, left); pad(left, 0, left); pad(0, 0);
    CHECK(countCalls(indicator) == signals, "trailer: menu chord cancels a pending left tap");
    const auto startLeft = pad(left, left);
    const auto pendingLeft = pad(left, 0, 0, left);
    now += .1;
    const auto menuLeft = pad(left, 0);
    now += .7;
    const auto stillLeft = pad(left, 0);
    const auto endLeft = pad(0, 0, 0, left);
    CHECK(!startLeft.second && !pendingLeft.second && menuLeft.second == left && stillLeft.second == left,
          "trailer: a sustained left hold reaches the game's vehicle menu until release");
    CHECK(!endLeft.second && countCalls(indicator) == signals && attached == bed,
          "trailer: holding left never signals or unhitches, even on release");
    const int beforeChord = countCalls(indicator);
    pad(left, left); now += .25;
    const auto passed = pad(left, 0);
    const auto interrupted = pad(left, 0, left, left);
    const auto canceled = pad(left, 0, 0, left);
    pad(0, 0);
    CHECK(passed.second == left && !interrupted.second && !canceled.second && countCalls(indicator) == beforeChord,
          "trailer: a menu chord ends the left hold until a new press");
    const int beforeRight = countCalls(indicator);
    pad(right, right); now += .5;
    const auto held = pad(right, 0);
    pad(0, 0);
    CHECK(held.second == right && countCalls(indicator) == beforeRight, "trailer: hold right passes unhitch only");
    attached = 0;
    CHECK(!(pad(left, left).first & (left | right)) && !pad(0, 0).second && countCalls(indicator) == beforeRight,
          "trailer: ordinary driving returns to the game after detach");
    // As in the Spawn by Hash scenario, the existing Mod Shop deliberately adds a trailing false.
    int rimFits = 0, cargoFits = 0;
    bool fitArgs = true;
    for (const auto& call : g_calls) if (call.name == "_0xF8D9720AB9633C40") {
        fitArgs &= call.cells.size() == 4 && call.cells[3] == 0 && (call.cells[0] == bed || call.cells[0] == box);
        if (call.cells.size() == 4 && call.cells[2] == rim) ++rimFits;
        else if (call.cells.size() == 4 && call.cells[2] == load) ++cargoFits;
        else fitArgs = false;
    }
    // Four Quad rim fits, two bale trailer fits, one declined rim and one cargo part.
    CHECK(rimFits == 7 && cargoFits == 1 && fitArgs,
          "trailer: Mod Shop fit uses the existing vehicle, item, false convention (%d rims, %d cargo)", rimFits, cargoFits);
    for (auto& [name, pe] : g_argMismatch) {
        if (name == "_0xF8D9720AB9633C40" && pe.first == 4 && pe.second == 3) continue;
        CHECK(false, "trailer: %s pushed %d cells, expected %d", name.c_str(), pe.first, pe.second);
    }
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
}  // namespace trailerTest
