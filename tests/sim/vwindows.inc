// KEROSENE_SIM_VWINDOWS. The simulated intact signal stays zero, as in the field log.
namespace vwindows { void logMarker(); void reset(); }
static int simVWindows() {
    W[PLAYER].model = PLAYER_KEY;
    g_pedOk.insert(PLAYER_KEY);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    tap(VK_F7); frames(12);
    CHECK(open("Vehicle") && open("Windows"), "Vehicle > Windows");
    if (g_fail) return 1;
    const char* up = "ROLL_UP_WINDOW";
    const char* down = "ROLL_DOWN_WINDOW";
    auto press = [](const char* label, int key) {
        if (!selectRow(label, 15)) return false;
        tap(key); frames(3); return true;
    };
    CHECK(press("Front Left", VK_LEFT) && !countCalls(down), "no writes on foot");
    const uint64_t car = g_playerVeh = newEnt(1, mkey("elegy"), 0, 0, 0, 0);
    frames(8);
    shot("vehicle_windows");
    const int page = ui::testPageByTitle("Windows");
    CHECK(ui::testRowValue(page, "Front Left") == "Unknown", "no unobserved pane positions");
    auto mask = [car](const char* name, double since) {
        int bits = 0;
        for (const auto& c : g_calls) {
            if (c.name != name || c.t < since) continue;
            if (c.cells.size() != 3 || c.cells[0] != car || c.cells[2] >= 4) return -1;
            bits |= 1 << int(c.cells[2]);
        }
        return bits;
    };
    CHECK(press("Front Left", VK_LEFT) && countCalls(down) == 1 && mask(down, 0) == 1, "front left is slot zero");
    vwindows::logMarker();
    CHECK(ui::testRowValue(page, "Front Left") == "Down" && ui::testRowValue(page, "Front Right") == "Unknown",
          "window commands update just their own rows");
    frames(100);
    CHECK(loggedSince("WIN #2 OBSERVE", 0) && loggedSince("intact[0..3]=0,0,0,0", 0) &&
          loggedSince("WIN #1 AFTER", 0) == 1 && countCalls(down) == 1, "manual marker preserves pending sample and its ID");
    CHECK(press("Front Left", VK_RIGHT) && countCalls(up) == 1 && mask(up, 0) == 1, "a false intact result permits raising");
    CHECK(press("Front Left", VK_LEFT) && countCalls(down) == 2 && mask(down, 0) == 1, "lower again after manual raise");
    CHECK(press("Front Right", VK_LEFT) && mask(down, 0) == 3, "front right is slot 1");
    CHECK(press("Rear Left", VK_LEFT) && mask(down, 0) == 7, "rear left is slot 2");
    CHECK(press("Rear Right", VK_LEFT) && mask(down, 0) == 15 && countCalls(down) == 5, "rear right is slot 3");
    const double all = g_simTime;
    CHECK(press("Roll All Windows Down", VK_RETURN) && mask(down, all) == 15 && countCalls(down, all) == 4, "lower all four once");
    CHECK(press("Roll All Windows Up", VK_RETURN) && mask(up, all) == 15 && countCalls(up, all) == 4 &&
          loggedSince("SENT_UP slot=-1 count=4", all), "raise all four even with zero glass readings");
    CHECK(ui::testRowValue(page, "Rear Right") == "Up" && ui::testRowValue(page, "Front Left") == "Up",
          "all command updates both rows");
    g_playerVeh = newEnt(1, mkey("elegy"), 0, 0, 0, 0);
    frames(110);
    CHECK(ui::testRowValue(page, "Front Left") == "Unknown", "new car clears previous requests");
    CHECK(!loggedSince(" AFTER model=", all) && countCalls(up, all) == 4, "changing vehicles cancels the delayed sample");
    CHECK(press("Front Left", VK_RIGHT), "raise on the new vehicle");
    vwindows::reset();
    frames(110);
    CHECK(!loggedSince(" AFTER model=", all) && countCalls(up, all) == 5, "reset cancels the sample without repeating a command");
    CHECK(g_argMismatch.empty(), "window cell counts match NativeDB");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
