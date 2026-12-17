#pragma once
#include "natives.h"
#include <cmath>
#include <initializer_list>

namespace targeting {
constexpr float metersPerMile = 1609.344f;
struct Band {
    float low, high;
    bool contains(float d) const { return d <= high && (low == 0 ? d >= 0 : d > low); }
};
constexpr Band bands[] = {{0, 100}, {100, 500}, {500, 3000}};
constexpr const char* bandNames[] = {"Close 0.062 mi", "Medium 0.311 mi", "Far 1.864 mi"};

inline bool liveVehicle(Entity e) {
    return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) && ENTITY::IS_ENTITY_A_VEHICLE(e) && !ENTITY::IS_ENTITY_DEAD(e);
}

inline float distance(Vector3 a, Vector3 b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x*x + y*y + z*z);
}

inline Vector3 pos(Entity e) { return ENTITY::GET_ENTITY_COORDS(e, FALSE); }
inline uint64_t model(Entity e) {
    return nativeExists(0x6DEF2C9A2589560Cull) ? vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e) : 0;
}
inline bool rail(Vehicle v) {
    const uint64_t key = model(v);
    return key && nativeExists(0x3E120E8B03F73707ull) && vh::invoke<bool>(0x3E120E8B03F73707ull, key);
}

// Same managed nearby list as src/game.cpp. Never use GET_CLOSEST_VEHICLE during streaming.
inline bool readable(uint64_t addr, size_t size) {
    if (addr < 0x10000 || addr > UINT64_MAX - size - 4096) return false;
    for (uint64_t page = addr & ~0xfffull; page < addr + size; page += 4096) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(page), &info, sizeof info) || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(info.Protect & 0xEE)) return false;
    }
    return true;
}

template<class Visit>
void scanList(Ped p, bool people, Visit visit) {
    if (!nativeExists(people ? 0x8173B594DC070A03ull : 0x05DEF27D30079634ull)) return;
    alignas(16) uint64_t buf[8]{};
    if (people) PED::GET_PED_NEARBY_PEDS(p, reinterpret_cast<Any>(buf), -1);
    else PED::GET_PED_NEARBY_VEHICLES(p, reinterpret_cast<Any>(buf));
    if ((buf[0] & 7) || !readable(buf[0], 40)) return;
    const auto* q = reinterpret_cast<const uint64_t*>(buf[0]);
    const uint64_t count = q[2];
    if (!count || count > 512 || !readable(buf[0], 40 + size_t(count) * 16)) return;
    // Snapshot before invoking another native.
    Entity list[512];
    for (size_t i = 0; i < count; ++i) list[i] = {q[5+i*2], q[6+i*2]};
    for (size_t i = 0; i < count; ++i)
        if (list[i].valid() && visit(list[i])) break;
}

template<class Visit>
void nearby(Ped p, Visit visit) {
    scanList(p, false, [&](Vehicle v) { return liveVehicle(v) && visit(v); });
}

// Like Kerosene's Visuals page, ask a few nearby pedestrians too. The game
// supplies a short local list for each one, even with a very large radius.
struct Candidates {
    Vehicle items[96]{};
    int count = 0;

    void collect(Ped p, bool extend) {
        auto add = [&](Vehicle v) {
            if (count == 96) return true;
            for (int i = 0; i < count; ++i)
                if (items[i] == v) return false;
            if (liveVehicle(v)) items[count++] = v;
            return count == 96;
        };
        scanList(p, false, add);
        if (!extend || count == 96 || !nativeExists(0xD225B15A307E896Eull)) return;
        int remaining = 4;
        scanList(p, true, [&](Ped other) {
            if (p == other || !ENTITY::DOES_ENTITY_EXIST(other) || !ENTITY::IS_ENTITY_A_PED(other) ||
                ENTITY::IS_ENTITY_DEAD(other)) return false;
            scanList(other, false, add);
            return --remaining == 0 || count == 96;
        });
    }
};

