// SPDX-License-Identifier: MIT
// A request for a copy of the runner's on-disk saves. Only the UI fiber advances a request.
// Destroying it abandons the pick. Never cancel ViceHook's unrelated restore queue.
#pragma once

#include <map>
#include <string>

namespace missionpick {
class Backup {
    std::string folder;
    std::map<std::string, bool> earlier;  // ordinary copy ID -> contains story data
    double nextPoll = 0;

public:
    // Null means no error. An empty id after poll() means still waiting.
    const char* begin();
    const char* poll(double now, std::string& id);
    const char* check(const std::string& id) const;
};
}  // namespace missionpick
