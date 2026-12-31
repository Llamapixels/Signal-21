// What the uniform means to the world around: officers stay calm, the police forget what they had on the player, police
// gates open and parked police cars aren't locked. Included once, inside the plugin's namespace; job fiber only.

constexpr uint32_t kCopGroup = 0xA49E591C;  // "COP": the group all of the game's officers are in, whatever their department

// On duty or in uniform. Somebody the police are after is no colleague, unless they're on duty.
bool badge() {
    const Ped p = me();
    if (!p.valid()) return false;
    if (g_duty) return true;
    const Lead& l = leadNow();
    return l.worn && l.ped == p && PLAYER::GET_PLAYER_WANTED_LEVEL(p) == 0;
}

struct Badge {
    double nextFast = 0, nextSlow = 0;
    bool was = false;
    Vehicle in;          // the car they sit in, and since when
    double since = 0;
    int keys = 0;        // how often its engine was started for them
} g_badge;

// ---------------------------------------------------------------------------------------------- officers around

// The game's officers attack anyone who stands next to them for some 18 seconds or has a gun out, without any stars. None
// of the game's "police ignore the player" switches changes that (measured, 12 of them); telling the officers does.
struct Calmed { Ped ped; bool helping = false; double at = -10; };
std::vector<Calmed> g_calmed;
bool isCop(Entity e) { return uint32_t(PED::GET_PED_RELATIONSHIP_GROUP_HASH(e)) == kCopGroup; }

void releaseOfficers(bool all) {
    const Vector3 here = posOf(me());
    for (size_t i = 0; i < g_calmed.size();) {
        const Ped o = g_calmed[i].ped;
        const bool there = exists(o);
        if (there && !all && dist3(posOf(o), here) < 90) { ++i; continue; }
        if (there && !ENTITY::IS_ENTITY_A_MISSION_ENTITY(o)) PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(o, FALSE);
        g_calmed.erase(g_calmed.begin() + long(i));
    }
}
void calmOfficers() {
    const Ped p = me();
    for (const Entity e : around(posOf(p), 45, What::People, 64)) {
        if (e == p || !isCop(e) || isDown(e) || ENTITY::IS_ENTITY_A_MISSION_ENTITY(e)) continue;  // ours, or the story's
        bool known = false;
        for (const Calmed& c : g_calmed) known = known || c.ped == e;
        if (!known) {
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(e, TRUE);
            g_calmed.push_back({e});
        }
        if (PED::IS_PED_IN_COMBAT(e, p)) {
            TASK::CLEAR_PED_TASKS(e, TRUE, FALSE);
            log("badge: an officer went at the player; told to stop");
        }
    }
}
// They no longer see a fight for themselves, so they are sent into one: whoever shoots at the player has them to deal with too.
void officersHelp() {
    const bool fight = g_call && g_call->phase == Phase::Fighting && exists(g_call->ped) && !isDown(g_call->ped) && (g_call->kind->armed || personOf(g_call->ped).gun == 2);
    for (Calmed& c : g_calmed) {
        if (!exists(c.ped) || isDown(c.ped)) continue;
        if (!fight) {
            if (c.helping) c.helping = false, TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE);
            continue;
        }
        if (g_clock - c.at < 8 || vehicleOf(c.ped).valid() || dist3(posOf(c.ped), posOf(g_call->ped)) > 45) continue;
        if (!c.helping) log("badge: an officer nearby joins the fight");
        c.helping = true, c.at = g_clock;
        TASK::TASK_COMBAT_PED(c.ped, g_call->ped, 0, 16, 6000, 0);
    }
}

// ---------------------------------------------------------------------------------------------- heat

