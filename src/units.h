// Other units: they start out of sight on a real road, drive to the player, do their job on foot and drive off again.
// Included once, inside the plugin's namespace; job fiber only.

enum class Leg { Coming, Work, Leaving };
const char* const kJobNames[] = {"Transport", "Backup", "Ambulance", "Impound", "Air unit", "Roadblock", "SWAT", "K-9 unit"};
struct Unit {
    Job job = Job::Backup;
    Leg leg = Leg::Coming;
    Vehicle car;
    std::vector<Ped> crew;    // the driver first
    std::vector<double> told; // when each last got an order
    Vector3 to, goal;         // where they are needed, and the road by it
    Entity subject;           // the prisoner, the patient or the car
    double born = 0, since = 0, orderAt = -10, bestAt = 0;
    float best = 1e9f, away = 1e9f, nearest = 1e9f;
    int step = 0, moved = 0, marker = 0, nudges = 0;
    double slowAt = -1;
    bool lights = false, chasing = false;
    Object strip;             // a roadblock's spikes, across the road on the side the suspect comes from
    Vector3 stripAt, dir;     // and the way they drive
    float along = -1e9f;      // where their car was, seen from the spikes
    int glows = -1;      // the pattern its light bar shows
    double glowAt = -10;
    bool popped = false, second = false, settled = false, faced = false;
    uint32_t gun = kPistol;
    Ped dog;
    double dogTold = -10, bitAt = -10, sniffAt = -1;
    bool scent = false;
    int bites = 0, lap = 0;
    double lapAt = -1;
    int start = 0;
    bool open = false;  // no road where the player is: from the nearest one across to them
    bool rolled = false;  // the SWAT truck got going, or it was swapped
    Vector3 from;         // where it started
};
std::vector<Unit> g_units;
bool partnerNear(const Vector3& p, float r);  // in partner.h
constexpr uint64_t kAmbulance = 0x3B0670BEA7102573ull;
constexpr uint32_t kAmbulanceLook = 0x7F996E99u;
constexpr Hash kTendScenario = Hash(0x0E726ECFu);  // kneeling by someone on the ground, from the EMS mod
const uint64_t kMedics[2] = {0x903978ED51A7B94Aull, 0x6134999300302880ull};
constexpr uint64_t kSwatTruck = 0x0BB9FDEFC4BDE3DBull;  // "SWAT, Special Response Team" on its sides with this look
constexpr uint32_t kSwatLook = 0x0948AC66u, kRifle = 0x298D4E30u;
const uint64_t kSwatTeam[] = {0xE30935864A8FDB5Aull, 0xF3DE794C9BFD8990ull, 0x805B0BB8D215893Full};
const uint64_t kDogs[] = {0x9358E3A84ADD3C63ull, 0x1CFE14F55D98CE23ull};  // a Belgian Malinois and a German shepherd
bool onFootJob(Job j) { return j == Job::Backup || j == Job::Swat || j == Job::Dog; }  // officers who get out and help

bool unitComing(Job job) {
    for (const Unit& u : g_units) if (u.job == job && u.leg != Leg::Leaving) return true;
    return false;
}
bool unitNear(const Vector3& p, float r) {
    if (partnerNear(p, r)) return true;
    for (const Unit& u : g_units) {
        if (!onFootJob(u.job) || u.leg == Leg::Leaving) continue;
        if (exists(u.car) && dist3(posOf(u.car), p) < r) return true;
        for (const Ped o : u.crew) if (exists(o) && !isDown(o) && dist3(posOf(o), p) < r) return true;
    }
    return false;
}
bool airOver(const Vector3& p) {
    for (const Unit& u : g_units) if (u.job == Job::Air && u.leg != Leg::Leaving && exists(u.car)) {
        const Vector3 at = posOf(u.car);
        if (dist2(at.x, at.y, p.x, p.y) < 170) return true;
    }
    return false;
}
bool swatHere() {
    for (const Unit& u : g_units) if (u.job == Job::Swat && u.leg == Leg::Work) return true;
    return false;
}
float swatFrom(const Vector3& at) {  // how far the nearest of the team is
    float best = 1000;
    for (const Unit& u : g_units) if (u.job == Job::Swat && u.leg == Leg::Work)
        for (const Ped o : u.crew) if (exists(o) && !isDown(o)) best = std::min(best, dist3(posOf(o), at));
    return best;
}
bool dogHere() {
    for (const Unit& u : g_units) if (u.job == Job::Dog && u.leg == Leg::Work && exists(u.dog)) return true;
    return false;
}
void policeCars(std::vector<Vehicle>* out) {
    for (const Unit& u : g_units) if (u.leg == Leg::Coming && u.chasing && exists(u.car)) out->push_back(u.car);
}
Ped unitDriver(const Unit& u) { return u.crew.empty() ? Ped{} : u.crew[0]; }

