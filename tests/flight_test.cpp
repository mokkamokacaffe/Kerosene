// From the repository root in an x64 MSVC developer prompt:
// cl /std:c++17 /EHsc tests/flight_test.cpp /Fobuild/flight_test.obj /Febuild/flight_test.exe
// Run build/flight_test.exe. Only synthetic data is used.
#include <windows.h>
#include <intrin.h>
#include <cstdint>
#include <cmath>
#include <cstring>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <string>
struct Vehicle {
    int id = 0;
    bool valid() const { return id != 0; }
    bool operator==(Vehicle v) const { return id == v.id; }
};
static void* image;
static uint32_t version = 1794606036u;
static bool aboard = true;
uint32_t getGameVersion() { return version; }
void* getGameBase() { return image; }
namespace util {
void log(const char*, ...) {}
void notify(const char*, ...) {}
}  // namespace util
namespace game {
int modelOf(Vehicle) { return 1; }
bool exists(Vehicle v) { return v.id == 1; }
Vehicle vehicle() { return {aboard ? 1 : 0}; }
Vehicle me() { return {1}; }
}  // namespace game
namespace VEHICLE {
Vehicle GET_PED_IN_VEHICLE_SEAT(Vehicle, int) { return {1}; }
}  // namespace VEHICLE
namespace vautodrive {
bool active() { return false; }
}  // namespace vautodrive
namespace models {
struct Model {
    std::string category, name;
};
int VEHICLES;
const Model* find(int, int) {
    static Model plane{"Planes", "216cstreamer"};
    return &plane;
}
}  // namespace models
namespace ENTITY {
bool IS_ENTITY_A_VEHICLE(Vehicle) { return true; }
}  // namespace ENTITY
namespace i18n {
std::string tr(const char* s) { return s; }
}  // namespace i18n
namespace ui {
struct Menu {
    Menu& noSave() { return *this; }
    Menu& toggle(const char*, bool*, const char*, void (*)()) { return *this; }
    template <class T>
    Menu& info(const char*, const char*, T) {
        return *this;
    }
};
int create(const char*, const char*) { return 1; }
Menu get(int) { return {}; }
}  // namespace ui
#include "../src/flight.h"
int main() {
    using namespace flight;
    assert(flight::build() == 1);
    image = VirtualAlloc(nullptr, 0x7500000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    auto obj = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    assert(image && obj);
    auto base = reinterpret_cast<uintptr_t>(image), p = reinterpret_cast<uintptr_t>(obj);
    const uint8_t load[] = {0x4C, 0x8B, 0x35, 0x27, 0x79, 0x97, 0x06};
    const uint8_t test[] = {0x41, 0xF6, 0x86, 0x52, 0x04, 0, 0, 0x02};
    memcpy(reinterpret_cast<void*>(base + 0xB84932), load, sizeof load);
    memcpy(reinterpret_cast<void*>(base + 0xB84B38), test, sizeof test);
    memcpy(reinterpret_cast<void*>(base + 0x74FC260), &p, sizeof p);
    auto& flags = obj[0x452];
    auto& height = *reinterpret_cast<float*>(obj + 0x45C);
    height = 845;
    flags = 0x80;
    assert(object(true) == p);
    auto code = reinterpret_cast<unsigned char*>(base + 0x18F650);
    const unsigned char stock[] = {0x48, 0x85, 0xc9, 0x74, 0x0a, 0x80, 0x79, 0x30, 2, 0x0f, 0x84, 0x11, 0, 0, 0};
    assert(!powerPenalty(true));
    memcpy(code, stock, sizeof stock);
    code[3] = 0xeb;
    assert(!powerPenalty(true) && !powerSite);
    code[3] = 0x74;
    DWORD old;
    assert(VirtualProtect(code, 16, PAGE_EXECUTE_READ, &old));
    assert(powerPenalty(true) && powerSite && code[3] == 0xeb);
    MEMORY_BASIC_INFORMATION mbi{};
    assert(VirtualQuery(code, &mbi, sizeof mbi) && mbi.Protect == PAGE_EXECUTE_READ);
    assert(change(p, true) && height == 5000 && flags == 0x82);
    assert(!change(p, true));
    auto air = reinterpret_cast<float*>(base + 0x651C2A0);
    const float nativeAir[] = {0, 800, 2000, 1, 1, 0};
    memcpy(air, nativeAir, sizeof nativeAir);
    assert(raisedEnabled && extendAir && !airSite);
    owner = p;
    craft = {1};
    air[5] = 1;
    applyAir(true);
    assert(!airSite && air[5] == 1);
    air[5] = 0;
    assert(VirtualProtect(air, sizeof nativeAir, PAGE_READONLY, &old));
    applyAir(true);
    assert(airSite && extendAir && air[2] == 9200 && height == 5000);
    assert(VirtualQuery(air, &mbi, sizeof mbi) && mbi.Protect == PAGE_READONLY);
    applyAir(false);
    assert(!airSite && !memcmp(air, nativeAir, sizeof nativeAir) && height == 5000);
    applyAir(true);
    release();
    assert(!airSite && extendAir && !memcmp(air, nativeAir, sizeof nativeAir));
    assert(!powerSite && !memcmp(stock, code, sizeof stock));
    assert(VirtualQuery(code, &mbi, sizeof mbi) && mbi.Protect == PAGE_EXECUTE_READ);
    assert(!owner && height == 845 && flags == 0x80);
    flags = 2;
    assert(!change(p, true));
    flags = 0;
    assert(change(p, true));
    assert(powerPenalty(true));
    owner = p;
    craft = {1};
    applyAir(true);
    assert(airSite);
    aboard = false;
    watch();
    assert(!airSite && extendAir && !memcmp(air, nativeAir, sizeof nativeAir));
    assert(!powerSite && !memcmp(stock, code, sizeof stock));
    assert(!owner && height == 845 && flags == 0);
    aboard = true;
    assert(change(p, true));
    owner = p;
    craft = {1};
    height = 1234;
    watch();
    assert(!owner && height == 1234);
    flags = 0;
    // A fresh install applies automatically, and leaving the seat restores stock settings.
    aboard = true;
    assert(raisedEnabled && extendAir);
    updatePilot(1);
    assert(owner && powerSite && airSite && height == 5000 && air[2] == 9200);
    raisedEnabled = false;
    preferenceChanged();
    updatePilot(1.1);
    assert(!owner && !powerSite && airSite && height == 1234 && air[2] == 9200);
    aboard = false;
    updatePilot(2);
    assert(!owner && !powerSite && !airSite && height == 1234 && air[2] == 2000);
    aboard = true;
    updatePilot(3);
    assert(!owner && !powerSite && airSite && height == 1234 && air[2] == 9200);
    extendAir = false;
    preferenceChanged();
    updatePilot(3.1);
    assert(!owner && !powerSite && !airSite && air[2] == 2000);
    raisedEnabled = true;
    preferenceChanged();
    updatePilot(3.2);
    assert(owner && powerSite && !airSite && height == 5000 && air[2] == 2000);
    extendAir = true;
    preferenceChanged();
    updatePilot(3.3);
    assert(owner && powerSite && airSite && height == 5000 && air[2] == 9200);
    extendAir = false;
    preferenceChanged();
    updatePilot(3.4);
    assert(owner && powerSite && !airSite && height == 5000 && air[2] == 2000);
    extendAir = true;
    preferenceChanged();
    updatePilot(3.5);
    reset();
    updatePilot(4);
    assert(!owner && !raisedEnabled && !powerSite && !extendAir && !airSite && height == 1234 && air[2] == 2000);
    version = 0;
    assert(!object(true));
    version = 1794606036u;
    *reinterpret_cast<uint8_t*>(base + 0xB84932) = 0;
    assert(!object(true));
    assert(!change(1, true));
    VirtualFree(image, 0, MEM_RELEASE);
    VirtualFree(obj, 0, MEM_RELEASE);
    puts("Ceiling simulation passed: validation, restoration, conflicts, invalid memory, pilot exit");
}