// Taking the stars away leaves the record of what happened; with it the police stay interested. Each department has its own.
// Some records stay whatever is done (seen in the Keys, 2026-12-30): those are tried again now and then, not twice a second.
struct { uint32_t department = 0; double again = 0; } g_stays;
void wipeHeat(bool always) {
    const Ped p = me();
    if (!p.valid()) return;
    const uint32_t department = vh::invoke<uint32_t>(0x9AB9EA8A6F0865ECull, p);  // LAW::_GET_LAW_FACTION_OF_PED: the one in charge here
    if (!department) return;
    const bool record = vh::invoke<BOOL>(0x723168B594433AC4ull, p, department, FALSE) != 0;  // _HAS_ENTITY_CRIMES_FOR_FACTION
    if (!record) g_stays = {};
    if (!record && !always) return;
    const bool stays = record && g_stays.department == department;
    if (stays && !always && g_clock < g_stays.again) return;
    vh::invoke<void>(0x18C604751D80CE34ull, p, department, TRUE);  // _ABSOLVE_PED_FROM_WITNESSES
    if (record && !stays) log(fmt("badge: record at %08X wiped", department));
    if (record) g_stays = {department, g_clock + (stays ? 10 : 0.4)};
}

// ---------------------------------------------------------------------------------------------- gates

// The gates of the stations and their impound lots: the ids the game knows them by, and where they hang.
struct Gate { uint64_t id; float x, y, z; };
const Gate kGates[] = {
    {0x1FAFE6426C2F8628ull, -1253.11f, -1362.88f, 1.30f}, {0xFF93503F6B9E6A6Bull, -1256.01f, -1368.23f, 1.25f},  // Vice City: the lot
    {0xC4A2C9E01F2AA204ull, -1257.67f, -1380.22f, 1.36f}, {0xACF6BA498D98C8ADull, -1240.83f, -1359.41f, 1.63f},  // its garage, and the street
    {0x4C336325FADB4305ull, 1417.65f, 2579.66f, 1.98f}, {0x242B549C0CDB2721ull, 1413.00f, 2583.56f, 1.93f},      // Vice Beach
    {0x5BE78D7EC2F8CE27ull, 1388.36f, 2553.65f, 1.82f}, {0xAEBB744614B9FE9Bull, 1393.01f, 2549.75f, 1.83f},
    {0x7370FBF57537AE04ull, 1346.15f, 2576.19f, 1.60f}, {0x39B11D3B3CDF3964ull, 1349.01f, 2581.71f, 1.51f},
    {0xB213B5B36767C91Aull, 1344.13f, 2570.50f, 1.63f},
    {0xC2507A7B4087AE58ull, -2621.84f, -3541.97f, 8.12f}, {0xEE7A5E1D351C82CCull, -2693.72f, -3511.62f, 6.80f},  // Hamlet
    {0xE9ED5E30D6A454D7ull, -2682.29f, -3563.98f, 7.05f}, {0x7644E256751F4FA6ull, -2652.73f, -3565.09f, 7.78f},
    {0xC37DD5FF71A6250Full, -2675.15f, -3543.19f, 8.22f}, {0xECD35DDD398A09C3ull, -2647.08f, -3586.58f, 7.68f},
    {0x0DBA617EC4995EC5ull, -2668.72f, -3587.67f, 7.42f}, {0xB93C099F38D20880ull, -2749.06f, -3577.18f, 5.86f},
    {0xB1509E556CAD87E5ull, -2683.65f, -3620.74f, 7.65f},
    {0xB4689C415F57846Dull, -2756.52f, -6217.87f, 2.46f},                                                        // Key Lento
    {0x4370FCC49EB6B71Cull, -6284.13f, -6843.20f, 3.28f},                                                        // Coast Guard
    {0x9C505A6DBABE3322ull, -7027.00f, 227.11f, 8.56f}, {0xCC9C1D9235CD7BAAull, -7026.59f, 251.81f, 9.49f},      // Capri
    {0x78CE50CA38D14274ull, -7028.20f, 245.93f, 9.44f},
    {0xB8EB912FB9C11902ull, -6249.37f, 3167.90f, 4.92f}, {0x75C7F470D6E47B43ull, -6243.30f, 3168.02f, 4.91f},    // Port Gellhorn
    {0xCC6E5864C2111D76ull, -2892.56f, 4297.23f, 22.63f},                                                        // Ambrosia
    {0xC06FD1EF7B70808Aull, 148.97f, 4096.21f, 3.32f}, {0xDDB713FCB35A46AAull, 143.16f, 4094.43f, 3.32f},        // Leonard County
    {0x317F6DD03E108D72ull, -2510.10f, 7935.23f, 24.17f}, {0x454C297D0BFDA00Aull, -2503.44f, 7935.46f, 24.17f},  // Highway Patrol
    {0xF097C7D640BB99FCull, -2556.15f, 7928.43f, 24.12f}, {0xE9879FC5620C230Eull, -2550.07f, 7928.43f, 24.12f},
};
constexpr int kGateCount = int(std::size(kGates));
struct GateState {
    bool open = false, held = false, wasLocked = true;
    double at = -10, tried = -10;  // told to open: first, and last
    float seen = 0;                // how far open it was then
    Vector3 from;                  // the player's side of it
} g_gates[kGateCount];

