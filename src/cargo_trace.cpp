// Observe game-script activity only. The six PROPSET names in the SDK are
// unverified. Never call them, guess a selector or treat a set as an object.
#include "cargo_inspect.h"

#include <atomic>

namespace cargoTrace {
namespace {
enum Kind { VehicleSet, Members, Add, Remove, Kinds };
struct Native { uint64_t id; int cells; };
constexpr Native natives[Kinds] = {
    {0x9FD7FC1A31D53290ull, 3}, {0x9F01F96A8C7D8E49ull, 6},
    {0x65D1A91527F0506Eull, 3}, {0xAA26284BA753E8C5ull, 4}
};
struct Sample {
    unsigned run;
    Kind kind;
    Entity ref, result;
    uint32_t arg, hash;
    int value;
    bool a, b, returned;
};

// Several game threads may report at once. A callback never waits, allocates,
// logs, or retains pointers. One producer at a time, one script-thread reader.
constexpr unsigned capacity = 32;
Sample queue[capacity];
std::atomic<unsigned> active{0}, head{0}, tail{0}, dropped{0}, malformed{0};
std::atomic_flag writing = ATOMIC_FLAG_INIT;

void observe(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret) {
    const unsigned run = active.load(std::memory_order_acquire);
    if (!run) return;
    int i = 0;
    while (i < Kinds && natives[i].id != id) ++i;
    if (i == Kinds) return;
    if (!args || argc != natives[i].cells) {
        ++malformed;
        return;
    }
    Sample s{};
    s.run = run;
    s.kind = Kind(i);
    s.ref.a = args[0];
    s.ref.b = args[1];
    s.arg = uint32_t(args[2]);
    if (i == VehicleSet && ret) {
        s.result.a = ret[0];
        s.result.b = ret[1];
        s.returned = true;
    } else if (i == Members) {
        s.hash = uint32_t(args[3]);
        s.a = (args[4] & 255) != 0;
        s.b = (args[5] & 255) != 0;
        if (ret) {
            s.value = int32_t(ret[0]);
            s.returned = true;
        }
    } else if (i == Remove) {
        s.a = (args[2] & 255) != 0;
        s.b = (args[3] & 255) != 0;
    }
    if (writing.test_and_set(std::memory_order_acquire)) {
        ++dropped;
        return;
    }
    const unsigned t = tail.load(std::memory_order_relaxed);
    if (active.load(std::memory_order_relaxed) == run) {
        if (t - head.load(std::memory_order_acquire) < capacity) {
            queue[t % capacity] = s;
            tail.store(t + 1, std::memory_order_release);
        } else ++dropped;
    }
    writing.clear(std::memory_order_release);
}

// Local aliases correlate game calls with a later scan without logging raw
// references. Evicted entries get fresh numbers, never another object's alias.
unsigned alias(Entity ref) {
    if (!ref.valid()) return 0;
    struct Entry { Entity ref; unsigned id = 0; };
    static Entry refs[512];
    static unsigned next = 0;
    for (const auto& row : refs) if (row.ref == ref) return row.id;
    auto& row = refs[next % 512];
    row.ref = ref;
    return row.id = ++next;
}

// From here down, script thread only. Bound both work per frame and log size.
unsigned serial = 0, seen[Kinds]{};
double until = 0;
int page = -1;

void drain(unsigned budget) {
    while (budget--) {
        const unsigned h = head.load(std::memory_order_relaxed);
        if (h == tail.load(std::memory_order_acquire)) return;
        const Sample s = queue[h % capacity];
        head.store(h + 1, std::memory_order_release);
        if (s.run != serial || ++seen[s.kind] > 32) continue;
        const auto ref = alias(s.ref);
        if (s.kind == VehicleSet)
            util::log("TRAILER PROPSET run=%u GET vehicle=%u selector=%u set=%u returned=%d",
                      serial, ref, s.arg, alias(s.result), int(s.returned));
        else if (s.kind == Members)
            util::log("TRAILER PROPSET run=%u MEMBERS set=%u arg=%u hash=%08X flags=%d,%d result=%d returned=%d",
                      serial, ref, s.arg, s.hash, int(s.a), int(s.b), s.value, int(s.returned));
        else if (s.kind == Add)
            util::log("TRAILER PROPSET run=%u ADD vehicle=%u hash=%08X", serial, ref, s.arg);
        else
            util::log("TRAILER PROPSET run=%u DELETE set=%u flags=%d,%d", serial, ref, int(s.a), int(s.b));
    }
}

void stop(const char* reason, bool refresh = true) {
    if (!active.exchange(0)) return;
    drain(capacity);
    util::log("TRAILER PROPSET run=%u END reason=%s get=%u members=%u add=%u delete=%u dropped=%u malformed=%u detail_cap=32",
              serial, reason, seen[VehicleSet], seen[Members], seen[Add], seen[Remove], dropped.load(), malformed.load());
    if (refresh && ui::isOpen() && ui::currentMenu() == page) ui::refresh();
}

void start() {
    if (active.load()) return;
    using Watch = BOOL (*)(uint64_t, NativeWatcher);
    const auto vh = GetModuleHandleW(L"ViceHook.dll");
    const auto watch = vh ? reinterpret_cast<Watch>(reinterpret_cast<void*>(GetProcAddress(vh, "nativeWatch"))) : nullptr;
    unsigned mask = 0;
    // ViceHook deduplicates repeated registrations. No unwatch export:
    // callbacks stay dormant after stop and are removed on plugin unload.
    for (int i = 0; i < Kinds; ++i) {
        seen[i] = 0;
        if (watch && game::nativeOk(natives[i].id) && watch(natives[i].id, observe)) mask |= 1u << i;
    }
    if (!mask) {
        util::log("TRAILER PROPSET unavailable watcher=%d", int(watch != nullptr));
        return util::toast("Prop tracing is unavailable on this ViceHook build.");
    }
    dropped = malformed = 0;
    page = ui::currentMenu();
    until = util::now() + 90.0;
    if (!++serial) ++serial;
    active.store(serial, std::memory_order_release);
    util::log("TRAILER PROPSET run=%u START seconds=90 watched_get=%u members=%u add=%u delete=%u",
              serial, mask & 1u, (mask >> 1) & 1u, (mask >> 2) & 1u, (mask >> 3) & 1u);
    util::toast("Watching game prop sets for 90 seconds.");
    ui::refresh();
}
}  // namespace

void mark(Vehicle trailer, unsigned scanId) {
    util::log("TRAILER PROPSET scan=%u vehicle=%u last_run=%u active=%d",
              scanId, alias(trailer), serial, int(active.load() != 0));
}

void tick(double now) {
    if (!active.load()) return;
    if (now >= until) stop("timeout");
    else drain(4);
}

void reset() { stop("reset", false); }

void addAction(ui::Menu& m) {
    if (!active.load()) {
        m.action("Trace Prop Sets", "Watch game script calls for 90 seconds. Start before approaching a loaded trailer, then scan it. No cargo changes.", start).exp();
    } else {
        m.action("Stop Prop Trace", "Finish recording prop set calls in ViceHook.log. A loaded trailer can have no calls during the trace.",
                 [] { stop("manual"); }).exp().val([] {
                     const int left = int(until - util::now() + 0.999);
                     return util::fmt("%d s", left > 0 ? left : 0);
                 });
    }
}
}  // namespace cargoTrace
