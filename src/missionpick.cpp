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

int g_askMenu = -1;
int g_asked = -1;     // the mission Yes would start
int g_waiting = -1;   // the one that goes out once the page listens
double g_until = 0, g_heardSince = 0;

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

void ask(int i) {
    g_asked = i;
    ui::push(g_askMenu);
}

void start() {
    if (g_asked < 0) return;
    if (const char* why = missionev::off())
        return util::notify("%s: %s", i18n::tr("Mission Picker").c_str(), i18n::tr(why).c_str());
    const std::string name = label(g_asked);
    const bool open = missionev::heard(kProgressMenu) || openPage(kMissions[g_asked]);
    g_waiting = g_asked;
    g_heardSince = 0;
    g_until = util::now() + (open ? 30.0 : 90.0);
    ui::close();  // the game's own question comes next, and it needs the keys
    util::log("mission: picked %s (%s), the page %s", name.c_str(), kMissions[g_asked].id, open ? "opens" : "didn't open");
    util::notify(open ? "%s: the pause menu opens at Progress. Confirm it there."
                      : "%s: open the pause menu at Progress > Missions within 90 s, then confirm it there.", name.c_str());
}

void waitForPage(double now) {
    if (g_waiting < 0) return;
    const std::string name = label(g_waiting);
    if (now > g_until) {
        g_waiting = -1;
        util::log("mission: Progress > Missions never listened, %s is forgotten", name.c_str());
        return util::notify("%s: Progress > Missions didn't open in time. The pick is forgotten.", name.c_str());
    }
    if (!missionev::heard(kProgressMenu)) {
        g_heardSince = 0;
        return;
    }
    if (g_heardSince == 0) g_heardSince = now;
    if (now - g_heardSince < 0.6) return;  // it has only just opened: its list comes first
    const bool sent = missionev::sendTo(kProgressMenu, util::joaat(kMissions[g_waiting].id));
    g_waiting = -1;
    if (!sent)
        return util::notify("%s: %s", name.c_str(), i18n::tr("switched off after a fault this session (ViceHook.log)").c_str());
    util::log("mission: %s sent to Progress > Missions%s", name.c_str(), g_paused ? ", in the pause" : "");
    util::notify("%s: sent. Confirm it in the pause menu.", name.c_str());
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
    if (g_waiting >= 0) g_runUntil = now + 1.0;  // a second more, for what it says then
    waitForPage(now);
    runOn(now < g_runUntil || (g_paused && drew));  // what's drawn goes first, or it would stay over the pause menu
}

// Turn Everything Off, Reset Kerosene: the pick is forgotten. Pressed over the pause menu, the script runs on until the menu
// and what it says are off the screen (tick): stopped at once, they'd stand there and take no key until the game goes on.
void cancel() {
    g_waiting = -1;
    g_runUntil = 0;
    if (!g_paused) runOn(false);
}

void reset() {
    g_waiting = -1;
    g_runUntil = 0;
    g_paused = false;
    runOn(false);
}

void addItems(int missionMenu) {
    static const bool s_unloadHandler = util::onPluginUnload(&reset);
    (void)s_unloadHandler;
    const int page = ui::create("Mission Picker", "mission_picker");
    g_askMenu = ui::create("Start This Mission?", "mission_picker_ask");
    ui::get(g_askMenu).noSearch = true;  // Search All would show the names, and they give the story away
    int lists[std::size(kChapters)];
    for (int c = 0; c < int(std::size(kChapters)); ++c) {  // a page for each: a key bound to a mission finds it by the page's name
        lists[c] = ui::create(kChapters[c], util::fmt("mission_picker_%d", c).c_str());
        ui::get(lists[c]).noSearch = true;
        ui::get(lists[c]).rebuild = [c](ui::Menu& m) {
            for (int i = 0; i < kCount; ++i)
                if (kMissions[i].chapter == c)
                    m.action(label(i),
                             util::fmt(i18n::tr("%s in the game's files. It asks before it starts.").c_str(), kMissions[i].id),
                             [i] { ask(i); });
        };
    }
    ui::get(g_askMenu).rebuild = [](ui::Menu& m) {
        if (g_asked >= 0) m.title = label(g_asked);
        m.info("Read This First", "A story mission can change your save: copy it first if you want to keep it as it is. The game "
               "asks once more, and it may refuse a mission you haven't played yet.")
            .action("Stop", "Back to the list. Nothing starts.", [] { ui::pop(); })
            .action("Yes, Start It", "Opens the pause menu at Progress > Missions and starts it from there.", start)
            .exp();
    };
    auto& m = ui::get(page);
    m.action("Random Mission", "Picks one of the missions below for you, and asks before it starts.",
             [] { ask(rand() % kCount); });
    for (int c : {1, 2, 3, 4, 5, 0}) m.link(kChapters[c], lists[c], "Its missions. The names give the story away.");
    m.action("Cancel Mission Pick", "Forgets a mission you picked that hasn't started yet.", [] {
        util::notify(g_waiting < 0 ? "No mission is waiting" : "Mission pick forgotten");
        g_waiting = -1;
    });
    ui::get(missionMenu)
        .link("Mission Picker", page, "Start a story mission again, by chapter or at random, through the game's own replay.")
        .exp()
        .markNew("0.15.6");
}
}  // namespace missionpick
