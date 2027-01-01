// Kerosene - Skip Stage, Restart Checkpoint, Restart Mission, Quit Mission and Skip Dialogue Line (Mission), 0.15.6.
//
// What you choose for a running mission in the pause menu reaches it as a UI event: "item_selected" with the choice in it,
// on the channel "pause_menu". These rows send the same event, so the mission does what it does for the pause menu. The
// idea, the four choices and where the game sends from are Menyoo's (menyoo-dx12 4.3.1, MIT: hook.rs, config/rvas.json).
//
// No native sends one, so the game's own function is called, on game build 1.0.2.1 only and once the code there has been
// checked. An event nobody listens to stays with the game until somebody does: a Quit Mission from a loading screen would
// wait for the next mission. So nothing is sent while nobody listens.
//
// Skip Dialogue Line is a native, but it wants the number the mission gave its conversation (0 does nothing). The game
// keeps a list of its conversations, and the numbers are read from there.
#include "kerosene.h"

#include <cstring>
#include <vector>

namespace missionev {
namespace {
constexpr uint32_t kPauseMenu = 0x01C46AD2;     // joaat("pause_menu")
constexpr uint32_t kItemSelected = 0xB841988C;  // joaat("item_selected")
constexpr uint32_t kSkipStage = 0xB0D1F534, kRestartStage = 0x1BA4EF77;
constexpr uint32_t kRestartMission = 0x686063B4, kQuitMission = 0xC9738CD6;
// Both take the conversation's number.
constexpr uint64_t kSkipLine = 0x859E14FF699C0194ull, kLinePlaying = 0xD099E30AE1338986ull;
constexpr int kMaxTalks = 36;  // the room in the game's list of conversations

struct Event {
    uint64_t type, item, data;  // three script cells
};

const char* g_why = "needs game build 1.0.2.1";
uint32_t g_armed = 0;  // the choice that was pressed once
double g_armedUntil = 0;
}  // namespace

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr uint64_t kManagerRva = 0x074FC240;  // -> the UI events: who listens, and what waits
constexpr uint64_t kSendRva = 0x01B96760;     // send(manager, channel, event)
constexpr uint64_t kCallRva = 0x01B96547;     // the game calling it: both addresses above are in these bytes
constexpr uint64_t kTalksRva = 0x0AB739C0;    // -> the conversations (only read)
constexpr uint8_t kSendSig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                                0x48, 0x81, 0xEC, 0x78, 0x01, 0x00, 0x00};
constexpr uint8_t kCallSig[] = {0x48, 0x8B, 0x0D, 0xF2, 0x5C, 0x96, 0x05, 0xBA, 0xB9, 0xDF, 0xE5, 0x7E,
                                0x49, 0x89, 0xF0, 0xE8, 0x05, 0x02, 0x00, 0x00};
uint64_t g_base = 0;
int g_state = 0;  // 0 not looked yet, 1 the code is there, -1 it isn't, or it faulted

template <class T> T at(uint64_t address) { return *reinterpret_cast<const T*>(address); }  // only inside __try

