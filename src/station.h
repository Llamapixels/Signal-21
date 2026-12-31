// The station: signing on, the locker and the garage. Included once, inside the plugin's namespace.
// Everything that says "waits" runs on the job fiber only.

int stationNear(const Vector3& p, float* away = nullptr) {  // by its desk or its garage, whichever is closer
    int best = 0;
    float bd = 1e9f;
    for (int i = 0; i < kStationCount; ++i) {
        const Station& s = kStations[i];
        const float d = std::min(dist3(p, vec(s.x, s.y, s.z)), dist3(p, vec(s.cx, s.cy, s.cz)));
        if (d < bd) bd = d, best = i;
    }
    if (away) *away = bd;
    return best;
}
void routeToStation() {
    float d;
    const Station& s = kStations[stationNear(posOf(me()), &d)];
    setWaypoint(s.x, s.y, s.z);
    say("Route set", fmt("%s, %s away.", s.name, distText(d).c_str()));
}

std::vector<int> g_blips;
void showBlips(bool on) {
    if (on == !g_blips.empty()) return;
    for (int id : g_blips) mapMarkerRemove(id);
    g_blips.clear();
    if (!on) return;
    for (const Station& s : kStations) {
        const int id = mapMarkerAdd(vec(s.x, s.y, s.z), VH_MARKER_FRIENDLY);
        if (id <= 0) continue;
        if (s.label) mapMarkerName(id, s.label);
        g_blips.push_back(id);
    }
    log(fmt("%d stations on the map", int(g_blips.size())));
}

// ---------------------------------------------------------------------------------------------- the locker

// Gives what's chosen and missing, fills ammo up and heals. Never takes anything away. Waits.
// The game lets a person carry two handguns and two long guns, and turns down whatever has no room.
void equip(bool tell, bool service = false) {
    const Ped p = me();
    if (!p.valid()) return;
    const bool honest = getHookVersion() >= (28u << 8);  // before 0.28 ViceHook said yes to a gun that was turned down
    int given = 0;
    std::vector<const char*> left;
    for (int i = 0; i < kGunCount; ++i) {
        const Gun& g = kGuns[i];
        if (!(S.guns >> i & 1) || !unlocked(g.rank)) continue;
        const auto has = [&] { return WEAPON::HAS_PED_GOT_WEAPON(p, g.key, 0, FALSE) != 0; };
        if (!has()) {
            const bool took = giveWeapon(p, g.key) || (g.item && giveItem(p, g.key, 1));
            if (!took || !honest) {
                for (int k = 0; k < 10 && !has(); ++k) WAIT(0);
                if (me() != p) return;
                if (!has()) {
                    left.push_back(g.name);
                    log(fmt("locker: the game held back the %s", g.name));
                    continue;
                }
            }
        }
        ++given;
        if (g.ammo) {
            const Hash type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, g.key);
            if (type && WEAPON::GET_PED_AMMO_BY_TYPE(p, type) < g.ammo) WEAPON::SET_PED_AMMO_BY_TYPE(p, type, g.ammo, 0);
        }
        WAIT(0);
        if (me() != p) return;
    }
    WEAPON::SET_CURRENT_PED_WEAPON(p, kUnarmed, TRUE, 0, FALSE, FALSE, 4);  // the game puts each new one in their hand
    const int full = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    if (full > 0 && full < 100000) ENTITY::SET_ENTITY_HEALTH(p, full, Entity{}, FALSE, FALSE);
    log(fmt("locker: %d pieces, %d held back", given, int(left.size())));
    if (!left.empty() && !service) {
        std::string names;
        for (size_t i = 0; i < left.size(); ++i) names += (i == 0 ? "" : i + 1 == left.size() ? " and " : ", ") + std::string(left[i]);
        say("Locker", "The game held back the " + names + ". You can carry two handguns and two long guns: if you're full, drop one and pick Take gear.", Tone::Info, 8);
    } else if (tell) say("Locker", "Geared up. Ammo and health are full.", Tone::Good, 3);
}

// ---------------------------------------------------------------------------------------------- the garage