// The game's scripts open a door the same way: unlock it, say how far, keep it there (seen in its own calls). Kept too
// soon it stays shut, and without that it swings back by itself (measured), so it's held once it stands open.
void gateFlags(uint64_t id, int which, int value) { vh::invoke<void>(0x395269F19E3F424Eull, id, TRUE, which, value, 0); }
constexpr int kDoorLocked = 1, kDoorHeld = 0x100000;
float gateRatio(int i) { return std::fabs(vh::invoke<float>(0x568293CB26F4DBBCull, kGates[i].id)); }  // sliding ones count below zero
void pushGate(int i) {
    GateState& s = g_gates[i];
    s.tried = g_clock, s.seen = gateRatio(i);
    vh::invoke<void>(0x3A20BEF482A4EB87ull, kGates[i].id, 1.0f, FALSE, s.from, 2);  // away from the player, at its own speed
}
void openGate(int i) {
    const Gate& g = kGates[i];
    GateState& s = g_gates[i];
    if (s.open || vh::invoke<BOOL>(0xDD4AA653EA2F8271ull, g.id)) return;  // _IS_BROKEN_DOOR: somebody drove through it
    s.wasLocked = vh::invoke<BOOL>(0x3ADEA79DDF95AD81ull, g.id) != 0;
    s.open = true, s.held = false, s.at = g_clock, s.from = posOf(me());
    gateFlags(g.id, kDoorLocked, 0);
    pushGate(i);
}
void mindGate(int i) {  // an open one: hold it once it's there, tell it again when nothing happened
    GateState& s = g_gates[i];
    if (s.held) return;
    const float r = gateRatio(i);
    if (r > 0.98f) gateFlags(kGates[i].id, kDoorHeld, kDoorHeld), s.held = true;
    else if (g_clock - s.tried > 1.2) {
        if (r < s.seen + 0.03f) pushGate(i);  // too far away at first, and not really there yet
        else s.tried = g_clock, s.seen = r;
    }
}
void shutGate(int i) {
    const Gate& g = kGates[i];
    GateState& s = g_gates[i];
    if (!s.open) return;
    s.open = false;
    gateFlags(g.id, kDoorHeld, 0);
    vh::invoke<void>(0xD86113579EC79365ull, g.id, 0.0f, FALSE, 2);
    if (s.wasLocked) gateFlags(g.id, kDoorLocked, kDoorLocked);
}
void shutGates() { for (int i = 0; i < kGateCount; ++i) shutGate(i); }
void updateGates() {
    const Ped p = me();
    const Vehicle v = vehicleOf(p);
    const Vector3 here = posOf(p);
    const float speed = v.valid() ? speedOf(v) : 0;
    const Vector3 f = v.valid() ? ENTITY::GET_ENTITY_FORWARD_VECTOR(v) : Vector3{};
    for (int i = 0; i < kGateCount; ++i) {
        const Gate& g = kGates[i];
        const float dx = g.x - here.x, dy = g.y - here.y, d = std::hypot(dx, dy);
        if (g_gates[i].open) {
            if (d > (v.valid() ? 34 : 16) && g_clock - g_gates[i].at > 5) shutGate(i);
            else mindGate(i);
            continue;
        }
        if (d > 60 || std::fabs(g.z - here.z) > 8) continue;
        // They take up to 4 s, so sooner at speed. Only for who heads for them: some stand right by a street.
        const bool wants = v.valid() ? d < 9 || (d < std::min(55.0f, 20 + speed * 2.2f) && (f.x * dx + f.y * dy) / d > 0.55f) : d < 7;
        if (!wants) continue;
        openGate(i);
        for (int j = 0; j < kGateCount; ++j) if (j != i && dist3(vec(g.x, g.y, g.z), vec(kGates[j].x, kGates[j].y, kGates[j].z)) < 7) openGate(j);  // its other wing
        log(fmt("badge: gate %d opens, %.0f m away", i, double(d)));
    }
}

