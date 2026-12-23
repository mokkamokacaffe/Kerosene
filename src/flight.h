// Layout from https://github.com/paulohenriquekavasouza/ViceUnbound/blob/main/src/main.cpp
/* MIT License

Copyright (c) 2026 paulohenriquekavasouza

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
#pragma once
#if defined(_WIN32) && defined(_MSC_VER)
#include <intrin.h>
namespace flight {
static uintptr_t owner;
static Vehicle craft{};
static float previous;
constexpr float raised = 5000.f;

template <class T>
static bool readAt(uintptr_t p, T& value) {
    SIZE_T n = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(p), &value, sizeof value, &n) &&
           n == sizeof value;
}
static uintptr_t object(bool verify) {
    if (getGameVersion() != 1794606036u) return 0;
    auto base = reinterpret_cast<uintptr_t>(getGameBase());
    if (!base) return 0;
    if (verify) {
        const uint8_t load[] = {0x4C, 0x8B, 0x35, 0x27, 0x79, 0x97, 0x06};
        const uint8_t test[] = {0x41, 0xF6, 0x86, 0x52, 0x04, 0, 0, 0x02};
        uint8_t a[sizeof load], b[sizeof test];
        if (!readAt(base + 0xB84932, a) || !readAt(base + 0xB84B38, b) || memcmp(a, load, sizeof a) ||
            memcmp(b, test, sizeof b))
            return 0;
    }
    uintptr_t p = 0;
    if (!readAt(base + 0x74FC260, p) || p < 65536 || p > 0x7ffffffff000ull || (p & 3)) return 0;
    return p;
}
// ViceUnbound's excess-altitude check is independent of the HUD setting.
// Only claim the stock instruction, and restore only our exact edit.
static uintptr_t powerSite;
static bool powerPenalty(bool disable) {
    if (getGameVersion() != 1794606036u || !getGameBase()) return false;
    auto site = reinterpret_cast<uintptr_t>(getGameBase()) + 0x18F650;
    if (disable ? powerSite != 0 : powerSite != site) return false;
    uint8_t expected[] = {0x48, 0x85, 0xC9, 0x74, 0x0A, 0x80, 0x79, 0x30, 0x02, 0x0F, 0x84, 0x11, 0, 0, 0};
    if (!disable) expected[3] = 0xEB;
    uint8_t actual[sizeof expected];
    if (!readAt(site, actual) || memcmp(actual, expected, sizeof actual)) return false;
    auto at = reinterpret_cast<volatile char*>(site + 3);
    DWORD old = 0, ignored = 0;
    auto page = reinterpret_cast<void*>(site + 3);
    if (!VirtualProtect(page, 1, PAGE_EXECUTE_READWRITE, &old)) return false;
    const char desired = char(disable ? 0xEB : 0x74);
    const bool changed = _InterlockedCompareExchange8(at, desired, char(expected[3])) == char(expected[3]);
    if (changed) powerSite = disable ? site : 0;
    const bool protectedAgain = VirtualProtect(page, 1, old, &ignored) != 0;
    const bool flushed = FlushInstructionCache(GetCurrentProcess(), page, 1) != 0;
    return changed && protectedAgain && flushed;
}
// Stretch the last segment of the shared altitude table so
// density stays full through 800 m and reaches half at the selected ceiling.
// This changes no coordinates, gravity, input, or world bounds.
static constexpr float airEnd = 800.f + 2.f * (raised - 800.f);
static uintptr_t airSite;
static bool extendAir = true;
static bool airCurve(bool enable) {
    if (getGameVersion() != 1794606036u || !getGameBase()) return false;
    auto table = reinterpret_cast<uintptr_t>(getGameBase()) + 0x0651C2A0;
    auto site = table + 2 * sizeof(float);
    if (enable ? (airSite != 0) : (airSite != site)) return false;
    const float expected[] = {0.f, 800.f, enable ? 2000.f : airEnd, 1.f, 1.f, 0.f};
    float actual[6];
    if (!readAt(table, actual) || memcmp(actual, expected, sizeof actual)) return false;
    auto page = reinterpret_cast<void*>(site);
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(page, &info, sizeof info) || info.State != MEM_COMMIT ||
        (info.Protect != PAGE_READONLY && info.Protect != PAGE_READWRITE))
        return false;
    const float desired = enable ? airEnd : 2000.f;
    LONG from, to;
    static_assert(sizeof(float) == sizeof(LONG));
    memcpy(&from, &expected[2], sizeof from);
    memcpy(&to, &desired, sizeof to);
    DWORD old = 0, ignored = 0;
    if (!VirtualProtect(page, sizeof(float), PAGE_READWRITE, &old)) return false;
    const bool changed = InterlockedCompareExchange(static_cast<volatile LONG*>(page), to, from) == from;
    if (changed) airSite = enable ? site : 0;
    const bool restored = VirtualProtect(page, sizeof(float), old, &ignored) != 0;
    return changed && restored;
}
static void applyAir(bool enable) {
    if (enable == (airSite != 0)) return;
    const bool ok = airCurve(enable);
    util::log("Flight AIR extended=%d ok=%d", int(airSite != 0), int(ok));
    if (!ok) util::notify("Air density change failed. Check ViceHook.log.");
}

static bool change(uintptr_t p, bool enable) {
    MEMORY_BASIC_INFORMATION region{};
    if (!p || !VirtualQuery(reinterpret_cast<void*>(p + 0x452), &region, sizeof region) || region.State != MEM_COMMIT ||
        region.Protect != PAGE_READWRITE || uintptr_t(region.BaseAddress) + region.RegionSize < p + 0x460)
        return false;
    __try {
        auto& flags = *reinterpret_cast<volatile uint8_t*>(p + 0x452);
        auto& height = *reinterpret_cast<volatile float*>(p + 0x45C);
        if (enable) {
            if ((flags & 2) || !std::isfinite(float(height))) return false;
            previous = height;
            height = raised;
            flags |= 2;
        } else {
            if (height != raised) return false;
            flags &= ~2;
            height = previous;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
static void releaseCeiling() {
    if (!owner && !powerSite) return;
    bool powerRestored = !powerSite || powerPenalty(false);
    bool restored = owner && object(false) == owner && change(owner, false);
    owner = 0;
    util::log("Flight CEILING off restored=%d powerRestored=%d", int(restored), int(powerRestored));
    if (!powerRestored) util::notify("Flight reset incomplete. Restart the game.");
}
static void release() {
    applyAir(false);
    releaseCeiling();
    craft = {};
}
static void watch() {
    if (!craft.valid()) return;
    if (!game::exists(craft) || !(game::vehicle() == craft) ||
        !(VEHICLE::GET_PED_IN_VEHICLE_SEAT(craft, -1) == game::me()) || vautodrive::active()) {
        release();
        return;
    }
    if (!owner) return;
    uint8_t flags = 0;
    float z = 0;
    if (object(false) != owner || !readAt(owner + 0x452, flags) || !(flags & 2) || !readAt(owner + 0x45C, z) ||
        z != raised)
        releaseCeiling();
}
// Remember the preference, never the live game override.
static bool raisedEnabled = true;
static bool unavailable = false;
static Vehicle attempted{};
static double nextPilotCheck = 0;

static const models::Model* aircraft(Vehicle v) {
    if (!game::exists(v) || !ENTITY::IS_ENTITY_A_VEHICLE(v)) return nullptr;
    const auto* m = models::find(models::VEHICLES, game::modelOf(v));
    if (!m) return nullptr;
    if (m->category == "Planes" || m->category == "Helicopters") return m;
    // Aircraft also listed under police and military models.
    for (auto name : {"buzzard", "maverick", "cargobob", "crake", "lazer", "polmav", "valkyrie"})
        if (m->name == name) return m;
    return nullptr;
}

static void updatePilot(double now) {
    if (craft.valid()) {
        watch();
        if (!craft.valid()) {
            attempted = {};
            unavailable = false;
            return;
        }
        if (craft == attempted) return;
    }
    if ((!raisedEnabled && !extendAir) || now < nextPilotCheck) return;
    nextPilotCheck = now + .25;
    Vehicle v = game::vehicle();
    if (!v.valid() || !game::exists(v) || vautodrive::active() ||
        !(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == game::me())) {
        attempted = {};
        unavailable = false;
        return;
    }
    if (v == attempted) return;
    attempted = v;
    unavailable = false;
    if (!aircraft(v)) return;
    craft = v;
    applyAir(extendAir);
    if (!raisedEnabled || owner) return;
    const auto p = object(true);
    if (!powerSite && p && change(p, true)) {
        owner = p;
        if (powerPenalty(true)) {
            util::log("Flight CEILING on limit=%.0f powerRelief=1", double(raised));
            return;
        }
        releaseCeiling();
    }
    unavailable = true;
    util::log("Flight CEILING unavailable layout=%d", int(p != 0));
    util::notify("Flight ceiling unavailable. Check ViceHook.log.");
}

static void preferenceChanged() {
    attempted = {};
    nextPilotCheck = 0;
    unavailable = false;
    if (!raisedEnabled) releaseCeiling();
    if (!extendAir) applyAir(false);
    if (!raisedEnabled && !extendAir) craft = {};
}

static void reset() {
    raisedEnabled = false;
    extendAir = false;
    preferenceChanged();
}

static int build() {
    int id = ui::create("Flight", "flight");
    ui::get(id)
        .info("Flight Ceiling",
              "Applies when you pilot an aircraft manually. The game setting resets when you leave the controls.",
              [] {
                  if (!raisedEnabled) return i18n::tr("Game default");
                  if (unavailable || (craft.valid() && !owner)) return i18n::tr("Unavailable");
                  return owner ? i18n::tr("5,000 m") : i18n::tr("5,000 m (ready)");
              })
        .toggle("Raised Ceiling", &raisedEnabled,
                "Automatically raise the ceiling to 5,000 m when piloting. Descend below 800 m before switching off.",
                preferenceChanged)
        .toggle("Extend Air Density", &extendAir,
                "Keeps air denser above 800 m for all aircraft. Descend below 800 m before turning off or changing seats.",
                preferenceChanged);
    return id;
}
}  // namespace flight
#else
namespace flight {
inline void updatePilot(double) {}
inline void reset() {}
inline void release() {}
inline int build() {
    int id = ui::create("Flight", "flight");
    ui::get(id).info("Flight Ceiling", "Requires a Windows MSVC build.").na();
    return id;
}
}  // namespace flight
#endif
