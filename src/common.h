// Small helpers, the game's functions this plugin uses, and the settings file. Included once, inside the plugin's namespace.
// Much of it is the EMS mod's.

std::wstring g_dir, g_ini;

int iniInt(const wchar_t* sec, const wchar_t* key, int def, int lo, int hi) {
    const int v = int(GetPrivateProfileIntW(sec, key, def, g_ini.c_str()));
    return v < lo || v > hi ? def : v;
}
long long iniLong(const wchar_t* sec, const wchar_t* key) {
    wchar_t b[32] = {};
    GetPrivateProfileStringW(sec, key, L"0", b, 32, g_ini.c_str());
    return std::max(0ll, _wtoi64(b));
}
void iniSet(const wchar_t* sec, const wchar_t* key, long long v) {
    WritePrivateProfileStringW(sec, key, std::to_wstring(v).c_str(), g_ini.c_str());
}

struct KeyName { const char* name; int vk; };
const KeyName kKeyNames[] = {
    {"NONE", 0}, {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"DELETE", VK_DELETE},
    {"INSERT", VK_INSERT}, {"MULTIPLY", VK_MULTIPLY}, {"DIVIDE", VK_DIVIDE}, {"ADD", VK_ADD}, {"SUBTRACT", VK_SUBTRACT},
    {"DECIMAL", VK_DECIMAL},
};

// A key by name (F7, K, 5, NUMPAD5, HOME ...); def when the text names no key.
int keyByName(std::string s, int def) {
    for (char& c : s) c = char(toupper(static_cast<unsigned char>(c)));
    if (s.size() == 1 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= '0' && s[0] <= '9'))) return s[0];
    if (s.size() >= 2 && s[0] == 'F') {
        const int n = atoi(s.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
    }
    if (s.size() == 7 && s.compare(0, 6, "NUMPAD") == 0 && isdigit(static_cast<unsigned char>(s[6]))) return VK_NUMPAD0 + s[6] - '0';
    for (const KeyName& k : kKeyNames) if (s == k.name) return k.vk;
    return def;
}
std::string keyLabel(int vk) {
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "NUMPAD" + std::to_string(vk - VK_NUMPAD0);
    for (const KeyName& k : kKeyNames) if (vk == k.vk) return k.name;
    return std::string(1, char(vk));
}
int iniKey(const wchar_t* name, int def) {
    wchar_t w[32] = {};
    GetPrivateProfileStringW(L"keys", name, L"", w, 32, g_ini.c_str());
    std::string s;
    for (const wchar_t* p = w; *p; ++p) if (*p != L' ') s += char(*p < 128 ? *p : '?');
    return s.empty() ? def : keyByName(s, def);
}

// ---------------------------------------------------------------------------------------------- small helpers

