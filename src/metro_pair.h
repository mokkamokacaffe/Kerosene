// Single-session learning for one physical doorway of metrotrain2.
// Secondary door keys are kept out of the 12-slot menu and its arrays.
#pragma once
namespace metroPair {
constexpr unsigned base = 0x0B4Fu, extra = 0xF000u;
constexpr int primary(int side, int door) {
    if ((side != -1 && side != 1) || (door != 0 && door != 2)) return -1;
    return (side > 0 ? 2 : 0) + door / 2;
}
constexpr bool wide(unsigned change) { return (change & 0x1Eu) == 0x1Eu; }
constexpr bool single(unsigned mask) { return mask && !(mask & (mask - 1)); }
inline int key(unsigned mask) {
    for (int i = 12; i < 16; ++i) if (mask == (1u << i)) return i;
    return -1;
}

struct Frame { unsigned valid{}, moving{}, open{}; };
struct Trace {
    Frame initial{};
    unsigned first{}, changed{}, simultaneous{};
    bool bad{};
    void begin(int slot, Frame f) {
        *this = {};
        initial = f;
        first = slot >= 0 && slot < 4 ? 1u << slot : 0;
        bad = !first || (f.valid & ~extra) != base || f.moving || (f.open & first);
    }
    void add(Frame f) {
        bad |= f.valid != initial.valid || (initial.open & ~f.open) != 0;
        changed |= f.moving | (f.open ^ initial.open);
        if (f.moving & first) simultaneous |= f.moving & extra;
    }
    bool complete(Frame f, unsigned partner) const {
        const unsigned wanted = first | partner;
        return !bad && (f.valid & wanted) == wanted && f.valid == initial.valid && !f.moving && !(initial.open & wanted) &&
               changed == wanted && f.open == (initial.open | wanted);
    }
    unsigned native(Frame f, unsigned before, unsigned after, unsigned opened) const {
        const unsigned partner = changed & extra;
        return !before && wide(after & opened) && single(partner) && simultaneous == partner &&
               complete(f, partner) ? partner : 0;
    }
    bool half(Frame f, unsigned before, unsigned after, unsigned opened) const {
        return !before && (opened & 6u) == 6u && (after & 6u) == 6u &&
               !(after & 0x38u) && complete(f, 0);
    }
};

// A native observation permits only an isolated comparison. Menu and D-pad
// support require a second, independent width gain on a stopped local spawn.
struct Entry {
    unsigned partner{}, layout{};
    bool verified{}, conflict{};
};
struct Map {
    Entry slots[4]{};
    bool observe(int slot, unsigned mask, unsigned layout) {
        if (slot < 0 || slot > 3 || key(mask) < 0 || (layout & ~extra) != base || !(layout & mask)) return false;
        auto& e = slots[slot];
        for (int i = 0; i < 4; ++i)
            if (i != slot && slots[i].partner == mask) slots[i].conflict = e.conflict = true;
        if (e.partner && (e.partner != mask || e.layout != layout)) e.conflict = true;
        if (e.conflict) return false;
        e.layout = layout;
        e.partner = mask;
        return true;
    }
    unsigned lookup(int slot, unsigned layout, bool proven = true) const {
        if (slot < 0 || slot > 3) return 0;
        const auto& e = slots[slot];
        return !e.conflict && e.layout == layout && (!proven || e.verified) ? e.partner : 0;
    }
};
}  // namespace metroPair
