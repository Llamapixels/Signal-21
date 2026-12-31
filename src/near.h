// Who and what is around, and places on the road. Included once, inside the plugin's namespace; job fiber only.

enum class What { People = 1, Cars = 2 };
std::vector<Entity> around(const Vector3& p, float r, What what, int most = 60) {
    static int set = 0;
    std::vector<Entity> out;
    if (!set || !ITEMSET::IS_ITEMSET_VALID(set)) set = ITEMSET::CREATE_ITEMSET(TRUE);
    if (!set) return out;
    ITEMSET::_CLEAR_ITEMSET(set);
    ENTITY::_GET_ENTITIES_NEAR_POINT(p, r, set, int(what));
    const int n = std::min(most, ITEMSET::GET_ITEMSET_SIZE(set));
    for (int i = 0; i < n; ++i) {
        const Entity e = MISC::_GET_ENTITY_FROM_ITEM(ITEMSET::GET_INDEXED_ITEM_IN_ITEMSET(i, set));
        if (exists(e)) out.push_back(e);
    }
    ITEMSET::_CLEAR_ITEMSET(set);
    return out;
}
Ped driverOf(Vehicle v) { return VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1); }
float speedOf(Entity e) { return ENTITY::GET_ENTITY_SPEED(e); }
float mph(float v) { return v * 2.23694f; }

// A road point somewhere within R of P. It gives a different one each time.
bool someRoad(const Vector3& p, float r, Vector3* at, float* heading) {
    alignas(16) float out[4] = {};
    alignas(16) int id[4] = {};
    if (!PATHFIND::GET_RANDOM_VEHICLE_NODE(p, r, TRUE, TRUE, TRUE, Any(out), Any(id))) return false;
    if (!std::isfinite(out[0]) || !std::isfinite(out[1]) || (out[0] == 0 && out[1] == 0)) return false;
    *at = vec(out[0], out[1], out[2]);
    *heading = 0;
    Vector3 n;
    float h;
    if (roadNear(*at, &n, &h) && dist2(n.x, n.y, at->x, at->y) < 12) *at = n, *heading = h;
    return true;
}
// The road nearest P even when it isn't right beside it.
bool roadBy(const Vector3& p, float r, Vector3* at, float* heading) {
    Vector3 first;
    float firstH = 0;
    const bool any = roadNear(p, &first, &firstH) && dist2(first.x, first.y, p.x, p.y) < r;
    *at = first, *heading = firstH;
    if (any && std::fabs(first.z - p.z) < 5) return true;
    float best = any ? dist2(first.x, first.y, p.x, p.y) + 6 * std::fabs(first.z - p.z) : 1e9f;  // it's on a bridge overhead, or under one
    for (int i = 0; i < 14; ++i) {
        Vector3 n;
        float h;
        if (!someRoad(p, r, &n, &h)) continue;
        const float d = dist2(n.x, n.y, p.x, p.y) + 6 * std::fabs(n.z - p.z);
        if (d < best) best = d, *at = n, *heading = h;
    }
    return best < 1e8f;
}
// Off the road beside ROAD, whose line runs along H: a sidewalk well clear of the lanes, or else the road's edge.
Vector3 besideRoad(const Vector3& road, float h) {
    const float rx = std::cos(h), ry = std::sin(h);
    float best = 0;
    Vector3 at;
    for (float side : {0.0f, 8.0f, -8.0f, 13.0f, -13.0f}) {
        Vector3 s, n;
        float nh = h;
        if (!pavementNear(vec(road.x + rx * side, road.y + ry * side, road.z), &s)) continue;
        if (!roadNear(s, &n, &nh)) n = road, nh = h;
        const float off = std::fabs((s.x - n.x) * std::cos(nh) + (s.y - n.y) * std::sin(nh));  // from the middle of the nearest road
        if (off > best && off < 18) best = off, at = s;
        if (best >= 6) break;
    }
    if (best >= 4) return at;
    at = vec(road.x + rx * 7, road.y + ry * 7, road.z);
    float z;
    if (groundZ(at.x, at.y, road.z, &z)) at.z = z;
    return at;
}
float turn(float a) { return std::remainder(a, 2 * kPi); }
float headingTo(const Vector3& a, const Vector3& b) { return std::atan2(-(b.x - a.x), b.y - a.y); }
bool inSight(const Vector3& p) {  // could the player see something appear here?
    const float d = dist3(posOf(me()), p);
    float x, y;
    return d < 45 || (d < 170 && toScreen(vec(p.x, p.y, p.z + 1), &x, &y) && x > -0.05f && x < 1.05f && y > -0.1f && y < 1.1f);
}
// Along the road V drives on, node by node, until AHEAD metres from it: straight on where roads cross. HEADING is the way on
// from there. False when the road can't be followed that far.
bool followRoad(Vehicle v, float ahead, Vector3* at, float* heading) {
    const Vector3 from = posOf(v);
    Vector3 p = from;
    float h = headingOf(v);
    for (int i = 0, lost = 0; i < 40; ++i) {
        const Vector3 probe = vec(p.x - std::sin(h) * 22, p.y + std::cos(h) * 22, p.z);
        Vector3 n;
        float way = h;
        bool on = roadNear(probe, &n, &way) && dist2(n.x, n.y, probe.x, probe.y) < 20 && std::fabs(n.z - p.z) < 7 && dist2(n.x, n.y, p.x, p.y) > 6;
        if (on && std::cos(way - h) < 0) way += kPi;  // the other side's lane
        on = on && std::fabs(turn(way - h)) < 0.75f;
        if (!on && ++lost > 3) return false;
        if (on) p = n, h = way, lost = 0;
        else p = probe;
        if (on && dist2(p.x, p.y, from.x, from.y) >= ahead) { *at = p, *heading = h; return true; }
    }
    return false;
}
// Where a car can start its way to TO: LO to HI metres from it, out of sight, and facing it if possible.
bool startPoint(const Vector3& to, float lo, float hi, Vector3* at, float* heading) {
    float best = 1e9f;
    for (int i = 0; i < 26; ++i) {
        Vector3 n;
        float h;
        if (!someRoad(to, hi, &n, &h)) continue;
        const float d = dist2(n.x, n.y, to.x, to.y);
        if (d < lo) continue;
        const float score = std::fabs(turn(h - headingTo(n, to))) * 60 + (inSight(n) ? 1000 : 0) + std::fabs(d - lo) * 0.2f + std::fabs(n.z - to.z) * 3 +
                            (MISC::IS_POSITION_OCCUPIED(vec(n.x, n.y, n.z + 1), 2.5f, FALSE, TRUE, FALSE, FALSE, FALSE, Entity{}, FALSE) ? 500 : 0);
        if (score < best) best = score, *at = n, *heading = h;
    }
    return best < 1e8f;
}

