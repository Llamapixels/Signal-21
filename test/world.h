// patroltest: runs the plugin's own source against a stand-in game, with no GTA. Time is simulated: a shift takes milliseconds.
//   patroltest            runs every test; exit code 0 when all pass
//   patroltest --shots    also writes shots/<name>.json, the drawing calls of some frames (test/render.py draws them)
//   patroltest --random N FIRST   only random play, N shifts from seed FIRST
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

static ULONGLONG g_ticks = 1000000;
static ULONGLONG simTicks() { return g_ticks; }
#define GetTickCount64 simTicks
#include "patrol.cpp"
#undef GetTickCount64

// ---------------------------------------------------------------------------------------------- the fake world

enum class Do { Nothing, Flee, Combat, Follow, Enter, DriveTo, Wander, Brake, FleeCar, ChaseCar, Heli, Goto };
struct Ent {
    int type = 1;  // 1 ped, 2 vehicle
    uint64_t model = 0;
    Vector3 pos;
    float heading = 0, speed = 0, dent = 0, engine = 1;
    bool started = false;
    int health = 200;
    bool melee = false, hitByMe = false;  // fights with their hands; the player hit them
    bool dead = false, frozen = false, cuffed = false, tackled = false;
    int in = 0, seat = -9, goal = 0, flat = 0;
    float most = 1000;
    ULONGLONG enterAt = 0, limpUntil = 0;
    Do task = Do::Nothing;
    uint32_t dict = 0, clip = 0, outfit = 0, look = 0, body = 1;
    std::vector<uint32_t> parts;
    std::set<uint32_t> weapons;
    std::map<uint32_t, int> ammo;
    int lock = 1;
    uint32_t group = 0;                   // the officers' group for the game's own police
    bool deaf = false, police = false;    // told to mind their own business; a police car
    bool female = false, mission = false, siren = false, muted = false;
    Vector3 dest;
    float pace = 0, stop = 6;
    int shots = 0;        // times told to shoot from a car
    float turned = 0;     // by force, in radians
    float turning = 0;
};
struct World {
    std::map<int, Ent> ents;
    int next = 10, player = 1;
    bool way = false;
    Vector3 wayAt;
    int maxWanted = 5;
    bool policeIgnore = false, record = false;
    int stars = 0;
    struct Door { bool locked = true, held = false, broken = false; float ratio = 0, to = 0, idle = 0; int deaf = 0; };  // deaf: not loaded yet, so many orders are lost
    std::map<uint64_t, Door> doors;
    long long wallet = 1000, walletCap = 1000000, checking = 0;
    float lake = 0;
    Vector3 lakeAt{};
    bool truckLocked = false;  // the SWAT truck won't start, as in parts of the city
    std::set<uint32_t> noRoom;  // weapons the game turns down
    uint32_t hook = 24u << 8;
    bool recordStays = false;
    int wipes = 0;
    bool pedSpawnFails = false, vehSpawnFails = false, animLoads = true, roads = true, pavement = true, seats = true, outfitWorks = true, warpWorks = true, enterWorks = true, camWorks = true, occupied = false, thinLook = false, aiming = false, lineOfSight = true, weaponsWork = true, ragdolls = true;
    std::set<uint64_t> noModel;
    std::vector<int> found;
    bool carsDrive = true, sirenNative = true;
    int hornMiss = 0;
    ULONGLONG horn = 0;
    std::map<uint32_t, std::vector<uint64_t>> outfits;  // a piece: the kit, and its variant in the high half

    uint32_t nextOutfit = 100;
    std::set<int> markers;
    int nextMarker = 1, cam = 0;
    bool scriptCam = false;
    std::map<int, ULONGLONG> audio;  // id -> when it ends
    int nextAudio = 1;
    float shore = -1e6f;  // west of this there are no roads
    std::vector<std::string> played;
    std::vector<uint32_t> said;
} w;

struct Draw { char kind; std::vector<float> v; uint32_t c; std::string text; int align, font; };
static std::vector<Draw> g_draws;
static std::vector<std::string> g_log;
static std::set<int> g_blocked;
static int g_failures = 0;
static const char* g_test = "";
static std::vector<std::string> g_unknown;

static std::set<std::string> g_unused;
#define CHECK(x) do { if (!(x)) { ++g_failures; printf("  FAIL %s:%d  %s\n", g_test, __LINE__, #x); } } while (0)

static Entity ref(int id) { Entity e; if (id) e.a = uint64_t(id), e.b = uint64_t(id); return e; }
static Ent* ent(Entity e) { auto i = w.ents.find(int(e.a)); return i == w.ents.end() ? nullptr : &i->second; }
static Ent& player() { return w.ents[w.player]; }

// ---------------------------------------------------------------------------------------------- scripts

struct Fiber { void* f; ULONGLONG wake; };
static std::vector<Fiber> g_fibers;
static void* g_mainFiber;
static Fiber* g_current;
static KeyboardHandler g_handler;
static void (*g_unload)();