bool sendUnit(Job job, const Vector3& to, Entity subject) {  // waits
    int same = 0;
    for (const Unit& u : g_units) same += u.job == job && u.leg != Leg::Leaving;
    if (same >= (job == Job::Backup ? 3 : 1)) { say(kJobNames[int(job)], "Already on the way.", Tone::Info, 3); return true; }
    Unit u;
    u.job = job, u.to = to, u.subject = subject;
    u.lights = job == Job::Medics || onFootJob(job);
    Vector3 at;
    float h;
    float gh;
    if (!roadBy(to, 90, &u.goal, &gh)) {  // a beach, a pier, a big parking lot
        if (!roadBy(to, 330, &u.goal, &gh)) { log("unit: no road near the player"); return false; }
        u.open = true, u.goal = to;
    }
    if (!startPoint(to, 120, 270, &at, &h)) { log("unit: nowhere to start from"); return false; }
    const bool medics = job == Job::Medics, swat = job == Job::Swat;
    const int which = job == Job::Dog ? 2 + randomInt(2) : randomInt(4);  // the dog rides in an SUV
    const uint64_t model = medics ? kAmbulance : swat ? kSwatTruck : kCars[which].model;
    if (!spawnVehicle(model, vec(at.x, at.y, at.z + 0.5f), h, &u.car) || !exists(u.car)) { log("unit: the car didn't load"); return false; }
    takeOver(u.car);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(u.car, FALSE, 0, FALSE);
    dress(u.car, medics ? kAmbulanceLook : swat ? kSwatLook : kCars[which].looks[randomInt(looksIn(kCars[which]))]);
    const uint64_t* uniform = medics ? kMedics : kCrews[g_stationCrew].model;
    if (swat) VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(u.car, TRUE);  // its engine only starts with a key, and this counts as one
    const int people = job == Job::Transport || job == Job::Dog ? 1 : swat ? 4 : 2;
    if (swat) u.gun = kRifle;
    for (int i = 0; i < people; ++i) {
        const int sex = randomInt(2);
        Ped p;
        if (!spawnPed(swat ? kSwatTeam[i % 3] : uniform[sex] ? uniform[sex] : uniform[1 - sex], vec(at.x, at.y, at.z + 2 + 2 * float(i)), h, &p) || !exists(p)) continue;
        calm(p);
        PED::SET_PED_INTO_VEHICLE(p, u.car, int(u.crew.size()) - 1);
        PED::SET_DRIVER_ABILITY(p, 1.0f);
        u.crew.push_back(p), u.told.push_back(-10);
    }
    if (u.crew.empty()) { deleteEntity(u.car); log("unit: nobody to drive it"); return false; }
    VEHICLE::SET_VEHICLE_ENGINE_ON(u.car, TRUE, TRUE, FALSE);
    u.born = u.since = u.bestAt = g_clock, u.from = at;
    u.marker = mapMarkerAddForEntity(u.car, VH_MARKER_FRIENDLY);
    u.away = dist3(at, to);
    log(fmt("unit: %s on the way, %.0f m", kJobNames[int(job)], double(u.away)));
    log("made: unit car " + idOf(u.car));
    g_units.push_back(std::move(u));
    return true;
}
// The game keeps the SWAT truck's engine locked in parts of the city, and nothing a plugin can set changes that: then the
// team changes over to an SUV on the spot. Waits.
bool swatTruck(const Unit& u) { return u.job == Job::Swat && !u.rolled; }
void swapTruck(Unit& u) {
    const Vector3 at = posOf(u.car);
    const float h = headingOf(u.car);
    const Vehicle old = u.car;
    Vehicle v;
    const Car& suv = kCars[3];
    if (!spawnVehicle(suv.model, vec(at.x, at.y, at.z + 40), h, &v) || !exists(v)) { log("unit: the SUV didn't load"); return; }
    takeOver(v);
    dress(v, suv.looks[0]);
    for (size_t i = 0; i < u.crew.size(); ++i) if (exists(u.crew[i])) PED::SET_PED_INTO_VEHICLE(u.crew[i], v, int(i) - 1);
    if (u.marker) mapMarkerRemove(u.marker);
    if (exists(old)) deleteEntity(old);
    ENTITY::SET_ENTITY_COORDS(v, at, FALSE, FALSE, FALSE, FALSE, -1);
    face(v, h);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    u.car = v, u.orderAt = -10, u.slowAt = -1, u.glows = -1, u.bestAt = g_clock;
    u.marker = mapMarkerAddForEntity(v, VH_MARKER_FRIENDLY);
    log("unit: the SWAT truck won't start, they take an SUV");
    log("made: unit car " + idOf(v));
}
void dismiss(Unit& u) {  // off they go
    if (u.leg == Leg::Leaving) return;
    u.leg = Leg::Leaving, u.since = g_clock, u.step = 0;
    if (u.marker) mapMarkerRemove(u.marker), u.marker = 0;
    if (exists(u.strip)) deleteEntity(u.strip);
    if (exists(u.dog) && exists(unitDriver(u))) TASK::TASK_GO_TO_ENTITY(u.dog, unitDriver(u), -1, 1.0f, 2.5f);
    log(fmt("unit: %s leaves", kJobNames[int(u.job)]));
}
void putAway(Unit& u) {
    if (exists(u.strip)) deleteEntity(u.strip);
    if (u.marker) mapMarkerRemove(u.marker), u.marker = 0;
    for (const Ped p : u.crew) if (exists(p)) g_litter.push_back({p, -1});
    if (exists(u.dog)) g_litter.push_back({u.dog, -1});
    if (exists(u.car)) g_litter.push_back({u.car, -1});
}
bool allIn(Unit& u) {
    for (size_t i = 0; i < u.crew.size(); ++i) if (exists(u.crew[i]) && !isDown(u.crew[i]) && !(vehicleOf(u.crew[i]) == u.car)) return false;
    return true;
}
// Everyone back in their seats, on foot first and by force when that takes too long.
void boardCrew(Unit& u, double t) {
    for (size_t i = 0; i < u.crew.size(); ++i) {
        const Ped p = u.crew[i];
        if (!exists(p) || isDown(p) || vehicleOf(p) == u.car) continue;
        if (t > 16) TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE), PED::SET_PED_INTO_VEHICLE(p, u.car, int(i) - 1);
        else if (g_clock - u.told[i] > 9) u.told[i] = g_clock, enter(p, u.car, int(i) - 1, 1.5f);
    }
}
void dogIn(Unit& u) {  // jumped in with its handler
    if (exists(u.dog)) deleteEntity(u.dog);
    u.dog = Ped{}, u.step = 0, u.sniffAt = -1;
}
bool step(Unit& u, int next) { u.step = next, u.since = g_clock; for (double& d : u.told) d = -10; return true; }

