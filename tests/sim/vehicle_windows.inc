// Real host, simulated window commands. See examples/vehicle-windows/test.sh.
bool loadExampleAddon(const char* file);
namespace exampleTest {
static int panes = 15, up, down, writes, invalid;
static bool leaving;

bool native(const std::string& n) {
    if (n == "IS_PED_EXITING_TRANSPORT") { g_ret[0] = leaving; return true; }
    if (n != "ROLL_UP_WINDOW" && n != "ROLL_DOWN_WINDOW" && n != "IS_VEHICLE_WINDOW_INTACT") return false;
    const int i = int(g_cells[2]);
    if (i < 0 || i >= 4 || !g_playerVeh || g_cells[0] != g_playerVeh) { ++invalid; return true; }
    if (n == "IS_VEHICLE_WINDOW_INTACT") g_ret[0] = !!(panes & (1 << i));
    else {
        ++writes;
        (n == "ROLL_UP_WINDOW" ? up : down) |= 1 << i;
    }
    return true;
}

static int run(const std::string& mode) {
    active = true;
    W[PLAYER].model = PLAYER_KEY;
    g_pedOk.insert(PLAYER_KEY);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    if (mode == "missing") g_ndb.erase(0xDA11EA31D6B94BA3ull);
    CHECK(loadExampleAddon("VehicleWindows.asi"), "load Vehicle Windows");
    frames(8);
    tap(mode == "larp" ? VK_F4 : VK_F7);
    frames(15);
    CHECK(open("Addons") && open("Vehicle Windows"), "open addon");
    if (g_fail) return 1;
    if (mode == "missing") {
        CHECK(simHasPrefix(simTexts(), "Windows unavailable") && !writes, "missing up native disables commands");
    } else {
        auto press = [](const char* name, int key) {
            if (!selectRow(name, 15)) return false;
            tap(key); frames(15); return true;
        };
        CHECK(press("Front Left", VK_LEFT) && !writes, "reject on foot");
        g_playerVeh = newEnt(1, mkey("elegy"), 0, 0, 0, 0);
        frames(24);
        shot("vehicle_windows");
        CHECK(press("Front Left", VK_LEFT) && down == 1 && writes == 1, "left lowers a single window");
        panes = 14;
        CHECK(press("Log Window Marker", VK_RETURN) && loggedSince("WIN #2 OBSERVE", 0) == 1 &&
              loggedSince("intact[0..3]=0,1,1,1", 0) && writes == 1, "manual marker records a false intact signal");
        frames(105);
        CHECK(writes == 1 && loggedSince("WIN #1 AFTER", 0) == 1, "manual marker preserves original follow-up ID");
        CHECK(!simHasPrefix(simTexts(), "Front Left [No glass]"), "a zero reading does not label a pane missing");
        CHECK(press("Front Left", VK_RIGHT) && up == 1 && writes == 2 &&
              loggedSince("SENT_UP slot=0 count=1", 0), "right issues raise even with a zero reading");
        down = 0;
        CHECK(press("Front Left", VK_LEFT) && down == 1 && writes == 3, "lower again after manual raise with stale zero");
        CHECK(press("Front Right", VK_LEFT) && down == 3 && writes == 4, "front right maps to slot 1");
        CHECK(press("Rear Left", VK_LEFT) && down == 7 && writes == 5, "rear left maps to slot 2");
        CHECK(press("Rear Right", VK_LEFT) && down == 15 && writes == 6, "rear right maps to slot 3");
        panes = 0;
        up = down = 0;
        frames(24);
        CHECK(press("All Windows", VK_RIGHT) && writes == 10 && up == 15 &&
              loggedSince("SENT_UP slot=-1 count=4", 0), "raise all four after all intact signals go low");
        CHECK(press("All Windows", VK_LEFT) && writes == 14 && down == 15, "lower all four despite zero readings");
        const auto changed = g_simTime;
        g_playerVeh = newEnt(1, mkey("elegy"), 0, 0, 0, 0);
        frames(105);
        CHECK(!loggedSince("AFTER", changed) && writes == 14, "switching cars cancels the old follow-up");
        leaving = true;
        CHECK(press("Front Left", VK_LEFT) && writes == 14, "stop on exit");
        CHECK(!invalid, "vehicle and slot bounds");
    }
    CHECK(g_argMismatch.empty(), "NativeDB cell counts match");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
} // namespace exampleTest