// The game's memory and code, guarded (no C++ objects in these four: SEH).
bool same(uint64_t rva, const uint8_t* sig, size_t n) {
    __try {
        return memcmp(reinterpret_cast<const void*>(g_base + rva), sig, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

// The listeners are a table: groups of 16 marks (0x80 and up: empty) and 16 slots of channel, callback and script thread.
bool listening(uint32_t channel) {
    __try {
        const uint64_t manager = at<uint64_t>(g_base + kManagerRva);
        if (!manager) return false;
        const uint32_t groups = at<uint32_t>(manager + 0x38);
        uint64_t group = at<uint64_t>(manager + 0x40);
        for (uint32_t g = 0; g < groups && g < 256; ++g, group += 0xD0)
            for (uint64_t s = 0; s < 16; ++s) {
                const uint64_t slot = group + 0x10 + s * 12;
                if (at<uint8_t>(group + s) < 0x80 && at<uint32_t>(slot) == channel && at<uint32_t>(slot + 8)) return true;
            }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

bool send(uint32_t channel, const Event& e) {
    __try {
        using SendFn = uint8_t (*)(uint64_t, uint32_t, const Event*);
        reinterpret_cast<SendFn>(g_base + kSendRva)(at<uint64_t>(g_base + kManagerRva), channel, &e);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

int talks(uint32_t* ids) {
    __try {
        const uint64_t all = at<uint64_t>(g_base + kTalksRva);
        const int n = all ? at<int>(all + 0xB78) : 0;
        if (n > kMaxTalks) return 0;
        for (int i = 0; i < n; ++i) ids[i] = at<uint32_t>(at<uint64_t>(all + 0xA58 + uint64_t(i) * 8) + 0x188);
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}

bool ready() {
    if (!g_state) {
        g_base = reinterpret_cast<uint64_t>(getGameBase());
        g_state = g_base && getGameVersion() == KEROSENE_GAME_BUILD && same(kCallRva, kCallSig, sizeof kCallSig) &&
                          same(kSendRva, kSendSig, sizeof kSendSig)
                      ? 1
                      : -1;
        if (g_state < 0) util::log("mission: this game build's UI events aren't where 1.0.2.1 has them, the rows are off");
    }
    return g_state > 0;
}

void faulted() {
    g_state = -1;
    g_why = "switched off after a fault this session (ViceHook.log)";
}
}  // namespace
#else  // the simulator, and builds that aren't MSVC: the game's code isn't there
bool simOn = false, simListening = true, simProgress = false;  // who listens: the mission's side, the Progress page
std::vector<uint32_t> simSent, simTalks;  // channel, type and choice of each event; the conversations' numbers
namespace {
bool ready() { return simOn; }
bool listening(uint32_t channel) { return channel == kPauseMenu ? simListening : simProgress; }
bool send(uint32_t channel, const Event& e) {
    simSent.insert(simSent.end(), {channel, uint32_t(e.type), uint32_t(e.item)});
    return true;
}
int talks(uint32_t* ids) {
    int n = 0;
    for (uint32_t id : simTalks)
        if (n < kMaxTalks) ids[n++] = id;
    return n;
}
void faulted() {}
}  // namespace
#endif

namespace {
// twice: a choice that loses what you did asks for a second press, as Force Mission Fail does.
void choose(const char* name, uint32_t choice, bool twice) {
    const std::string label = i18n::tr(name);
    if (!ready()) return util::notify("%s: %s", label.c_str(), i18n::tr(g_why).c_str());
    const double t = util::now();
    if (twice && (g_armed != choice || t > g_armedUntil)) {
        g_armed = choice;
        g_armedUntil = t + 3.0;
        return util::notify("Press %s again within 3 s to confirm", label.c_str());
    }
    g_armed = 0;
    if (!listening(kPauseMenu))
        return util::notify("%s: the game isn't taking it right now. Try again in a moment.", label.c_str());
    if (!send(kPauseMenu, Event{kItemSelected, choice, 0})) {
        faulted();
        return util::notify("%s: %s", label.c_str(), i18n::tr(g_why).c_str());
    }
    util::log("mission: sent %s (a mission runs: %d)", name, weatherfix::missionNow());
    util::notify("%s: sent to the mission", label.c_str());
}

void skipLine() {
    if (!game::nativeOk(kSkipLine) || !game::nativeOk(kLinePlaying))
        return util::notify("Skip Dialogue Line needs natives this game build doesn't have");
    if (!ready()) return util::notify("%s: %s", i18n::tr("Skip Dialogue Line").c_str(), i18n::tr(g_why).c_str());
    uint32_t ids[kMaxTalks];
    int skipped = 0;
    for (int i = 0, n = talks(ids); i < n; ++i) {
        if (!ids[i] || !vh::invoke<BOOL>(kLinePlaying, int(ids[i]))) continue;
        vh::invoke<void>(kSkipLine, int(ids[i]));
        util::log("mission: skipped a line of conversation 0x%08X", ids[i]);
        ++skipped;
    }
    util::notify(skipped ? "Line skipped" : "Nobody is talking in a mission's conversation right now");
}
}  // namespace

// For the Mission Picker (missionpick.cpp), which sends the same event to the pause menu's Progress page.
const char* off() { return ready() ? nullptr : g_why; }
bool heard(uint32_t channel) { return listening(channel); }
bool sendTo(uint32_t channel, uint32_t item) {
    if (!ready()) return false;  // another row has faulted since
    const bool sent = send(channel, Event{kItemSelected, item, 0});
    if (!sent) faulted();
    return sent;
}

void addItems(int missionMenu) {
    ui::get(missionMenu)
        .action("Skip Stage", "Skips the stage of the mission you're in and goes on to the next one.",
                [] { choose("Skip Stage", kSkipStage, false); })
        .markNew("0.15.6")
        .action("Restart Checkpoint", "Starts the mission's current stage again, as in the pause menu. Press twice.",
                [] { choose("Restart Checkpoint", kRestartStage, true); })
        .markNew("0.15.6")
        .action("Restart Mission", "Starts the mission again from its beginning, as in the pause menu. Press twice.",
                [] { choose("Restart Mission", kRestartMission, true); })
        .markNew("0.15.6")
        .action("Quit Mission", "Leaves the mission, as in the pause menu: what you did in it is lost. Press twice.",
                [] { choose("Quit Mission", kQuitMission, true); })
        .markNew("0.15.6")
        .action("Skip Dialogue Line", "Skips the line being spoken in a mission's conversation, to the next one.", skipLine)
        .exp()
        .markNew("0.15.6");
}
}  // namespace missionev
