// From a Visual Studio x64 developer prompt in the repo, with build/ present:
// cl /nologo /std:c++17 /EHsc /MT /W4 /WX /wd4324 /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /Febuild\presence-test.exe tests\discord_presence_test.cpp
// build\presence-test.exe
// An isolated local Windows pipe. No Discord account, client, game, or real activity.
#include "../src/discord_presence.cpp"
#include "../src/json.cpp"

#include <cassert>

namespace util {
std::string fmt(const char* format, ...) {
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    return text;
}
std::wstring moduleDir() { std::abort(); }
void notify(const char*, ...) { std::abort(); }
std::string lastLog;
void log(const char* format, ...) {
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    lastLog = text;
}
}  // namespace util

static const char* testLayer = "larp (CNF)";
const char* ui::presenceLayer() { return testLayer; }
bool wine::detected() { return false; }

namespace {
using namespace discordPresence;

bool testPeer(HANDLE pipe, HANDLE&) {
    ULONG pid = 0;
    return GetNamedPipeServerProcessId(pipe, &pid) && pid == GetCurrentProcessId();
}

const wchar_t* testImage = nullptr;
bool checkTestImage(HANDLE pipe, HANDLE& worker) {
    return testPeer(pipe, worker) && startSignerCheck(testImage, worker);
}

struct Peer {
    HANDLE pipe;
    explicit Peer(const std::wstring& prefix) {
        pipe = CreateNamedPipeW((prefix + L"2").c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                PIPE_TYPE_BYTE | PIPE_NOWAIT, 1, 8192, 8192, 0, nullptr);
        assert(pipe != INVALID_HANDLE_VALUE);
    }
    ~Peer() { CloseHandle(pipe); }

