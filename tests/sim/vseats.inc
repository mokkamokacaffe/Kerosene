// Vehicle > Seats integration. Input is driven through the real menu.
namespace vseats {
void logMarker();
int& railExitSide();
void railStop();
void reset();
Vehicle currentRail();
Vehicle metroInterior();
bool onBench();
void standUp();
}
namespace seatTest {
bool active = false;
static bool mission, noCamera;
static int kicked, standRequests;
static uint64_t aim, hit, taken, reserved, dead, lastVehicle;
static int passengers, writes, lastSeat, probes, badQueries;
static bool refuse, leaving, refuseNpc, refuseExit, otherPlayer;
static uint64_t driver, driven;
static int moves, exits, movedTo, npcSeat = -1;
static bool npcGuard, playerGuard, forceShuffle, loseDriver;
static float rayLength, speed, shiftX;
static uint64_t train;
static bool bench, autoShuffle, noRailCount, reservedRail;
static int shifts, railSeats = 4, stops;
static bool useScenario, clearSight, obstructed;
static uint64_t scenarioOwner, screenTarget, relay;
static bool findPoint, refuseWarp, refuseBench, detachedBench;
static float interiorX, interiorZ;
static int benchTasks, swaps, warps, modelSeats;
static uint64_t benchUser, pointType = 0x4AC78505;

bool guarded(uint64_t ped) { return g_pflags[std::make_pair(ped, 51)]; }

bool native(const std::string& n) {
    const auto& c = g_cells;
    if (n == "IS_THIS_MODEL_A_TRAIN") g_ret[0] = train && c[0] == W[train].model;
    else if (n == "_IS_PED_ON_TRANSPORT_ENTITY") g_ret[0] = bench && c[0] == PLAYER && c[2] == train;
    else if (n == "_GET_PED_IN_TRANSPORT_SEAT") retEnt(bench && c[0] == train && int(c[2]) == 0 ? PLAYER : 0);
    else if (n == "_IS_TRANSPORT_SEAT_OCCUPIED") g_ret[0] = reservedRail && int(c[2]) == 0;
    else if (n == "GET_VEHICLE_MODEL_NUMBER_OF_SEATS") g_ret[0] = train ? railSeats : (modelSeats ? modelSeats : passengers + 1);
    else if (n == "GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS" && train && c[0] == train)
        retVec(interiorX, 7.71f, interiorZ);
    else if (n == "FIND_SCENARIO_OF_TYPE_HASH")
        retEnt(findPoint && c[2] == (pointType == 0x8438A898 ? 0x8438A898 : 0x4AC78505) ? 0x4444 : 0);
    else if (g_nid == 0x5197855056DBAF4Aull) g_ret[0] = pointType;
    else if (g_nid == 0xAC964F1DA459A66Aull) retEnt(benchUser);
    else if (n == "GET_ENTITY_ATTACHED_TO" && c[0] == PLAYER) retEnt(useScenario && !detachedBench ? scenarioOwner : 0);
    else if (n == "TASK_USE_SCENARIO_POINT") {
        ++benchTasks;
        if (c[0] != PLAYER || c[2] != 0x4444 || c[6] != 1 || benchUser || scenarioOwner != train) ++badQueries;
        if (!refuseBench) { useScenario = true; benchUser = PLAYER; }
    }
    else if (n == "GET_ENTITY_POPULATION_TYPE" && c[0] == driver) g_ret[0] = mission ? 7 : 4;
    else if (n == "CLEAR_PED_TASKS" && c[0] == PLAYER && useScenario) {
        ++standRequests;
        useScenario = false;
        benchUser = 0;
    }
    else if (g_nid == 0x44C88ED01F49E127ull && c[0] == driver) {
        ++kicked;
        if (npcSeat < 0 || driven != g_playerVeh || otherPlayer || mission || g_simCarAir || g_simCarSpeed > .1f) ++badQueries;
        else {
            taken &= ~(1ull << (npcSeat + 1));
            driven = 0;
        }
    }
    else if (g_nid == 0x44C88ED01F49E127ull) {
        ++swaps;
        if (c[0] != PLAYER) ++badQueries;
        else if (!refuseWarp) g_playerVeh = 0;
    }
    else if (n == "IS_PED_USING_ANY_SCENARIO" || n == "PED_HAS_USE_SCENARIO_TASK") g_ret[0] = useScenario;
    else if (n == "_GET_SCENARIO_POINT_TYPE_PED_IS_USING") g_ret[0] = pointType;
    else if (n == "_GET_SCENARIO_POINT_PED_IS_USING") retEnt(useScenario ? 0x4444 : 0);
    else if (n == "DOES_SCENARIO_POINT_EXIST") g_ret[0] = c[0] == 0x4444;
    else if (n == "_GET_SCENARIO_POINT_ENTITY") retEnt(scenarioOwner);
    else if (n == "SET_TRAIN_SPEED") {
        if (train && c[0] == train && g_playerVeh == train && g_simRiderSeat == -1) {
            ++stops;
            speed = fcell(c[2]);
        } else ++badQueries;
    }
    else if (n == "GET_ENTITY_SPEED" && train && c[0] == train) memcpy(&g_ret[0], &speed, 4);
    else if (n == "SET_ENTITY_COORDS_NO_OFFSET" && driver && c[0] == driver) {
        ++shifts;
        shiftX = fcell(c[2]) - W[driver].x;
        taken &= ~1ull;
        driven = 0;
    }
    else if (n == "GET_SCREEN_COORD_FROM_WORLD_COORD" && screenTarget && fcell(c[0]) == W[screenTarget].x) {
        writeFloat(c[2], 0.5f); writeFloat(c[3], 0.5f); g_ret[0] = 1;
    }
    else if (n == "HAS_ENTITY_CLEAR_LOS_TO_ENTITY") g_ret[0] = clearSight && c[2] == screenTarget;
    else if (n == "GET_PED_NEARBY_VEHICLES" && relay) {
        static uint64_t list[7];
        list[2] = c[0] == relay;
        list[5] = screenTarget;
        list[6] = 0xBEEF;
        *reinterpret_cast<uint64_t*>(c[2]) = reinterpret_cast<uint64_t>(list);
    }
    else if (n == "GET_ENTITY_PLAYER_IS_FREE_AIMING_AT") {
        if (aim) { *reinterpret_cast<Entity*>(c[1]) = {aim, 0xBEEF}; g_ret[0] = 1; }
    } else if (n == "IS_GAMEPLAY_CAM_RENDERING") g_ret[0] = !noCamera;
    else if (n == "START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") {
        ++probes;
        const float x = fcell(c[2]) - fcell(c[0]), y = fcell(c[2], 1) - fcell(c[0], 1), z = fcell(c[3]) - fcell(c[1]);
        rayLength = std::sqrt(x*x + y*y + z*z);
        g_ret[0] = 7;
    } else if (n == "GET_SHAPE_TEST_RESULT") {
        *reinterpret_cast<uint64_t*>(c[1]) = (hit || obstructed) ? 1 : 0;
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
        const bool original = driver && driven == c[0] && (seat == -1 || seat == npcSeat);
        if (n == "GET_PED_IN_VEHICLE_SEAT") retEnt(mine ? PLAYER : (taken & bit) ?
            (original ? driver : 0xABC) : 0);
        else g_ret[0] = !mine && !((taken | reserved) & bit);
    } else if (n == "SET_PED_INTO_VEHICLE" || n == "TASK_WARP_PED_INTO_VEHICLE") {
        if (n == "TASK_WARP_PED_INTO_VEHICLE") ++warps;
        if (driver && c[0] == driver) {
            ++moves;
            movedTo = int(c[4]);
            npcGuard = guarded(driver);
            if (movedTo < 0 || movedTo >= passengers || c[2] != driven) { ++badQueries; return true; }
            if (loseDriver) { taken &= ~1ull; driven = 0; }
            else if (!refuseNpc) {
                taken = (taken & ~1ull) | (1ull << (movedTo + 1));
                npcSeat = movedTo;
            }
            return true;
        }
        ++writes;
        lastVehicle = c[2];
        lastSeat = int(c[4]);
        playerGuard = guarded(PLAYER);
        if (!refuse) {
            g_playerVeh = lastVehicle;
            g_simRiderSeat = forceShuffle || (autoShuffle && !playerGuard) ? -1 : lastSeat;
        }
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

int run(const std::string& mode) {
    active = true;
    Ent player;
    player.model = PLAYER_KEY;
    W[PLAYER] = player;
    g_pedOk.insert(PLAYER_KEY);
    if (mode == "missing") g_ndb.erase(0x355B131B1FAD3E4Eull);
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(65);
    tap(mode == "larp" ? VK_F4 : VK_F7);
    frames(15);
    CHECK(open("Vehicle") && open("Seats"), "open Vehicle > Seats");
    if (g_fail) return 1;
    auto shown = [](const char* s) { return simHasPrefix(simTexts(), s); };
    auto back = [] { tap(VK_BACK); frames(15); };
    auto press = [&](const char* s) {
        if (std::string(s) == "Log Seat Marker") { vseats::logMarker(); return true; }
        if (std::string(s) == "Rail Stop") { vseats::railStop(); return true; }
        if (std::string(s) == "Exact Bands") {
            if (!open("Targeting") || !open("Exact Distance Bands")) return false;
            back();
            return selectRow("Get in Driver Seat");
        }
        if (!selectRow(s, 15)) return false;
        tap(VK_RETURN); frames(16); return true;
    };
    auto adjust = [&](const char* s, int key) {
        if (std::string(s) == "Rail Driver Exit") { ++vseats::railExitSide(); return true; }
        if (!open("Targeting") || !selectRow(s, 15)) return false;
        tap(key); frames(20);
        back();
        if (!selectRow("Get in Driver Seat")) return false;
        frames(20);
        return true;
    };
    if (mode == "missing") {
        CHECK(shown("Seat controls unavailable") && !shown("Get in Driver Seat") && !writes, "fail closed without a seat native");
    } else {
        shot("vehicle_seats");
        CHECK(press("Targeting") && shown("Targeting Method") && shown("Range") &&
              shown("Show Targeting Dot") && shown("Highlight Target"), "targeting options grouped together");
        CHECK(press("Show Targeting Dot") && !overlay("101015ef"), "hide dot independently");
        CHECK(press("Show Targeting Dot"), "restore dot");
        back();
        CHECK(selectRow("Get in Driver Seat"), "focus entry for targeting");
        CHECK(overlay("101015ef"), "entry page draws an aiming dot on foot");
        CHECK(press("Switch Seat") && shown("Get in a vehicle") && !shown("Seat 1"), "no seats on foot");
        CHECK(!overlay("101015ef"), "no dot on the seat list");
        back();
        back();
        CHECK(open("Trains & Railway") && open("Passenger Management") && selectRow("Board Train") &&
              overlay("101015ef"), "boarding a train shares the on-foot free aim dot");
        CHECK(selectRow("Stand Up") && !overlay("101015ef"), "no boarding dot over untargeted controls");
        back();
        CHECK(open("Driver Controls") && selectRow("Take Driver Seat") && overlay("101015ef"),
              "taking a targeted cab shares the aiming dot");
        back(); back();
        CHECK(open("Seats"), "return to regular seats");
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
        CHECK(press("Get in Driver Seat") && writes == 1, "cannot board the current vehicle through targeting");
        taken = 2;
        CHECK(press("Switch Seat") && shown("Seat 1 - Driver  [You]") && shown("Seat 2 - Front passenger  [Occupied]") &&
              shown("Seat 4 - Rear right") && !shown("Seat 5"), "four seats with current and occupied indicators");
        shot("switch_seat");
        CHECK(press("Seat 1") && writes == 1, "selecting the current row never reseats the player");
        CHECK(press("Next Available Seat") && lastSeat == 1 && writes == 2, "skip the occupied passenger");
        CHECK(press("Seat 4") && lastSeat == 2 && writes == 3, "direct numbered selection");
        CHECK(guarded(PLAYER), "passenger hold remains armed between passenger seats");
        CHECK(press("Next Available Seat") && lastSeat == -1 && writes == 4 && !guarded(PLAYER), "wrap and release the guard");
        CHECK(selectRow("Seat 3", 10), "select a free row");
        taken = 14;
        tap(VK_RETURN); frames(18);
        CHECK(writes == 4, "recheck a seat taken before activation");
        CHECK(press("Next Available Seat") && writes == 4, "all other seats taken");
        taken = 0;
        passengers = 0;
        frames(20);
        CHECK(!shown("Seat 2") && !shown("Next Available Seat") && writes == 4, "single seat hides old rows");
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
        noCamera = true;
        CHECK(press("Get in Driver Seat") && writes == 6, "an unavailable gameplay camera cannot target a stale hit");
        noCamera = false;
        const double logStart = g_simTime;
        aim = car;
        CHECK(press("Get in Driver Seat") && writes == 7, "start one more request");
        g_playerVeh = car;
        g_simRiderSeat = -1;
        frames(80);
        CHECK(writes == 7 && loggedSince("Now in seat 1", logStart), "delayed seating confirmed without a second write");
        CHECK(overlay("101015ef"), "targeting stays active for hops while seated");
        g_playerVeh = 0;
        refuse = false;
        passengers = 3;
        taken = 1;
        reserved = 2;
        driver = newEnt(0, mkey("player_jason"), 0, 0, 0, 0);
        driven = car;
        CHECK(press("Get in Passenger Seat") && writes == 8 && lastSeat == 1 && !moves && !exits,
              "passenger entry skips the driver and a reserved seat");
        CHECK(playerGuard && guarded(PLAYER) && driven == car, "protect passenger before boarding, leave NPC driving");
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
        CHECK(npcGuard && !guarded(driver), "NPC protected before transfer and released after driver entry");
        frames(130);
        CHECK(loggedSince("AFTER_HANDOFF original=seated", 0), "verify the same NPC after the handoff");
        g_playerVeh = 0;
        aim = car;
        taken = 15;
        npcSeat = -1;
        CHECK(press("Get in Driver Seat") && exits == 0 && writes == 10 && moves == 1, "full road vehicle keeps the driver");
        taken = 1;
        refuseNpc = true;
        CHECK(press("Get in Driver Seat") && writes == 10 && moves == 2, "wait for the NPC before seating player");
        frames(95);
        CHECK(moves == 3 && movedTo == 1 && exits == 0 && guarded(driver), "try another free slot instead of ejecting");
        frames(200);
        CHECK(exits == 0 && writes == 10 && moves == 4 && !guarded(driver), "refusal cancels and restores NPC flag");
        refuseNpc = false;
        loseDriver = true;
        press("Get in Driver Seat");
        frames(105);
        CHECK(!driven && !exits && writes == 10 && !guarded(driver), "driver disappearance is not a successful transfer");
        loseDriver = false;
        driven = car;
        taken = 1;
        otherPlayer = true;
        CHECK(press("Get in Driver Seat") && exits == 0 && moves == 5 && writes == 10, "never move another player");
        otherPlayer = false;
        refuseNpc = true;
        press("Get in Driver Seat");
        const auto original = driver;
        driver = newEnt(0, mkey("player_lucia"), 0, 0, 0, 0);
        frames(100);
        CHECK(!exits && moves == 6 && writes == 10 && !guarded(original), "replacement driver cancels handoff");
        // First slot refuses. Observe during the wait, then let the NPC take the second.
        press("Get in Driver Seat");
        std::string request;
        for (const auto& line : g_logs) {
            const auto start = line.find("SEAT #"), end = line.find(" RESEAT original");
            if (start != std::string::npos && end != std::string::npos) request = line.substr(start, end - start);
        }
        press("Log Seat Marker");
        refuseNpc = false;
        frames(225);
        CHECK(!exits && moves == 8 && movedTo == 1 && writes == 11 && g_playerVeh == car && g_simRiderSeat == -1,
              "retry succeeds with the same NPC in the next free passenger seat");
        CHECK(!request.empty() && loggedSince(request + " RESEAT", 0) == 2 &&
              loggedSince(request + " AFTER_HANDOFF original=seated", 0) == 1,
              "intervening manual marker keeps both attempts and the follow-up on the original ID");
        g_playerVeh = 0;
        taken = 0;
        driven = 0;
        writes = 0;

        W[car].x = 101;
        CHECK(press("Get in Driver Seat") && !writes, "close excludes vehicles past 100 m");
        CHECK(adjust("Range", VK_RIGHT) && overlay("ff409ebf"), "medium highlights an eligible target in pink");
        shot("seat_target");
        W[car].x = 100;
        frames(22);
        CHECK(overlay("ff409ebf"), "medium retains close targets by default");
        CHECK(press("Exact Bands") && press("Get in Driver Seat") && !writes, "optional medium band excludes 100 m");
        W[car].x = 500;
        autoShuffle = true;
        CHECK(press("Get in Passenger Seat") && writes == 1 && lastSeat == 0 && g_simRiderSeat == 0 && playerGuard,
              "medium includes 500 m, flag 51 prevents a vacancy shuffle before it begins");
        autoShuffle = false;
        g_simRiderSeat = -1;
        frames(24);
        CHECK(writes == 2 && g_simRiderSeat == 0, "restore selected passenger after external shuffle");
        CHECK(press("Log Seat Marker") && loggedSince("HOLD expected=2 corrections=1 flag51=1", 0),
              "marker distinguishes passenger target and live flag from actual script seat");
        CHECK(press("Release Seat Hold") && !guarded(PLAYER), "release hold restores original player setting");
        g_simRiderSeat = -1;
        frames(24);
        CHECK(writes == 2 && g_simRiderSeat == -1, "manual release leaves driver alone");
        g_playerVeh = 0;
        aim = hit = 0;
        g_camYaw = 90;
        CHECK(adjust("Range", VK_RIGHT) && std::fabs(rayLength - 2500.f) < 0.01f, "last clear segment goes from 500 to 3000 m");
        aim = car;
        CHECK(press("Get in Driver Seat") && writes == 2, "optional far band excludes 500 m");
        W[car].x = 3001;
        CHECK(press("Get in Driver Seat") && press("Get in Passenger Seat") && writes == 2, "range cap applies to both actions");
        W[car].x = 3000;
        g_pflags[std::make_pair(PLAYER, 51)] = true;
        CHECK(press("Get in Passenger Seat") && writes == 3 && lastSeat == 0, "far includes 3 km");
        g_playerVeh = 0;
        frames(26);
        CHECK(guarded(PLAYER), "preserve an existing flag on exit");
        g_pflags[std::make_pair(PLAYER, 51)] = false;
        aim = 0;
        CHECK(adjust("Targeting", VK_RIGHT) && press("Get in Driver Seat") && lastVehicle == car && writes == 4,
              "nearest respects exact far lower bound");
        g_playerVeh = 0;
        W[car].x = 850;
        screenTarget = car;
        relay = driver;
        frames(40);
        CHECK(overlay("ff409ebf") && press("Log Seat Marker") && loggedSince("source=nearest candidates=1", 0),
              "extend nearest beyond the player list through a nearby pedestrian");
        adjust("Targeting", VK_LEFT);
        clearSight = true;
        obstructed = true;
        frames(24);
        CHECK(press("Get in Driver Seat") && writes == 4 && !overlay("ff409ebf"), "terrain hit blocks screen fallback");
        obstructed = false;
        clearSight = false;
        CHECK(press("Get in Driver Seat") && writes == 4, "screen candidate requires clear line of sight");
        clearSight = true;
        frames(25);
        CHECK(overlay("ff409ebf") && press("Get in Driver Seat") && writes == 5 && lastVehicle == car &&
              loggedSince("source=screen-los", 0), "far camera miss can recover a clear loaded car under the dot");
        g_playerVeh = 0;
        relay = screenTarget = 0;
        clearSight = false;
        W[car].x = 5;
        aim = car;
        press("Exact Bands");
        frames(24);
        CHECK(overlay("ff409ebf") && press("Get in Passenger Seat") && writes == 6, "far also keeps nearby targets by default");
        leaving = true;
        frames(20);
        CHECK(!guarded(PLAYER), "release on exit task");
        leaving = false;
        g_playerVeh = 0;
        adjust("Targeting", VK_RIGHT);
        adjust("Range", VK_LEFT); adjust("Range", VK_LEFT);
        CHECK(overlay("ff409ebf") && !overlay("101015ef"), "nearest snaps the marker without a center dot");
        CHECK(press("Get in Passenger Seat") && lastVehicle == nearCar && writes == 7, "snap to closest vehicle");
        taken = 2;
        g_simRiderSeat = -1;
        frames(54);
        CHECK(writes == 7 && !guarded(PLAYER), "shuffle never displaces someone in the old passenger seat");
        taken = 0;
        g_playerVeh = 0;
        adjust("Targeting", VK_LEFT);
        aim = car;
        forceShuffle = true;
        press("Get in Passenger Seat"); frames(100);
        CHECK(writes == 10 && !guarded(PLAYER) && loggedSince("Passenger hold released", 0), "persistent shuffle stops after two corrections");
        forceShuffle = false;
        g_playerVeh = 0;
        frames(36);
        CHECK(selectRow("Get in Driver Seat", 15), "select driver before aim change");
        aim = 0; hit = car;
        const int oldProbes = probes;
        for (int n = 0; n < 25 && probes == oldProbes; ++n) frame();
        aim = nearCar;
        tap(VK_RETURN); frames(16);
        CHECK(writes == 10, "changed target cancels entry");

        // Replay observed rail behavior: no passenger slots and no ordinary ride
        // association while sitting manually. Never invent a numbered seat.
        g_playerVeh = 0;
        aim = train = car;
        noRailCount = true;
        railSeats = 1;
        passengers = 0;
        frames(40);
        CHECK(press("Get in Passenger Seat") && writes == 10 && !exits && !shifts, "metro with no passenger slots stays untouched");
        CHECK(press("Log Seat Marker") && loggedSince("rail=1 normal=0 aboard=0", 0) &&
            loggedSince("rawPassengers=0 total=1", 0), "record driver-only metro capacity");
        const auto oldModel = W[train].model;
        W[train].model = mkey("metrotrain2");
        interiorX = -.22f;
        interiorZ = 2.14f;
        CHECK(vseats::metroInterior().a == train && !vseats::currentRail().valid() && !vseats::onBench(),
              "manual metro interior identifies a passenger target only, never an occupied seat");
        interiorX = 2.5f;
        CHECK(!vseats::metroInterior().valid(), "platform beside the metro is outside the interior");
        interiorX = 0;
        interiorZ = 4.f;
        CHECK(!vseats::metroInterior().valid(), "metro roof is outside the passenger compartment");
        interiorZ = 0;
        W[train].model = oldModel;
        useScenario = true;
        CHECK(press("Log Seat Marker") && loggedSince("scenario=1 task=1", 0) &&
            press("Switch Seat") && shown("Get in a vehicle"), "nearby train and unrelated activity do not imply a ride");
        back();
        scenarioOwner = train;
        frames(60);
        CHECK(press("Log Seat Marker") && loggedSince("point=1 ownerIsCar=1", 0), "capture the actual scenario owner");
        CHECK(press("Switch Seat") && shown("Rail transport - bench") && !shown("Seat 2"),
              "identify activity on the carriage without fabricating a seat");
        back();
        useScenario = false;
        scenarioOwner = 0;
        railSeats = 4;
        passengers = 3;
        bench = true;
        frames(52);
        CHECK(press("Switch Seat") && shown("Rail transport") && shown("Seat 2 - Front passenger  [You]"),
              "detect rail bench through transport despite empty vehicle handle");
        back();
        CHECK(press("Log Seat Marker") && loggedSince("rail=1 normal=0 aboard=1", 0), "log transport evidence");
        noRailCount = bench = false;
        reservedRail = true;
        frames(32);
        CHECK(press("Get in Passenger Seat") && lastSeat == 1 && writes == 11, "skip a transport-only reservation");
        reservedRail = false;
        g_playerVeh = 0;
        taken = 1;
        passengers = 0;
        railSeats = 1;
        driven = car;
        refuseExit = true;
        frames(40);
        CHECK(vseats::railExitSide() == 1, "rail driver exit defaults to left three metres");
        vseats::railExitSide() = 0;
        CHECK(press("Get in Driver Seat") && !shifts && !exits && !shown("Rail Stop"), "respect disabled rail exit, stop is driver only");
        speed = 2.f;
        CHECK(adjust("Rail Driver Exit", VK_RIGHT) && press("Get in Driver Seat") && !shifts && !exits,
              "no takeover of a moving train");
        speed = 0;
        press("Get in Driver Seat");
        speed = 3.f; frames(110);
        CHECK(!shifts && exits == 1 && writes == 11, "cancel delayed rail exit when train starts moving");
        speed = 0;
        press("Get in Driver Seat");
        frames(115);
        CHECK(exits == 2 && shifts == 1 && std::fabs(shiftX + 3.f) < 0.01f && writes == 12 && lastSeat == -1,
              "stopped rail fallback moves the original NPC three metres left and waits for vacancy");
        speed = 34.14f;
        CHECK(press("Rail Stop") && speed == 0 && stops == 1 && loggedSince("BEFORE_STOP", 0), "driver can request one rail stop");
        speed = 3.f;
        frames(82);
        CHECK(stops == 1 && speed == 3.f && loggedSince("speed=3.00m/s", 0), "log rebound without overriding cruise");
        speed = 0;
        g_playerVeh = 0;
        driven = car;
        taken = 1;
        frames(36);
        adjust("Rail Driver Exit", VK_RIGHT);
        press("Get in Driver Seat");
        frames(115);
        CHECK(shifts == 2 && std::fabs(shiftX - 3.f) < 0.01f && writes == 13, "right platform moves NPC in opposite direction");
        // A manual bench has a point on the carriage but no passenger index.
        g_playerVeh = 0;
        taken = 1;
        driven = car;
        useScenario = true;
        scenarioOwner = car;
        frames(50);
        CHECK(press("Switch Seat") && shown("Seat 1 - Driver  [Occupied]"), "show occupied cab from the bench");
        speed = 5.f;
        CHECK(press("Seat 1") && exits == 3 && !g_playerVeh, "keep a moving train driver at the controls");
        speed = 0;
        press("Seat 1"); frames(120);
        CHECK(g_playerVeh == car && g_simRiderSeat == -1 && shifts == 3, "allow a stopped cab handoff from the bench");
        back();
        useScenario = false;
        g_playerVeh = 0;
        findPoint = true;
        scenarioOwner = nearCar;
        frames(45);
        CHECK(press("Get in Passenger Seat") && !benchTasks, "reject a point on the next carriage");
        scenarioOwner = car;
        pointType = 1;
        CHECK(press("Get in Passenger Seat") && !benchTasks, "reject an unrelated interaction on the train");
        pointType = 0x4AC78505;
        benchUser = driver;
        CHECK(press("Get in Passenger Seat") && !benchTasks, "leave an occupied bench alone");
        benchUser = 0;
        CHECK(press("Get in Passenger Seat") && benchTasks == 1 && loggedSince("BENCH confirmed", 0) &&
              !g_playerVeh, "verify the observed carriage point and attachment independently of car seats");
        CHECK(vseats::onBench(), "an active scenario owned by the right carriage identifies the bench");
        vseats::standUp();
        CHECK(!vseats::onBench() && standRequests == 1, "stand up ends only a verified bench task");
        vseats::standUp();
        CHECK(standRequests == 1, "ignore stand-up request away from a bench");
        pointType = 0x8438A898;
        detachedBench = true;
        frames(40);
        CHECK(press("Get in Passenger Seat") && benchTasks == 2 && vseats::onBench() && !g_playerVeh,
              "second bus sit type verifies through the point user without an attachment");
        benchUser = driver;
        CHECK(!vseats::onBench(), "a different point user invalidates the seat");
        benchUser = PLAYER;
        frames(40);
        vseats::standUp();
        CHECK(standRequests == 2 && !vseats::onBench(), "leave a verified second-type bench exactly once");
        detachedBench = false;
        pointType = 0x4AC78505;
        refuseBench = true;
        frames(40);
        press("Get in Passenger Seat"); frames(250);
        CHECK(benchTasks == 3 && loggedSince("BENCH unconfirmed", 0), "refused bench times out without a repeated request");
        train = 0;
        scenarioOwner = 0;
        taken = 0;
        passengers = 1;
        aim = car;
        g_playerVeh = nearCar;
        g_simRiderSeat = -1;
        frames(48);
        CHECK(press("Get in Passenger Seat") && g_playerVeh == car && g_simRiderSeat == 0, "hop to another passenger seat");
        aim = nearCar;
        frames(26);
        CHECK(press("Get in Driver Seat") && g_playerVeh == nearCar && g_simRiderSeat == -1, "hop directly to another driver seat");
        aim = car;
        driven = car;
        npcSeat = -1;
        taken = 1;
        frames(26);
        CHECK(press("Get in Driver Seat") && g_playerVeh == car && npcSeat == 0 && g_simRiderSeat == -1,
              "relocate the same NPC before leaving the source vehicle");
        g_simRiderSeat = 0;
        taken = 1; npcSeat = -1;
        frames(35);
        CHECK(press("Switch Seat") && press("Seat 1") && !swaps && g_simRiderSeat == 0,
              "full cockpit asks for a second selection");
        refuseWarp = true;
        CHECK(press("Seat 1") && swaps == 1 && g_simRiderSeat == 0 && npcSeat == -1, "refused release never moves the pilot");
        refuseWarp = false;
        refuseNpc = true;
        CHECK(press("Seat 1") && press("Seat 1") && swaps == 2 && g_playerVeh == car && g_simRiderSeat == 0 &&
              npcSeat == -1, "restore original passenger on refused pilot relocation");
        refuseNpc = false;
        CHECK(press("Seat 1") && press("Seat 1") && swaps == 3 && g_playerVeh == car && g_simRiderSeat == -1 &&
              npcSeat == 0 && !guarded(driver), "full cockpit swaps the two occupants with no NPC exit");
        passengers = 3;
        npcSeat = -1;
        g_simRiderSeat = 0;
        taken = 1;
        frames(23);
        CHECK(press("Seat 1") && g_simRiderSeat == -1 && npcSeat == 1 && swaps == 3,
              "an extra seat avoids the full swap");
        taken = 0; driven = 0;
        modelSeats = 3;
        CHECK(press("Seat 2") && g_simRiderSeat == 0, "select an ordinary passenger position");
        g_pflags[std::make_pair(PLAYER, 51)] = false;
        frames(24);
        CHECK(guarded(PLAYER), "rearm a cleared passenger flag while still in position");
        const auto priorWarps = warps;
        CHECK(press("Seat 4") && warps > priorWarps && g_simRiderSeat == 2, "use the separate task for an extra position");
        g_simRiderSeat = 0;
        frames(45);
        CHECK(g_simRiderSeat == 2, "restore a hold after the game slides the rider into the cabin");
        for (int i = 0; i < 2; ++i) { g_simRiderSeat = -1; frames(45); }
        CHECK(g_simRiderSeat == 0, "repeated exterior shuffle returns to the previous passenger position");
        driven = car; taken = 1; npcSeat = -1;
        const auto priorWrites = writes;
        CHECK(press("Seat 4") && writes == priorWrites && g_simRiderSeat == 0, "protect driver from an unstable position");
        modelSeats = 12;
        frames(24);
        CHECK(!shown("Seat 5"), "a model-only capacity cannot invent additional live seats");
        W[car].model = 0xAFB9906D03F76A66ull;
        passengers = 5;
        modelSeats = 6;
        frames(24);
        CHECK(shown("Seat 5 - Unstable") && press("Seat 5") && writes == priorWrites,
              "protect driver at the recorded six-position minivan hold");
        W[car].model = 0x2F81C06CC0A606B0ull;
        passengers = 4;
        modelSeats = 5;
        frames(24);
        CHECK(shown("Seat 4 - Unstable") && press("Seat 4") && writes == priorWrites,
              "protect driver at the recorded five-position hold");
        passengers = 16;
        frames(25);
        CHECK(!shown("Seat 1") && shown("Seat count unavailable"), "reject beyond the 16-position script bound");
        back();
        vseats::reset();
        g_playerVeh = car;
        g_simRiderSeat = -1;
        passengers = 3;
        modelSeats = 4;
        taken = 2;
        npcSeat = 0;
        driven = car;
        g_simSeat = true;
        g_simCarSpeed = 0;
        CHECK(press("Kick Passengers Out") && shown("Seat 2") && !shown("Seat 1"), "list passengers, never the driver");
        CHECK(press("Kick All Passengers") && !kicked, "request group confirmation");
        g_simCarAir = true;
        CHECK(press("Kick All Passengers") && !kicked, "no exits in the air");
        g_simCarAir = false;
        g_simCarSpeed = 4;
        CHECK(press("Seat 2") && !kicked, "no exits while moving");
        g_simCarSpeed = 0;
        CHECK(selectRow("Seat 2"), "select rider");
        mission = true;
        tap(VK_RETURN); frames(12);
        CHECK(!kicked, "reject a newly protected mission passenger");
        mission = false;
        otherPlayer = true;
        frames(60);
        CHECK(!shown("Seat 2") && !kicked, "never list a second player");
        otherPlayer = false;
        frames(60);
        CHECK(press("Seat 2") && kicked == 1 && !driven && g_simRiderSeat == -1, "force out selected NPC only");
        driven = car;
        taken = 2;
        frames(60);
        CHECK(press("Kick All Passengers") && kicked == 1, "first group request stays pending");
        driver = newEnt(0, mkey("player_jason"), 0, 0, 0, 0);
        CHECK(press("Kick All Passengers") && kicked == 1, "reject a replacement passenger before confirmation");
        frames(60);
        CHECK(press("Kick All Passengers") && kicked == 1 && press("Kick All Passengers") && kicked == 2,
              "confirm group removal of current occupants");
        CHECK(!badQueries, "no out-of-range seat queries or invalid kicks (%d)", badQueries);
    }
    for (auto& [name, pair] : g_argMismatch) printf("%s pushed %d cells, expected %d\n", name.c_str(), pair.first, pair.second);
    CHECK(g_argMismatch.empty(), "NativeDB cell counts match");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
}  // namespace seatTest
