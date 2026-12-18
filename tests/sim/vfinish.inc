// KEROSENE_SIM_FINISH=1. The rig has a cab, two coaches and a duplicate
// handle. The Mod Shop simulator supplies the kit and records each fit.
namespace finishTest {
bool active = false;
std::vector<uint64_t> cars;
int retries = 0;

bool native(const std::string& n) {
    if (n == "IS_THIS_MODEL_A_TRAIN") g_ret[0] = g_cells[0] == mkey("metrotrain2");
    else if (n == "GET_TRAIN_CARRIAGE")
        retEnt(!cars.empty() && g_cells[0] == cars.front() && g_cells[2] < cars.size() ? cars[g_cells[2]] : 0);
    else return false;
    return true;
}

static int run() {
    active = true;
    Ent pl; pl.model = PLAYER_KEY; pl.x = 100; pl.y = 200; pl.z = 30; W[PLAYER] = pl;
    g_pedOk.insert(PLAYER_KEY);
    g_vehKeys.insert(mkey("metrotrain2"));
    g_simSeat = g_simShop = true;
    const auto lead = g_playerVeh = newEnt(1, mkey("metrotrain2"), 100, 200, 30, 0);
    const auto coach = newEnt(1, mkey("metrotrain2"), 120, 200, 30, 0);
    const auto rear = newEnt(1, mkey("metrotrain2"), 140, 200, 30, 0);
    cars = {lead, coach, rear, rear};
    constexpr uint32_t paint = 0xFDB508CB, width = 0xAFF34718, size = 0x70CC453C;
    constexpr uint32_t colour = 0xF0000001, other = 0xF0000002, wide = 0xF0000003, large = 0xF0000004;
    vmods::simReset(true, 0x1234);
    vmods::simSlot(paint, {colour, other});
    vmods::simSlot(width, {wide});
    vmods::simSlot(size, {large});
    vmods::simSlot(0x96853611, {0xF0000005}); // secondary
    vmods::simSlot(0x805D8F10, {0xF0000006}); // livery
    vmods::simSlot(0xAC89920D, {0xF0000007}); // interior
    vmods::simSlot(0x892F1B11, {0xF0000008}); // tread
    vmods::simSlot(0x1324C9DA, {0x1D07C02C}); // engine, out of scope
    g_simItemSlot = {{colour, paint}, {other, paint}, {wide, width}, {large, size}};
    g_simFitted[lead][paint] = colour;
    g_simFitted[lead][width] = wide + 10; // not listed
    vmods::simHooks([](uint64_t, uint32_t) { ++retries; }, nullptr);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    tap(VK_F7); frames(8);
    auto press = [](const char* label, int key = VK_RETURN) {
        if (!selectRow(label, 32)) return false;
        tap(key); frames(3); return true;
    };
    auto back = [] { tap(VK_BACK); frames(3); };
    CHECK(press("Vehicle") && press("Trains & Railway") && press("Carriage Management") &&
          press("Selected Carriage", VK_RIGHT), "finish: select the second carriage");
    CHECK(press("Paint & Appearance") && selectRow("Secondary Colour", 8) && selectRow("Livery", 8) &&
          selectRow("Interior Props", 8) && !selectRow("Engine", 8) && press("Primary Colour"),
          "finish: only appearance slots are available");
    if (g_fail) return 1;
    const size_t start = g_calls.size();
    const auto previous = g_argMismatch;
    g_simFitted[lead][paint] = other;
    CHECK(press("Copy From Your Carriage") && !g_simFitted[coach][paint], "finish: stale source item cancels copy");
    g_simFitted[lead][paint] = colour;
    cars[1] = rear;
    CHECK(press("Copy From Your Carriage") && !g_simFitted[coach][paint] && !g_simFitted[rear][paint],
          "finish: replacing the selected car does not redirect its pending action");
    cars[1] = coach;
    back(); back();
    CHECK(press("Paint & Appearance") && press("Primary Colour") && press("Copy From Your Carriage") &&
          g_simFitted[coach][paint] == colour && !g_simFitted[rear][paint],
          "finish: selected coach alone receives the listed paint");
    const size_t first = g_notes.size();
    CHECK(press("Part F0000002") && g_simFitted[coach][paint] == colour, "finish: no overlapping fits");
    frames(90);
    CHECK(notedSince("Carriage parts confirmed: 1 of 1", first), "finish: delayed slot check confirms the paint");
    back(); back();

    CHECK(press("Apply Changes To", VK_RIGHT) && press("Wheels & Tires") && selectRow("Tire Tread", 8) &&
          press("Wheel Width") && !selectRow("Copy From Your Carriage", 5), "finish: unlisted source part cannot be copied");
    CHECK(press("Part F0000003") && g_simFitted[coach][width] == wide && g_simFitted[rear][width] == wide &&
          g_simFitted[lead][width] == wide + 10, "finish: all carriages excludes the lead");
    g_simFitted[rear][width] = 0;
    const size_t check = g_notes.size();
    frames(90);
    CHECK(!g_simFitted[rear][width] && !retries && notedSince("Carriage parts confirmed: 1 of 2", check),
          "finish: count a missing part without a delayed add");
    back(); back();
    CHECK(press("Apply Changes To", VK_RIGHT) && press("Wheels & Tires") && press("Wheel Size"),
          "finish: choose entire train");
    vmods::simSlot(size, {});
    CHECK(press("Part F0000004") && !g_simFitted[lead][size] && !g_simFitted[coach][size] && !g_simFitted[rear][size],
          "finish: changed kit cancels the fit");
    vmods::simSlot(size, {large});
    CHECK(press("Part F0000004") && g_simFitted[lead][size] == large && g_simFitted[coach][size] == large &&
          g_simFitted[rear][size] == large, "finish: entire train reaches the lead as well");
    frames(90);
    back(); back();
    vmods::simReset(false, 0);
    CHECK(press("Wheels & Tires") && selectRow("No compatible slots", 3),
          "finish: missing kit reader leaves no fitting actions");
    int fits = 0;
    bool valid = true;
    for (size_t i = start; i < g_calls.size(); ++i) {
        const Call& c = g_calls[i];
        if (c.name == "_0xF8D9720AB9633C40") {
            ++fits;
            valid &= c.cells.size() == 4 && c.cells[1] == 0xBEEF && c.cells[3] == 0;
        }
        if (c.name == "_0xBAF45734DD937C4E") valid = false;
    }
    CHECK(valid && fits == 6, "finish: one four-cell request per fit and no removals (%d requests)", fits);
    // Existing Mod Shop convention: the fit native also receives a trailing false.
    g_argMismatch.erase("_0xF8D9720AB9633C40");
    CHECK(g_argMismatch == previous, "finish: every other native matches the NativeDB");
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
}  // namespace finishTest