    void put(const void* data, DWORD length) {
        DWORD n = 0;
        assert(WriteFile(pipe, data, length, &n, nullptr) && n == length);
    }
    void send(uint32_t op, const std::string& body) {
        Header h{op, uint32_t(body.size())};
        put(&h, sizeof h);
        put(body.data(), h.size);
    }
    std::string receive(uint32_t op) {
        Header h{};
        DWORD n = 0;
        assert(ReadFile(pipe, &h, sizeof h, &n, nullptr) && n == sizeof h && h.op == op && h.size <= 8192);
        std::string body(h.size, '\0');
        assert(ReadFile(pipe, body.data(), h.size, &n, nullptr) && n == h.size);
        return body;
    }
    json::Value request(uint32_t op) {
        json::Value v;
        assert(json::parse(receive(op), &v));
        return v;
    }
    void empty() {
        DWORD count = 0;
        assert(PeekNamedPipe(pipe, nullptr, 0, nullptr, &count, nullptr) && !count);
    }
};

void checkCard(const json::Value& request, const std::string& expected, std::time_t start,
               const char* logoPath, const char* hover) {
    assert(request.s("cmd") == "SET_ACTIVITY" && request.s("nonce") == "show");
    const auto* args = request.get("args");
    assert(args && args->obj.size() == 2 && args->n("pid") == GetCurrentProcessId());
    const auto* card = args->get("activity");
    assert(card && card->obj.size() == 6 && card->n("type", -1) == 0 && card->s("details") == expected);
    assert(card->s("name") == "Grand Theft Auto VI");
    const auto* art = card->get("assets");
    assert(art && art->s("large_text") == hover);
    const std::string k = "https://kerosene.gg/Kerosene-K-512.png";
    assert(art->obj.size() == 4 && art->s("large_image").find("https://") == 0);
    assert(art->s("large_image").find(logoPath) != std::string::npos);
    assert(art->s("small_image") == k && art->s("small_text") == "Kerosene");
    assert(card->get("timestamps") && card->get("timestamps")->n("start") == double(start));
    const auto& buttons = card->list("buttons");
    assert(buttons.size() == 1 && buttons[0].s("label") == "Get Kerosene" && buttons[0].s("url") == "https://kerosene.gg");
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    using namespace discordPresence;
    assert(argc == 1 || argc == 2);  // optional path to a signed Discord executable
    assert(enabled());
    enabled() = false;
    tick(1);
    assert(!g_session.start && g_session.pipe == INVALID_HANDLE_VALUE);
    enabled() = true;
    // Read only a synthetic copy of the public Multi switch. D closes and removes the temporary file.
    const std::string fixture = "build/presence-switch-" + std::to_string(GetCurrentProcessId()) + ".tmp";
    auto multi = [&](const char* text) {
        FILE* f = fopen(fixture.c_str(), "w+bDx");
        assert(f);
        fputs(text, f);
        rewind(f);
        const bool owns = multiOwnsSwitch(f);
        fclose(f);
        return owns;
    };
    assert(multi("# Multi\n# status\ndiscord_rpc=1\nstate=off\n"));
    assert(!multi("# Multi\r\n# status\r\ndiscord_rpc=0\r\nstate=connected\r\n"));
    assert(multi(""));  // during a rewrite
    assert(details("") == "Playing with Kerosene");
    assert(details("darner") == "Playing Darner with Kerosene");
    assert(details("Vodka") == "Playing VODKA with Kerosene");
    json::Value sample;
    assert(json::parse(activity("", 42), &sample));
    checkCard(sample, "Playing with Kerosene", 42, "Gta-6-Logo.png", "Grand Theft Auto VI");
    assert(json::parse(activity("darner", 42), &sample));
    checkCard(sample, "Playing Darner with Kerosene", 42, "Gta-6-Logo.png", "Darner");
    assert(json::parse(activity("LarpCity", 42), &sample));
    checkCard(sample, "Playing LarpCity with Kerosene", 42, "larp/raw/apps/launcher/assets/badge-256.png", "LarpCity");
    assert(json::parse(activity("SHADDER (larp)", 42), &sample));
    checkCard(sample, "Playing SHADDER (larp) with Kerosene", 42, "shadder_logo_transparent.png", "SHADDER (larp)");
    assert(json::parse(activity("SHADDER Native", 42), &sample));
    checkCard(sample, "Playing SHADDER Native with Kerosene", 42, "shadder_logo_transparent.png", "SHADDER Native");
    for (const char* name : {"EngineHook", "CNF 2.0", "VIctory", "foxhound", "Ocean Drive", "Larp (GIMZZY)", "larp-amd", "larp-dilih",
                             "MiniXS (larp)", "Nerr (larp)", "Nerr 7", "DarlingLucia", "Tequila (Vodka)",
                             "Vodka Continued", "VIctory Bogdy", "larp-more-better (larp)", "bandaid (larp)",
                             "vodka-rdna (Vodka)", "LarpSandwich", "CoinTosser"}) {
        assert(json::parse(activity(name, 42), &sample));
        checkCard(sample, std::string("Playing ") + name + " with Kerosene", 42, "Gta-6-Logo.png", name);
    }

    const std::wstring prefix = LR"(\\.\pipe\kerosene-presence-test-)" + std::to_wstring(GetCurrentProcessId()) + L"-";
    std::wstring clientPrefix = prefix;
    clientPrefix[2] = L'?';  // the same Windows namespace spelling used by Discord's client
    {
        Peer peer(prefix);
        Session untrusted;
        untrusted.tick(1, clientPrefix.c_str());  // production verifier must reject the test process
        assert(untrusted.pipe == INVALID_HANDLE_VALUE);
        char data[8];
        DWORD n = 0;
        assert(!ReadFile(peer.pipe, data, sizeof data, &n, nullptr) && !n);  // not even a handshake
    }
    // The test binary must fail the real signer check. Optionally check a local Discord file
    // through the same background worker without starting or contacting the installed client.
    for (int i = 0; i < argc; ++i) {
        testImage = argv[i];
        Peer peer(prefix);
        Session pending;
        pending.tick(1, clientPrefix.c_str(), checkTestImage);
        assert(pending.checking && pending.phase == Session::Waiting);
        peer.empty();
        assert(WaitForSingleObject(pending.checking, 10000) == WAIT_OBJECT_0);
        pending.tick(2, clientPrefix.c_str(), checkTestImage);
        assert(!pending.checking);
        if (i) assert(peer.request(Handshake).s("client_id") == kClientId);
        else assert(pending.pipe == INVALID_HANDLE_VALUE);
    }
    Session s;
    auto step = [&](double now) { s.tick(now, clientPrefix.c_str(), testPeer); };
    step(1);  // no server
    assert(s.pipe == INVALID_HANDLE_VALUE);
    const auto started = s.start;
    {
        Peer peer(prefix);
        step(3);
        assert(s.pipe == INVALID_HANDLE_VALUE);  // retry delay
        step(11);
        const auto hello = peer.request(Handshake);
        assert(hello.n("v") == 1 && hello.s("client_id") == kClientId);
        peer.empty();  // no activity before READY
        const std::string ready = R"({"cmd":"DISPATCH","evt":"READY","data":{"user":{"username":"unused"}}})";
        const Header h{Frame, DWORD(ready.size())};
        peer.put(&h, 4);
        step(11.2);
        peer.empty();
        peer.put(&h.size, 4);
        peer.put(ready.data(), 6);
        step(11.4);
        peer.empty();
        peer.put(ready.data() + 6, h.size - 6);
        step(11.6);
        checkCard(peer.request(Frame), "Playing Larp (CNF) with Kerosene", started, "larp/raw/apps/launcher/assets/badge-256.png", "Larp (CNF)");
        peer.send(Frame, R"({"cmd":"SET_ACTIVITY","nonce":"other"})");
        step(12);
        assert(s.phase == Session::Sent);
        peer.send(Frame, R"({"cmd":"SET_ACTIVITY","nonce":"show","evt":null,"data":{"name":"Grand Theft Auto VI"}})");
        step(13);
        assert(s.phase == Session::Active);
        assert(util::lastLog == "Discord RPC: activity accepted (title: matched)");
        peer.send(Ping, "hello");
        step(14);
        assert(peer.receive(Pong) == "hello");
        step(77);
        peer.empty();  // no periodic republishing
    }
    step(78);  // peer disconnected
    assert(s.pipe == INVALID_HANDLE_VALUE);
    {
        Peer peer(prefix);
        testLayer = "Vodka";
        step(88);
        peer.request(Handshake);
        peer.send(Frame, R"({"cmd":"DISPATCH","evt":"READY"})");
        step(89);
        checkCard(peer.request(Frame), "Playing VODKA with Kerosene", started, "vodka/raw/launcher/src-tauri/icons/icon.png", "VODKA");
        s.stop(true);  // disable before acknowledgement
        auto clear = peer.request(Frame);
        assert(clear.s("nonce") == "clear" && clear.get("args")->get("activity")->type == json::Value::Null);
        assert(!s.start && s.pipe == INVALID_HANDLE_VALUE);
    }
    for (int test = 0; test < 5; ++test) {
        Peer peer(prefix);
        step(100);
        peer.request(Handshake);
        if (test == 0) peer.send(Frame, R"({"evt":"ERROR"})");
        if (test == 1) peer.send(Frame, "bad json");
        if (test == 4) peer.send(Frame, R"({"evt":"READY"})");
        if (test == 2) {
            const Header h{Frame, 65537};
            peer.put(&h, sizeof h);
        }
        step(test == 3 ? 106 : 101);  // no READY before timeout
        assert(s.pipe == INVALID_HANDLE_VALUE);
        s.stop(false);
    }
    {
        Peer peer(prefix);
        g_session.tick(1, clientPrefix.c_str(), testPeer);
        peer.request(Handshake);
        peer.send(Frame, R"({"cmd":"DISPATCH","evt":"READY"})");
        g_session.tick(2, clientPrefix.c_str(), testPeer);
        peer.request(Frame);
        yieldToOwner();  // must not send a clear for the new owner
        char data[8];
        DWORD n = 0;
        assert(!ReadFile(peer.pipe, data, sizeof data, &n, nullptr) && !n);
        assert(g_session.pipe == INVALID_HANDLE_VALUE);
    }
    {
        Peer peer(prefix);
        g_session.tick(1, clientPrefix.c_str(), testPeer);
        peer.request(Handshake);
        peer.send(Frame, R"({"cmd":"DISPATCH","evt":"READY"})");
        g_session.tick(2, clientPrefix.c_str(), testPeer);
        peer.request(Frame);
        peer.send(Frame, R"({"cmd":"SET_ACTIVITY","nonce":"show"})");
        g_session.tick(3, clientPrefix.c_str(), testPeer);
        assert(g_session.phase == Session::Active);
        enabled() = false;
        tick(4);
        auto clear = peer.request(Frame);
        assert(clear.s("nonce") == "clear" && clear.get("args")->get("activity")->type == json::Value::Null);
        assert(!g_session.start && g_session.pipe == INVALID_HANDLE_VALUE);
    }
    puts("Discord presence: default on, opt-out, launcher artwork, GTA VI fallback, K badge, button and IPC checks passed.");
}