// On the road. True once they have arrived.
bool approach(Unit& u) {
    const Ped d = unitDriver(u);
    const Vector3 at = posOf(u.car);
    if (exists(u.subject) && u.job != Job::Impound) u.to = posOf(u.subject);
    Vector3 road;
    float h;
    if (u.open) {  // the game finds the way across by itself
        if (dist2(u.to.x, u.to.y, u.goal.x, u.goal.y) > 25) u.goal = u.to, u.orderAt = -10;
    } else if (dist2(u.to.x, u.to.y, u.goal.x, u.goal.y) > 45 && g_clock - u.orderAt > 4 && roadBy(u.to, 90, &road, &h)) u.goal = road, u.orderAt = -10;
    u.away = dist2(at.x, at.y, u.to.x, u.to.y);
    const float left = dist2(at.x, at.y, u.goal.x, u.goal.y);
    const bool level = std::fabs(at.z - u.to.z) < 6;  // not on the bridge above
    if (level && (left < 11 || (u.away < 20 && speedOf(u.car) < 2) || u.away < 16)) return true;
    u.nearest = std::min(u.nearest, u.away);
    if (level && u.away < 45 && u.away > u.nearest + 4) return true;  // going past: the rest on foot
    if (speedOf(u.car) > 1.5f) u.slowAt = -1;
    else if (u.slowAt < 0) u.slowAt = g_clock;
    if (u.slowAt >= 0 && g_clock - u.slowAt > 4.5) u.slowAt = g_clock, u.orderAt = -10, ++u.nudges;  // not moving: told again, the other way of driving
    if (g_clock - u.orderAt > 25) {
        u.orderAt = g_clock;
        if (u.open) driveOpen(d, u.car, u.goal, 16.0f);
        else drive(d, u.car, u.goal, u.lights ? 25.0f : 19.0f, !u.lights && u.nudges % 2 == 0, 6);
    }
    if (left < u.best - 4) u.best = left, u.bestAt = g_clock;
    const double idle = g_clock - u.bestAt;
    if (level && u.away < 40 && idle > 6) return true;  // close enough to walk
    const bool lost = u.open && u.away > u.nearest + 70;  // off the wrong way
    if (!lost && idle < (u.open ? 18 : u.nudges && speedOf(u.car) < 1.5f ? 5 : 9)) return false;
    if (u.open && level && u.away < 110 && !lost) return true;  // no way through for a car: the rest on foot
    if (u.moved < 4 && !inSight(at)) {  // stuck somewhere out of view: on by another road
        Vector3 n;
        if (startPoint(u.to, u.open ? 90.0f : 60.0f, u.open ? 330.0f : 130.0f, &n, &h)) {
            ENTITY::SET_ENTITY_COORDS(u.car, n, FALSE, FALSE, FALSE, FALSE, -1);
            face(u.car, h);
            VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(u.car, FALSE, 0, FALSE);
            log(fmt("unit: stuck %.0f m away, on by another road", double(left)));
        }
        ++u.moved, u.best = u.nearest = 1e9f, u.bestAt = g_clock, u.orderAt = -10;
    } else if (idle > 16) {
        u.bestAt = g_clock, u.orderAt = -10, ++u.moved;
    }
    return false;
}
// After a car: the game's own pursuit driving. Far behind and out of view, they come in from a road closer by.
void pursue(Unit& u, Vehicle target, Ped who) {
    const Ped d = unitDriver(u);
    if (!u.chasing || g_clock - u.orderAt > 20) {
        u.chasing = true, u.orderAt = g_clock;
        TASK::TASK_VEHICLE_CHASE(d, who, 0);
        TASK::SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE(d, g_call && g_call->ram ? 0.0f : 6.0f);
    }
    const Vector3 at = posOf(u.car), it = posOf(target);
    u.away = dist3(at, it);
    if (u.away < 220) u.bestAt = g_clock;
    if (g_clock - u.bestAt < 5 || inSight(at)) return;
    u.bestAt = g_clock;
    Vector3 n;
    float h;
    const Vector3 ahead = offsetOf(target, 0, 60, 0);
    if (!startPoint(ahead, 70, 170, &n, &h)) return;
    ENTITY::SET_ENTITY_COORDS(u.car, n, FALSE, FALSE, FALSE, FALSE, -1);
    face(u.car, headingTo(n, it));
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(u.car, FALSE, 0, FALSE);
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(u.car, 14, FALSE);
    u.orderAt = -10;
}