struct TargetInfo {
    const char* source = "miss";
    int candidates = 0;
    float distanceM = -1;
};

inline Vehicle nearest(Ped p, Band band, TargetInfo& info, Vehicle source) {
    const Vector3 origin = pos(p);
    Candidates candidates;
    candidates.collect(p, band.high > 100);
    info.candidates = candidates.count;
    info.source = "list-miss";
    Vehicle result{};
    for (int i = 0; i < candidates.count; ++i) {
        const Vehicle v = candidates.items[i];
        if (v == source) continue;
        const float d = distance(origin, pos(v));
        if (band.contains(d) && (!result.valid() || d < info.distanceM)) {
            result = v;
            info.distanceM = d;
            info.source = "nearest";
        }
    }
    return result;
}

inline bool projectPoint(Vector3 point, float& x, float& y) {
    alignas(16) float a[4]{}, b[4]{};
    if (!GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(point, reinterpret_cast<Any>(a), reinterpret_cast<Any>(b)))
        return false;
    x = a[0]; y = b[0];
    return x >= 0 && x <= 1 && y >= 0 && y <= 1;
}

// Beyond the short-range probe, distant traffic can be visible without a
// collision hit. Only consider a vehicle under the dot with clear sight.
inline Vehicle underDot(Ped p, Band band, TargetInfo& info, Vehicle source) {
    if (band.high <= 100 || !nativeExists(0xD2DC5E5303200848ull)) return {};
    Candidates candidates;
    candidates.collect(p, true);
    info.candidates = candidates.count;
    const Vector3 origin = pos(p);
    Vehicle result{};
    float best = 1.f;
    for (int i = 0; i < candidates.count; ++i) {
        const Vehicle v = candidates.items[i];
        if (v == source) continue;
        const Vector3 center = pos(v);
        const float d = distance(origin, center);
        float x, y;
        if (!band.contains(d) || d <= 100 || !projectPoint(center, x, y)) continue;
        const float dx = (x - 0.5f) * 1.7f, dy = y - 0.5f;
        const float error = dx*dx + dy*dy;
        const float tolerance = std::fmin(0.012f, std::fmax(0.003f, 1.6f / d));
        if (error > tolerance*tolerance || error > best ||
            (error == best && d >= info.distanceM)) continue;
        if (!ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(p, v, FALSE, FALSE)) continue;
        result = v;
        best = error;
        info.distanceM = d;
        info.source = "screen-los";
    }
    return result;
}

// A screen overlay only. Never change vehicle paint, shaders or opacity.
inline bool highlight(Vehicle v, bool snap) {
    float x, y;
    const Vector3 center = pos(v);
    if (!projectPoint(center, x, y)) return false;
    float w = 0.014f, h = 0.022f;
    if (nativeExists(0x4F1ED7B7E7660CD7ull)) {
        float x2, y2;
        for (Vector3 offset : {Vector3{1,0,0}, Vector3{0,2,0}, Vector3{0,0,1}}) {
            if (!projectPoint(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, offset), x2, y2)) continue;
            w = std::fmax(w, std::fabs(x2 - x));
            h = std::fmax(h, std::fabs(y2 - y));
        }
    }
    w = std::fmin(w, 0.16f); h = std::fmin(h, 0.22f);
    constexpr uint32_t red = 0xFF1838B3u;
    drawRect(x-w, y-h, 2*w, 2*h, 0xFF18381Au);
    drawRect(x-w, y-h, 2*w, 0.004f, red);
    drawRect(x-w, y+h, 2*w, 0.004f, red);
    drawRect(x-w, y-h, 0.0023f, 2*h, red);
    drawRect(x+w, y-h, 0.0023f, 2*h, red);
    if (snap) drawRect(x-0.002f, y-0.0035f, 0.004f, 0.007f, 0xFFFFFFFFu);
    return true;
}
} // namespace targeting
