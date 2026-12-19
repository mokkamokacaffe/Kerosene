// Exercise the built-in pages through real keyboard selection, on a two-car loop.
namespace railway { void reset(); Vehicle selected(); std::vector<Vehicle> targets(); std::vector<Vehicle> doorTargets(); }
namespace railTest {
static uint64_t lead, coach;
static bool wrongLead;
static float cruise, speed, coachDoor;
bool native(const std::string& n) {
    if (n == "IS_THIS_MODEL_A_TRAIN") g_ret[0] = g_cells[0] == mkey("metrotrain2");
    else if (n == "_IS_ENTITY_ON_TRAIN_TRACK") g_ret[0] = g_cells[0] == lead;
    else if (n == "_GET_TRAIN_CAR") retEnt(wrongLead ? coach : lead);
    else if (n == "GET_TRAIN_CARRIAGE") retEnt(g_cells[2] == 0 ? lead : g_cells[2] == 1 ? coach : 0);
    else if (g_nid == 0x668E1BDBC2DA5019ull) g_ret[0] = g_cells[2] == 0;
    else if (g_nid == 0x1CCF9BB8A9653CFAull) g_ret[0] = false;
    else if (g_nid == 0x098A5D55219FEBD4ull) {
        const float angle = g_cells[0] == coach ? coachDoor : 0.f;
        memcpy(g_ret, &angle, sizeof angle);
    }
    else if (n == "SET_TRAIN_SPEED") speed = g_simCarSpeed = fcell(g_cells[2]);
    else if (n == "SET_TRAIN_CRUISE_SPEED") cruise = fcell(g_cells[2]);
    else if (n == "GET_ENTITY_SPEED") memcpy(g_ret, &speed, sizeof(speed));
    else return false;
    return true;
}

static int run() {
    active = true;
    W[PLAYER].model = PLAYER_KEY;
    g_pedOk.insert(PLAYER_KEY);
    g_vehKeys.insert(mkey("metrotrain2"));
    g_simSeat = true;
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    tap(VK_F7); frames(10);
    auto press = [](const char* label, int key = VK_RETURN) {
        if (!selectRow(label, 38)) return false;
        tap(key); frames(4); return true;
    };
    auto back = [] { tap(VK_BACK); frames(4); };
    CHECK(press("Spawner") && press("Train Spawner") && press("Manage Spawned Trains"),
          "rail: train and fleet menus under the main Spawner");
    back(); back(); back();
    CHECK(press("Vehicle"), "rail: open Vehicle");
    shot("vehicle_integrated");
    CHECK(press("Trains & Railway"), "rail: available on foot");
    shot("railway");
    CHECK(press("Driver Controls") && press("Apply Speed") && !countCalls("SET_TRAIN_SPEED"),
          "rail: no driving on foot");
    lead = g_playerVeh = newEnt(1, mkey("metrotrain2"), 100, 200, 30, 0);
    coach = newEnt(1, mkey("metrotrain2"), 100, 185, 30, 0);
    g_simRiderSeat = 0;
    CHECK(press("Apply Speed") && !speed, "rail: no passenger acceleration");
    g_simRiderSeat = -1;
    wrongLead = true; // _GET_TRAIN_CAR points at the coach even from the driver seat.
    CHECK(press("Apply Speed") && fabs(speed - 11.176f) < .01f, "rail: 25 mph converted to m/s");
    CHECK(press("Reverse Direction") && press("Apply Speed") && speed > 0, "rail: no reversal in motion");
    speed = 0;
    CHECK(press("Cruise Speed") && cruise > 0 && speed == cruise && press("Emergency Stop") && !cruise && !speed,
          "rail: stop cancels cruise");
    CHECK(press("Reverse Direction") && press("Apply Speed") && speed < 0, "rail: reverse from rest");
    CHECK(press("Emergency Stop") && press("Reverse Direction") && !speed, "rail: stop then select forward");
    back();
    CHECK(press("Carriage Management") && railway::selected().a == lead && railway::doorTargets().size() == 2 &&
          railway::targets().size() == 1 && railway::targets().front().a == lead,
          "rail: all doors and only the selected car's parts by default");
    CHECK(press("Selected Carriage", VK_RIGHT) && railway::selected().a == coach &&
          railway::doorTargets().size() == 2, "rail: selection preserves entire train door scope");
    CHECK(press("Choose Carriage") && press("1.") && railway::selected().a == lead,
          "rail: direct car picker returns to the lead");
    CHECK(press("Choose Carriage") && press("2.") && railway::selected().a == coach &&
          railway::targets().size() == 1, "rail: direct picker separates same-model cars");
    shot("railway_carriages");
    CHECK(railway::doorTargets().size() == 2 && press("Apply Changes To", VK_LEFT) &&
          railway::doorTargets().size() == 1 && railway::doorTargets().front().a == coach,
          "rail: compatible door scope skips the locomotive");
    CHECK(press("Apply Changes To", VK_RIGHT) && railway::doorTargets().size() == 2 &&
          railway::targets().size() == 1, "rail: whole train doors do not expand the parts scope");
    CHECK(press("Apply Parts To", VK_RIGHT) && railway::targets().size() == 1 && railway::targets()[0].a == coach &&
          railway::doorTargets().size() == 2, "rail: compatible parts scope leaves door scope unchanged");
    CHECK(press("Apply Parts To", VK_RIGHT) && railway::targets().size() == 2, "rail: entire train parts include lead");
    W[coach].deleted = true;
    CHECK(railway::targets().empty() && railway::doorTargets().empty(), "rail: no stale selection retargeting");
    W[coach].deleted = false;
    back();
    CHECK(press("Railway Automation") && press("Stations") && press("Save Station"),
          "rail: save a platform stop");
    back(); back();
    W[lead].y += 30;
    CHECK(press("Railway Automation") && press("Station Dwell Time", VK_LEFT) && press("Station Dwell Time", VK_LEFT)
          && press("Automatic Driving") && cruise > 0 && speed == cruise, "rail: start from rest with five-second dwell");
    W[lead].y -= 30;
    frames(20);
    CHECK(!cruise && !speed, "rail: stop at recorded station");
    frames(350);
    CHECK(cruise > 0 && speed == cruise, "rail: resume after dwell");
    wrongLead = false;
    CHECK(press("Emergency Stop"), "rail: stop at the departure platform");
    coachDoor = 1.f;
    CHECK(press("Automatic Driving") && !cruise, "rail: an open coach blocks initial automatic departure");
    coachDoor = 0;
    CHECK(press("Automatic Driving") && cruise > 0, "rail: enable again after closing the coach");
    W[lead].y += 30;
    frames(5);
    W[lead].y -= 30;
    frames(10);
    coachDoor = .25f;
    frames(640);
    CHECK(!cruise, "rail: manually opened coach holds departure even with Automatic Doors off");
    coachDoor = 0;
    CHECK(press("Emergency Stop") && press("Automatic Driving"), "rail: start the next service");
    CHECK(press("Automatic Doors"), "rail: request door automation");
    W[lead].y += 30;
    frames(5);
    W[lead].y -= 30;
    frames(400);
    CHECK(!cruise && !countCalls("SET_VEHICLE_DOOR_OPEN"), "rail: unknown side holds departure without opening doors");
    CHECK(press("Emergency Stop"), "rail: cancel automation");
    W[lead].y += 30;
    frames(4);
    CHECK(press("Automatic Driving") && cruise > 0, "rail: restart after leaving platform");
    W[lead].y -= 30;
    frames(5);
    g_playerVeh = 0;
    const int calls = countCalls("SET_TRAIN_CRUISE_SPEED");
    frames(390);
    CHECK(countCalls("SET_TRAIN_CRUISE_SPEED") == calls && railway::targets().empty(),
          "rail: losing the cab cancels pending departure");
    back();
    g_playerVeh = lead;
    g_simRiderSeat = 0;
    const int exits = countCalls("TASK_LEAVE_ANY_VEHICLE");
    CHECK(press("Passenger Management") && press("Exit at Next Station") &&
          countCalls("TASK_LEAVE_ANY_VEHICLE") == exits, "rail: no immediate exit at the departure station");
    W[lead].y += 30;
    frames(10);
    speed = 2.f;
    W[lead].y -= 30;
    frames(10);
    CHECK(countCalls("TASK_LEAVE_ANY_VEHICLE") == exits, "rail: no exit while moving through a station");
    speed = 0;
    frames(10);
    CHECK(countCalls("TASK_LEAVE_ANY_VEHICLE") == exits + 1, "rail: leave once at the next stop");
    railway::reset();
    CHECK(g_argMismatch.empty(), "rail: native widths agree with NativeDB");
    printf("Railway controls: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
} // namespace railTest
