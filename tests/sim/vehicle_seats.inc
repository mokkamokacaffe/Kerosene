// Vehicle Seats through the real addon loader and menu. See examples/vehicle-seats/test.sh.
bool loadExampleAddon(const char* file);

namespace exampleTest {
static uint64_t aim, hit, taken, reserved, dead, lastVehicle;
static int passengers, writes, lastSeat, probes, badQueries;
static bool refuse, leaving, refuseNpc, refuseExit, otherPlayer;
static uint64_t driver, driven;
static int moves, exits, movedTo;
static float rayLength, speed, shiftX;
static uint64_t train;
static bool bench, autoShuffle, noRailCount, reservedRail;
static int shifts;

bool native(const std::string& n) {
    const auto& c = g_cells;
    if (n == "IS_THIS_MODEL_A_TRAIN") g_ret[0] = train && c[0] == W[train].model;
    else if (n == "_IS_PED_ON_TRANSPORT_ENTITY") g_ret[0] = bench && c[0] == PLAYER && c[2] == train;
    else if (n == "_GET_PED_IN_TRANSPORT_SEAT") retEnt(bench && c[0] == train && int(c[2]) == 0 ? PLAYER : 0);
    else if (n == "_IS_TRANSPORT_SEAT_OCCUPIED") g_ret[0] = reservedRail && int(c[2]) == 0;
    else if (n == "GET_VEHICLE_MODEL_NUMBER_OF_SEATS") g_ret[0] = 4;
    else if (n == "GET_ENTITY_SPEED" && train && c[0] == train) memcpy(&g_ret[0], &speed, 4);
    else if (n == "SET_ENTITY_COORDS_NO_OFFSET" && driver && c[0] == driver) {
        ++shifts;
        shiftX = fcell(c[2]) - W[driver].x;
        taken &= ~1ull;
        driven = 0;
    }
    else if (n == "GET_ENTITY_PLAYER_IS_FREE_AIMING_AT") {
        if (aim) { *reinterpret_cast<Entity*>(c[1]) = {aim, 0xBEEF}; g_ret[0] = 1; }
    } else if (n == "IS_GAMEPLAY_CAM_RENDERING") g_ret[0] = 1;
    else if (n == "START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") {
        ++probes;
        const float x = fcell(c[2]) - fcell(c[0]), y = fcell(c[2], 1) - fcell(c[0], 1), z = fcell(c[3]) - fcell(c[1]);
        rayLength = std::sqrt(x*x + y*y + z*z);
        g_ret[0] = 7;
    } else if (n == "GET_SHAPE_TEST_RESULT") {
        *reinterpret_cast<uint64_t*>(c[1]) = hit ? 1 : 0;
        if (hit) *reinterpret_cast<Entity*>(c[4]) = {hit, 0xBEEF};
        g_ret[0] = 2;
    } else if (n == "GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS") g_ret[0] = noRailCount ? 0 : passengers;
    else if (n == "GET_VEHICLE_PED_IS_USING" && driver && c[0] == driver) retEnt(driven);
    else if (n == "IS_PED_A_PLAYER" && driver && c[0] == driver) g_ret[0] = otherPlayer;
    else if (n == "CLEAR_PED_TASKS_IMMEDIATELY" && driver && c[0] == driver) {
        ++exits;
        if (!refuseExit) { taken &= ~1ull; driven = 0; }
    }
    else if (n == "IS_PED_EXITING_TRANSPORT") g_ret[0] = leaving;
    else if (n == "IS_ENTITY_DEAD") g_ret[0] = c[0] == dead;
    else if (n == "GET_PED_IN_VEHICLE_SEAT" || n == "IS_VEHICLE_SEAT_FREE") {
        const int seat = int(c[2]);
        if (seat < -1 || seat >= passengers || seat >= 63) { ++badQueries; return true; }
        const uint64_t bit = uint64_t(1) << (seat + 1);
        const bool mine = c[0] == g_playerVeh && seat == g_simRiderSeat;
        if (n == "GET_PED_IN_VEHICLE_SEAT") retEnt(mine ? PLAYER : (taken & bit) ?
            (seat == -1 && driver && driven == c[0] ? driver : 0xABC) : 0);
        else g_ret[0] = !mine && !((taken | reserved) & bit);
    } else if (n == "SET_PED_INTO_VEHICLE") {
        if (driver && c[0] == driver) {
            ++moves;
            movedTo = int(c[4]);
            if (movedTo < 0 || movedTo >= passengers || c[2] != driven) { ++badQueries; return true; }
            if (!refuseNpc) taken = (taken & ~1ull) | (1ull << (movedTo + 1));
            return true;
        }
        ++writes;
        lastVehicle = c[2];
        lastSeat = int(c[4]);
        if (!refuse) { g_playerVeh = lastVehicle; g_simRiderSeat = autoShuffle ? -1 : lastSeat; }
    } else return false;
    return true;
}

static bool overlay(const char* color) {
    shot("seat_dot");
    FILE* f = fopen((g_root + "seat_dot.txt").c_str(), "r");
    if (!f) return false;
    char line[512];
    bool found = false;
    while (fgets(line, sizeof line, f)) if (std::string(line).find(color) != std::string::npos) found = true;
    fclose(f);
    return found;
}

static int run(const std::string& mode) {
    active = true;
    Ent player;
    player.model = PLAYER_KEY;
    W[PLAYER] = player;
    g_pedOk.insert(PLAYER_KEY);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    if (mode == "missing") g_ndb.erase(0x355B131B1FAD3E4Eull);
    CHECK(loadExampleAddon("VehicleSeats.asi"), "load the Vehicle Seats addon");
    frames(8);
    tap(mode == "larp" ? VK_F4 : VK_F7);
    frames(15);
    CHECK(open("Addons") && open("Vehicle Seats"), "open Addons > Vehicle Seats");
    if (g_fail) return 1;
    auto shown = [](const char* s) { return simHasPrefix(simTexts(), s); };
    auto press = [](const char* s) {
        if (!selectRow(s, 15)) return false;
        tap(VK_RETURN); frames(16); return true;
    };
    auto adjust = [](const char* s, int key) {
        if (!selectRow(s, 15)) return false;
        tap(key); frames(20); return true;
    };
    auto back = [] { tap(VK_BACK); frames(15); };
    if (mode == "missing") {
        CHECK(shown("Seat controls unavailable") && !shown("Get in Driver Seat") && !writes, "fail closed without a seat native");
    } else {
        shot("vehicle_seats");
        CHECK(overlay("101015ef"), "entry page draws an aiming dot on foot");
        CHECK(press("Switch Seat") && shown("Get in a vehicle") && !shown("Seat 1"), "no seats on foot");
        CHECK(!overlay("101015ef"), "no dot on the seat list");
        back();
        const auto nearCar = newEnt(1, mkey("banshee"), 1, 0, 0, 0);
        const auto car = newEnt(1, mkey("elegy"), 5, 0, 0, 0);
        passengers = 3;
        g_camYaw = 90;
        CHECK(press("Get in Driver Seat") && !writes && probes >= 1, "no hit never selects the nearest car");
        CHECK(std::fabs(rayLength - 100.f) < 0.01f, "close ray reaches 100 m");
        const int beforeHit = probes;
        hit = nearCar;
        aim = PLAYER;
        CHECK(press("Get in Driver Seat") && !writes && probes == beforeHit, "positive non-vehicle hit blocks fallback");
        aim = dead = car;
        CHECK(press("Get in Driver Seat") && !writes, "reject a destroyed vehicle");
        dead = 0;
        taken = 1;
        CHECK(press("Get in Driver Seat") && !writes, "reject a stale occupant handle");
        taken = 0;
        reserved = 1;
        CHECK(press("Get in Driver Seat") && !writes, "reject an empty but reserved seat");
        reserved = 0;
        CHECK(press("Get in Driver Seat") && writes == 1 && lastVehicle == car && lastSeat == -1,
              "aim wins over the nearer vehicle and row 1 maps to driver");
        CHECK(press("Get in Driver Seat") && writes == 1, "no cross-vehicle jump while seated");
        taken = 2;
        CHECK(press("Switch Seat") && shown("Seat 1 - Driver  [You]") && shown("Seat 2 - Front passenger  [Occupied]") &&
              shown("Seat 4 - Rear right") && !shown("Seat 5"), "four seats with current and occupied indicators");
        shot("switch_seat");
        CHECK(press("Seat 1") && writes == 1, "selecting the current row never reseats the player");
        CHECK(press("Next Available Seat") && lastSeat == 1 && writes == 2, "skip the occupied passenger");
        CHECK(press("Seat 4") && lastSeat == 2 && writes == 3, "direct numbered selection");
        CHECK(press("Next Available Seat") && lastSeat == -1 && writes == 4, "wrap to the driver");
        CHECK(selectRow("Seat 3", 10), "select a free row");
        taken = 14;
        tap(VK_RETURN); frames(18);
        CHECK(writes == 4, "recheck a seat taken before activation");
        CHECK(press("Next Available Seat") && writes == 4, "all other seats taken");
        taken = 0;
        passengers = 0;
        frames(20);
        CHECK(!shown("Seat 2") && press("Next Available Seat") && writes == 4, "single seat hides old rows");
        passengers = 7;
        frames(20);
        CHECK(shown("Seat 8") && press("Seat 8") && lastSeat == 6 && writes == 5, "more than four seats");
        CHECK(selectRow("Seat 1", 12), "select driver before changing vehicle");
        g_playerVeh = nearCar;
        g_simRiderSeat = 0;
        tap(VK_RETURN); frames(20);
        CHECK(writes == 5, "old selection cannot move the player in a different car");
        leaving = true;
        frames(20);
        CHECK(shown("Get in a vehicle") && !shown("Seat 1"), "hide controls while leaving");
        leaving = false;
        passengers = 1000;
        frames(20);
        CHECK(shown("Seat count unavailable") && !shown("Seat 1"), "reject implausible capacity");
        back();
        g_playerVeh = 0;
        aim = 0;
        passengers = 1;
        refuse = true;
        auto before = g_notes.size();
        CHECK(press("Get in Driver Seat") && lastVehicle == nearCar && writes == 6, "use a fresh camera hit");
        frames(85);
        CHECK(writes == 6 && notedSince("Could not confirm", before), "report a refused move without retrying");
        g_camPitch = 0; g_camYaw = 1;  // neither projected point is centered in this fixture
        CHECK(press("Get in Driver Seat") && writes == 6, "ambiguous camera units never guess a vehicle");
        const double logStart = g_simTime;
        aim = car;
        CHECK(press("Get in Driver Seat") && writes == 7, "start one more request");
        g_playerVeh = car;
        g_simRiderSeat = -1;
        frames(80);
        CHECK(writes == 7 && loggedSince("Now in seat 1", logStart), "delayed seating confirmed without a second write");
        CHECK(!overlay("101015ef"), "no dot in a vehicle");
        g_playerVeh = 0;
        refuse = false;
        passengers = 3;
        taken = 1;
        reserved = 2;
        driver = newEnt(0, mkey("player_jason"), 0, 0, 0, 0);
        driven = car;
        CHECK(press("Get in Passenger Seat") && writes == 8 && lastSeat == 1 && !moves && !exits,
              "passenger entry skips the driver and a reserved seat");
        CHECK(press("Switch Seat") && press("Next Available Seat") && lastSeat == 2 && writes == 9, "cycle after boarding");
        back();
        g_playerVeh = 0;
        taken = 15;
        CHECK(press("Get in Passenger Seat") && writes == 9 && !moves && !exits, "full vehicle refuses passenger entry");
        taken = 3;
        reserved = 0;
        aim = driver;
        CHECK(press("Get in Driver Seat") && moves == 1 && movedTo == 1 && !exits && writes == 10 &&
              lastSeat == -1 && lastVehicle == car, "aim through window, move NPC into first free seat and take wheel");
        g_playerVeh = 0;
        taken = 15;
        aim = car;
        CHECK(press("Get in Driver Seat") && moves == 1 && exits == 1 && writes == 11 && lastSeat == -1,
              "full vehicle clears NPC first, then seats player");
        g_playerVeh = 0;
        driven = car;
        taken = 1;
        refuseNpc = true;
        CHECK(press("Get in Driver Seat") && writes == 11 && moves == 2, "wait for the NPC before seating player");
        frames(65);
        CHECK(exits == 2 && writes == 12, "refused relocation falls back to one exit");
        g_playerVeh = 0;
        driven = car;
        taken = 15;
        refuseExit = true;
        press("Get in Driver Seat");
        frames(110);
        CHECK(exits == 3 && writes == 12, "failed exit never overwrites a driver");
        otherPlayer = true;
        CHECK(press("Get in Driver Seat") && exits == 3 && moves == 2 && writes == 12, "never move another player");
        otherPlayer = false;
        taken = 1;
        press("Get in Driver Seat");
        driver = newEnt(0, mkey("player_lucia"), 0, 0, 0, 0);
        frames(75);
        CHECK(exits == 3 && moves == 3 && writes == 12, "a replacement driver cancels the fallback");
        taken = 0;
        W[car].x = W[PLAYER].x + 101.f;
        CHECK(press("Get in Driver Seat") && writes == 12, "close excludes vehicles past 100 m");
        CHECK(adjust("Range", VK_RIGHT) && overlay("ff1838b3"), "medium highlights an eligible target in red");
        shot("seat_target");
        W[car].x = 100;
        CHECK(press("Get in Driver Seat") && writes == 12, "medium excludes 100 m");
        W[car].x = 500;
        CHECK(press("Get in Passenger Seat") && writes == 13 && lastSeat == 0, "medium includes 500 m");
        g_simRiderSeat = -1;
        frames(24);
        CHECK(writes == 14 && g_simRiderSeat == 0, "restore selected passenger after driver shuffle");
        CHECK(press("Release Seat Hold"), "release hold");
        g_simRiderSeat = -1;
        frames(24);
        CHECK(writes == 14 && g_simRiderSeat == -1, "manual release leaves driver alone");
        g_playerVeh = 0;
        aim = hit = 0;
        g_camYaw = 90;
        CHECK(adjust("Range", VK_RIGHT) && std::fabs(rayLength - 3000.f) < 0.01f, "far ray reaches 3 km");
        aim = car;
        CHECK(press("Get in Driver Seat") && writes == 14, "far excludes 500 m");
        W[car].x = 3001;
        CHECK(press("Get in Driver Seat") && press("Get in Passenger Seat") && writes == 14, "range cap applies to both actions");
        W[car].x = 3000;
        CHECK(press("Get in Passenger Seat") && writes == 15 && lastSeat == 0, "far includes 3 km");
        g_playerVeh = 0;
        aim = 0;
        CHECK(adjust("Targeting", VK_RIGHT) && press("Get in Driver Seat") && lastVehicle == car && writes == 16,
              "nearest respects the far lower bound");
        g_playerVeh = 0;
        W[car].x = 5;
        adjust("Range", VK_LEFT); adjust("Range", VK_LEFT);
        CHECK(overlay("ff1838b3") && !overlay("101015ef"), "nearest snaps the marker without a center dot");
        CHECK(press("Get in Passenger Seat") && lastVehicle == nearCar && writes == 17, "snap to closest vehicle");
        taken = 2;
        g_simRiderSeat = -1;
        frames(25);
        CHECK(writes == 17, "shuffle never displaces someone in the old passenger seat");
        taken = 0;
        g_playerVeh = 0;
        adjust("Targeting", VK_LEFT);
        aim = car;
        autoShuffle = true;
        press("Get in Passenger Seat"); frames(100);
        CHECK(writes == 20 && loggedSince("Passenger hold released", 0), "persistent shuffle stops after two corrections");
        autoShuffle = false;
        g_playerVeh = 0;
        frames(36);
        CHECK(selectRow("Get in Driver Seat", 15), "select driver before aim change");
        aim = 0; hit = car;
        const int oldProbes = probes;
        for (int n = 0; n < 25 && probes == oldProbes; ++n) frame();
        aim = nearCar;
        tap(VK_RETURN); frames(16);
        CHECK(writes == 20, "changed target cancels entry");
        g_playerVeh = 0;
        aim = train = car;
        noRailCount = bench = true;
        frames(52);
        CHECK(press("Switch Seat") && shown("Rail transport") && shown("Seat 2 - Front passenger  [You]"),
              "detect rail bench through transport despite empty vehicle handle");
        back();
        CHECK(press("Log Seat Marker") && loggedSince("rail=1 normal=0 aboard=1", 0), "log transport evidence");
        noRailCount = bench = false;
        reservedRail = true;
        frames(32);
        CHECK(press("Get in Passenger Seat") && lastSeat == 1 && writes == 21, "skip a transport-only reservation");
        reservedRail = false;
        g_playerVeh = 0;
        taken = 15;
        driven = car;
        speed = 2.f;
        frames(32);
        CHECK(adjust("Rail Driver Exit", VK_RIGHT) && press("Get in Driver Seat") && !shifts && exits == 3,
              "no takeover of a moving train");
        speed = 0;
        press("Get in Driver Seat");
        speed = 3.f; frames(110);
        CHECK(!shifts && exits == 4 && writes == 21, "cancel delayed rail exit when train starts moving");
        speed = 0;
        press("Get in Driver Seat");
        frames(115);
        CHECK(exits == 5 && shifts == 1 && std::fabs(shiftX + 3.f) < 0.01f && writes == 22 && lastSeat == -1,
              "stopped rail fallback moves the original NPC three metres left and waits for vacancy");
        g_playerVeh = 0;
        driven = car;
        taken = 15;
        adjust("Rail Driver Exit", VK_RIGHT);
        press("Get in Driver Seat");
        frames(115);
        CHECK(shifts == 2 && std::fabs(shiftX - 3.f) < 0.01f && writes == 23, "right platform moves NPC in opposite direction");
        CHECK(!badQueries, "no out-of-range seat queries (%d)", badQueries);
    }
    for (auto& [name, pair] : g_argMismatch) printf("%s pushed %d cells, expected %d\n", name.c_str(), pair.first, pair.second);
    CHECK(g_argMismatch.empty(), "NativeDB cell counts match");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
}  // namespace exampleTest