static void CALLBACK fiberMain(void* p) { reinterpret_cast<void (*)()>(p)(); }
void scriptRegister(HMODULE, void (*m)()) { g_fibers.push_back({CreateFiber(1 << 20, fiberMain, reinterpret_cast<void*>(m)), 0}); }
void scriptRegisterAdditionalThread(HMODULE h, void (*m)()) { scriptRegister(h, m); }
void scriptUnregister(HMODULE) { for (Fiber& f : g_fibers) DeleteFiber(f.f); g_fibers.clear(); }
void scriptWait(DWORD ms) {
    if (!g_current) return;
    g_current->wake = g_ticks + ms;
    SwitchToFiber(g_mainFiber);
}
void keyboardHandlerRegister(KeyboardHandler h) { g_handler = h; }
void keyboardHandlerUnregister(KeyboardHandler) { g_handler = nullptr; }
void unloadHandlerRegister(HMODULE, void (*h)()) { g_unload = h; }
void blockGameKey(int vk) { g_blocked.insert(vk); }
void blockGameInput(uint32_t) {}
BOOL gameInView() { return TRUE; }
int getPadKind() { return 1; }
int eventSubscribe(HMODULE, const char*, VhEventHandler, void*) { return 1; }
int getHookFeature(const char*) { return 1; }
uint32_t getHookVersion() { return w.hook; }
uint32_t getGameVersion() { return 1794606036; }
void logLine(const char* s) { g_log.push_back(s); }
void* getGameBase() { return nullptr; }

// ---------------------------------------------------------------------------------------------- drawing

static void record(char k, std::vector<float> v, uint32_t c, const char* t = "", int al = 0, int font = 0) {
    for (float f : v) if (!std::isfinite(f)) { ++g_failures; printf("  FAIL %s: drew a bad number\n", g_test); }
    if (*t || k != 't') g_draws.push_back({k, std::move(v), c, t, al, font});
}
void drawRect(float x, float y, float W_, float h, uint32_t c) { record('r', {x, y, W_, h}, c); }
void drawText(const char* s, float x, float y, float size, uint32_t c, int al) { record('t', {x, y, size}, c, s, al, 0); }
void drawTextFont(const char* s, float x, float y, float size, uint32_t c, int al, int f) { record('t', {x, y, size}, c, s, al, f); }
void drawPoly(const float* xy, int n, uint32_t c) {
    if (n < 3 || n > 64) ++g_failures;
    record('p', std::vector<float>(xy, xy + n * 2), c);
}
void drawLine(float a, float b, float c, float d, float width, uint32_t col) { record('l', {a, b, c, d, width}, col); }
float getTextWidth(const char* s, float size) {  // Segoe UI Semibold in a 2560 x 1440 window
    static HDC dc = CreateCompatibleDC(nullptr);
    static std::map<int, HFONT> fonts;
    const int px = int(size * 1440 + 0.5f);
    HFONT& f = fonts[px];
    if (!f) f = CreateFontW(-px, 0, 0, 0, 600, 0, 0, 0, 0, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI Semibold");
    SelectObject(dc, f);
    wchar_t b[512];
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, b, 512) - 1;
    SIZE z{};
    if (n > 0) GetTextExtentPoint32W(dc, b, n, &z);
    return float(z.cx) / 2560;
}

// ---------------------------------------------------------------------------------------------- ViceHook's helpers