void transportWork(Unit& u, double t) {
    const Ped d = unitDriver(u);
    if (!g_call || g_call->phase != Phase::Handover || !(g_call->ped == u.subject)) { dismiss(u); return; }
    Call& c = *g_call;
    const float gap = exists(d) ? dist3(posOf(d), posOf(c.ped)) : 0;
    switch (u.step) {
    case 0:
        TASK::TASK_LEAVE_ANY_VEHICLE(d, 0, 0);
        step(u, 1);
        break;
    case 1:  // over to the prisoner
        if (t > 1.8 && g_clock - u.told[0] > 4) u.told[0] = g_clock, TASK::TASK_GO_TO_ENTITY(d, c.ped, -1, 1.4f, 1.5f);
        if ((t > 2 && gap < 2.4f) || t > 14) {
            TASK::TASK_TURN_PED_TO_FACE_ENTITY(d, c.ped, 1500, 0, 0, 0);
            step(u, 2);
        }
        break;
    case 2:  // into the back
        if (t < 1.2) break;
        c.seat = VEHICLE::IS_VEHICLE_SEAT_FREE(u.car, 2) ? 2 : 1;
        TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE);
        enter(c.ped, u.car, c.seat);
        {
            int seat = c.seat;
            for (Extra* e : prisoners(c)) {
                e->seat = --seat >= 0 ? seat : -9;
                TASK::CLEAR_PED_TASKS(e->ped, TRUE, FALSE);
                if (e->seat >= 0) enter(e->ped, u.car, e->seat);
            }
        }
        TASK::TASK_GO_TO_ENTITY(d, c.ped, -1, 1.4f, 1.2f);
        step(u, 3);
        break;
    case 3: {
        const auto seated = [&](Ped p, int seat, double most) {
            if (vehicleOf(p) == u.car || seat < 0) return true;
            if (t < most) return false;
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
            PED::SET_PED_INTO_VEHICLE(p, u.car, seat);
            return true;
        };
        bool in = seated(c.ped, c.seat, 17) && t > 2.5;
        const std::vector<Extra*> others = prisoners(c);
        for (const Extra* e : others) in = seated(e->ped, e->seat, 19) && in;
        if (!in) break;
        log(fmt("transport: %d in the car", 1 + int(others.size())));
        u.crew.push_back(c.ped), u.told.push_back(1e18);  // leaves with them
        for (const Extra* e : others) if (e->seat >= 0) u.crew.push_back(e->ped), u.told.push_back(1e18);
        endCall(End::Transport);
        dismiss(u);
        break;
    }
    }
}
// An officer on foot at a case: fights along, chases and tackles, or stands by. TOLD is when they last got an order.
// Of several suspects each officer takes the one closest to them, the dangerous ones first.
struct Target { Ped ped; Mood mood; Extra* mate; };
Target targetFor(const Vector3& from) {
    Call& c = *g_call;
    const auto cost = [&](Ped p, Mood m) { return dist3(from, posOf(p)) + (m == Mood::Fight ? 0.0f : m == Mood::Run ? 12.0f : m == Mood::Yield ? 20.0f : 1000.0f); };
    Target t{c.ped, moodOf(c), nullptr};
    float least = cost(t.ped, t.mood);
    for (Extra& e : c.extras) {
        if (!loose(e) || e.mood < Mood::Fight || e.frozen) continue;
        const float k = cost(e.ped, e.mood);
        if (k < least) least = k, t = {e.ped, e.mood, &e};
    }
    return t;
}
void takeDown(const Target& t, int ms) {  // off their feet, and out of breath
    goLimp(t.ped, ms, ms + 400);
    if (t.mate) t.mate->stamina = 0, t.mate->downSince = g_clock;
    else g_call->stamina = 0, g_call->downSince = g_clock;
}
void officerActs(Ped o, double& told, float spread, uint32_t gun = kPistol) {
    Call& c = *g_call;
    const Target t = targetFor(posOf(o));
    const float gap = dist3(posOf(o), posOf(t.ped));
    if (t.mood == Mood::Fight) {
        if (g_clock - told < 4) return;
        told = g_clock;
        if (PED::IS_PED_IN_COMBAT(o, t.ped)) return;
        if (c.kind->armed || personOf(t.ped).gun == 2) arm(o, gun, 120);
        attack(o, t.ped);
    } else if (t.mood == Mood::Run) {
        if (gap < 1.9f && !PED::IS_PED_RAGDOLL(t.ped)) {
            log("backup: an officer tackles the suspect");
            takeDown(t, 2200);
        }
        if (g_clock - told < 1.5) return;
        told = g_clock;
        TASK::TASK_GO_TO_ENTITY(o, t.ped, -1, 0.6f, 3.0f);
    } else if (t.mood == Mood::Yield && (t.mate || (c.away > 14 && g_clock - c.since > 6))) {  // handcuffs, when the player is busy elsewhere
        double& near_ = t.mate ? t.mate->nearBy : c.nearSince;
        if (gap > 2.3f) {
            if (g_clock - told > 2) told = g_clock, near_ = -1, TASK::TASK_GO_TO_ENTITY(o, t.ped, -1, 1.0f, 2.0f);
        } else if (near_ < 0) near_ = g_clock, told = g_clock, TASK::TASK_TURN_PED_TO_FACE_ENTITY(o, t.ped, 2000, 0, 0, 0);
        else if (g_clock - near_ > 2.2) {
            told = g_clock + 2;
            if (t.mate) cuffMate(c, *t.mate);
            else log("backup: an officer handcuffs the suspect"), TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE), inCustody(c);
        }
    } else if (c.phase == Phase::Standoff && c.breachAt > 0 && gun != kPistol) {  // going in
        if (told > c.breachAt && g_clock - told < 2.5) return;
        told = g_clock + 0.001;
        arm(o, gun, 120);
        TASK::TASK_GO_TO_ENTITY(o, t.ped, -1, 1.2f + 0.7f * spread, 3.0f);
    } else if (g_clock - told > 7) {
        told = g_clock;
        const float stay = c.phase == Phase::Standoff ? 13.0f + 2 * spread : 4.0f + spread;  // out of the way of the talking
        if (gun != kPistol) arm(o, gun, 120);
        else if (c.phase != Phase::Standoff) WEAPON::SET_CURRENT_PED_WEAPON(o, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
        if (gap > stay + 3) TASK::TASK_GO_TO_ENTITY(o, t.ped, -1, stay, 2.0f);
        else TASK::TASK_TURN_PED_TO_FACE_ENTITY(o, t.ped, 5000, 0, 0, 0);
    }
}
// With a car close behind the back doors the game lets them out through the roof hatch, and there's no way down from there.
bool offRoof(const Unit& u, Ped o) {
    if (!exists(u.car) || u.job != Job::Swat) return false;
    const Vector3 a = posOf(o), c = posOf(u.car);
    if (a.z - c.z < 2.2f || dist2(a.x, a.y, c.x, c.y) > 4) return false;
    for (const float side : {2.3f, -2.3f, 3.0f, -3.0f}) {
        Vector3 to = offsetOf(u.car, side, -0.8f, 0);
        float z;
        if (!groundZ(to.x, to.y, to.z + 1, &z) || std::fabs(z - c.z) > 2) continue;
        ENTITY::SET_ENTITY_COORDS(o, vec(to.x, to.y, z), FALSE, FALSE, FALSE, FALSE, -1);
        log("unit: down from the roof of the truck");
        return true;
    }
    return false;
}
void backupWork(Unit& u) {
    const bool active = g_call && exists(g_call->ped);
    const Phase ph = active ? g_call->phase : Phase::Offer;
    const bool searching = active && g_call->hidden && u.job == Job::Dog;
    const bool needed = active && (searching || ph >= Phase::PullOver) && ph <= Phase::Handover;
    if (!needed && g_clock - u.since > 14) { dismiss(u); return; }
    if (ph == Phase::Handover && !(g_call->kind->scene == Scene::Shootout)) { dismiss(u); return; }
    for (size_t i = 0; i < u.crew.size(); ++i) {
        const Ped o = u.crew[i];
        if (!exists(o) || isDown(o)) continue;
        if (vehicleOf(o).valid()) {
            if (g_clock - u.told[i] > 5) u.told[i] = g_clock, TASK::TASK_LEAVE_ANY_VEHICLE(o, 0, 0);
        } else if (offRoof(u, o)) {
            u.told[i] = -10;
        } else if (active && g_call->hidden) {  // behind the dog
            if (exists(u.dog) && g_clock - u.told[i] > 2) u.told[i] = g_clock, TASK::TASK_GO_TO_ENTITY(o, u.dog, -1, 2.0f, 2.0f);
        } else if (active) {
            officerActs(o, u.told[i], float(i), u.gun);
        }
    }
    if (needed) u.since = g_clock;
}
// The dog: follows a scent, runs down whoever flees, goes round a car, and stays with its handler otherwise.
void dogWork(Unit& u) {
    const Ped o = unitDriver(u);
    if (!exists(u.dog)) {
        if (u.step || !exists(o) || vehicleOf(o).valid()) return;  // out of the back once the handler is
        u.step = 1;
        const Vector3 at = offsetOf(u.car, 1.7f, -1.6f, 0);
        float z = at.z - 0.6f;
        groundZ(at.x, at.y, at.z, &z);
        Ped d;
        if (!spawnPed(kDogs[randomInt(2)], vec(at.x, at.y, z), headingOf(u.car), &d) || !exists(d)) { log("k9: the dog didn't load"); return; }
        calm(d);
        u.dog = d;
        log("made: dog " + idOf(d));
        return;
    }
    if (isDown(u.dog)) return;
    const Vector3 at = posOf(u.dog);
    const auto go = [&](Entity to, float stop, float pace, double every) {
        if (g_clock - u.dogTold < every) return;
        u.dogTold = g_clock;
        TASK::TASK_GO_TO_ENTITY(u.dog, to, -1, stop, pace);
    };
    Call* const c = g_call && exists(g_call->ped) ? g_call : nullptr;
    if (c && c->hidden && c->phase == Phase::Search && !c->frozen) {  // nose down, at a pace the officer can follow
        const float gap = dist3(at, posOf(c->ped)), mine = dist3(at, posOf(me()));
        if (!u.scent) u.scent = true, radio("scent"), say("K-9", "The dog has a scent. Stay with it.", Tone::Info, 6);
        if (gap < 4.5f) {
            log("k9: found them");
            reveal(*c);
            radio("dogspot");
            react(*c, false);
        } else if (mine < 22) go(c->ped, 2.0f, 1.7f, 2.5);
        else if (g_clock - u.dogTold > 2.5) u.dogTold = g_clock, TASK::TASK_STAND_STILL(u.dog, 3000);
        return;
    }
    if (c) {
        const Target t = targetFor(at);
        const float gap = dist3(at, posOf(t.ped));
        const bool prey = (t.mood == Mood::Run || (t.mood == Mood::Fight && !c->kind->armed && personOf(t.ped).gun != 2)) && !vehicleOf(t.ped).valid();
        if (prey && gap < 160) {
            if (gap < 2.2f && g_clock - u.bitAt > 5 && !PED::IS_PED_RAGDOLL(t.ped)) {
                u.bitAt = g_clock;
                log("k9: the dog takes them down");
                say("K-9", "The dog has them. Move in.", Tone::Good, 4);
                takeDown(t, 3200);
                if (++u.bites > 1 || chance(0.75f)) {  // few go on after that
                    if (t.mate) yield(*t.mate);
                    else giveUp(*c);
                }
            } else if (g_clock - u.bitAt > 3) go(t.ped, 0.4f, 3.0f, 0.8);
            return;
        }
        if (c->sniffAt > 0 && c->phase == Phase::Talking && exists(c->wheels)) {  // round the car
            static const float kRound[][2] = {{-1.7f, -2.7f}, {-1.7f, 0}, {-1.7f, 2.7f}, {1.7f, 2.7f}, {1.7f, 0}, {1.7f, -2.7f}};  // corner by corner, the doors in between
            constexpr int kPoints = int(std::size(kRound));
            if (u.sniffAt < 0) {  // over to the corner nearest to it
                u.sniffAt = g_clock, u.lap = 0, u.lapAt = -1;
                float best = 1e9f;
                for (int i = 0; i < kPoints; ++i) if (const float d = dist3(at, offsetOf(c->wheels, kRound[i][0], kRound[i][1], 0)); d < best) best = d, u.start = i;
            }
            if (u.lap < kPoints) {
                const auto& r = kRound[(u.start + u.lap) % kPoints];
                const Vector3 to = offsetOf(c->wheels, r[0], r[1], 0);
                if (u.lapAt < 0) u.lapAt = g_clock, TASK::TASK_GO_STRAIGHT_TO_COORD_RELATIVE_TO_ENTITY(u.dog, c->wheels, vec(r[0], r[1], 0), u.lap ? 1.5f : 2.4f, 6000, 0);
                if (dist2(at.x, at.y, to.x, to.y) < 1.0f || g_clock - u.lapAt > (u.lap ? 3.5 : 9)) ++u.lap, u.lapAt = -1;
            } else {
                const CarRecord& r = carOf(c->wheels);
                const bool hit = (r.find && r.findCause == kDrugs) || personOf(c->ped).drug;
                c->sniffAt = u.sniffAt = -1;
                if (hit) c->consent = true;
                found(*c, 0, "K-9", hit ? "The dog sits down by the door. That's a reason to search" : "Walks round the car, no alert", hit);
            }
            return;
        }
    }
    if (exists(o) && !vehicleOf(o).valid()) {
        if (dist3(at, posOf(o)) > 3.5f) go(o, 1.6f, dist3(at, posOf(o)) > 10 ? 3.0f : 1.6f, 2);
    }
}
void medicWork(Unit& u, double t) {
    const Ped patient = u.subject;
    if (!exists(patient)) { if (t > 6) dismiss(u); return; }
    const bool gone = dead(patient);
    float gap = 1e9f;
    for (const Ped m : u.crew) if (exists(m)) gap = std::min(gap, dist3(posOf(m), posOf(patient)));
    switch (u.step) {
    case 0:
        for (const Ped m : u.crew) if (exists(m)) TASK::TASK_LEAVE_ANY_VEHICLE(m, 0, 0);
        step(u, 1);
        break;
    case 1:
        for (size_t i = 0; i < u.crew.size(); ++i)
            if (t > 2 && exists(u.crew[i]) && g_clock - u.told[i] > 4) u.told[i] = g_clock, TASK::TASK_GO_TO_ENTITY(u.crew[i], patient, -1, 1.0f + 0.4f * float(i), 2.0f);
        if ((t > 3 && gap < 2.4f) || t > 22) step(u, 2);
        break;
    case 2: {  // looking after them
        for (size_t i = 0; i < u.crew.size(); ++i) if (exists(u.crew[i]) && g_clock - u.told[i] > 60) {
            u.told[i] = g_clock;
            TASK::TASK_START_SCENARIO_IN_PLACE_HASH(u.crew[i], kTendScenario, -1, TRUE, 0, ENTITY::GET_ENTITY_HEADING(u.crew[i]), FALSE);
        }
        if (t < 9) break;
        for (const Ped m : u.crew) if (exists(m)) TASK::CLEAR_PED_TASKS(m, TRUE, FALSE);
        const bool case_ = g_call && g_call->phase == Phase::Care && g_call->ped == u.subject;
        if (!gone) {  // up again, and into the ambulance
            vh::invoke<void>(0x6D7347397E589D74ull, patient);  // may get up
            goLimp(patient, 200, 400);
        }
        if (case_) {
            u.crew.push_back(patient), u.told.push_back(1e18);
            g_call->ped = Ped{};
            endCall(End::Handled);
        }
        step(u, gone ? 4 : 3);
        break;
    }
    case 3:
        if (t > 2.5 && g_clock - u.told[0] > 30) {
            u.told[0] = g_clock;
            calm(patient);
            TASK::CLEAR_PED_TASKS(patient, TRUE, FALSE);
            enter(patient, u.car, VEHICLE::IS_VEHICLE_SEAT_FREE(u.car, 2) ? 2 : 1);
        }
        if (vehicleOf(patient) == u.car || t > 15) {
            if (!(vehicleOf(patient) == u.car)) PED::SET_PED_INTO_VEHICLE(patient, u.car, 1);
            dismiss(u);
        }
        break;
    default:
        if (t > 2) dismiss(u);
    }
}
void impoundWork(Unit& u, double t) {  // the second officer drives it away
    const Vehicle v = u.subject;
    if (!exists(v) || u.crew.size() < 2 || !exists(u.crew[1])) { dismiss(u); return; }
    const Ped o = u.crew[1];
    if (u.step == 0) { TASK::TASK_LEAVE_ANY_VEHICLE(o, 0, 0); VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 1); step(u, 1); return; }
    if (t > 2 && g_clock - u.told[1] > 9 && !(vehicleOf(o) == v)) u.told[1] = g_clock, enter(o, v, -1, 1.5f);
    if (!(vehicleOf(o) == v) && t < 24) return;
    if (!(vehicleOf(o) == v)) PED::SET_PED_INTO_VEHICLE(o, v, -1);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    TASK::TASK_VEHICLE_DRIVE_WANDER(o, v, 14.0f, 1074528293, FALSE);
    g_litter.push_back({v, -1}), g_litter.push_back({o, -1});
    u.crew.pop_back(), u.told.pop_back();
    say("Impound", "The car is on its way to the lot.", Tone::Good, 4);
    dismiss(u);
}

