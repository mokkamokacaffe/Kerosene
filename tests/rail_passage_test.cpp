// Standalone C++17. No loaded game or SDK required.
#include "../src/rail_passage.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>

int main() {
    using namespace railPassage;
    using engine::world::Probe;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    assert(!metroLine({0,0,2}, {0,1,0}).valid());
    assert(!metroLine({0,0,2}, {nan,0,0}).valid());
    assert(!metroLine({.7f,0,2}, {-1,0,0}).valid());
    assert(!cabLine({.5f,0,1}).valid() && !cabLine({8,2,1}).valid());
    assert(!cabLine({2,13,1}).valid() && !cabLine({2,3,nan}).valid());
    assert(!doorCentre(0, 1).valid() && !doorCentre(1, 3).valid());
    assert(!endBand(-1, 1, 0).valid() && !endBand(1, 2, 2).valid() && !endBand(0, 2, 1).valid());
    for (unsigned bits = 0; bits < 64; ++bits) {
        const char* label = profileWidth(bits, true);
        assert(!std::strcmp(profileWidth(bits, false), "inconclusive"));
        if (!bits) assert(!std::strcmp(label, "none"));
        else if (bits == 6 || bits == 7) assert(!std::strcmp(label, "narrow"));
        else if (bits == 30 || bits == 31 || bits == 62 || bits == 63) assert(!std::strcmp(label, "wide"));
        else assert(!std::strcmp(label, "inconclusive"));
    }
    assert(!std::strcmp(profileWidth(0x7F, true), "inconclusive"));
    for (int band : {0,1}) {
        const unsigned shift = unsigned(band * 3);
        const Reading clear{0x3F};
        assert(clearColumns(clear, band) == (7u << shift));
        assert(clearColumns({0x07}, band) == 0u);
        assert(openedColumns({0x08,0x37}, clear, band) == (7u << shift));
        assert(openedColumns({0x08,0x37}, {0x2D,0x12}, band) == (6u << shift));
        assert(openedColumns({0,0x07,0x08,0x10,0x20}, clear, band) == 0u);
        assert(openedColumns(clear, clear, band) == 0u);
        for (int end : {1,-1}) {
            auto row = endBand(1, 1-end, band);
            int n = 0;
            auto r = inspect(row, {5,1}, [&](float, float, float y, float z, engine::Handle&) {
                const int order[] = {1,0,2};
                const float expected = 7.20f + .25f * (band*3 + order[n%3]);
                assert(std::abs(y*end - expected) < .001f && z == (n < 3 ? 2.14f-.50f : 2.14f+.40f));
                ++n;
                return Probe::Clear;
            }, end*.25f);
            assert(n == 6 && r.clear == 63);
        }
    }
    for (float s : {-1.f,1.f}) {
        assert(metroLine({1.18f*s,-8.16f,2.14f}, {s,0.f,0.f}).valid());
        assert(!metroLine({1.51f*s,-8.16f,2.14f}, {s,0.f,0.f}).valid());
        for (int i = 0; i < 3; ++i) {
            const auto line = doorCentre(int(s), i);
            assert(line.valid() && line.from*s > 0 && line.to*s > 1.9f);
            assert(line.y == (1-i)*8.2f && line.z == 2.14f);
            const auto half = inspect(line, {5,1}, [&](float, float, float y, float, engine::Handle& owner) {
                if (y-line.y > .3f) { owner = {5,1}; return Probe::Hit; }
                return Probe::Clear;
            }, .40f);
            assert(half.car == 0x24 && half.clear == 0x1b);
        }
        auto doorway = metroLine({.55f*s,7.2f,2.14f}, {s,0.f,0.f});
        assert(doorway.valid() && doorway.y == 7.2f && doorway.from == .52f*s && doorway.to == 2.04f*s);
        auto cab = cabLine({s*2.4f,5.f,2.f});
        assert(cab.valid() && cab.from == s*2.4f && cab.to == s*.6f);
        int calls = 0;
        engine::Handle car{1,2};
        auto r = inspect(cab,car,[&](float from,float to,float y,float z,engine::Handle& owner){
            assert(from == cab.from && to == cab.to && std::abs(y - cab.y) <= .211f);
            assert(z == (calls < 3 ? 1.50f : 2.40f));
            switch (calls++) {
                case 0: return Probe::Clear;
                case 1: return Probe::Unknown;
                case 2: owner = car; return Probe::Hit;
                case 3: owner = {1,3}; return Probe::Hit;
                case 4: return Probe::Hit;
                default: return Probe::Clear;
            }
        });
        assert(calls==6 && r.clear==33 && r.unknown==2 && r.car==4 && r.other==8 && r.world==16);
    }
    puts("PASS pinned metro aim, cab lines, mirrored profiles, all 64 width masks and five hit categories");
}
