// KEROSENE_SIM_VENGINE. Inspect the requests made by the real Engine page.
namespace vengine { void reset(); }
static int simVEngine() {
    W[PLAYER].model = PLAYER_KEY;
    g_pedOk.insert(PLAYER_KEY);
    g_simShop = true;
    g_simCarHealth = 920.f;
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    tap(VK_F7); frames(12);
    CHECK(open("Vehicle") && selectRow("Instant Repair", 30), "Vehicle > Instant Repair");
    tap(VK_DOWN);
    CHECK(selectRow("Engine", 1), "Engine immediately follows Instant Repair");
    tap(VK_RETURN); frames(4);
    const int page = ui::testPageByTitle("Engine");
    CHECK(ui::testCurrentTitle() == "Engine", "open Engine");
    if (g_fail) return 1;
    const char* ignition = "SET_VEHICLE_ENGINE_ON";
    const char* keep = "SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED";
    const char* health = "SET_VEHICLE_ENGINE_HEALTH";
    auto press = [](const char* label) {
        if (!selectRow(label, 15)) return false;
        tap(VK_RETURN); frames(3); return true;
    };
    CHECK(press("Start Engine") && press("Fix Engine Only") && press("Keep Engine Running") &&
          !countCalls(ignition) && !countCalls(health) && !countCalls(keep) &&
          ui::testRowToggle(page, "Keep Engine Running") == 0, "on-foot requests are ignored and cannot arm a future car");
    const uint64_t car = g_playerVeh = newEnt(1, mkey("elegy"), 0, 0, 0, 0);
    frames(5);
    CHECK(ui::testRowValue(page, "Engine Health") == "92%", "shows engine health as a percentage");
    shot("vehicle_engine");
    CHECK(press("Start Engine") && countCalls(ignition) == 1 && !countCalls(health), "ignition is independent of repair");
    CHECK(press("Fix Engine Only") && countCalls(health) == 1 && countCalls(ignition) == 1, "engine-only repair keeps ignition untouched");
    CHECK(!countCalls("SET_VEHICLE_FIXED") && !countCalls("SET_VEHICLE_BODY_HEALTH") &&
          !countCalls("SET_VEHICLE_PETROL_TANK_HEALTH") && !countCalls("SET_VEHICLE_TYRE_FIXED") &&
          !countCalls("SET_VEHICLE_DIRT_LEVEL"), "repair preserves body, glass, tank, tires and dirt");
    CHECK(press("Keep Engine Running") && simCalledWith(keep, car, 1, 0), "keep engine set on this vehicle");
    CHECK(press("Shut Engine Off") && countCalls(ignition) == 2 && simCalledWith(keep, car, 0, 0) &&
          !ui::testRowToggle(page, "Keep Engine Running"), "manual shutoff also clears the exit flag");
    int starts = 0, stops = 0, repairs = 0;
    for (const auto& c : g_calls) {
        if (c.name == ignition && c.cells.size() == 5 && c.cells[0] == car && c.cells[3] == 1 && c.cells[4] == 0) {
            if (c.cells[2] == 1) ++starts;
            if (c.cells[2] == 0) ++stops;
        }
        if (c.name == health && c.cells.size() == 3 && c.cells[0] == car && fcell(c.cells[2]) == 1000.f) ++repairs;
    }
    CHECK(starts == 1 && stops == 1 && repairs == 1, "one request per press with the expected vehicle and arguments");
    CHECK(press("Keep Engine Running"), "enable keep on this ride again");
    g_playerVeh = 0; frames(60);
    CHECK(countCalls(keep) == 3 && countCalls(ignition) == 2, "the exit flag survives leaving without repeated ignition writes");
    const double changed = g_simTime;
    g_playerVeh = newEnt(1, mkey("banshee"), 0, 0, 0, 0); frames(12);
    CHECK(countCalls(keep, changed) == 1 && simCalledWith(keep, car, 0, changed) &&
          ui::testRowValue(page, "Last Engine Request") == "-", "switching vehicles clears only the old ride");
    CHECK(press("Keep Engine Running"), "enable on the second car");
    const double off = g_simTime;
    vengine::reset(); vengine::reset(); frames(5);
    CHECK(countCalls(keep, off) == 1 && simCalledWith(keep, g_playerVeh, 0, off), "reset releases once");
    CHECK(press("Keep Engine Running"), "enable before despawn");
    W[g_playerVeh].deleted = true;
    const double gone = g_simTime;
    frames(8);
    CHECK(!countCalls(keep, gone) && !ui::testRowToggle(page, "Keep Engine Running"), "a deleted car is forgotten without writes");
    CHECK(g_argMismatch.empty(), "engine cell counts match NativeDB");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