bool wantsSwat() { return g_call && g_call->phase >= Phase::Driving && g_call->phase < Phase::Custody && (g_call->kind->armed || g_call->kind->scene == Scene::Hostage || g_call->phase == Phase::Fighting); }
void requestSwat() {  // waits
    if (!g_duty) return;
    if (!wantsSwat()) { say("SWAT", "They come for armed suspects."); return; }
    if (unitComing(Job::Swat)) { say("SWAT", "Already on the way.", Tone::Info, 3); return; }
    radio("swat");
    const Vector3 to = exists(g_call->ped) ? posOf(g_call->ped) : g_call->hasSpot ? g_call->spot : posOf(me());
    if (sendUnit(Job::Swat, to, g_call->ped)) answer("swat");
    else say("SWAT", "The truck can't reach you here.", Tone::Bad);
}
void requestDog() {  // waits
    if (!g_duty) return;
    if (unitComing(Job::Dog)) { say("K-9 unit", "Already on the way.", Tone::Info, 3); return; }
    radio("k9");
    if (sendUnit(Job::Dog, posOf(me()), g_call && !g_call->hidden ? g_call->ped : Ped{})) answer("k9");
    else say("K-9 unit", "They can't reach you here.", Tone::Bad);
}
void askSniff() {
    if (!talking() || !exists(g_call->wheels)) return;
    if (!dogHere()) { say("K-9 unit", "The dog isn't here yet."); return; }
    g_call->sniffAt = g_clock;
    say("K-9", "The dog is going round the car.", Tone::Info, 4);
}