std::string fmt(const char* f, ...) {
    char b[512];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
void log(const std::string& s) { logLine(("Signal21: " + s).c_str()); }

std::mt19937& rng() {
    static std::mt19937 r{std::random_device{}()};
    return r;
}
int randomInt(int n) { return std::uniform_int_distribution<int>(0, n - 1)(rng()); }
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
float dist2(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
float dist3(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
Vector3 vec(float x, float y, float z) {
    Vector3 v;
    v.x = x, v.y = y, v.z = z;
    return v;
}
std::string money(long long n) {
    std::string d = std::to_string(n);
    for (int i = int(d.size()) - 3; i > 0; i -= 3) d.insert(size_t(i), ",");
    return "$" + d;
}
std::string distText(float m) {
    const float mi = m / 1609.34f;
    return mi < 0.1f ? fmt("%d ft", int(m * 3.281f / 10 + 0.5f) * 10) : fmt("%.1f mi", mi);
}

// ---------------------------------------------------------------------------------------------- natives

Ped me() { return PLAYER::PLAYER_PED_ID(); }
std::string idOf(Entity e) { return fmt("%llx:%llx", (unsigned long long)e.a, (unsigned long long)e.b); }  // as ViceHook's test channel takes it
bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
bool dead(Entity e) { return ENTITY::IS_ENTITY_DEAD(e) != 0; }
Vector3 posOf(Entity e) { return ENTITY::GET_ENTITY_COORDS(e, TRUE); }
Vector3 offsetOf(Entity e, float x, float y, float z) { return ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, vec(x, y, z)); }
Vehicle vehicleOf(Ped p) { return PED::GET_VEHICLE_PED_IS_USING(p, FALSE); }
uint64_t modelOf(Entity e) { return vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e); }  // the whole 64-bit key

void deleteEntity(Entity e) {
    if (!exists(e)) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    alignas(16) Entity ref = e;
    ENTITY::DELETE_ENTITY(Any(&ref));
}

// The nearest road node: its position and heading (radians).
bool roadNear(const Vector3& p, Vector3* at, float* heading) {
    alignas(16) float out[4] = {};
    alignas(16) float dir[4] = {};
    if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(p, Any(out), Any(dir), 1, 3.0f, FALSE)) return false;
    if (!std::isfinite(out[0]) || !std::isfinite(out[1]) || std::fabs(out[0]) > 1e6f || std::fabs(out[1]) > 1e6f) return false;
    float h = std::isfinite(dir[0]) && std::fabs(dir[0]) < 1e4f ? dir[0] : 0;
    if (std::fabs(h) > 2 * kPi + 0.01f) h *= kPi / 180;
    *at = vec(out[0], out[1], out[2]);
    *heading = h;
    return true;
}
bool groundZ(float x, float y, float z, float* out) {
    alignas(16) float gz[4] = {};
    alignas(16) float normal[4] = {};
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(vec(x, y, z + 1.5f), Any(gz), Any(normal))) return false;
    if (!std::isfinite(gz[0]) || std::fabs(gz[0] - z) > 12) return false;
    *out = gz[0];
    return true;
}
// The ground at a place whose height is only a guess: close by first, then from further up. False when none is loaded there.
bool findGround(float x, float y, float z, float* out) {
    for (float up : {1.5f, 6.0f, 20.0f, 60.0f}) {
        alignas(16) float gz[4] = {}, normal[4] = {};
        if (MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(vec(x, y, z + up), Any(gz), Any(normal)) && std::isfinite(gz[0]) && std::fabs(gz[0] - z) < 120 && gz[0] != 0) {
            *out = gz[0];
            return true;
        }
    }
    return false;
}
// The nearest pavement to a road point, when the game knows one close by.
bool pavementNear(const Vector3& p, Vector3* at) {
    alignas(16) float out[4] = {};
    if (!PATHFIND::GET_SAFE_COORD_FOR_PED(p, TRUE, Any(out), 0)) return false;
    if (!std::isfinite(out[0]) || !std::isfinite(out[1]) || !std::isfinite(out[2])) return false;
    if (dist2(out[0], out[1], p.x, p.y) > 25 || std::fabs(out[2] - p.z) > 5) return false;
    *at = vec(out[0], out[1], out[2]);
    return true;
}

struct Waypoint { bool set = false; float x = 0, y = 0, z = 0; } g_way;
void setWaypoint(float x, float y, float z) {
    vh::invoke<void>(0x43D5F41AED047FF0ull, x, y, z, 0);  // HUD::_SET_NEW_WAYPOINT_AT_COORD: three numbers and a flag
    g_way = {true, x, y, z};
}
void clearWaypoint() {
    if (!g_way.set) return;
    g_way.set = false;
    if (!HUD::IS_WAYPOINT_ACTIVE()) return;
    const Vector3 w = MAP::_GET_WAYPOINT_COORDS();
    const bool known = std::isfinite(w.x) && std::isfinite(w.y) && (w.x != 0 || w.y != 0);
    if (!known || dist2(w.x, w.y, g_way.x, g_way.y) < 30) HUD::SET_WAYPOINT_OFF();  // leave one the player set alone
}

// Which way something faces: a flat unit vector, and radians (0 is north, as the game's spawners take it).
Vector3 facing(Entity e) {
    Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
    const float l = std::hypot(f.x, f.y);
    return std::isfinite(l) && l > 0.01f ? vec(f.x / l, f.y / l, 0) : vec(0, 1, 0);
}
float headingOf(Entity e) { const Vector3 f = facing(e); return std::atan2(-f.x, f.y); }
void face(Entity e, float radians) {
    const float h = std::fmod(radians, 2 * kPi);  // SET_ENTITY_HEADING takes radians here and ignores big numbers (measured 2026-12-29)
    ENTITY::SET_ENTITY_HEADING(e, h < 0 ? h + 2 * kPi : h);
}
bool toScreen(const Vector3& p, float* x, float* y) {
    alignas(16) float sx[4] = {}, sy[4] = {};
    if (!GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(p, Any(sx), Any(sy))) return false;
    *x = sx[0], *y = sy[0];
    return std::isfinite(*x) && std::isfinite(*y) && *x > -0.5f && *x < 1.5f && *y > -0.5f && *y < 1.5f;
}
bool inView(float x, float y) { return x > 0 && x < 1 && y > 0 && y < 1; }
