// SPDX-License-Identifier: MIT
// Shared Director Mode and Mission picker, based on maqrashi's Kerosene PRs #528 and #535.
// Kerosene - Mission > Mission Picker: a story mission again, by chapter or at random (0.15.6, issue #277).
//
// Progress > Missions in the pause menu starts a mission again when it gets the UI event "item_selected" with the mission's
// id, on the channel "progress_menu"; then the game asks, and does the rest. The page listens only while it's open. So a
// pick opens it at the mission and sends the event once it listens (missionev.cpp sends it). The way and the list of
// missions are Menyoo's (menyoo-dx12 4.3.1, MIT: hook.rs, config/names.json, config/rvas.json).
//
// The pause menu stops the game, and ViceHook runs Kerosene inside one of the game's own scripts, which stops with it. So
// while a pick waits, the game's own switch for that is used: this script runs on in a pause. Until the game goes on, only
// the menu and the pick do anything (main.cpp), and a job waits (jobs.cpp).
#include "kerosene.h"
#include "missionbackup.h"

#include <cstdlib>
#include <cstring>

namespace missionpick {
namespace {
struct Mission {
    int chapter;
    const char* name;
    const char* id;
};
#include "missions_catalog.inc"  // kMissions
constexpr int kCount = int(sizeof kMissions / sizeof kMissions[0]);
constexpr const char* kChapters[] = {"Other Missions", "Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4", "Chapter 5"};
constexpr uint32_t kProgressMenu = 0x14B6FFAA;  // joaat("progress_menu")
// Opens a page of the pause menu: app and card, list and item (two names to a cell), options. 0: it didn't open.
constexpr uint64_t kOpenPage = 0xFA1DBFBD03C82A74ull;

// Only the confirmation page can create a request. The target never follows the menu
// cursor, a later search, or a key binding while ViceHook works in the background.
enum class Phase { Idle, Copying, WaitingForPage };
struct Request {
    Phase phase = Phase::Idle;
    int mission = -1;
    double deadline = 0;
    double listeningSince = -1;
    Backup backup;
    std::string copy;
};
Request g_request;
int g_picker = -1, g_askMenu = -1, g_recentMenu = -1;
int g_asked = -1;
std::string g_query;
struct Recent {
    int mission;
    std::string copy;
};
std::vector<Recent> g_recent;  // requests actually sent this session, never a claim of completion

constexpr uint64_t kCanBePaused = 0x860915E7CDEAC891ull;  // SET_THIS_SCRIPT_CAN_BE_PAUSED
bool g_runsOn = false;    // this script runs on in a pause
double g_runUntil = 0;
bool g_paused = false;    // the game is paused, in this frame

void runOn(bool on) {
    if (on == g_runsOn || !game::nativeOk(kCanBePaused)) return;
    MISC::SET_THIS_SCRIPT_CAN_BE_PAUSED(on ? FALSE : TRUE);
    g_runsOn = on;
}

// A name that's there again in its chapter gets a number.
std::string label(int i) {
    int nth = 1;
    for (int j = 0; j < i; ++j)
        if (kMissions[j].chapter == kMissions[i].chapter && !strcmp(kMissions[j].name, kMissions[i].name)) ++nth;
    return nth > 1 ? util::fmt("%s (%d)", kMissions[i].name, nth) : std::string(kMissions[i].name);
}

bool openPage(const Mission& m) {
    if (!game::nativeOk(kOpenPage)) return false;
    const uint64_t app = util::joaat("progress"), card = util::joaat("missions_card");
    const uint64_t list = util::joaat(util::fmt("missions_chapter_%d", m.chapter ? m.chapter : 1).c_str());
    return vh::invoke<BOOL>(kOpenPage, app | card << 32, list | uint64_t(util::joaat(m.id)) << 32, 0) != FALSE;
}

std::string qualified(int i) {
    return i18n::tr(kChapters[kMissions[i].chapter]) + " / " + label(i);
}

void cancelAndNotify() {
    missionpick::cancel();
    util::notify("Mission pick forgotten");
}

void failed(const char* reason) {
    g_request = {};
    util::notify("%s: %s", i18n::tr("Mission Picker").c_str(), i18n::tr(reason).c_str());
}

void ask(int i) {
    if (g_request.phase != Phase::Idle) return util::notify("Cancel the current mission pick first.");
    g_asked = i;
    if (ui::isOpen() && ui::currentMenu() == g_askMenu) {
        ui::refresh();
        ui::select(0);
    } else ui::push(g_askMenu);
}

// These are reasons to refuse a pick, not proof that the game is in free roam.
// Never take over the wardrobe's save hold or launch from a replacement model.
const char* blocked() {
    // The menu can stay open over Progress after cancellation. Player natives must wait for gameplay.
    if (g_paused) return "Resume the game before starting another replay.";
    if (const char* why = missionev::off()) return why;
    if (failsafe::savesHeld() || game::transformed() || wearlook::onMask())
        return "Restore your character and wait for pending saves before replay.";
    if (weatherfix::missionNow() == 1) return "Leave the current mission or activity before replay.";
    if (freecam::active()) return "Turn off the free camera before opening a replay.";
    return nullptr;
}

void start(int selected) {
    if (selected < 0 || selected != g_asked || !ui::isOpen() || ui::currentMenu() != g_askMenu ||
        g_request.phase != Phase::Idle) return;
    if (const char* why = blocked()) return failed(why);
    if (const char* why = g_request.backup.begin()) return failed(why);
    g_request.phase = Phase::Copying;
    g_request.mission = selected;
    g_request.deadline = util::now() + 30;
    util::notify("Backing up saves. Back cancels the pick.");
}

void checkCopy(double now) {
    if (!ui::isOpen() || ui::currentMenu() != g_askMenu) {
        if (ui::currentMenu() == g_askMenu) ui::pop();
        return cancelAndNotify();
    }
    if (now >= g_request.deadline) return failed("Backup timed out. No replay requested.");
    if (const char* why = g_request.backup.poll(now, g_request.copy)) return failed(why);
    if (g_request.copy.empty()) return;
    if (const char* why = blocked()) return failed(why);

    const auto& target = kMissions[g_request.mission];
    const bool open = missionev::heard(kProgressMenu) || openPage(target);
    g_request.phase = Phase::WaitingForPage;
    g_request.deadline = now + (open ? 30.0 : 90.0);
    ui::pop();  // don't leave a live Yes action behind the pause menu
    ui::close();
    g_asked = -1;
    util::log("mission: picked %s, ViceHook copy %s", target.id, g_request.copy.c_str());
    util::notify(open ? "%s: the pause menu opens at Progress. Confirm it there."
                      : "%s: open the pause menu at Progress > Missions within 90 s, then confirm it there.",
                 label(g_request.mission).c_str());
}

void waitForPage(double now) {
    const int i = g_request.mission;
    if (now >= g_request.deadline) return failed("Progress > Missions didn't open in time. The pick is forgotten.");
    if (missionev::off()) return failed("switched off after a fault this session (ViceHook.log)");
    // While the player is opening Progress by hand, gameplay may still change.
    // The paused path must never call the player natives used by blocked().
    if (!g_paused) {
        if (const char* why = blocked()) return failed(why);
    } else if (failsafe::savesHeld()) return failed("A save is waiting. No replay requested.");
    if (!missionev::heard(kProgressMenu)) {
        g_request.listeningSince = -1;
        return;
    }
    if (g_request.listeningSince < 0) g_request.listeningSince = now;
    if (now - g_request.listeningSince < 0.6) return;

    // A restore can be queued or a copy rotated away during the 90 s manual-open window.
    if (const char* why = g_request.backup.check(g_request.copy)) return failed(why);
    if (util::now() >= g_request.deadline) return failed("Progress > Missions didn't open in time. The pick is forgotten.");
    if (!missionev::heard(kProgressMenu)) {
        g_request.listeningSince = -1;
        return;
    }
    const auto& target = kMissions[i];
    if (!missionev::sendTo(kProgressMenu, util::joaat(target.id)))
        return failed("switched off after a fault this session (ViceHook.log)");
    g_recent.erase(std::remove_if(g_recent.begin(), g_recent.end(),
                                  [i](const Recent& r) { return r.mission == i; }), g_recent.end());
    g_recent.insert(g_recent.begin(), {i, g_request.copy});
    if (g_recent.size() > 8) g_recent.pop_back();
    util::log("mission: sent %s to Progress > Missions, ViceHook copy %s", target.id, g_request.copy.c_str());
    g_request = {};
    util::notify("%s: sent. Confirm it in the pause menu.", label(i).c_str());
}

void addMission(ui::Menu& menu, int i, bool withChapter, const std::string& copy = {}) {
    std::string help = util::fmt(i18n::tr("%s in the game's files. It asks before it starts.").c_str(), kMissions[i].id);
    if (!copy.empty()) help += util::fmt(i18n::tr(" Previous backup ID %s. Older backups can expire.").c_str(), copy.c_str());
    menu.action(withChapter ? qualified(i) : label(i), help, [i] { ask(i); });
}

void addSearch(ui::Menu& page, int results) {
    page.action("Find Mission", "Search all chapters by name or mission ID.", [results] {
        ui::textInput("Mission name or ID", "", [results](const std::string& query) {
            g_query = util::trim(query);
            if (!g_query.empty()) ui::push(results);
        });
    });
}

void cancelPick() {
    if (g_request.phase == Phase::Idle) return util::notify("No mission is waiting");
    cancelAndNotify();
}
}  // namespace

bool inPause() {
    static int s_clock = 0, s_plain = 0;
    if (!g_runsOn) return g_paused = false;
    const int clock = MISC::GET_GAME_TIMER(), plain = MISC::_GET_GAME_TIMER_NON_SCALED_CLIPPED();  // slow motion stops only the first
    g_paused = clock == s_clock && plain == s_plain;
    s_clock = clock;
    s_plain = plain;
    return g_paused;
}
bool paused() { return g_paused; }

void tick(double now, bool drew) {
    if (g_request.phase == Phase::Copying) checkCopy(now);
    if (g_request.phase == Phase::WaitingForPage) {
        g_runUntil = now + 1.0;
        waitForPage(now);
    }
    runOn(now < g_runUntil || (g_paused && drew));
}

// Turn Everything Off, Reset Kerosene: the pick is forgotten. Pressed over the pause menu, the script runs on until the menu
// and what it says are off the screen (tick): stopped at once, they'd stand there and take no key until the game goes on.
void cancel() {
    g_request = {};
    g_asked = -1;
    g_runUntil = 0;
    if (!g_paused) runOn(false);
}

void reset() {
    g_paused = false;
    cancel();
}

void addItems(int missionMenu) {
    static const bool s_unloadHandler = util::onPluginUnload(&reset);
    (void)s_unloadHandler;
    g_picker = ui::create("Mission Picker", "mission_picker");
    g_askMenu = ui::create("Start This Mission?", "mission_picker_ask");
    const int results = ui::create("Mission Results", "mission_picker_results");
    g_recentMenu = ui::create("Recent Picks", "mission_picker_recent");
    // Only local search shows spoilers. No chapter, results, history or confirmation rows in Search All.
    for (int id : {g_askMenu, results, g_recentMenu}) ui::get(id).noSearch = true;
    ui::get(results).rebuild = [](ui::Menu& m) {
        const std::string query = util::lower(g_query);
        for (int i = 0; !query.empty() && i < kCount; ++i)
            if (util::lower(label(i)).find(query) != std::string::npos ||
                util::lower(kMissions[i].id).find(query) != std::string::npos) addMission(m, i, true);
        if (m.items.empty()) m.info("No missions found", "Go back and try a different title or ID.");
    };
    ui::get(g_recentMenu).rebuild = [](ui::Menu& m) {
        for (const auto& pick : g_recent) addMission(m, pick.mission, true, pick.copy);
        if (m.items.empty()) m.info("No recent picks", "Requests sent to the game appear here for this session.");
    };
    ui::get(g_askMenu).rebuild = [](ui::Menu& m) {
        if (g_asked < 0) {
            m.title = "Start This Mission?";
            m.info("No mission selected", "Choose a mission first.");
            return;
        }
        m.title = label(g_asked);
        m.info("Read This First", "Replay can change your story. ViceHook copies saves on disk, including other slots. "
               "Unsaved progress is excluded. The game decides which missions you can replay.",
               [i = g_asked] { return std::string(kMissions[i].id); })
            .action("Stop", "Back to the list. Nothing starts.", [] {
                if (ui::currentMenu() != g_askMenu) return;
                if (g_request.phase == Phase::Copying) cancelAndNotify();
                g_asked = -1;
                ui::pop();
            })
            .action("Yes, Start It", "Back up saves, then ask the game to replay this mission. Confirm in Progress > Missions.",
                    [i = g_asked] { start(i); })
            .exp();
    };
    int lists[std::size(kChapters)];
    for (int c = 0; c < int(std::size(kChapters)); ++c) {
        lists[c] = ui::create(kChapters[c], util::fmt("mission_picker_%d", c).c_str());
        ui::get(lists[c]).noSearch = true;
        ui::get(lists[c]).rebuild = [c](ui::Menu& m) {
            for (int i = 0; i < kCount; ++i)
                if (kMissions[i].chapter == c) addMission(m, i, false);
        };
    }
    auto& m = ui::get(g_picker);
    addSearch(m, results);
    m.link("Recent Picks", g_recentMenu, "The last eight distinct replay requests this session, including variants.")
        .action("Random Mission", "Picks one of the missions below for you, and asks before it starts.",
                [] { ask(rand() % kCount); });
    for (int c : {1, 2, 3, 4, 5, 0}) m.link(kChapters[c], lists[c], "Its missions. The names give the story away.");
    m.action("Cancel Mission Pick", "Forgets a mission you picked that hasn't started yet.", cancelPick);
    ui::get(missionMenu)
        .link("Mission Picker", g_picker, "Start a story mission again, by chapter or at random, through the game's own replay.")
        .exp()
        .markNew("0.15.6");
}

void addDirectorMenu(int creator) {
    const int director = ui::create("Director Mode", "director_mode");
    ui::get(creator).link("Director Mode", director, "Choose a story mission to film or revisit an earlier pick.").exp();
    ui::get(director)
        .link("Story Missions", g_picker, "Choose a replay by chapter, name or mission ID.")
        .link("Recent Picks", g_recentMenu, "Requests sent to the game this session. The game may decline a replay.")
        .info("Replay Backups", "ViceHook copies all save slots before replay. Review backups in ViceMenu under Mods > Save backups. "
              "Restoring replaces all slots on the next launch.")
        .action("Cancel Mission Pick", "Forgets a mission you picked that hasn't started yet.", cancelPick);
}
}  // namespace missionpick