// ---------------------------------------------------------------------------------------------- the helicopter

constexpr uint64_t kHeli = 0x964E35F77D2E6F77ull;
constexpr uint32_t kHeliLook = 0x5630C72Cu;  // white and green, "Police Vice-Dale"
double g_airReady = 0, g_blockReady = 0;     // when each can be asked for again
bool wantsAir() { return g_call && exists(g_call->ped) && g_call->phase >= Phase::Search && g_call->phase <= Phase::GivingUp && g_call->phase != Phase::Talking && g_call->phase != Phase::Care; }
void requestAir() {  // waits
    if (!g_duty) return;
    if (unitComing(Job::Air)) { say("Air unit", "Already up there.", Tone::Info, 3); return; }
    if (!wantsAir()) { say("Air unit", "They come for a suspect on the run."); return; }
    if (g_clock < g_airReady) { say("Air unit", "Still refueling. Try again in a minute."); return; }
    const Ped him = g_call->ped;
    const Vector3 it = posOf(him), here = posOf(me());
    const float a = headingTo(it, here) + float(randomInt(100) - 50) / 100;  // from behind the player
    const Vector3 at = vec(it.x - std::sin(a) * 330, it.y + std::cos(a) * 330, it.z + 85);
    Unit u;
    u.job = Job::Air, u.leg = Leg::Work, u.subject = him;
    radio("air");
    if (!spawnVehicle(kHeli, at, a + kPi, &u.car) || !exists(u.car)) { log("air: the helicopter didn't load"); say("Air unit", "Can't take off right now.", Tone::Bad); return; }
    takeOver(u.car);
    vh::invoke<void>(0x6641A3E95C5A9BCFull, u.car, kHeliLook);
    vh::invoke<void>(0x656F4E4D7BF52DB0ull, u.car, TRUE, TRUE);  // its searchlight
    ENTITY::SET_ENTITY_INVINCIBLE(u.car, TRUE);  // a scrape along a tower mustn't end in a fireball over the street
    const uint64_t* uniform = kCrews[g_stationCrew].model;
    Ped p;
    if (!spawnPed(uniform[0] ? uniform[0] : uniform[1], vec(at.x, at.y, at.z + 4), 0, &p) || !exists(p)) { deleteEntity(u.car); return; }
    calm(p);
    PED::SET_PED_INTO_VEHICLE(p, u.car, -1);
    if (!(vehicleOf(p) == u.car)) { deleteEntity(p), deleteEntity(u.car); log("air: the pilot isn't in"); say("Air unit", "Can't take off right now.", Tone::Bad); return; }
    VEHICLE::SET_VEHICLE_ENGINE_ON(u.car, TRUE, TRUE, FALSE);
    u.crew.push_back(p), u.told.push_back(-10);
    u.born = u.since = u.bestAt = g_clock;
    u.marker = mapMarkerAddForEntity(u.car, VH_MARKER_FRIENDLY);
    u.away = 330;
    g_airReady = g_clock + 60;
    answer("air");
    log("air: on the way");
    log("made: helicopter " + idOf(u.car) + ", pilot " + idOf(p));
    g_units.push_back(std::move(u));
}
void airWork(Unit& u) {
    const Ped d = unitDriver(u);
    if (wantsAir()) u.since = g_clock;
    else if (g_clock - u.since > 10) { dismiss(u); return; }
    if (g_clock - u.born > 210) { radio("airfuel"); dismiss(u); return; }
    if (!g_call || !exists(g_call->ped)) return;
    if (!(u.subject == g_call->ped)) u.subject = g_call->ped, u.orderAt = -10;
    const Vector3 at = posOf(u.car), it = posOf(u.subject);
    u.away = dist2(at.x, at.y, it.x, it.y);
    if (g_clock - u.orderAt > 15) u.orderAt = g_clock, TASK::TASK_HELI_CHASE(d, u.subject, vec(0, -20, 62));
    if (u.away < 120 && u.step == 0) {
        u.step = 1;
        log(fmt("air: over the suspect after %.0f s", g_clock - u.born));
        if (!g_call->hidden) radio("airspot");
    }
    if (u.away < 420) u.bestAt = g_clock;
    else if (g_clock - u.bestAt > 7 && !inSight(at)) {  // outrun: in again from closer by
        u.bestAt = g_clock, u.orderAt = -10;
        const float a = headingTo(it, at);
        ENTITY::SET_ENTITY_COORDS(u.car, vec(it.x - std::sin(a) * 260, it.y + std::cos(a) * 260, it.z + 80), FALSE, FALSE, FALSE, FALSE, -1);
        face(u.car, a + kPi);
    }
}
// Its light on the suspect at night. Every frame, from the menu fiber: a light lasts one frame.
void airLight() {
    if (!g_call || g_units.empty()) return;
    static int hour = 12;
    static double nextLook = 0;
    if (g_clock > nextLook) nextLook = g_clock + 3, hour = CLOCK::GET_CLOCK_HOURS();
    if (hour > 5 && hour < 20) return;
    for (const Unit& u : g_units) {
        if (u.job != Job::Air || u.leg == Leg::Leaving || u.away > 120 || !exists(u.subject)) continue;
        const Vector3 it = posOf(u.subject);
        GRAPHICS::DRAW_LIGHT_WITH_RANGE(vec(it.x, it.y, it.z + 9), 235, 242, 255, 17.0f, 7000.0f);
    }
}

// ---------------------------------------------------------------------------------------------- the roadblock

