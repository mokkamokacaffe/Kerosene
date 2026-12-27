// SPDX-License-Identifier: MIT
// ViceHook 0.32+ save API. Its result is shared between callers, so require an unambiguous
// change in the copy list as well. No game save operation or manual restore is intercepted.
#include "missionbackup.h"
#include "kerosene.h"
#include "vhx.h"
#include "workshop.h"  // json::parse

#include <cstring>
#include <ctime>

namespace missionpick {
namespace {
constexpr const char* kUnclear = "Can't identify the story backup. Check ViceHook's Save backups page.";
constexpr const char* kBusy = "ViceHook is busy or has a restore queued. Check Save backups first.";
constexpr const char* kSaving = "Wait for the autosave to finish. Replay needs a working autosave check.";

// Neither truncation nor an embedded NUL can safely be treated as the end of a list.
bool readText(int (*read)(char*, int), std::string& out) {
    out.resize(65536);
    const int n = read(out.data(), int(out.size()));
    if (n < 0 || n >= int(out.size()) || std::strlen(out.c_str()) != size_t(n)) return false;
    out.resize(size_t(n));
    return true;
}

bool info(std::string& path, std::string& result) {
    std::string text;
    if (!readText(vhx::calls().savesInfo, text)) return false;
    const auto lines = util::split(text, '\n');
    if (lines.size() != 4 || lines[0].empty() || !lines[1].empty() || !lines[3].empty()) return false;
    path = lines[0];
    result = lines[2];
    return true;
}

bool stamp(const std::string& id) {
    return id.size() == 15 && id[8] == '-' && id.find_first_not_of("0123456789") == 8 &&
           id.find_first_not_of("0123456789", 9) == std::string::npos;
}

bool copies(std::map<std::string, bool>& out) {
    std::string text;
    if (!readText(vhx::calls().savesList, text)) return false;
    out.clear();
    for (const auto& line : util::split(text, '\n')) {
        if (line.empty()) continue;
        json::Value copy;
        if (!json::parse(line, &copy)) return false;
        const auto* before = copy.get("before");
        if (!before || before->type != json::Value::Bool) return false;
        if (before->b) continue;  // a previous restore's safety copy
        const auto id = copy.s("id");
        const auto& saves = copy.list("saves");
        const bool story = std::any_of(saves.begin(), saves.end(), [](const json::Value& v) {
            return v.type == json::Value::String && v.str.size() == 8 && v.str.compare(0, 4, "SARC") == 0 &&
                   v.str.find_first_not_of("0123456789", 4) == std::string::npos;
        });
        if (!stamp(id) || !out.emplace(id, story && copy.n("bytes") > 0).second) return false;
    }
    return true;
}

// ViceHook compares local timestamps and ignores copies from the future. Never pick a
// future-dated row just because it sorts first, or guess across a system clock change.
std::string localStamp() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &now)) return {};
#else
    if (!localtime_r(&now, &local)) return {};
#endif
    char stamp[16];
    return std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &local) ? stamp : "";
}
}  // namespace

const char* Backup::begin() {
    if (!vhx::ready(vhx::Feature::ReplayBackups)) return "Replay needs ViceHook 0.32.0 or later with save backups.";
    const auto& api = vhx::calls();
    if (api.autosaveRunning() != 0) return kSaving;
    const int state = api.savesState();
    if (state == VH_SAVES_OFF) return "ViceHook couldn't find this runner's saves.";
    if (state != VH_SAVES_IDLE) return kBusy;
    std::string result;
    if (!info(folder, result) || !copies(earlier)) return kUnclear;
    if (api.savesBackup() != 1) return "ViceHook couldn't start the backup. Check ViceHook.log.";
    return nullptr;
}

const char* Backup::poll(double now, std::string& id) {
    if (now < nextPoll) return nullptr;
    nextPoll = now + 0.4;
    const auto& api = vhx::calls();
    const int state = api.savesState();
    if (state == VH_SAVES_BUSY) return nullptr;
    if (state != VH_SAVES_IDLE) return kBusy;
    if (api.autosaveRunning() != 0) return kSaving;

    std::string path, result;
    std::map<std::string, bool> after;
    if (!info(path, result) || path != folder || !copies(after) || after.empty()) return kUnclear;
    // savesInfo has no typed completion result. Known responses in 0.33, 0.35 and 0.38.1.
    // An unrecognised answer, even after BUSY -> IDLE, must leave the game alone.
    if (result == "a new copy is made") {
        for (const auto& row : after) {
            if (earlier.count(row.first)) continue;
            if (!id.empty() || !row.second) return kUnclear;
            id = row.first;
        }
    } else if (result == "nothing is new since the last copy") {
        if (earlier != after || !after.rbegin()->second || after.rbegin()->first > localStamp()) return kUnclear;
        id = after.rbegin()->first;
    }
    return id.empty() ? kUnclear : nullptr;
}

const char* Backup::check(const std::string& id) const {
    const auto& api = vhx::calls();
    if (api.savesState() != VH_SAVES_IDLE) return kBusy;
    if (api.autosaveRunning() != 0) return kSaving;
    std::string path, result;
    std::map<std::string, bool> current;
    if (!info(path, result) || path != folder || !copies(current) || !current.count(id) || !current.at(id)) return kUnclear;
    return nullptr;
}
}  // namespace missionpick
