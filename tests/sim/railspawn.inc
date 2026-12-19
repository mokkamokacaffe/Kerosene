// Native counts, ordinary spawner rejection, formation persistence, and automatic station recognition.
namespace railspawn {
bool isRail(uint64_t);
int stationsMenu();
bool station(Vehicle, int&);
void despawn(); void reset();
}
namespace ui { void push(int); }
namespace game { bool createVehicle(uint64_t, Vector3, float, Vehicle*); }
namespace vehicles {
void spawnKey(uint64_t, const std::string&);
void spawnWith(uint64_t, const std::string&, const std::string&, std::function<void(const Vehicle&)>);
}

namespace railSpawnTest {
static bool track = true;
static uint64_t car = 0;
bool native(const std::string& n) {
    if (n == "IS_THIS_MODEL_A_TRAIN")
        g_ret[0] = g_cells[0] == mkey("metrotrain2") || g_cells[0] == mkey("test_rail");
    else if (n == "_IS_ENTITY_ON_TRAIN_TRACK") g_ret[0] = track;
    else if (n == "_GET_TRAIN_CAR") retEnt(g_playerVeh);
    else if (n == "GET_TRAIN_CARRIAGE") retEnt(g_cells[2] == 0 ? car : 0);
    else return false;
    return true;
}

static int run() {
    active = true;
    Ent player;
    player.model = PLAYER_KEY;
    W[PLAYER] = player;
    g_pedOk.insert(PLAYER_KEY);
    for (const char* model : {"banshee", "train", "metrotrain2", "test_rail", "freighttrailer"})
        g_vehKeys.insert(mkey(model));
    simGetPadState() = reinterpret_cast<FARPROC>(&simGetPadStateFn);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    const std::string path = g_root + "mods/Kerosene/trains_saved.ini";
    if (std::filesystem::exists(path)) { printf("Rail plan tests need a clean simulator directory.\n"); return 1; }
    railspawn::reset();
    tap(getenv("KEROSENE_SIM_LAYER") ? VK_F4 : VK_F7); frames(8);
    auto press = [](const char* row, int button = VK_RETURN) {
        if (!selectRow(row, 32)) return false;
        tap(button);
        frames(4);
        return true;
    };
    for (const char* name : {"metrotrain2", "metromule", "train", "traincar2", "freight", "freightcar", "freightgrain", "tankercar"})
        CHECK(railspawn::isRail(mkey(name)), "rail catalog guard: %s", name);
    CHECK(railspawn::isRail(mkey("test_rail")) && !railspawn::isRail(mkey("freighttrailer")),
          "64-bit game classification catches additional models and permits road trailers");
    Vehicle result = {0x999, 0xbeef};
    bool rejected = false;
    jobs::post("test rail refusal", [&] { rejected = !game::createVehicle(mkey("test_rail"), {}, 0.f, &result); });
    frames(10);
    CHECK(rejected && !result.valid(), "generic caller rejected, result cleared");
    vehicles::spawnKey(mkey("train"), "train");
    frames(3);
    CHECK(ui::testCurrentTitle() == "Train Spawner", "hash or typed rail model opens the native train menu");
    ui::pop();
    bool modified = false;
    vehicles::spawnWith(mkey("metrotrain2"), "metro", "", [&](const Vehicle&) { modified = true; });
    frames(10);
    CHECK(!modified && countCalls("<spawnVehicle>") == 0 && countCalls("DELETE_ENTITY") == 0 &&
          countCalls("FREEZE_ENTITY_POSITION") == 0, "saved train refused before road placement, deletion, freeze or restore");
    ui::push(railspawn::stationsMenu()); frames(3);
    CHECK(press("Platform Side", VK_RIGHT),
          "select station and left platform");
    press("Save Station");
    CHECK(!std::filesystem::exists(path), "cannot mark the player's position on foot");
    g_playerVeh = newEnt(1, mkey("metrotrain2"), 100, 200, 30, 0);
    car = newEnt(1, mkey("metrotrain2"), 100, 184, 30, 0);
    const Vehicle lead = {g_playerVeh, 0xbeef};
    g_simSeat = true;
    track = false;
    press("Save Station");
    CHECK(!std::filesystem::exists(path), "off-track train refused");
    track = true;
    g_simCarSpeed = 6.f;
    press("Save Station");
    CHECK(!std::filesystem::exists(path), "moving train refused");
    g_simCarSpeed = 0.f;
    press("Save Station");
    int side = 0;
    CHECK(std::filesystem::exists(path) && railspawn::station(lead, side) && side == -1, "saved station matches stopped cab and left platform");
    auto& e = W[g_playerVeh];
    e.h = 3.14159265f;
    CHECK(railspawn::station(lead, side) && side == 1, "reversed cab faces the other platform side");
    e.h = 1.5708f;
    CHECK(!railspawn::station(lead, side) && !side, "crossing rejected and platform reset");
    e.h = 0.f;
    e.x += 3.f;
    CHECK(!railspawn::station(lead, side), "parallel track rejected");
    e.x = 100.f; e.z += 4.f;
    CHECK(!railspawn::station(lead, side), "different elevation rejected");
    e.z = 30.f; e.y += 6.f;
    CHECK(!railspawn::station(lead, side), "outside longitudinal station tolerance");
    e.y = 200.f;
    track = false;
    CHECK(!railspawn::station(lead, side), "on-track signal rechecked every match");
    track = true;
    ui::pop();
    railspawn::reset();
    CHECK(railspawn::station(lead, side) && side == -1, "saved station survives reload");
    railspawn::despawn();
    CHECK(alive(lead.a) && alive(car) && !countCalls("DELETE_MISSION_TRAIN") && !countCalls("DELETE_ALL_TRAINS") &&
          !countCalls("_0xD726B338CE1546BF") && !countCalls("<spawnVehicle>"),
          "no unverified train creation, loose carriage or deletion of ambient trains");
    jobs::post("test road spawn", [&] { game::createVehicle(mkey("banshee"), {}, 0.f, &result); });
    frames(10);
    CHECK(result.valid() && alive(result.a) && countCalls("<spawnVehicle>") == 1,
          "ordinary vehicle can still be created through the same worker");
    CHECK(g_argMismatch.empty(), "rail planning native widths agree with NativeDB");
    printf("Rail spawn guard and plans: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
} // namespace railSpawnTest