constexpr uint64_t kSpikes = 0xB02E4B5CE83A395Cull;  // 8.6 m of them
bool wantsBlock() { return g_call && g_call->phase == Phase::Fleeing && exists(g_call->wheels); }
bool blockCar(const Vector3& at, float heading, const Vector3& behind, Unit& u) {  // waits
    const int which = randomInt(4);
    if (!spawnVehicle(kCars[which].model, vec(at.x, at.y, at.z + 0.4f), heading, &u.car) || !exists(u.car)) return false;
    takeOver(u.car);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(u.car, TRUE);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(u.car, FALSE, 0, FALSE);
    vh::invoke<void>(0x6641A3E95C5A9BCFull, u.car, kCars[which].looks[randomInt(looksIn(kCars[which]))]);
    u.lights = true;
    const uint64_t* uniform = kCrews[g_stationCrew].model;
    const int sex = randomInt(2);
    Ped p;
    if (!placePed(uniform[sex] ? uniform[sex] : uniform[1 - sex], behind, heading, &p)) { deleteEntity(u.car); return false; }
    u.crew.push_back(p), u.told.push_back(-10);
    u.job = Job::Roadblock, u.leg = Leg::Work, u.to = behind;
    u.born = u.since = u.bestAt = g_clock;
    return true;
}
void requestBlock() {  // waits
    if (!g_duty) return;
    if (!wantsBlock()) { say("Roadblock", "For when a car is running from you."); return; }
    if (unitComing(Job::Roadblock)) { say("Roadblock", "One is already set up ahead.", Tone::Info, 3); return; }
    if (g_clock < g_blockReady) { say("Roadblock", "The units are still packing up."); return; }
    const Vehicle v = g_call->wheels;
    const Vector3 it = posOf(v);
    const float h0 = headingOf(v), ahead = clampf(speedOf(v) * 11, 190, 330);
    const Vector3 centre = offsetOf(v, 0, ahead, 0);
    Vector3 at;
    float heading = 0, best = 1e9f;
    for (int i = 0; i < 40; ++i) {
        Vector3 n;
        float h;
        if (!someRoad(centre, 130, &n, &h)) continue;
        const float d = dist2(n.x, n.y, it.x, it.y), way = headingTo(it, n), off = std::fabs(turn(way - h0));
        if (d < 140 || off > 0.75f || std::fabs(n.z - it.z) > 30) continue;
        const float across = 1 - std::fabs(std::cos(h - way));  // 0 when the road runs the way they come
        const float score = off * 130 + across * 160 + std::fabs(d - ahead) * 0.3f + (inSight(n) ? 300 : 0) + (MISC::IS_POSITION_OCCUPIED(vec(n.x, n.y, n.z + 1), 4.0f, FALSE, TRUE, FALSE, FALSE, FALSE, Entity{}, FALSE) ? 60 : 0);
        if (score < best) best = score, at = n, heading = h;
    }
    if (best > 400) { say("Roadblock", "No good place ahead of them. Try again in a moment.", Tone::Bad); return; }
    radio("block");
    g_blockReady = g_clock + 25;
    if (std::cos(heading - headingTo(it, at)) < 0) heading += kPi;  // the way the suspect drives through
    const Vector3 dir = vec(-std::sin(heading), std::cos(heading), 0), right = vec(dir.y, -dir.x, 0);
    const auto by = [&](float along, float side) { return vec(at.x + dir.x * along + right.x * side, at.y + dir.y * along + right.y * side, at.z); };
    Unit a, b;
    if (!blockCar(by(0, -3.1f), heading + kPi / 2, by(3.4f, -2.6f), a)) { log("roadblock: the cars didn't load"); say("Roadblock", "They couldn't get there in time.", Tone::Bad); return; }
    const bool two = blockCar(by(1.2f, 3.1f), heading + kPi / 2, by(4.6f, 2.6f), b);
    a.dir = b.dir = dir, a.stripAt = b.stripAt = by(-12, 0);
    float z;
    if (groundZ(a.stripAt.x, a.stripAt.y, at.z, &z)) a.stripAt.z = z;
    if (spawnObject(kSpikes, a.stripAt, &a.strip) && exists(a.strip)) {
        takeOver(a.strip);
        face(a.strip, heading);
        ENTITY::SET_ENTITY_COORDS(a.strip, a.stripAt, FALSE, FALSE, FALSE, FALSE, -1);
        ENTITY::FREEZE_ENTITY_POSITION(a.strip, TRUE);
    } else log("roadblock: the spikes didn't load");
    a.marker = mapMarkerAddForEntity(a.car, VH_MARKER_FRIENDLY);
    b.second = true;
    log(fmt("roadblock: %.0f m ahead of them", double(dist3(at, it))));
    log("made: roadblock " + idOf(a.car) + (exists(a.strip) ? ", spikes " + idOf(a.strip) : ""));
    g_units.push_back(std::move(a));
    if (two) g_units.push_back(std::move(b));
}
void roadblockWork(Unit& u, double t) {
    const Ped o = unitDriver(u);
    if (!u.settled && settle(o, u.to, dist3(posOf(me()), u.to))) {
        u.settled = true;
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(u.car, FALSE, 0, FALSE);
        TASK::TASK_STAND_STILL(o, 120000);
        float z;
        if (exists(u.strip) && groundZ(u.stripAt.x, u.stripAt.y, u.stripAt.z, &z)) u.stripAt.z = z, ENTITY::SET_ENTITY_COORDS(u.strip, u.stripAt, FALSE, FALSE, FALSE, FALSE, -1);
    }
    if (!u.faced && t > 0.7) {  // a turn made right after something appears is lost
        u.faced = true;
        const float way = headingTo(vec(0, 0, 0), u.dir);
        if (exists(u.strip)) face(u.strip, way);
        face(o, way + kPi);
    }
    bool over = !wantsBlock() || t > 55;
    if (!over) {
        const Vector3 it = posOf(g_call->wheels);
        u.away = dist3(it, u.stripAt);
        const float along = (it.x - u.stripAt.x) * u.dir.x + (it.y - u.stripAt.y) * u.dir.y;
        over = along > 45 || u.away > 520 || (u.away > 90 && t > 12 && u.away > u.best + 70);
        u.best = std::min(u.best, u.away);
    }
    if (!over) return;
    if (exists(u.strip)) deleteEntity(u.strip);
    if (!u.settled) ENTITY::FREEZE_ENTITY_POSITION(o, FALSE);
    int others = 0;
    for (const Unit& x : g_units) others += x.job == Job::Backup && x.leg != Leg::Leaving;
    if (!wantsBlock() || others >= 3) { dismiss(u); return; }
    log("roadblock: they're past it; the unit joins the chase");
    u.job = Job::Backup, u.leg = Leg::Coming, u.lights = true, u.second = false;
    u.born = u.since = u.bestAt = g_clock, u.best = 1e9f, u.orderAt = -10, u.chasing = false;
    step(u, 0);
    if (!u.marker) u.marker = mapMarkerAddForEntity(u.car, VH_MARKER_FRIENDLY);
}
// The spikes, looked at every frame: a fast car is over them between two of the units' own looks.
void updateStrips() {
    if (!wantsBlock()) return;
    const Vehicle v = g_call->wheels;
    for (Unit& u : g_units) {
        if (u.job != Job::Roadblock || u.popped || !exists(u.strip)) continue;
        const Vector3 p = posOf(v);
        const float dx = p.x - u.stripAt.x, dy = p.y - u.stripAt.y, along = dx * u.dir.x + dy * u.dir.y, side = dx * u.dir.y - dy * u.dir.x;
        const bool crossed = u.along < 1.6f && along > -1.6f && u.along > -60 && std::fabs(side) < 5.2f && std::fabs(p.z - u.stripAt.z) < 4;
        u.along = along;
        if (!crossed) continue;
        u.popped = true;
        for (int tire : {0, 1, 4, 5}) VEHICLE::SET_VEHICLE_TYRE_BURST(v, tire, TRUE, 1000.0f);
        VEHICLE::SET_VEHICLE_MAX_SPEED(v, 15.0f);
        g_call->tiredAt = std::min(g_call->tiredAt, g_clock + 9 + randomInt(14));
        log("roadblock: over the spikes");
        radio("spiked");
        say("Spikes", "Their tires are gone. Close in.", Tone::Good, 4);
    }
}
// What would help most in a car chase right now, one after another. -1 for nothing.
int nextHelp() {
    if (!wantsBlock() || g_clock - g_call->since < 3) return -1;
    if (!unitComing(Job::Backup)) return int(Job::Backup);
    if (!unitComing(Job::Air) && g_clock >= g_airReady) return int(Job::Air);
    if (!unitComing(Job::Roadblock) && g_clock >= g_blockReady) return int(Job::Roadblock);
    return -1;
}