Vehicle g_myCar;
bool g_beenOut = false;  // the patrol car has left the station since it was taken or serviced
struct Litter { Entity e; double at; };  // things to delete: at a time, or (at < 0) once the player is far away
std::vector<Litter> g_litter;

struct Garage {
    bool open = false, take = false, leave = false, busy = false, moved = false;
    int station = 0, at = 0, livery = 0;
    Vehicle car;                     // the one on show
    int carAt = -1, carLivery = -1;  // what it is
    bool failed = false;             // the chosen one didn't load
    double changedAt = 0, openedAt = 0;
    int cam = 0;
    Vector3 spot, from;
    float heading = 0, side = 1;
    std::string note;
} G;

// Straight in front of the station's garage, or the nearest place beside it that nothing stands on.
void freeSpot(const Station& s, Entity ignore, Vector3* at, float* heading) {
    const float shift[][2] = {{0, 0}, {4, 0}, {-4, 0}, {0, 7}, {0, -7}, {8, 0}, {-8, 0}, {4, 7}, {-4, 7}};
    const float c = std::cos(s.ch), n = std::sin(s.ch);
    *heading = s.ch;
    for (const auto& o : shift) {
        Vector3 p = vec(s.cx + o[0] * c - o[1] * n, s.cy + o[0] * n + o[1] * c, s.cz);
        float z;
        if (groundZ(p.x, p.y, s.cz, &z)) {
            if (std::fabs(z - s.cz) > 1.5f && &o != &shift[0]) continue;  // a wall, a roof or a ditch
            p.z = z;
        }
        if (MISC::IS_POSITION_OCCUPIED(vec(p.x, p.y, p.z + 0.8f), 1.9f, FALSE, TRUE, FALSE, FALSE, FALSE, ignore, FALSE)) continue;
        *at = p;
        return;
    }
    *at = vec(s.cx, s.cy, s.cz);
    log("garage: every place looks taken; using the usual one");
}

std::vector<uint32_t> partsOf(Vehicle v) {
    std::vector<uint32_t> ids(512);
    const int n = getVehicleParts(v, ids.data(), int(ids.size()));
    ids.resize(size_t(std::clamp(n, 0, int(ids.size()))));
    return ids;
}
// Puts a police version on. In this game the body is a part too, and a version takes off what it doesn't list: should one
// leave the car in pieces, its own parts go back on. Waits.
bool dress(Vehicle v, uint32_t look) {
    const std::vector<uint32_t> before = partsOf(v);
    vh::invoke<void>(0x6641A3E95C5A9BCFull, v, look);  // VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH
    WAIT(500);
    if (!exists(v)) return false;
    const std::vector<uint32_t> after = partsOf(v);
    log(fmt("garage: version %08X, %d parts before, %d after", look, int(before.size()), int(after.size())));
    if (before.empty() || after.size() * 5 >= before.size() * 2) return true;
    for (uint32_t id : after) if (std::find(before.begin(), before.end(), id) == before.end()) removeVehiclePart(v, id);
    for (uint32_t id : before) addVehiclePart(v, id);
    return false;
}

// The show car becomes what is chosen. Waits.
bool showCar() {
    const int at = G.at, livery = G.livery;
    const Car& c = kCars[at];
    G.busy = true;
    if (exists(G.car) && G.carAt != at) deleteEntity(G.car), G.car = Vehicle{};
    G.carAt = -1;
    bool ok = exists(G.car);
    for (int tries = 0; !ok && tries < 2; ++tries) {
        Vehicle v;
        ok = spawnVehicle(c.model, vec(G.spot.x, G.spot.y, G.spot.z + 0.6f), G.heading, &v) && exists(v);
        if (ok) G.car = v;
        else WAIT(300);
    }
    if (ok) {
        const Vehicle v = G.car;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
        VEHICLE::SET_VEHICLE_LIGHTS(v, 2);  // on, for the show
        if (!dress(v, c.looks[livery])) log(fmt("garage: %s version %d is incomplete here", c.name, livery + 1));
        ok = exists(G.car);
    }
    G.carAt = at, G.carLivery = livery;
    G.failed = !ok;
    G.busy = false;
    if (!ok) log(fmt("garage: the %s didn't load", c.name));
    return ok;
}