static bool fileThere(const wchar_t* path) {  // the same name in the project's dist folder
    const std::wstring p = path;
    const size_t at = p.find(L"Signal21\\sound");
    const size_t at2 = at == std::wstring::npos ? p.find(L"Signal21\\voice") : at;
    if (at2 == std::wstring::npos) return false;
    for (const wchar_t* d : {L"..\\..\\dist\\", L"..\\..\\..\\dist\\"}) if (GetFileAttributesW((d + p.substr(at2)).c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    return false;
}
static std::map<int, float> g_volumes;  // of what is playing
int audioPlay(const wchar_t* path, float volume, BOOL) {
    if (!fileThere(path)) { ++g_failures; printf("  FAIL %s: no sound file %ls\n", g_test, path); }
    const std::wstring f = path;
    const std::wstring n = f.substr(f.find_last_of(L"\\/") + 1);
    std::string s;
    for (wchar_t c : n) s += char(c);
    w.played.push_back(s);
    w.audio[w.nextAudio] = g_ticks + 2500;
    g_volumes[w.nextAudio] = volume;
    return w.nextAudio++;
}
int audioPlayAt(const wchar_t* p, Vector3, float, float v, BOOL l) { return audioPlay(p, v, l); }
int audioPlaying(int id) { return w.audio.count(id) ? int(w.audio[id] > g_ticks) : -1; }
BOOL audioVolume(int id, float v) { if (!w.audio.count(id)) return FALSE; g_volumes[id] = v; return TRUE; }
BOOL audioStop(int id) { return w.audio.erase(id) != 0; }
int audioError(char*, int) { return 0; }
static BOOL spawn(int type, uint64_t model, Vector3 pos, float h, Entity* out) {
    scriptWait(100);
    if ((type == 1 ? w.pedSpawnFails : w.vehSpawnFails) || w.noModel.count(model)) return FALSE;
    Ent e;
    e.type = type, e.model = model, e.pos = pos, e.heading = h, e.outfit = uint32_t(model), e.body = uint32_t(model >> 9 & 0xFFFFF) | 1, e.lock = 2;
    if (type == 2) for (uint32_t i = 1; i <= 100; ++i) e.parts.push_back(i);
    w.ents[w.next] = e;
    *out = ref(w.next++);
    return TRUE;
}
BOOL spawnPed(uint64_t m, Vector3 p, float h, Ped* o) { return spawn(1, m, p, h, o); }
BOOL spawnVehicle(uint64_t m, Vector3 p, float h, Vehicle* o) { return spawn(2, m, p, h, o); }
BOOL spawnObject(uint64_t m, Vector3 p, Object* o) { return spawn(3, m, p, 0, o); }
int getVehicleParts(Vehicle v, uint32_t* out, int cap) {
    if (!ent(v)) return -1;
    const std::vector<uint32_t>& l = ent(v)->parts;
    for (int i = 0; i < int(l.size()) && i < cap; ++i) out[i] = l[size_t(i)];
    return int(l.size());
}
BOOL addVehiclePart(Vehicle v, uint32_t id) { if (Ent* e = ent(v)) { if (!std::count(e->parts.begin(), e->parts.end(), id)) e->parts.push_back(id); return TRUE; } return FALSE; }
BOOL removeVehiclePart(Vehicle v, uint32_t id) { if (Ent* e = ent(v)) { e->parts.erase(std::remove(e->parts.begin(), e->parts.end(), id), e->parts.end()); return TRUE; } return FALSE; }
BOOL giveWeapon(Ped p, uint32_t k) { if (!w.weaponsWork || !ent(p)) return FALSE; if (w.noRoom.count(k)) return w.hook < (28u << 8); ent(p)->weapons.insert(k); return TRUE; }
BOOL giveItem(Ped p, uint32_t k, int) { return giveWeapon(p, k); }
int mapMarkerAdd(Vector3, uint32_t) { w.markers.insert(w.nextMarker); return w.nextMarker++; }
int mapMarkerAddForEntity(Entity, uint32_t) { return mapMarkerAdd({}, 0); }
BOOL mapMarkerName(int id, uint32_t) { return w.markers.count(id) != 0; }
BOOL mapMarkerRemove(int id) { return w.markers.erase(id) != 0; }
// The clothes come as three pieces (the outfit's number, +1, +2, in categories 200 to 202), the body as eight.
static std::map<uint32_t, uint32_t> g_kits;  // kit -> category
uint32_t outfitSave(Ped p) {
    const Ent* e = ent(p);
    if (!e) return 0;
    std::vector<uint64_t>& l = w.outfits[w.nextOutfit];
    for (uint32_t i = 0; i < 8; ++i) l.push_back(uint64_t(7) << 32 | (0x50000000 + e->body * 8 + i)), g_kits[0x50000000 + e->body * 8 + i] = 100 + i;
    for (uint32_t i = 0; i < 3; ++i) l.push_back(uint64_t(9) << 32 | (e->outfit + i)), g_kits[e->outfit + i] = 200 + i;
    return w.nextOutfit++;
}
static alignas(8) uint8_t g_record[0x80];
static const uint8_t* fakeRecord(uint32_t o) {
    if (!w.outfits.count(o)) return nullptr;
    const std::vector<uint64_t>& l = w.outfits[o];
    const uint32_t n = uint32_t(l.size());
    const uint64_t* at = l.data();
    memcpy(g_record + 0x4C, &n, 4), memcpy(g_record + 0x50, &at, 8);
    return g_record;
}
static uint8_t fakeIsBody(uint32_t category) { return category < 200; }
BOOL outfitApply(Ped p, uint32_t o) {
    scriptWait(150);
    if (!w.outfitWorks || !ent(p) || !w.outfits.count(o)) return FALSE;
    uint32_t body = 0, worn = 0;
    for (uint64_t k : w.outfits[o]) {
        const uint32_t kit = uint32_t(k), c = g_kits[kit];
        if (c == 100) body = (kit - 0x50000000) / 8;
        if (c == 200) worn = kit;
    }
    if (!body || w.outfits[o].size() != 11) return FALSE;
    ent(p)->body = body, ent(p)->outfit = worn;
    return TRUE;
}
void outfitRelease(uint32_t o) { w.outfits.erase(o); }
int64_t moneyGet(int k) { return k == VH_MONEY_WALLET ? w.wallet : w.checking; }
BOOL moneyAdd(int k, int64_t n) {
    if (k != VH_MONEY_WALLET) { w.checking += n; return TRUE; }
    if (w.wallet + n > w.walletCap) return FALSE;
    w.wallet += n;
    return TRUE;
}

// ---------------------------------------------------------------------------------------------- natives

static uint64_t g_id, g_ret[16];
static std::vector<uint64_t> g_args;
void nativeInit(uint64_t id) { g_id = id; g_args.clear(); }
void nativePush64(uint64_t c) { g_args.push_back(c); }
static Entity argE(size_t i) { Entity e; e.a = g_args.at(i), e.b = g_args.at(i + 1); return e; }
static float argF(size_t i) { float f; memcpy(&f, &g_args.at(i), 4); return f; }
static Vector3 argV(size_t i) { Vector3 v; memcpy(&v, &g_args.at(i), 8); memcpy(&v.z, &g_args.at(i + 1), 4); return v; }
template <class T> static void ret(T v) { memcpy(g_ret, &v, sizeof v); }
static Vector3 offset(const Ent& e, Vector3 o) {
    const float s = std::sin(e.heading), c = std::cos(e.heading);
    return vec(e.pos.x + o.x * c - o.y * s, e.pos.y + o.x * s + o.y * c, e.pos.z + o.z);
}
static const std::string& nameOf(uint64_t id) {
        static const std::map<uint64_t, std::string> names = [] {
            std::map<uint64_t, std::string> m;
            FILE* f = nullptr;
            if (fopen_s(&f, NATIVES_H, "rb") == 0 && f) {
                char line[1024];
                while (fgets(line, sizeof line, f)) {
                    const std::string s = line;
                    const size_t id = s.find("(0x"), par = s.find('(');
                    if (s.find("static inline") == std::string::npos || id == std::string::npos) continue;
                    const size_t sp = s.rfind(' ', par);
                    m[_strtoui64(s.c_str() + id + 1, nullptr, 16)] = s.substr(sp + 1, par - sp - 1);
                }
                fclose(f);
            }
            return m;
        }();
        static const std::string none = "?";
        const auto it = names.find(id);
        return it == names.end() ? none : it->second;
}
uint64_t* nativeCall() {
    memset(g_ret, 0, sizeof g_ret);
    Ent* e = g_args.size() >= 2 ? ent(argE(0)) : nullptr;
    switch (g_id) {
    case 0x6471F11FF69D8A77: ret(ref(w.player)); return g_ret;  // PLAYER_PED_ID
    case 0xD72BDB9D71FB0122: {  // PLAY_PED_AMBIENT_SPEECH_NATIVE
        const uint8_t* b = reinterpret_cast<const uint8_t*>(uintptr_t(g_args.at(2)));
        uint32_t hash;
        memcpy(&hash, b + 0x10, 4);
        for (int i = 0; i < 0x60; ++i) CHECK(b[i] == 0 || (i >= 0x10 && i < 0x14));
        CHECK(e && !e->dead && int(argE(0).a) != w.player);
        w.said.push_back(hash);
        ret(int(w.said.size() % 3 != 0));  // now and then somebody has no such line
        return g_ret;
    }
    case 0xD1F0E9882BD42914: ret(int(e != nullptr)); return g_ret;
    case 0xE5D157829F6B52FE: if (e) ret(ref(e->in)); return g_ret;
    case 0x6DEF2C9A2589560C: if (e) ret(e->model); return g_ret;
    case 0x43D5F41AED047FF0: w.way = true; w.wayAt = vec(argF(0), argF(1), argF(2)); return g_ret;
    case 0x54B629567F80CD9A: if (e && w.ragdolls) { CHECK(int(argE(0).a) != w.player); e->limpUntil = g_ticks + 2400; ret(1); } return g_ret;
    case 0x6641A3E95C5A9BCF:
        if (!e) return g_ret;
        e->look = uint32_t(g_args[2]);
        e->parts.clear();
        for (uint32_t i = 0; i < (w.thinLook ? 8u : 90u); ++i) e->parts.push_back(i < 60 && !w.thinLook ? i + 1 : 1000 + i);
        return g_ret;
    case 0x3954A11BDFD4E440: ret(int(w.way)); return g_ret;
    case 0xFDF2CBC60573BE17: w.way = false; return g_ret;
    case 0x3C0878C4D64CF2F8: ret(w.wayAt); return g_ret;
    case 0x42E65B68B32C7387: {
        const Entity* p = reinterpret_cast<const Entity*>(g_args[0]);
        CHECK(g_args[0] % 16 == 0);
        CHECK(int(p->a) != w.player);
        CHECK(player().in != int(p->a));  // never the car they sit in
        for (auto& [id, o] : w.ents) if (o.in == int(p->a)) o.in = 0;
        w.ents.erase(int(p->a));
        return g_ret;
    }
    case 0x34DBCCABDC3002B3: {
        if (!w.roads) return g_ret;
        const Vector3 p = argV(0);
        float* o = reinterpret_cast<float*>(g_args[2]);
        o[0] = std::max(std::round(p.x / 50) * 50, std::ceil(w.shore / 50) * 50), o[1] = p.y, o[2] = 5;
        *reinterpret_cast<float*>(g_args[3]) = 0;
        ret(1);
        return g_ret;
    }
    case 0x75BE663549E37178: {
        if (!w.pavement) return g_ret;
        const Vector3 p = argV(0);
        float* o = reinterpret_cast<float*>(g_args[3]);
        o[0] = p.x + 6, o[1] = p.y, o[2] = p.z;
        ret(1);
        return g_ret;
    }
    case 0x9CE61954D5D63565: *reinterpret_cast<float*>(g_args[2]) = argV(0).z - 1.5f; ret(1); return g_ret;  // ground: wherever they look
    // what the uniform means to the world: the record with the police, the doors, the police cars
    case 0x9AB9EA8A6F0865EC: ret(0x639CCD75u); return g_ret;
    case 0x723168B594433AC4: ret(int(w.record)); return g_ret;
    case 0x18C604751D80CE34: CHECK(uint32_t(g_args.at(2)) == 0x639CCD75u); ++w.wipes; w.record = w.recordStays; return g_ret;
    case 0xDD4AA653EA2F8271: ret(int(w.doors[g_args.at(0)].broken)); return g_ret;
    case 0x3ADEA79DDF95AD81: ret(int(w.doors[g_args.at(0)].locked)); return g_ret;
    case 0x395269F19E3F424E: {
        World::Door& d = w.doors[g_args.at(0)];
        CHECK(!(g_args.at(3) & ~g_args.at(2)));
        if (g_args[2] & 1) d.locked = g_args[3] & 1;
        if (g_args[2] & 0x100000) d.held = (g_args[3] & 0x100000) != 0;
        return g_ret;
    }
    case 0x3A20BEF482A4EB87: { World::Door& d = w.doors[g_args.at(0)]; CHECK(!d.locked && !d.broken && argF(1) == 1.0f); if (d.deaf) --d.deaf; else if (!d.held) d.to = argF(1); return g_ret; }
    case 0xD86113579EC79365: { World::Door& d = w.doors[g_args.at(0)]; CHECK(!d.locked && !d.held); d.to = argF(1); return g_ret; }
    case 0x568293CB26F4DBBC: ret(float(w.doors[g_args.at(0)].ratio * (g_args[0] & 1 ? -1 : 1))); return g_ret;
    case 0x1A222320871FDED3: ret(int(e && e->police)); return g_ret;
    case 0xE34DDDDEB5DCE9F9: return g_ret;
    default: break;
    }
    const std::string& n = nameOf(g_id);
    static std::mt19937 dice{5};
    const auto random = [&](float a, float b) { return a + (b - a) * float(dice() % 10000) / 10000; };
    if (n == "GET_RANDOM_VEHICLE_NODE") {
        if (!w.roads) return g_ret;
        const Vector3 p = argV(0);
        const float r = argF(2);
        float* o = reinterpret_cast<float*>(g_args[6]);
        for (int i = 0; i < 20; ++i) {
            o[0] = std::round((p.x + random(-r, r)) / 50) * 50, o[1] = p.y + random(-r, r), o[2] = 5;
            if (dist2(o[0], o[1], p.x, p.y) <= r && o[0] >= w.shore) { ret(1); break; }
        }
    }
    else if (n == "IS_ITEMSET_VALID") ret(int(g_args[0] == 5));
    else if (n == "CREATE_ITEMSET") ret(5);
    else if (n == "_CLEAR_ITEMSET") w.found.clear();
    else if (n == "_GET_ENTITIES_NEAR_POINT") {
        for (auto& [id, o] : w.ents) {
            const Vector3 at = o.in && w.ents.count(o.in) ? w.ents[o.in].pos : o.pos;
            if (o.type == int(g_args[4]) && dist3(at, argV(0)) < argF(2)) w.found.push_back(id);
        }
        ret(int(w.found.size()));
    }
    else if (n == "GET_ITEMSET_SIZE") ret(int(w.found.size()));
    else if (n == "GET_INDEXED_ITEM_IN_ITEMSET") ret(w.found.at(size_t(g_args[0])));
    else if (n == "_GET_ENTITY_FROM_ITEM") ret(ref(int(g_args[0])));
    else if (n == "GET_PED_IN_VEHICLE_SEAT") { for (auto& [id, o] : w.ents) if (o.type == 1 && o.in && o.in == int(argE(0).a) && o.seat == int(g_args[2])) ret(ref(id)); }
    else if (n == "IS_VEHICLE_SIREN_ON") ret(int(e && e->siren));
    else if (g_id == 0x23E82748BCEE97B8ull) { if (e) e->siren = g_args[2] != 0; }
    else if (g_id == 0xBF8DB1700AE93DC1ull) {  }
    else if (n == "SET_CONTROL_VALUE_NEXT_FRAME") { if ((w.hornMiss > 0 ? (--w.hornMiss, false) : true) && player().in) w.ents[player().in].siren = !w.ents[player().in].siren; w.horn = g_ticks; }
    else if (n == "SET_VEHICLE_HAS_MUTED_SIRENS") { if (e) e->muted = g_args[2] != 0; }
    else if (n == "SET_SIREN_WITH_NO_DRIVER") { if (e) e->siren = g_args[2] != 0; }
    else if (n == "IS_PED_HUMAN" || n == "IS_VEHICLE_DRIVEABLE") ret(1);
    else if (n == "IS_ENTITY_A_MISSION_ENTITY") ret(int(e && e->mission));
    else if (n == "SET_ENTITY_AS_MISSION_ENTITY") { if (e) e->mission = true; }
    else if (n == "SET_ENTITY_AS_NO_LONGER_NEEDED") { if (Ent* o = ent(*reinterpret_cast<Entity*>(g_args[0]))) o->mission = false; }
    else if (n == "TASK_VEHICLE_DRIVE_TO_COORD") { if (e) { CHECK(e->in == int(argE(2).a)); e->task = Do::DriveTo, e->dest = argV(4), e->pace = argF(6), e->stop = argF(10); } }
    else if (n == "TASK_VEHICLE_DRIVE_WANDER") { if (e) e->task = Do::Wander, e->pace = argF(4); }
    else if (n == "TASK_VEHICLE_TEMP_ACTION") { if (e) e->task = Do::Brake; }
    else if (n == "TASK_VEHICLE_MISSION_PED_TARGET") { if (e) e->task = int(g_args[6]) == 4 ? Do::ChaseCar : Do::FleeCar, e->goal = int(argE(4).a), e->pace = argF(7); }
    else if (n == "TASK_VEHICLE_CHASE") { CHECK(ent(argE(2)) && ent(argE(2))->type == 1); if (e) e->task = Do::ChaseCar, e->goal = int(argE(2).a), e->pace = 38; }
    else if (n == "TASK_HELI_CHASE") { CHECK(e && e->in && ent(argE(2))); if (e) e->task = Do::Heli, e->goal = int(argE(2).a), e->pace = 45; }
    else if (n == "SET_VEHICLE_TYRE_BURST") { if (e) { CHECK(g_args[2] != 2 && g_args[2] != 3); ++e->flat; } }
    else if (n == "SET_VEHICLE_MAX_SPEED") { if (e) e->most = argF(2); }
    else if (n == "SET_VEHICLE_ENGINE_HEALTH") { const float h = argF(2); CHECK(h > 0.8f && h <= 1); if (e) e->engine = h; }  // it burns below that
    else if (n == "SET_VEHICLE_ENGINE_ON") { if (e) e->started = g_args.at(2) != 0; }
    else if (n == "SET_VEHICLE_FORWARD_SPEED") { if (e) e->speed = argF(2); }
    else if (n == "GET_WATER_HEIGHT_NO_WAVES") {  // a lake wherever a test says so
        const Vector3 p = argV(0);
        CHECK(g_args[2] % 16 == 0);
        *reinterpret_cast<float*>(g_args[2]) = 100;
        ret(int(w.lake > 0 && dist2(p.x, p.y, w.lakeAt.x, w.lakeAt.y) < w.lake));
    }
    else if (n == "TASK_DRIVE_BY") { CHECK(e && e->in && e->in != player().in && ent(argE(2))); if (e) ++e->shots; }
    else if (n == "IS_ENTITY_TOUCHING_ENTITY") { const Ent* o = ent(argE(2)); ret(int(e && o && dist3(e->pos, o->pos) < 4.4f)); }
    else if (n == "SET_ENTITY_ANGULAR_VELOCITY") { CHECK(e && e->type == 2); if (e) e->turning = argV(2).z; }
    else if (n == "HAS_ENTITY_CLEAR_LOS_TO_ENTITY") ret(int(w.lineOfSight));
    else if (n == "TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD") { if (e) e->task = Do::Nothing; }
    else if (n == "TASK_WANDER_STANDARD") { if (e) e->task = Do::Nothing; }
    else if (n == "GET_ENTITY_COORDS") { if (e) ret(e->in && w.ents.count(e->in) ? w.ents[e->in].pos : e->pos); }
    else if (n == "IS_ENTITY_DEAD" || n == "IS_PED_FATALLY_INJURED" || n == "IS_PED_DEAD_OR_DYING") ret(int(!e || e->dead));
    else if (n == "IS_ENTITY_A_VEHICLE") ret(BOOL(e && e->type == 2));
    else if (n == "GET_ENTITY_SPEED") { if (e) ret(e->speed); }
    else if (n == "GET_ENTITY_FORWARD_VECTOR") { if (e) ret(vec(-std::sin(e->heading), std::cos(e->heading), 0)); }
    else if (n == "SET_ENTITY_HEADING") { if (e) { CHECK(argF(2) >= 0 && argF(2) <= 2 * kPi + 0.001f); e->heading = argF(2); } }
    else if (n == "GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS") { if (e) ret(offset(*e, argV(2))); }
    else if (n == "IS_PED_MALE") ret(int(!e || !e->female));
    else if (n == "SET_ENTITY_COORDS") { if (e) e->pos = argV(2), e->in = 0; }
    else if (n == "FREEZE_ENTITY_POSITION") { if (e) e->frozen = g_args[2] != 0; }
    else if (n == "HAS_COLLISION_LOADED_AROUND_ENTITY") ret(1);
    else if (n == "GET_ENTITY_MAX_HEALTH") ret(200);
    else if (n == "GET_ENTITY_HEALTH") { if (e) ret(e->health); }
    else if (n == "SET_ENTITY_HEALTH") { if (e) e->health = int(g_args[2]); }
    else if (n == "SET_MAX_WANTED_LEVEL") w.maxWanted = int(g_args[0]);
    else if (n == "GET_MAX_WANTED_LEVEL") ret(w.maxWanted);
    else if (n == "SET_POLICE_IGNORE_PLAYER") w.policeIgnore = g_args[2] != 0;
    else if (n == "HAS_PED_GOT_WEAPON") ret(int(e && e->weapons.count(uint32_t(g_args[2]))));
    else if (n == "GET_PED_AMMO_TYPE_FROM_WEAPON") ret(uint32_t(g_args[2]) ^ 0x55u);
    else if (n == "GET_PED_AMMO_BY_TYPE") { if (e) ret(e->ammo[uint32_t(g_args[2])]); }
    else if (n == "SET_PED_AMMO_BY_TYPE") { if (e) e->ammo[uint32_t(g_args[2])] = int(g_args[3]); }
    else if (n == "IS_PED_ARMED") ret(int(w.aiming));
    else if (n == "IS_AIM_CAM_ACTIVE") ret(int(w.aiming));
    else if (n == "IS_PED_RAGDOLL") ret(int(e && e->limpUntil > g_ticks));
    else if (n == "SET_ENABLE_HANDCUFFS") { if (e) { e->cuffed = g_args[2] != 0; CHECK(!e->cuffed || e->clip != 0x4C633D07u); } }  // not with the hands-up loop still on
    else if (n == "REQUEST_ANIM_DICT") {}
    else if (n == "HAS_ANIM_DICT_LOADED") ret(int(w.animLoads));
    else if (n == "PLAY_ENTITY_SCRIPTED_ANIM") {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(g_args[2]);
        CHECK(uint64_t(b) % 16 == 0);
        if (e) memcpy(&e->dict, b + 8, 4), memcpy(&e->clip, b + 12, 4), e->task = Do::Nothing;
    }
    else if (n == "CLEAR_PED_TASKS" || n == "CLEAR_PED_TASKS_IMMEDIATELY") { if (e) { e->task = Do::Nothing, e->clip = 0; if (n.size() > 16) e->in = 0; } }
    else if (n == "TASK_FLEE_PED") { if (e) e->task = Do::Flee; }
    else if (n == "TASK_COMBAT_PED") { if (e) e->task = Do::Combat; }
    else if (n == "IS_PED_IN_MELEE_COMBAT") ret(int(e && e->melee && e->task == Do::Combat));
    else if (n == "HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY") ret(int(e && e->hitByMe));
    else if (n == "IS_PED_IN_COMBAT") ret(int(e && e->task == Do::Combat));
    else if (n == "TASK_GO_STRAIGHT_TO_COORD_RELATIVE_TO_ENTITY") { if (e && w.ents.count(int(argE(2).a))) e->task = Do::Goto, e->dest = offset(w.ents[int(argE(2).a)], argV(4)), e->pace = argF(6); }
    else if (n == "TASK_GO_TO_ENTITY") { if (e) e->task = Do::Follow, e->goal = int(argE(2).a), e->stop = argF(5), e->pace = argF(6) * (e->model == kDogs[0] || e->model == kDogs[1] ? 2.4f : 1.6f); }
    else if (n == "TASK_ENTER_VEHICLE") { if (e) e->task = Do::Enter, e->goal = int(argE(2).a), e->seat = int(g_args[5]), e->enterAt = g_ticks + 3500; }
    else if (n == "TASK_LEAVE_ANY_VEHICLE") { if (e && e->in) e->pos = offset(w.ents[e->in], vec(2, 0, 0)), e->in = 0; }
    else if (n == "IS_VEHICLE_SEAT_FREE") {
        int free = w.seats;
        for (auto& [id, o] : w.ents) if (o.in == int(argE(0).a) && o.seat == int(g_args[2])) free = 0;
        ret(free);
    }
    else if (n == "SET_PED_INTO_VEHICLE") { if (e && w.warpWorks) { CHECK(w.ents.count(int(argE(2).a))); e->in = int(argE(2).a), e->seat = int(g_args[4]); } }
    else if (n == "SET_VEHICLE_DOORS_LOCKED") { if (e) e->lock = int(g_args[2]); }
    else if (n == "GET_PLAYERS_LAST_VEHICLE") {}
    else if (n == "GET_VEHICLE_DOOR_LOCK_STATUS") ret(e ? e->lock : 0);
    else if (n == "GET_PED_RELATIONSHIP_GROUP_HASH") ret(e ? e->group : 0u);
    else if (n == "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS") { if (e) e->deaf = g_args[2] != 0; }
    else if (n == "GET_PLAYER_WANTED_LEVEL") ret(w.stars);
    else if (n == "CLEAR_PLAYER_WANTED_LEVEL") w.stars = 0;
    else if (n == "GET_CLOCK_HOURS") ret(23);
    else if (g_id == 0xDD880D8F2B9452E2ull) ret(g_kits.count(uint32_t(g_args.at(0))) ? g_kits[uint32_t(g_args[0])] : 0u);
    else if (g_id == 0x702229C7017811F7ull) { w.outfits.at(uint32_t(g_args.at(0))).push_back(g_args.at(1)); ret(1); }
    else if (g_id == 0x015459341C6A1F83ull) {
        std::vector<uint64_t>& l = w.outfits.at(uint32_t(g_args.at(0)));
        const size_t had = l.size();
        l.erase(std::remove_if(l.begin(), l.end(), [](uint64_t k) { return uint32_t(k) == uint32_t(g_args.at(1)); }), l.end());
        ret(int(l.size() < had));
    }
    else if (g_id == 0xFCB8DFE9665755DBull) ret(1);
    else if (g_id == 0x33E80177B03DA5B6ull) { if (e) e->outfit = uint32_t(g_args.at(2)); ret(int(w.outfitWorks)); }
    else if (n == "IS_POSITION_OCCUPIED") ret(int(w.occupied));
    else if (n == "HAS_ENTITY_CLEAR_LOS_TO_COORD") ret(int(w.lineOfSight));
    else if (n == "CREATE_CAMERA_WITH_PARAMS") { if (w.camWorks) w.cam = 7, ret(7); }
    else if (n == "DESTROY_CAM") { CHECK(int(g_args[0]) == w.cam); w.cam = 0; }
    else if (n == "RENDER_SCRIPT_CAMS") w.scriptCam = g_args[0] != 0;
    else if (n == "SET_CAM_COORD" || n == "SET_CAM_ROT") CHECK(int(g_args[0]) == w.cam);
    else if (n == "GET_SCREEN_COORD_FROM_WORLD_COORD") {
        // a simple camera behind the player, looking north
        const Vector3 p = argV(0);
        const float d = p.y - player().pos.y + 5;
        if (d > 0.5f) {
            *reinterpret_cast<float*>(g_args[2]) = 0.5f + (p.x - player().pos.x) / d * 0.6f;
            *reinterpret_cast<float*>(g_args[3]) = 0.45f - (p.z - player().pos.z - 1.2f) / d * 1.05f;
            ret(1);
        }
    }
    else g_unused.insert(n == "?" ? "unknown native " + std::to_string(g_id) : n);
    return g_ret;
}

// ---------------------------------------------------------------------------------------------- running it

static void frame(int ms = 33) {
    g_ticks += ULONGLONG(ms);
    const float dt = float(ms) / 1000;
    for (auto& [id, d] : w.doors) {  // 3 s from end to end; an open one nobody holds swings back
        if (d.held) { d.idle = 0; continue; }
        if (d.ratio == d.to) { if (d.to == 1 && (d.idle += dt) > 3) d.to = 0, d.idle = 0; continue; }
        d.ratio = d.to > d.ratio ? std::min(d.to, d.ratio + dt / 3) : std::max(d.to, d.ratio - dt / 3);
    }
    for (auto& [id, e] : w.ents) {
        if (e.in && w.ents.count(e.in)) { e.pos = w.ents[e.in].pos; continue; }
        if (e.type == 2) {  // a car, with whoever drives it
            e.heading += e.turning * dt, e.turned += e.turning * dt, e.turning = 0;
            Ent* d = nullptr;
            for (auto& [i, o] : w.ents) if (o.type == 1 && o.in == id && o.seat == -1) d = &o;
            if (d && d == &player()) continue;
            float want = 0;
            Vector3 to = e.pos;
            if (d && !d->dead && w.carsDrive && !e.dead) {
                const Ent* g = w.ents.count(d->goal) ? &w.ents[d->goal] : nullptr;
                switch (d->task) {
                case Do::DriveTo: to = d->dest, want = dist2(e.pos.x, e.pos.y, to.x, to.y) < d->stop ? 0 : d->pace; break;
                case Do::Wander: to = offset(e, vec(0, 50, 0)), want = d->pace; break;
                case Do::FleeCar: { const Vector3 p = player().pos; to = vec(e.pos.x * 2 - p.x, e.pos.y * 2 - p.y, e.pos.z), want = d->pace; break; }
                case Do::Heli: if (g) to = g->in && w.ents.count(g->in) ? w.ents[g->in].pos : g->pos, want = dist2(e.pos.x, e.pos.y, to.x, to.y) < 20 ? 0 : d->pace; break;
                case Do::ChaseCar: if (g) to = g->in && w.ents.count(g->in) ? w.ents[g->in].pos : g->pos, want = dist2(e.pos.x, e.pos.y, to.x, to.y) < 8 ? 0 : d->pace; break;
                default: break;
                }
            }
            if (w.truckLocked && e.model == 0x0BB9FDEFC4BDE3DBull) want = 0;
            want = std::min(want, e.most);
            e.speed += std::clamp(want - e.speed, -12 * dt, 6 * dt);
            if (!d && dist3(e.pos, player().pos) > 140) e.speed = 0;  // nothing rolls that far off
            if (!d && e.speed > 0) for (auto& [i, o] : w.ents) if (i != id && o.type == 2 && dist3(o.pos, e.pos) < 4.8f) { e.dent = o.dent = std::max(e.dent, e.speed), e.speed = o.speed = 0; break; }
            if (e.speed < 0.05f) { e.speed = 0; continue; }
            if (want > 0) {  // nothing on wheels turns on the spot
                const float to_ = std::atan2(-(to.x - e.pos.x), to.y - e.pos.y), off = std::remainder(to_ - e.heading, 2 * kPi);
                e.heading += e.speed > 15 ? std::clamp(off, -1.2f * dt, 1.2f * dt) : off;
            }
            e.pos.x -= std::sin(e.heading) * e.speed * dt, e.pos.y += std::cos(e.heading) * e.speed * dt;
            continue;
        }
        if (e.type != 1 || id == w.player || e.dead || e.frozen || e.limpUntil > g_ticks) continue;
        const Ent* to = e.task == Do::Follow && w.ents.count(e.goal) ? &w.ents[e.goal] : &player();
        const Vector3 p = to->in && w.ents.count(to->in) ? w.ents[to->in].pos : to->pos;
        const float d = std::max(0.01f, dist2(e.pos.x, e.pos.y, p.x, p.y));
        e.speed = 0;
        if (e.task == Do::Flee) e.speed = 4.5f, e.pos.x += (e.pos.x - p.x) / d * 4.5f * dt, e.pos.y += (e.pos.y - p.y) / d * 4.5f * dt;
        if (const float g = dist2(e.pos.x, e.pos.y, e.dest.x, e.dest.y); e.task == Do::Goto && g > 0.1f) e.pos.x += (e.dest.x - e.pos.x) / g * std::min(g, e.pace * dt), e.pos.y += (e.dest.y - e.pos.y) / g * std::min(g, e.pace * dt);
        if (e.task == Do::Follow && d > e.stop) e.pos.x += (p.x - e.pos.x) / d * e.pace * dt, e.pos.y += (p.y - e.pos.y) / d * e.pace * dt;
        if (e.task == Do::Enter && w.enterWorks && g_ticks > e.enterAt && w.ents.count(e.goal)) e.in = e.goal, e.task = Do::Nothing;
    }
    if (player().in && w.ents.count(player().in)) player().pos = w.ents[player().in].pos;
    g_draws.clear();
    g_blocked.clear();
    for (size_t i = 0; i < g_fibers.size(); ++i) {
        if (g_fibers[i].wake > g_ticks) continue;
        g_current = &g_fibers[i];
        SwitchToFiber(g_fibers[i].f);
    }
    g_current = nullptr;
}
static void run(double s) { for (double t = 0; t < s; t += 0.033) frame(); }
static void keyDown(int k) { g_handler(DWORD(k), 1, 0, 0, 0, 0, 0); }
static void keyUp(int k) { g_handler(DWORD(k), 1, 0, 0, 0, 1, 1); }
static void press(int k) { keyDown(k); frame(); keyUp(k); run(0.12); }

// The game's outfit requests, by the shape the plugin uses them.
static const void* fakeList(uint64_t) { return nullptr; }
static void* fakeId(void* out, uint64_t, uint32_t outfit) { memset(out, 0, 12), memcpy(out, &outfit, 4); return out; }
static void fakeRequest(void* out, const void* id, uint8_t, const void*, const void*, const void*) { memcpy(out, id, 12); }

static bool g_shots = false;
static void shot(const char* name) {
    if (!g_shots) return;
    CreateDirectoryW(L"shots", nullptr);
    FILE* f = nullptr;
    if (fopen_s(&f, (std::string("shots/") + name + ".json").c_str(), "wb") || !f) return;
    fputs("[", f);
    for (size_t i = 0; i < g_draws.size(); ++i) {
        const Draw& d = g_draws[i];
        fprintf(f, "%s[\"%c\",[", i ? ",\n" : "", d.kind);
        for (size_t k = 0; k < d.v.size(); ++k) fprintf(f, "%s%.5f", k ? "," : "", double(d.v[k]));
        std::string t;
        for (char c : d.text) { if (c == '"' || c == '\\') t += '\\'; t += c; }
        fprintf(f, "],%u,\"%s\",%d,%d]", d.c, t.c_str(), d.align, d.font);
    }
    fputs("]", f);
    fclose(f);
}
static void checkOnScreen() {
    for (const Draw& d : g_draws) {
        if (d.kind == 'l') continue;
        CHECK(d.v[0] > -0.02f && d.v[0] < 1.02f && d.v[1] > -0.02f && d.v[1] < 1.02f);
    }
}

