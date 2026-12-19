// Native Vehicle > Doors and the shared rail page. Layouts are synthetic.
namespace vdoors {
void recoverAfterReload();
void logMarker();
bool mapped(Vehicle, int);
bool closed(Vehicle, int);
void group(Vehicle, int, bool);
}
namespace doorTest {
struct Slot { bool present = false, broken = false; float angle = 0; };
static std::map<uint64_t, std::array<Slot, 12>> layouts;
static int writes, queries, invalidCalls;
static bool ignoreCommand;
static uint64_t train, coach;
static float speed;
static int reported;
static constexpr uint64_t existsId = 0x668E1BDBC2DA5019ull;
static constexpr uint64_t brokenId = 0x1CCF9BB8A9653CFAull;
static constexpr uint64_t angleId = 0x098A5D55219FEBD4ull;
static constexpr uint64_t openId = 0x5B98DBEDAAF31C6Dull;
static constexpr uint64_t shutId = 0xE02F15F695C3DB46ull;

static bool native() {
    if (g_nid == 0x187C68171888220Cull) { g_ret[0] = reported; return true; }
    if (g_nid == 0x3E120E8B03F73707ull) {
        g_ret[0] = train && g_cells[0] == W[train].model;
        return true;
    }
    if (g_nid == 0xB3246CD32F04F6C5ull) {
        retEnt(train && g_cells[0] == train ? (g_cells[2] == 0 ? train : g_cells[2] == 1 ? coach : 0) : 0);
        return true;
    }
    if (train && g_nid == 0x5ACC207E04945AEFull && (g_cells[0] == train || (coach && g_cells[0] == coach))) {
        std::memcpy(g_ret, &speed, sizeof speed);
        return true;
    }
    if (g_nid == 0x9FEA8FB799F9C643ull) { // IS_PED_EXITING_TRANSPORT
        g_ret[0] = g_simExitIn > 0;
        return true;
    }
    if (g_nid != existsId && g_nid != brokenId && g_nid != angleId && g_nid != openId && g_nid != shutId)
        return false;
    ++queries;
    if (g_cells.size() < 3 || (g_cells[0] != g_playerVeh && (!coach || g_cells[0] != coach)) || g_cells[1] != 0xBEEF ||
        !alive(g_cells[0]) || g_cells[2] >= (train && g_cells[0] == train && reported == 12 ? 12u : 6u)) {
        ++invalidCalls;
        return true;
    }
    auto& slot = layouts[g_cells[0]][g_cells[2]];
    if (g_nid == existsId) g_ret[0] = slot.present;
    else if (!slot.present) ++invalidCalls;
    else if (g_nid == brokenId) g_ret[0] = slot.broken;
    else if (slot.broken) ++invalidCalls;
    else if (g_nid == angleId) std::memcpy(g_ret, &slot.angle, sizeof slot.angle);
    else {
        ++writes;
        if (g_cells.size() != (g_nid == openId ? 5u : 4u) || g_cells[3] ||
            (g_nid == openId && g_cells[4])) ++invalidCalls;
        if (!ignoreCommand) slot.angle = g_nid == openId ? 1.f : 0.f;
    }
    return true;
}

static bool shown(const char* label) { return simHasPrefix(simTexts(), label); }

// Lists start at Auto. Right selects Force Open, Force Closed, then Auto again.
static bool step(const char* label, int key = VK_RIGHT) {
    if (!selectRow(label, 20)) return false;
    tap(key);
    frames(10);
    return true;
}

static int run(bool unsupported) {
    active = true;
    Ent player;
    player.model = PLAYER_KEY;
    W[PLAYER] = player;
    g_pedOk.insert(PLAYER_KEY);
    if (unsupported) {
        g_ndb.erase(angleId);
        g_playerVeh = newEnt(1, mkey("banshee"), 1.f, 2.f, 3.f, 0.f);
    }
    DllMain((HMODULE)0x5000, DLL_PROCESS_ATTACH, nullptr);
    frames(60);
    const int menuKey = std::getenv("KEROSENE_SIM_LAYER") ? VK_F4 : VK_F7;
    tap(menuKey);
    frames(10);
    CHECK(open("Vehicle") && open("Doors"), "navigate to Vehicle > Doors");
    if (g_fail) return 1;
    if (unsupported) {
        CHECK(shown("Door controls unavailable") && !queries, "missing native disables controls");
    } else {
        CHECK(shown("Get in a vehicle") && !queries, "on foot, no door probes");
        const auto bus = newEnt(1, mkey("bus2"), 1.f, 2.f, 3.f, 0.f);
        auto& b = layouts[bus];
        b[2].present = b[3].present = true;
        b[4] = {true, true, 0.f};
        g_playerVeh = bus;
        frames(15);
        bool& flag = g_pflags[{PLAYER, 546}];
        CHECK(shown("Front Right  [Closed]") && shown("Rear Right  [Closed]") &&
              !shown("Front Left") && !shown("Rear Left") && !shown("Hood") && !shown("Trunk"),
              "only intact sparse slots appear");
        const int page = ui::testPageByTitle("Doors");
        CHECK(ui::testRowValue(page, "Front Right") == "Auto", "binding finds the closed passenger door");
        CHECK(step("Front Right") && b[2].angle == 1 && b[3].angle == 0 && writes == 1 && !flag,
              "front opens independently, player flag unchanged by default");
        CHECK(ui::testRowValue(page, "Front Right") == "Force Open", "binding still finds the open passenger door");
        CHECK(step("Rear Right") && b[2].angle == 1 && b[3].angle == 1 && writes == 2, "rear opens too");
        CHECK(step("Front Right") && b[2].angle == 0 && b[3].angle == 1 && writes == 3,
              "front closes with rear still open");
        const double at = g_simTime;
        vdoors::logMarker();
        CHECK(loggedSince("vehicle-doors:", at) && loggedSince("snapshot", at) &&
              loggedSince("slot=2", at) && loggedSince("angle=", at) && loggedSince("model=", at) && writes == 3,
              "read-only door snapshot");
        tap(menuKey);
        b[2].angle = 1.f;
        b[3].angle = 0.f;
        frames(150);
        CHECK(b[2].angle == 0 && b[3].angle == 1 && writes == 5, "both holds correct drift with the menu shut");
        tap(menuKey);
        frames(12);
        CHECK(step("Front Right") && step("Rear Right", VK_LEFT), "return both to Auto");
        b[3].angle = .35f;
        frames(120);
        CHECK(shown("Rear Right  [Ajar]") && writes == 5, "Auto reports partial movement without fighting it");
        CHECK(selectRow("Front Right", 20), "select a closed door");
        b[2].angle = 1.f;  // The game opens it before the key press.
        tap(VK_RIGHT);
        frames(12);
        CHECK(b[2].angle == 1 && writes == 5 && shown("Front Right  [Open]"), "Force Open never toggles a stale row shut");
        CHECK(open("Release All"), "release without changing the physical position");
        b[2].angle = 0.f;
        ignoreCommand = true;
        CHECK(step("Front Right") && shown("Front Right  [Closed]"), "a refused command does not fake an open state");
        frames(480);
        ignoreCommand = false;
        const int stopped = writes;
        frames(180);
        CHECK(stopped > 6 && stopped <= 9 && stopped == writes && b[2].angle == 0, "bounded retries then release");
        CHECK(step("Rear Right") && b[3].angle == 1, "Force Open on a partially open door");
        b[2].angle = NAN;
        b[3].broken = true;
        frames(14);
        CHECK(shown("No operable doors") && !shown("Rear Right") && !shown("Front Right"),
              "broken and invalid slots disappear");
        b[2].angle = b[3].angle = 0.f;
        b[3].broken = false;
        frames(120);
        CHECK(b[3].angle == 0 && selectRow("Front Right", 20), "repairs do not revive stale holds");

        const auto plane = newEnt(1, mkey("shamal"), 1.f, 2.f, 3.f, 0.f);
        auto& p = layouts[plane];
        p[0].present = p[5].present = true;
        const int beforeSwitch = writes;
        g_playerVeh = plane;
        tap(VK_RIGHT);
        frames(15);
        CHECK(writes == beforeSwitch && shown("Front Left") && shown("Trunk / Cargo") && !shown("Front Right"),
              "switching vehicles drops the previous selection");
        CHECK(step("Trunk / Cargo") && p[5].angle == 1 && p[0].angle == 0, "slot five with slots one through four absent");
        CHECK(step("Front Left") && step("Trunk / Cargo") && p[0].angle == 1 && p[5].angle == 0,
              "closing cargo leaves the passenger slot open");
        reported = 8;
        frames(14);
        CHECK(!shown("2 operable slots / 8 doors reported") && shown("Front Left") && !invalidCalls,
              "reported count above six never causes probing beyond script IDs 0 through 5");
        reported = 0;
        W[plane].deleted = true;
        tap(VK_RIGHT);
        frames(12);
        CHECK(writes == beforeSwitch + 3 && shown("Get in a vehicle"), "a despawned vehicle receives no commands");

        const auto car = newEnt(1, mkey("banshee"), 1.f, 2.f, 3.f, 0.f);
        g_playerVeh = car;
        auto& slots = layouts[car];
        slots[0].present = slots[2].present = true;
        frames(12);
        CHECK(shown("Front Left") && shown("Front Right") && !shown("Rear Left"), "two-door passenger slot is 2");
        for (auto& slot : slots) slot.present = true;
        frames(12);
        CHECK(open("Door Groups") && step("Front Doors") && slots[0].angle && slots[2].angle &&
              !slots[1].angle && !slots[3].angle && !slots[4].angle && !slots[5].angle,
              "grouping uses script IDs 0 and 2 for front doors");
        CHECK(step("Front Doors") && step("Front Doors") && !slots[0].angle && !slots[2].angle,
              "close and release front doors");
        CHECK(step("Rear Cargo Doors") && slots[5].angle && !slots[1].angle && !slots[3].angle,
              "cargo group is independent of passenger doors");
        CHECK(step("Rear Cargo Doors") && step("Rear Cargo Doors") && !slots[5].angle,
              "release cargo group before testing individual slots");
        tap(VK_BACK); frames(10);
        bool independent = true;
        const char* names[] = {"Front Left", "Front Right", "Rear Left", "Rear Right", "Hood", "Trunk / Cargo"};
        const int physical[] = {0, 2, 1, 3, 4, 5};
        const int initial = writes;
        for (int i = 0; i < 6; ++i) {
            independent &= step(names[i]);
            for (int j = 0; j < 6; ++j) independent &= slots[j].angle == (physical[i] == j ? 1.f : 0.f);
            independent &= step(names[i]) && slots[physical[i]].angle == 0.f && step(names[i]);
        }
        CHECK(independent && writes == initial + 12, "all six labels target the right script slots");

        CHECK(step("All Doors") && slots[0].angle && slots[1].angle && slots[2].angle && slots[3].angle &&
              !slots[4].angle && !slots[5].angle, "All Doors opens the cabin only");
        CHECK(step("Front Right") && !slots[2].angle && ui::testRowValue(page, "All Doors") == "Mixed",
              "independent adjustment leaves a mixed set");
        CHECK(step("All Doors", VK_LEFT) && !slots[0].angle && !slots[1].angle && !slots[3].angle,
              "All Doors can close mixed cabin doors");
        CHECK(step("All Doors") && ui::testRowValue(page, "All Doors") == "Auto",
              "All Doors wraps to Auto without selecting Mixed");

        CHECK(open("Ignore Open Doors") && step("Rear Left") && !flag, "rear holds do not set the player flag");
        CHECK(step("Front Left") && flag, "optional player flag set for front holds");
        shot("vehicle_doors");
        const auto state = util::dataDir() + L"state.ini";
        std::string marker;
        for (const auto& line : util::readLines(state))
            if (line.find("door_flag_owner=") == 0) marker = line;
        CHECK(step("Front Right") && step("Front Left") && flag, "flag retained for the other held front door");
        CHECK(open("Release All") && !flag, "Release All restores the original flag");
        flag = true;
        CHECK(open("Ignore Open Doors") && step("Front Left") && open("Release All") && flag, "pre-existing flag survives");
        vdoors::recoverAfterReload();
        CHECK(flag, "reload after a release leaves another owner's flag alone");
        // Simulate reloading a DLL while it owned the flag. Only the original player in this session matches.
        const auto original = util::readLines(state);
        util::writeFile(state, marker + "-different-session\n");
        vdoors::recoverAfterReload();
        CHECK(flag, "stale ownership never clears the current player flag");
        util::writeFile(state, marker + "\n");
        vdoors::recoverAfterReload();
        CHECK(!flag, "hot reload restores the temporary flag for the original player");
        std::string savedState;
        for (const auto& line : original) savedState += line + "\n";
        util::writeFile(state, savedState);
        flag = false;
        CHECK(open("Ignore Open Doors") && step("Front Right") && flag, "hold passenger door before switching");
        const int held = writes;
        g_playerVeh = bus;
        tap(VK_RIGHT);
        frames(120);
        CHECK(!flag && writes == held && b[2].angle == 0, "switch clears flag and never redirects to the same slot");
        CHECK(open("Ignore Open Doors") && step("Front Right") && flag, "hold front door before effects off");
        tap(VK_BACK);
        tap(VK_BACK);
        CHECK(open("Settings") && open("Experimental Options") && !flag &&
              ui::testRowValue(page, "Front Right") == "Force Open", "disabling EXP only releases the player flag");
        CHECK(open("Experimental Options") && !flag, "enabling EXP does not silently reapply a player flag");
        tap(VK_BACK);
        CHECK(open("Vehicle") && open("Doors") && open("Ignore Open Doors") && flag, "opt back in for the held door");
        tap(VK_BACK);
        tap(VK_BACK);
        CHECK(open("Settings") && open("Turn Everything Off"), "Settings > Turn Everything Off");
        frames(12);
        b[2].angle = 0.f;
        tap(menuKey);
        frames(12);
        const auto before = queries;
        frames(120);
        CHECK(!flag && b[2].angle == 0 && before == queries, "effects off restores flag and stops idle polling");
        tap(menuKey);
        frames(12);
        tap(VK_BACK);
        CHECK(open("Vehicle") && open("Doors"), "return to Vehicle > Doors");
        CHECK(open("Ignore Open Doors") && step("Front Right") && flag, "hold front door before exiting");
        const int atExit = writes;
        g_simExitIn = 100;
        b[2].angle = 0.f;
        frames(90);
        CHECK(!flag && writes == atExit, "beginning an exit stops corrections and restores the player flag");
        frames(30);
        CHECK(shown("Get in a vehicle"), "fully detached from previous vehicle");
        g_playerVeh = bus;
        frames(15);
        CHECK(open("Ignore Open Doors") && step("Front Right") && flag, "enable the flag again after re-entry");
        flag = false;
        frames(30);
        CHECK(!flag && open("Release All"), "do not reapply a player flag that the game cleared");
        train = newEnt(1, mkey("metrotrain2"), 1.f, 2.f, 3.f, 0.f);
        auto& cab = layouts[train];
        for (int i = 0; i < 4; ++i) cab[i].present = true;
        g_playerVeh = train;
        frames(30);
        const Vehicle carRef{train, 0xBEEF};
        const int preRail = writes;
        CHECK(shown("Carriage Doors") && !shown("Front Left") && !shown("Ignore Open Doors") &&
              open("Carriage Doors"), "rail shortcut replaces ordinary car slots");
        CHECK(!vdoors::mapped(carRef, -1) && !vdoors::closed(carRef, -1) && vdoors::closed(carRef, 0) &&
              step("Side") && open("Open Doors") && writes == preRail, "unassigned sides never guess");
        CHECK(step("Side", VK_LEFT) && open("Open Doors") && cab[0].angle == 1 && cab[3].angle == 1 && writes == preRail + 4,
              "all doors on selected carriage");
        CHECK(open("Close Doors") && !cab[1].angle && writes == preRail + 8, "close all rail doors");
        CHECK(!shown("Rail Door Panels") && !shown("Slot 0") && !shown("Learn Open") && !shown("Open Left Doors"),
              "no panel controls or separate side actions on the passenger page");
        reported = 12;
        cab[10].present = cab[11].present = true;
        CHECK(open("Open Doors") && cab[10].angle && cab[11].angle && !invalidCalls, "upper rail slots");
        CHECK(open("Close Doors") && !cab[10].angle && !cab[11].angle, "close upper rail slots");
        CHECK(open("Release Door Control"), "release before changing layout");
        cab[10].present = false;
        cab[6].present = cab[8].present = cab[9].present = true;
        CHECK(step("Side") && open("Open Doors") && cab[0].angle && cab[1].angle && cab[6].angle &&
              cab[8].angle && !cab[2].angle && !cab[3].angle && !cab[9].angle && !cab[11].angle,
              "metro preset opens the four observed left panels only");
        CHECK(open("Close Doors") && step("Side") && open("Open Doors") &&
              cab[2].angle && cab[3].angle && cab[9].angle && cab[11].angle &&
              !cab[0].angle && !cab[1].angle && !cab[6].angle && !cab[8].angle,
              "metro preset opens the four observed right panels only");
        CHECK(!vdoors::mapped(carRef, -1) && !vdoors::mapped(carRef, 1),
              "operator preset cannot enable automatic station doors");
        CHECK(open("Close Doors") && open("Release Door Control") && step("Side", VK_LEFT) &&
              step("Side", VK_LEFT), "return to All");
        cab[6].present = cab[8].present = cab[9].present = cab[11].present = false;
        reported = 0;
        tap(VK_BACK); frames(10); tap(VK_BACK); frames(10);
        CHECK(open("Diagnostics") && open("Rail Door Panels") && shown("Slot 0") && !shown("Slot 4"), "mapping shows only available panels");
        CHECK(open("Toggle Test Panel") && cab[0].angle == 1, "test panel in isolation");
        speed = 10.f;
        CHECK(open("Learn Open as Left") && !vdoors::mapped(carRef, -1), "never teach sides while moving");
        speed = 0.f;
        cab[2].angle = .5f;
        CHECK(open("Learn Open as Left") && !vdoors::mapped(carRef, -1), "wait for moving panels before learning any");
        cab[1].angle = cab[2].angle = cab[3].angle = 1.f;
        CHECK(open("Learn Open as Left") && !vdoors::mapped(carRef, -1), "reject an all-open sample");
        cab[1].angle = cab[3].angle = 0.f;
        const auto beforeLearning = writes;
        CHECK(open("Learn Open as Left") && vdoors::mapped(carRef, -1) && !vdoors::mapped(carRef, 1) &&
              open("Learn Open as Right") && !vdoors::mapped(carRef, 1) && writes == beforeLearning,
              "learn only observed open panels and reject a contradictory label without moving doors");
        CHECK(open("Toggle Test Panel") && !cab[0].angle, "close test panel");
        cab[2].angle = 0.f;
        CHECK(step("Slot 1", VK_LEFT) && step("Slot 3", VK_LEFT), "manually assign remaining right panels");
        tap(VK_BACK); frames(10);
        tap(VK_BACK); frames(10);
        CHECK(open("Doors") && open("Carriage Doors"), "back to grouped controls");
        CHECK(vdoors::mapped(carRef, -1) && vdoors::mapped(carRef, 1) && step("Side") && open("Open Doors") &&
              cab[0].angle == 1 && cab[2].angle == 1 && !cab[1].angle && !cab[3].angle &&
              !vdoors::closed(carRef, -1) && vdoors::closed(carRef, 1), "only calibrated left panels open");
        CHECK(step("Side") && open("Open Doors") && cab[1].angle == 1 && cab[3].angle == 1, "right panels open");
        CHECK(open("Close Doors") && !cab[1].angle && !cab[3].angle && cab[2].angle == 1, "close only right");
        CHECK(step("Side", VK_LEFT) && open("Close Doors") && !cab[0].angle && !cab[2].angle, "close only left");
        cab[2].broken = true;
        CHECK(!vdoors::closed(carRef, -1), "a broken panel cannot confirm closure");
        cab[2].broken = false;
        shot("carriage_doors");
        CHECK(open("Open Doors") && open("Release Door Control"), "manual control can be released");
        cab[0].angle = 0;
        frames(120);
        CHECK(!cab[0].angle, "released panel stays closed");
        CHECK(open("Open Doors"), "start a new hold");
        speed = 10.f;
        cab[0].angle = 0;
        frames(120);
        CHECK(!cab[0].angle && step("Side", VK_LEFT) && open("Open Doors") && !cab[1].angle, "motion releases holds and blocks opening");
        speed = 0.f;
        CHECK(step("Side") && open("Open Doors"), "manual door controls available at next stop");
        vdoors::group(carRef, -1, false);
        frames(120);
        CHECK(vdoors::closed(carRef, -1), "automation takes over a manual hold");
        tap(VK_BACK); frames(10); tap(VK_BACK); frames(10);
        coach = newEnt(1, W[train].model, 1.f, 8.f, 3.f, 3.14159f);
        auto& reversed = layouts[coach];
        for (int i = 0; i < 4; ++i) reversed[i].present = true;
        CHECK(open("Diagnostics") && open("Rail Door Panels") && open("Choose Carriage") &&
              open("2.") && g_playerVeh == train && open("Toggle Test Panel") &&
              reversed[0].angle && !cab[0].angle, "diagnostics targets coach 2 without leaving the cab");
        const int beforeSnapshot = writes;
        const double snapshotTime = g_simTime;
        CHECK(open("Log Door States") && loggedSince("snapshot car=1 slot=0", snapshotTime) &&
              loggedSince("snapshot car=2 slot=0", snapshotTime) && writes == beforeSnapshot,
              "one diagnostic snapshot logs both lead and coach without changes");
        CHECK(open("Toggle Test Panel") && !reversed[0].angle, "shut the test panel on coach 2");
        tap(VK_BACK); frames(10); tap(VK_BACK); frames(10);
        CHECK(open("Doors") && open("Carriage Doors") && open("Open Doors") && cab[0].angle &&
              !cab[1].angle && !reversed[0].angle && reversed[1].angle,
              "door shortcut still defaults to entire train after choosing a diagnostic coach");
        CHECK(open("Close Doors") && open("Release Door Control"), "clear shortcut requests");
        tap(VK_BACK); frames(10); tap(VK_BACK); frames(10);
        CHECK(open("Trains & Railway") && open("Carriage Management") && open("Doors") &&
              step("Apply Changes To", VK_LEFT) && step("Apply Changes To", VK_LEFT) &&
              open("Open Doors") && !cab[0].angle && !reversed[0].angle && reversed[1].angle &&
              !reversed[2].angle && reversed[3].angle, "selected reversed coach opens the lead's left from shared labels");
        CHECK(open("Close Doors") && open("Release Door Control"), "release reversed coach");
        tap(VK_BACK); frames(10);
        CHECK(step("Apply Changes To") && step("Apply Changes To") && open("Doors") && open("Open Doors") &&
              cab[0].angle && !cab[1].angle && !reversed[0].angle && reversed[1].angle,
              "entire train uses the same physical side with a reversed carriage selected");
        CHECK(open("Close Doors") && open("Release Door Control"), "release train");
        W[coach].h = 1.5708f;
        CHECK(open("Open Doors") && cab[0].angle && !reversed[0].angle && !reversed[1].angle,
              "ambiguous carriage direction never opens unverified sides");
        tap(VK_BACK); frames(10); tap(VK_BACK); frames(10); tap(VK_BACK); frames(10);
        CHECK(open("Doors"), "return to vehicle doors");
        g_playerVeh = bus;
        frames(18);
        CHECK(!vdoors::mapped(carRef, -1), "leaving the train clears the side mapping");
        CHECK(open("Ignore Open Doors") && step("Front Right") && flag, "hold front door before shutdown");
        tap(VK_BACK);
        tap(VK_BACK);
        CHECK(open("Settings") && open("Advanced") && open("Unload Kerosene"), "Settings > Advanced > Unload Kerosene");
        CHECK(!flag, "shutdown restores flag");
        CHECK(invalidCalls == 0, "valid target, slot, query order and animation flags");
    }
    for (auto& [name, counts] : g_argMismatch)
        printf("  %s pushed %d, expected %d\n", name.c_str(), counts.first, counts.second);
    CHECK(g_argMismatch.empty(), "all native argument counts match the NativeDB");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
}  // namespace doorTest