void openGarage(int station) {  // waits
    if (G.open) return;
    const Ped p = me();
    if (!p.valid() || vehicleOf(p).valid()) { say("Garage", "Get out of your car first."); return; }
    const Station& s = kStations[station];
    G = Garage{};
    G.station = station;
    G.at = unlocked(kCars[S.car].rank) ? S.car : 0;
    G.livery = std::min(S.livery, looksIn(kCars[G.at]) - 1);
    g_fade = 1;
    WAIT(320);
    // the old patrol car goes back first when it's parked here
    if (exists(g_myCar) && dist3(posOf(g_myCar), vec(s.cx, s.cy, s.cz)) < 40) deleteEntity(g_myCar), g_myCar = Vehicle{};
    freeSpot(s, p, &G.spot, &G.heading);
    G.from = posOf(p);
    if (dist3(G.from, G.spot) < 6) {  // not where the car will stand
        ENTITY::SET_ENTITY_COORDS(p, vec(s.x, s.y, s.z), FALSE, FALSE, FALSE, FALSE, -1);
        G.moved = true;
    }
    ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    G.open = true;
    G.openedAt = g_clock;
    G.changedAt = -1;
    showCar();
    const Vector3 zero = vec(0, 0, 0);
    G.cam = CAM::CREATE_CAMERA_WITH_PARAMS(0x19286A9u, vec(G.spot.x, G.spot.y, G.spot.z + 2), zero, 42.0f, TRUE, 2);
    // the side of the car nothing stands in front of
    if (exists(G.car)) for (float side : {1.0f, -1.0f}) {
        G.side = side;
        const float a = G.heading + side * 0.62f;
        if (ENTITY::HAS_ENTITY_CLEAR_LOS_TO_COORD(G.car, vec(G.spot.x - std::sin(a) * 6.5f, G.spot.y + std::cos(a) * 6.5f, G.spot.z + 1.7f), TRUE, FALSE)) break;
    }
    if (G.cam > 0) {
        CAM::SET_CAM_ACTIVE(G.cam, TRUE);
        CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    } else {
        log("garage: the game gave no camera; choosing without a view");
    }
    log(fmt("garage: open at %s, spot %.1f %.1f %.1f", s.name, double(G.spot.x), double(G.spot.y), double(G.spot.z)));
    g_fade = 0;
}
void dropCamera() {
    if (G.cam <= 0) return;
    CAM::SET_CAM_ACTIVE(G.cam, FALSE);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(G.cam, FALSE);
    G.cam = 0;
}
void closeGarage() {  // nothing taken; waits
    g_fade = 1;
    WAIT(320);
    dropCamera();
    if (exists(G.car)) deleteEntity(G.car);
    const Ped p = me();
    if (p.valid()) {
        if (G.moved) ENTITY::SET_ENTITY_COORDS(p, G.from, FALSE, FALSE, FALSE, FALSE, -1);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    }
    G = Garage{};
    g_fade = 0;
}
// One press: the car on show is the player's, unlocked, running, with them at the wheel. Waits.
void takeCar() {
    G.take = false;
    const Ped p = me();
    const Car& c = kCars[G.at];
    if (!unlocked(c.rank)) return;
    if ((G.carAt != G.at || G.carLivery != G.livery || !exists(G.car)) && !showCar()) {
        G.note = "This car didn't load. Try again, or pick another.";
        sound(L"no");
        return;
    }
    const Vehicle v = G.car;
    const Vehicle old = g_myCar;
    g_fade = 1;
    WAIT(320);
    ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 1);
    VEHICLE::SET_VEHICLE_LIGHTS(v, 0);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    bool in = false;
    for (int tries = 0; tries < 4 && !in && exists(v) && me() == p; ++tries) {
        PED::SET_PED_INTO_VEHICLE(p, v, -1);
        for (int i = 0; i < 12 && !in; ++i) WAIT(50), in = vehicleOf(p) == v;
    }
    dropCamera();
    S.car = G.at, S.livery = G.livery;
    saveSettings();
    if (exists(v)) g_myCar = v, g_beenOut = false;
    if (exists(old) && !(old == v)) g_litter.push_back({old, -1});
    const std::string name = c.name;
    if (!in && G.moved && exists(p)) ENTITY::SET_ENTITY_COORDS(p, G.from, FALSE, FALSE, FALSE, FALSE, -1);
    G = Garage{};
    g_fade = 0;
    log(fmt("garage: %s taken, at the wheel: %s", name.c_str(), in ? "yes" : "no"));
    if (in) {
        sound(L"done");
        say(name, "Yours for the shift.", Tone::Good, 4);
        if (g_duty && S.autoCall && g_nextCall < 0) g_nextCall = g_clock + 12;
    } else if (exists(v)) {
        setWaypoint(posOf(v).x, posOf(v).y, posOf(v).z);
        say(name, "It's unlocked and waiting outside, marked on your map.", Tone::Info, 7);
    } else {
        say("Garage", "The car disappeared. Open the garage again.", Tone::Bad);
    }
}
void garageTick() {
    if (!G.open) return;
    if (G.leave) { closeGarage(); return; }
    if (G.take) { takeCar(); return; }
    if ((G.carAt != G.at || G.carLivery != G.livery) && g_clock - G.changedAt > 0.22 && unlocked(kCars[G.at].rank)) showCar();
}
// Every frame, from the menu fiber: slowly around the front of the car, which stands right of the panel.
void garageCamera() {
    if (G.cam <= 0) return;
    const float a = G.heading + G.side * (0.62f + 0.16f * float(std::sin((g_clock - G.openedAt) * 0.35)));
    const Vector3 at = vec(G.spot.x - std::sin(a) * 6.6f, G.spot.y + std::cos(a) * 6.6f, G.spot.z + 1.75f);
    const float back = a + kPi;                                                        // looking at the car
    const float rx = std::cos(back), ry = std::sin(back), side = 0.35f + 0.9f * menuScale(), shift = S.right ? side : -side;  // the camera's right; clear of the panel
    const Vector3 to = vec(G.spot.x + rx * shift, G.spot.y + ry * shift, G.spot.z + 0.65f);
    const float dx = to.x - at.x, dy = to.y - at.y, dz = to.z - at.z;
    const int hour = CLOCK::GET_CLOCK_HOURS();
    if (hour >= 19 || hour < 7) {  // a soft lamp on each side of the camera
        const float cx = std::cos(a), cy = std::sin(a);
        for (float s : {-3.5f, 3.5f}) GRAPHICS::DRAW_LIGHT_WITH_RANGE(vec(at.x + cx * s, at.y + cy * s, at.z + 1.6f), 255, 244, 228, 18.0f, 9000.0f);
    }
    CAM::SET_CAM_COORD(G.cam, at, FALSE);
    CAM::SET_CAM_ROT(G.cam, vec(std::atan2(dz, std::hypot(dx, dy)), 0, std::atan2(-dx, dy)), 2, FALSE);
}
void garageStep(int car, int livery) {
    if (car) G.at = (G.at + car + kCarCount) % kCarCount, G.livery = 0;
    if (livery) G.livery = (G.livery + livery + looksIn(kCars[G.at])) % looksIn(kCars[G.at]);
    G.changedAt = g_clock;
    G.failed = false;
    G.note.clear();
    sound(L"tick", 0.6f);
}

void serviceCar() {  // waits
    const Vehicle v = vehicleOf(me());
    if (!exists(v)) return;
    g_beenOut = false;
    VEHICLE::SET_VEHICLE_FIXED(v);
    VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0);
    equip(false, true);
    sound(L"done");
    say("Garage", "Car repaired and washed. Ammo and health are full.", Tone::Good, 4);
}

void cleanLitter() {
    const Vector3 here = posOf(me());
    float away;
    if (exists(g_myCar) && (stationNear(posOf(g_myCar), &away), away > 40)) g_beenOut = true;
    for (size_t i = g_litter.size(); i-- > 0;) {
        const Litter l = g_litter[i];
        const bool gone = !exists(l.e);
        const bool due = !gone && (l.at >= 0 ? g_clock >= l.at : dist3(posOf(l.e), here) > 90);
        if (due) deleteEntity(l.e);
        if (gone || due) g_litter.erase(g_litter.begin() + std::ptrdiff_t(i));
    }
}