double g_unitsNext = 0;
void updateUnits() {
    if (g_clock < g_unitsNext) return;
    g_unitsNext = g_clock + 0.2;
    const Vector3 here = posOf(me());
    for (size_t i = 0; i < g_units.size();) {
        Unit& u = g_units[i];
        const Ped d = unitDriver(u);
        const double t = g_clock - u.since;
        if (!exists(u.car) || dead(u.car) || !exists(d) || isDown(d)) {
            log(fmt("unit: %s is out of action", kJobNames[int(u.job)]));
            if (exists(d) && isDown(d) && dist3(posOf(d), here) < 120) radio("officerdown"), say("Officer down", std::string(kJobNames[int(u.job)]) + ": they need an ambulance.", Tone::Bad, 8);
            putAway(u);
            g_units.erase(g_units.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (u.leg != Leg::Leaving && !g_duty) dismiss(u);
        if (u.job == Job::Air) {
            if (!(vehicleOf(d) == u.car)) { putAway(u), deleteEntity(u.car); g_units.erase(g_units.begin() + std::ptrdiff_t(i)); continue; }  // nobody flies it any more
            if (u.leg == Leg::Work) airWork(u);
            else if (u.step == 0) u.step = 1, TASK::TASK_HELI_CHASE(d, me(), vec(0, -450, 130));  // up and away behind the player
            else if (t > 6 && ((!inSight(posOf(u.car)) && dist3(posOf(u.car), here) > 200) || t > 45)) {
                putAway(u);
                g_units.erase(g_units.begin() + std::ptrdiff_t(i));
                continue;
            }
            ++i;
            continue;
        }
        const int bar = !u.lights || u.leg == Leg::Leaving ? 0 : u.leg == Leg::Work ? 3 : 1;  // calm and silent once they are there
        if (bar != u.glows || (g_clock - u.glowAt > 0.9 && lit(u.car) != (bar > 0))) glow(u.car, bar, bar == 1), u.glows = bar, u.glowAt = g_clock;
        if (u.leg == Leg::Coming) {
            const bool chase = onFootJob(u.job) && g_call && g_call->phase == Phase::Fleeing && exists(g_call->wheels);
            bool here_ = false;
            if (swatTruck(u) && g_clock - u.born > 5) {
                if (dist2(posOf(u.car).x, posOf(u.car).y, u.from.x, u.from.y) < 8) swapTruck(u);
                u.rolled = true;
            }
            if (!(vehicleOf(d) == u.car)) {  // somebody pulled them out, or they never got in
                boardCrew(u, t);
                u.orderAt = -10, u.chasing = false;
            } else if (chase) {
                u.since = g_clock;
                pursue(u, g_call->wheels, g_call->ped);
            } else {
                u.since = g_clock;
                if (u.chasing) u.chasing = false, u.orderAt = -10, u.best = u.nearest = 1e9f, u.bestAt = g_clock;
                if (onFootJob(u.job)) {
                    if (g_call && exists(g_call->ped) && !g_call->hidden) u.subject = g_call->ped;
                    else u.to = here;
                }
                here_ = approach(u);
            }
            if (here_) {
                brake(d, u.car, 4000);
                u.leg = Leg::Work;
                step(u, 0);
                log(fmt("unit: %s is here after %.0f s, %.0f m away", kJobNames[int(u.job)], g_clock - u.born, double(u.away)));
            } else if (g_clock - u.born > 100 && !chase) {
                log(fmt("unit: %s couldn't get here", kJobNames[int(u.job)]));
                const bool prisoner = u.job == Job::Transport && g_call && g_call->phase == Phase::Handover;
                dismiss(u);
                if (prisoner) g_litter.push_back({g_call->ped, -1}), endCall(End::Transport);
            }
        } else if (u.leg == Leg::Work) {
            const bool again = onFootJob(u.job) && g_call && g_call->phase == Phase::Fleeing;
            if (again) {  // they drove off while the officers stood by
                boardCrew(u, t);
                if (allIn(u)) dogIn(u), u.leg = Leg::Coming, u.orderAt = -10, u.chasing = false;
            } else {
                switch (u.job) {
                case Job::Transport: transportWork(u, t); break;
                case Job::Swat: case Job::Backup: backupWork(u); break;
                case Job::Dog: backupWork(u); if (u.leg == Leg::Work) dogWork(u); break;
                case Job::Medics: medicWork(u, t); break;
                case Job::Impound: impoundWork(u, t); break;
                case Job::Roadblock: roadblockWork(u, t); break;
                case Job::Air: break;
                }
            }
        } else {
            if (u.step == 0) {
                boardCrew(u, t);
                if (allIn(u) || t > 20) {
                    if (!(vehicleOf(d) == u.car)) {  // no way back in: they leave on foot
                        for (const Ped p : u.crew) if (exists(p) && !vehicleOf(p).valid()) TASK::TASK_WANDER_STANDARD(p, 10.0f, 10);
                        step(u, 1);
                        ++i;
                        continue;
                    }
                    dogIn(u);
                    VEHICLE::SET_VEHICLE_ENGINE_ON(u.car, TRUE, TRUE, FALSE);
                    TASK::TASK_VEHICLE_DRIVE_WANDER(d, u.car, 15.0f, 1074528293, FALSE);
                    step(u, 1);
                }
            } else if (t > 4) {
                putAway(u);
                g_units.erase(g_units.begin() + std::ptrdiff_t(i));
                continue;
            }
        }
        ++i;
    }
}
