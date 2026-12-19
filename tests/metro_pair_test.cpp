// Standalone C++17. Synthetic door keys exercise the learner only.
#include "../src/metro_pair.h"
#include "../src/rail_checks.h"
#include "../src/rail_passage.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

namespace {
using namespace metroPair;
constexpr unsigned layout = base | extra;
constexpr unsigned rearLeft = 1u << 1;
constexpr unsigned candidate = 1u << 12;
constexpr unsigned second = 1u << 15;
constexpr unsigned middle = 1u << 6;
constexpr unsigned pair = rearLeft | candidate;
constexpr Frame closed{layout, 0, 0}, settled{layout, 0, pair};

Trace observed(Frame start = closed) {
    Trace t;
    t.begin(1, start);
    t.add({layout, pair, start.open});
    t.add({layout, 0, start.open | pair});
    return t;
}

void indices() {
    for (int side : {-1, 1}) {
        for (int door : {0, 2}) {
            const int slot = primary(side, door);
            assert(slot == (side < 0 ? 0 : 2) + (door == 2));
            const unsigned first = 1u << slot;
            assert(railChecks::metroDoorMask(side, door) == first);
            for (int i = 12; i < 16; ++i) {
                const unsigned partner = 1u << i;
                assert(key(partner) == i);
                const unsigned valid = base | partner;
                Trace t;
                t.begin(slot, {valid, 0, 0});
                t.add({valid, first | partner, 0});
                const Frame done{valid, 0, first | partner};
                t.add(done);
                assert(t.native(done, 0, 0x3E, 0x3E) == partner);
                assert(!t.half(done, 0, 6, 6));
            }
        }
        for (int door : {-1, 1, 3}) assert(primary(side, door) == -1);
    }
    for (int side : {-2, 0, 2}) assert(primary(side, 0) == -1);
    for (unsigned mask : {0u, rearLeft, middle, candidate | second, 1u << 16}) assert(key(mask) == -1);
}

void widths() {
    using namespace railPassage;
    // The two rear-left profiles in round 12 changed from 00 to 06 and 3E.
    const Reading nearBefore{0x20, 0x1F}, farBefore{0x08, 0x37};
    const Reading nearAfter{0x2D, 0x12}, farAfter{0x3F};
    const unsigned before = clearColumns(nearBefore, 0) | clearColumns(farBefore, 1);
    const unsigned halfAfter = clearColumns(nearAfter, 0) | clearColumns(farBefore, 1);
    const unsigned halfGain = openedColumns(nearBefore, nearAfter, 0);
    const unsigned fullAfter = clearColumns(nearAfter, 0) | clearColumns(farAfter, 1);
    const unsigned fullGain = halfGain | openedColumns(farBefore, farAfter, 1);
    assert(!before && halfAfter == 6 && halfGain == 6 && fullAfter == 0x3E && fullGain == 0x3E);

    Trace one;
    one.begin(1, closed);
    one.add({layout, rearLeft, 0});
    const Frame halfDone{layout, 0, rearLeft};
    one.add(halfDone);
    assert(one.half(halfDone, before, halfAfter, halfGain));
    assert(!one.half(halfDone, 1, halfAfter, halfGain));
    assert(!one.half(halfDone, before, fullAfter, fullGain));
    assert(!one.native(halfDone, before, fullAfter, fullGain)); // width alone cannot identify a second key

    const auto both = observed();
    assert(!both.native(settled, 1, fullAfter, fullGain));
    assert(!both.native(settled, before, halfAfter, halfGain));
    assert(both.native(settled, before, fullAfter, fullGain) == candidate);
    // A second key mirroring the primary can look like a native pair.
    // Its simultaneous movement on a local single-leaf request vetoes a trial.
    assert(!both.half(settled, before, halfAfter, halfGain));
    // Every required column must be both clear now and newly clear.
    for (unsigned after = 0; after < 64; ++after) for (unsigned gain = 0; gain < 64; ++gain) {
        const bool broad = (after & gain & 0x1Eu) == 0x1Eu;
        assert(both.native(settled, 0, after, gain) == (broad ? candidate : 0u));
        const bool narrow = (after & gain & 6u) == 6 && !(after & 0x38u);
        assert(one.half(halfDone, 0, after, gain) == narrow);
    }
    // The comparison on a local spawn opens the two leaves in separate stages.
    assert(!one.complete(halfDone, candidate));
    one.add({layout, candidate, rearLeft});
    assert(!one.complete({layout, candidate, rearLeft}, candidate));
    one.add(settled);
    assert(one.complete(settled, candidate) && wide(fullAfter & fullGain));
    assert(!one.native(settled, before, fullAfter, fullGain));
}

void signatures() {
    for (int slot : {-1, 4, 12}) {
        Trace t;
        t.begin(slot, closed);
        assert(t.bad);
    }
    assert(observed({layout ^ rearLeft, 0, 0}).bad);
    assert(observed({layout | (1u << 4), 0, 0}).bad);
    assert(observed({layout, middle, 0}).bad);
    assert(observed({layout, 0, rearLeft}).bad);
    assert(!observed({layout, 0, candidate}).native(settled, 0, 0x3E, 0x3E));
    Trace missing;
    missing.begin(1, {base, 0, 0});
    missing.add({base, pair, 0});
    missing.add({base, 0, pair});
    assert(!missing.complete({base, 0, pair}, candidate)); // reported state for an unreadable key
    assert(!missing.native({base, 0, pair}, 0, 0x3E, 0x3E));
    const Frame otherOpen{layout, 0, middle};
    const Frame otherDone{layout, 0, middle | pair};
    auto t = observed(otherOpen);
    assert(t.native(otherDone, 0, 0x3E, 0x3E) == candidate);
    t.add(settled); // an unrelated open panel closed, even if restored later
    assert(!t.native(otherDone, 0, 0x3E, 0x3E));
    t = observed();
    assert(!t.native({layout, candidate, rearLeft}, 0, 0x3E, 0x3E));
    assert(!t.native({layout, 0, rearLeft}, 0, 0x3E, 0x3E));
    assert(!t.native({layout ^ second, 0, pair}, 0, 0x3E, 0x3E));
    t.add({layout ^ second, 0, pair});
    assert(!t.native(settled, 0, 0x3E, 0x3E));
    t.begin(1, closed); // reset must discard the old signature
    assert(!t.bad && !t.changed && !t.simultaneous);
    t.add(settled);
    assert(!t.native(settled, 0, 0x3E, 0x3E)); // only endpoints observed
    t.begin(1, closed);
    t.add({layout, rearLeft, 0});
    t.add({layout, candidate, rearLeft});
    t.add(settled);
    assert(!t.native(settled, 0, 0x3E, 0x3E)); // sequential movement
    for (unsigned other : {middle, second}) {
        t.begin(1, closed);
        t.add({layout, pair | other, 0});
        t.add(settled);
        assert(!t.native(settled, 0, 0x3E, 0x3E));
    }
}

void conflicts() {
    Map map;
    for (int slot : {-1, 4}) {
        assert(!map.observe(slot, candidate, layout));
        assert(!map.lookup(slot, layout, false));
    }
    for (unsigned bad : {0u, rearLeft, candidate | second, 1u << 16})
        assert(!map.observe(1, bad, layout));
    assert(!map.observe(1, candidate, base));
    assert(!map.observe(1, candidate, candidate)); // no primary layout
    assert(!map.observe(1, candidate, layout ^ middle));
    assert(!map.observe(1, candidate, layout | (1u << 10)));
    assert(map.observe(1, candidate, layout));
    assert(map.observe(1, candidate, layout));
    assert(!map.lookup(1, layout)); // repeated native samples cannot prove a spawned pair
    assert(map.lookup(1, layout, false) == candidate);
    assert(!map.lookup(1, base | candidate, false));
    map.slots[1].verified = true; // simulate independent width confirmation
    assert(map.lookup(1, layout) == candidate);
    assert(map.observe(2, second, layout));
    assert(!map.observe(0, candidate, layout)); // one key claimed by two primaries
    assert(!map.lookup(1, layout) && !map.lookup(0, layout, false));
    assert(!map.observe(1, candidate, layout) && !map.observe(0, second, layout));
    map = {};
    assert(map.observe(1, candidate, layout));
    assert(!map.observe(1, second, layout));
    assert(!map.lookup(1, layout, false));
    map = {};
    assert(map.observe(1, candidate, layout));
    assert(!map.observe(1, candidate, base | candidate));
    assert(!map.lookup(1, layout, false));
}
}

int main() {
    indices();
    widths();
    signatures();
    conflicts();
    puts("PASS metro end indices, observed widths, isolated paired movement, partial samples and conflicting keys");
}