// ---------------------------------------------------------------------------------------------- telling people what to do

void takeOver(Entity e) { ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE); }
void calm(Ped p) {  // does what it's told and nothing else
    takeOver(p);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
}
void letGoOf(Entity e) {  // the game's own again
    if (!exists(e)) return;
    alignas(16) Entity ref = e;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(Any(&ref));
}
constexpr int kReckless = 786468;  // round and past the traffic; with 0 they wait behind it (measured: 12 m/s on average against 5)
void drive(Ped p, Vehicle v, const Vector3& to, float speed, bool careful, float stop = 6) {
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(p, v, to, speed, 0, 0, careful ? 1074528293 : kReckless, stop, -1.0f);
}
// To a place with no road beside it (a beach, a pier). Allowed against the traffic (512): without that they stay on their side of
// a divided road and drive off for good (measured from four roads by the pier: 0 of 12 came without it, 4 of 4 with it).
void driveOpen(Ped p, Vehicle v, const Vector3& to, float speed) {
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(p, v, to, speed, 0, 0, kReckless | 512, 8.0f, -1.0f);
}
void brake(Ped p, Vehicle v, int ms = 600000) { TASK::TASK_VEHICLE_TEMP_ACTION(p, v, 27, ms); }
void backOut(Ped p, Vehicle v) { TASK::TASK_VEHICLE_TEMP_ACTION(p, v, 28, 1700); }  // hard, straight back
// The light bar: 0 off, 1 everything, 2 amber, 3 calm corner flashes, 4 slow. Works with nobody inside while the engine runs.
void glow(Vehicle v, int pattern, bool loud = false) {
    if (!exists(v)) return;
    if (pattern) VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, pattern && !loud);
    vh::invoke<void>(0x23E82748BCEE97B8ull, v, pattern, 0, 0);
}
bool lit(Vehicle v) { return exists(v) && VEHICLE::IS_VEHICLE_SIREN_ON(v); }
// The lights of the player's car; the sound is a thing of its own. Waits a few frames.
bool g_litByMod = false;
void setLights(Vehicle v, bool on, bool loud) {
    if (!exists(v) || lit(v) == on) { if (exists(v)) VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, on && !loud); if (!on) g_litByMod = false; return; }
    glow(v, on ? 1 : 0, loud);
    for (int i = 0; i < 8 && exists(v) && lit(v) != on; ++i) WAIT(60);
    log(fmt("lights %s: %s", on ? "on" : "off", lit(v) == on ? "done" : "didn't change"));
    g_litByMod = on && lit(v);
}
// The game lets the bar of the player's car go dark once they get out. It stays on here, calm and silent.
void keepLit(Vehicle v) {
    static double next = 0;
    static bool was = false, out = false;
    static Vehicle of;
    if (std::fabs(next - g_clock) > 2) next = 0;
    if (g_clock < next) return;
    next = g_clock + 0.4;
    if (!(v == of)) of = v, was = out = false;
    if (!exists(v) || dead(v)) { was = false; return; }
    if (vehicleOf(me()) == v) {
        if (out && was) glow(v, 1);  // back in: full lights, still no sound
        out = false, was = lit(v);
        if (!was) VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, FALSE);
    } else if (was) {
        if (!out || !lit(v)) glow(v, 3);
        out = true;
    }
}
void enter(Ped p, Vehicle v, int seat, float pace = 1.0f) { TASK::TASK_ENTER_VEHICLE(p, v, 20000, seat, pace, 1); }
void arm(Ped p, uint32_t gun, int rounds) {
    giveWeapon(p, gun);
    const Hash type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, gun);
    if (type) WEAPON::SET_PED_AMMO_BY_TYPE(p, type, rounds, 0);
    WEAPON::SET_CURRENT_PED_WEAPON(p, gun, TRUE, 0, FALSE, FALSE, 4);
}
void attack(Ped p, Ped who) {
    for (int a : {5, 7, 43}) PED::SET_PED_COMBAT_ATTRIBUTES(p, a, TRUE);
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 8, FALSE);
    TASK::TASK_COMBAT_PED(p, who, 0, 16, 6000, 0);
}
bool isPolice(Ped p) {
    const uint64_t m = modelOf(p);
    for (const Crew& c : kCrews) if (m == c.model[0] || m == c.model[1]) return true;
    return false;
}