// ---------------------------------------------------------------------------------------------- police cars

bool policeCar(Entity v) { return vh::invoke<BOOL>(0x1A222320871FDED3ull, v) != 0; }  // VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE
void updateCars() {
    const Ped p = me();
    const Vehicle in = vehicleOf(p);
    if (!in.valid()) {
        for (const Entity e : around(posOf(p), 9, What::Cars, 16))
            if (policeCar(e) && VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(e) != 1) VEHICLE::SET_VEHICLE_DOORS_LOCKED(e, 1), log("badge: a police car is unlocked");
        g_badge.in = Vehicle{};
        // They have the keys. The game would have them hot-wire it unless the engine runs by the time they sit.
        const Vehicle to{PED::GET_VEHICLE_PED_IS_ENTERING(p, FALSE)};
        if (exists(to) && policeCar(to) && PED::GET_SEAT_PED_IS_TRYING_TO_ENTER(p) == -1 && !driverOf(to).valid()) VEHICLE::SET_VEHICLE_ENGINE_ON(to, TRUE, TRUE, FALSE);
        return;
    }
    // On duty any police car will do: the one the player drives is their patrol car.
    if (!(in == g_badge.in)) g_badge.in = in, g_badge.since = g_clock, g_badge.keys = 0;
    // The same for one they were put in.
    if (g_badge.keys < 3 && g_clock - g_badge.since > 0.2 + 0.6 * g_badge.keys && driverOf(in) == p && policeCar(in)) ++g_badge.keys, VEHICLE::SET_VEHICLE_ENGINE_ON(in, TRUE, TRUE, FALSE);
    if (!g_duty || g_clock - g_badge.since < 3 || in == g_myCar || G.open || !(driverOf(in) == p) || (g_call && (g_call->wheels == in || g_call->car == in)) || !policeCar(in)) return;
    if (exists(g_myCar)) g_litter.push_back({g_myCar, -1});
    takeOver(in);
    g_myCar = in, g_beenOut = true;
    log("badge: the player took another police car");
    say("Patrol car", "This one is yours for the shift.", Tone::Good, 4);
}

void updateBadge() {
    const bool on = badge();
    if (!on) {
        if (g_badge.was) releaseOfficers(true), shutGates();
        g_badge.was = false;
        return;
    }
    g_badge.was = true;
    if (g_clock >= g_badge.nextFast) {
        g_badge.nextFast = g_clock + 0.25;
        if (S.access) updateGates();
        else shutGates();
        officersHelp();
    }
    if (g_clock >= g_badge.nextSlow) {
        g_badge.nextSlow = g_clock + 0.5;
        if (S.protect) calmOfficers(), releaseOfficers(false);
        else releaseOfficers(true);
        if (S.access) updateCars();
        if (g_duty && S.protect) wipeHeat(false);
    }
}
void dropBadge() { releaseOfficers(true), shutGates(); }  // right before a reload
