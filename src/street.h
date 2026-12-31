// Things that happen around the player on patrol, without a call: they start out of sight up the road, and turn into a case
// once the player sees them. Nobody is blamed for driving past. Included once, inside the plugin's namespace; job fiber only.

double g_nextStreet = -1;
std::deque<int> g_streetPast;  // the last kinds, so they differ
bool streetIs(const Call& c, const char* line) { return !strcmp(c.kind->line, line); }

void dropStreet(bool now = false) {  // over without the player
    if (!g_street) return;
    Call* c = g_street;
    g_street = nullptr;
    const auto leave_ = [&](Ped p) {
        if (!exists(p)) return;
        if (now) { deleteEntity(p); return; }
        if (!isDown(p) && !vehicleOf(p).valid()) TASK::CLEAR_PED_TASKS(p, TRUE, FALSE), ENTITY::FREEZE_ENTITY_POSITION(p, FALSE), TASK::TASK_WANDER_STANDARD(p, 10.0f, 10);
        g_litter.push_back({p, -1});
    };
    leave_(c->ped);
    for (const Extra& e : c->extras) leave_(e.ped);
    if (exists(c->wheels)) c->things.push_back(c->wheels);
    for (const Entity e : c->things) if (exists(e)) { if (now) deleteEntity(e); else g_litter.push_back({e, -1}); }
    log("street: nobody saw it");
    delete c;
}
// Up the road, where the player can't see it begin; or anywhere around when there's nothing ahead, as by the sea.
bool streetPlace(Vector3* road, float* h, bool walking) {
    const Ped p = me();
    const Vehicle v = vehicleOf(p);
    const Vector3 here = posOf(p), ahead = v.valid() ? offsetOf(v, 0, 175, 0) : offsetOf(p, 0, 70, 0);
    for (int i = 0; i < 56; ++i) {
        const bool around = i >= 34;
        Vector3 n, side;
        float nh;
        if (!someRoad(around ? here : ahead, around ? 210.0f : v.valid() ? 95.0f : 80.0f, &n, &nh)) continue;
        const float d = dist2(n.x, n.y, here.x, here.y);
        if (d < (v.valid() ? 95 : 55) || d > 270 || std::fabs(n.z - here.z) > 12 || inSight(n)) continue;
        if (walking && (i < 24 || (around && i < 48)) && !pavementNear(n, &side)) continue;  // where people walk, if there is such a place
        *road = n, *h = nh;
        return true;
    }
    return false;
}
// A parked car with somebody at its door. Waits.
bool streetThief(Call& c, float h) {
    const Vector3 at = vec(c.road.x + std::cos(h) * 4.6f, c.road.y + std::sin(h) * 4.6f, c.road.z + 0.4f);
    Vehicle v;
    if (!spawnVehicle(plainCar(), at, h, &v) || !exists(v)) return false;
    takeOver(v);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(v, TRUE);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
    c.wheels = v;
    c.spot = vec(at.x - std::cos(h) * 1.5f, at.y - std::sin(h) * 1.5f, at.z);
    Ped p;
    if (!placePed(kSuspects[randomInt(int(std::size(kSuspects)))], c.spot, h, &p) || !live(c)) return false;
    c.ped = p, c.frozen = true;
    c.cause |= kStolenCar, c.why = "Stolen vehicle";
    CarRecord& r = carOf(v);
    r.stolen = true, r.owner = fullName(chance(0.5f));
    log("made: car " + idOf(v) + ", thief " + idOf(p));
    return true;
}
// A car with its hood up at the side of the road, and its driver in front of it. Waits.
bool streetStuck(Call& c, float h) {
    const Vector3 at = vec(c.road.x + std::cos(h) * 4.4f, c.road.y + std::sin(h) * 4.4f, c.road.z + 0.4f);
    Vehicle v;
    if (!spawnVehicle(plainCar(), at, h, &v) || !exists(v)) return false;
    takeOver(v);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(v, TRUE);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
    VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, kSteams);
    VEHICLE::SET_VEHICLE_UNDRIVEABLE(v, TRUE);
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, TRUE, TRUE);
    c.wheels = v, c.stuck = true;
    c.spot = vec(at.x - std::sin(h) * 3.4f, at.y + std::cos(h) * 3.4f, at.z);
    Ped p;
    if (!placePed(kSuspects[randomInt(int(std::size(kSuspects)))], c.spot, h + kPi, &p) || !live(c)) return false;
    c.ped = p, c.frozen = true, c.roll = 0;
    CarRecord& r = carOf(v);
    r = makeCar(personOf(p));
    r.stolen = chance(0.16f);  // now and then there's a reason they'd rather not have the police stop
    if (r.stolen) r.owner = fullName(chance(0.5f)), c.roll = 0.985f, personOf(p).nervous = true;
    log("made: car " + idOf(v) + ", stranded " + idOf(p));
    return true;
}
// Two cars that meet head-on: they really do, once the player is near enough for cars to roll there, so the dents are where
// they belong. Whoever was hurt is at the side of the road. Waits.
void streetWrecks(Call& c, float h) {
    const float fx = -std::sin(h), fy = std::cos(h), rx = std::cos(h), ry = std::sin(h);
    for (int i = 0; i < 2; ++i) {
        const float along = i ? 9.0f : -9.0f;
        Vehicle v;
        if (!spawnVehicle(plainCar(), vec(c.road.x + fx * along + rx * 1.6f, c.road.y + fy * along + ry * 1.6f, c.road.z + 0.4f), i ? h + kPi : h, &v) || !exists(v)) continue;
        takeOver(v);
        c.things.push_back(v);
        ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(v, TRUE);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
        if (!live(c)) return;
    }
    c.crash = 1;
}
void beginStreet(int which) {  // waits
    if (g_street || (g_call && g_call->phase != Phase::Offer)) return;
    const CallKind& k = kStreetKinds[which];
    Vector3 road;
    float h;
    if (!streetPlace(&road, &h, k.scene != Scene::Car)) return;
    const Store* by = &kStores[0];
    for (const Store& s : kStores) if (dist2(s.x, s.y, road.x, road.y) < dist2(by->x, by->y, road.x, road.y)) by = &s;
    Call* c = new Call;
    c->kind = &k, c->witnessed = true, c->phase = Phase::Driving;
    c->store = placeAt(road.x, road.y, *by, "On your patrol");
    c->t0 = c->since = g_clock;
    c->roll = float(randomInt(1000)) / 1000, c->stamina = 20 + randomInt(22);
    c->road = road, c->spot = besideRoad(road, h), c->hasSpot = true;
    g_street = c;
    g_streetPast.push_back(which);
    if (g_streetPast.size() > 3) g_streetPast.pop_front();
    if (streetIs(*c, "s_thief")) { if (!streetThief(*c, h)) { dropStreet(true); return; } }
    else if (streetIs(*c, "s_stuck")) { if (!streetStuck(*c, h)) { dropStreet(true); return; } }
    else if (k.scene == Scene::Car) spawnWheels(*c);
    else spawnSuspect(*c);
    if (!exists(c->ped)) { dropStreet(true); return; }
    if (streetIs(*c, "s_crash")) { streetWrecks(*c, h); if (g_street != c) return; }
    log(fmt("street: %s, %.0f m away", k.title, double(dist3(posOf(c->ped), posOf(me())))));
}
void askStreet(int which) {  // the player picked one from the menu. Waits.
    if (!g_duty || g_call) return;
    dropStreet();
    for (int i = 0; i < 12 && !g_street && !g_call; ++i) beginStreet(which), WAIT(120);
    if (g_street) say(kStreetKinds[which].title, "Up the road from here. Keep your eyes open.", Tone::Info, 5);
    else say(kStreetKinds[which].title, "No good spot on this road. Try again further on.");
}
int chooseStreet() {
    int total = 0;
    const auto fits = [](int i) { return std::find(g_streetPast.begin(), g_streetPast.end(), i) == g_streetPast.end(); };
    for (int i = 0; i < kStreetCount; ++i) if (fits(i)) total += kStreetKinds[i].weight;
    int at = randomInt(std::max(1, total));
    for (int i = 0; i < kStreetCount; ++i) if (fits(i) && (at -= kStreetKinds[i].weight) < 0) return i;
    return 0;
}

void tearOff(Call& c) {  // past the player and on
    if (c.halted) return;
    c.halted = true;
    TASK::TASK_VEHICLE_DRIVE_WANDER(c.ped, c.wheels, 34.0f, kReckless, FALSE);
}
// The player has seen it: from here on it's a case like any other.
void noticeStreet() {
    if (!g_street || g_call) return;
    Call* c = g_street;
    g_street = nullptr, g_call = c, g_nextCall = -1;
    log(fmt("street: the player sees it (%s)", c->kind->title));
    c->t0 = g_clock, c->triedAt = -10;
    setPhase(*c, c->kind->scene == Scene::Hurt ? Phase::Care : Phase::Search);
    const bool drives = exists(c->wheels) && vehicleOf(c->ped) == c->wheels;
    mark(*c, drives ? mapMarkerAddForEntity(c->wheels, VH_MARKER_OBJECTIVE) : mapMarkerAddForEntity(c->ped, VH_MARKER_OBJECTIVE));
    sound(L"offer");
    if (streetIs(*c, "s_racer")) tearOff(*c), c->why = c->top < 18 ? std::string("Street racing") : fmt("Street racing, %d mph", int(mph(c->top) + 0.5f));
    static const struct { const char* line; const char* what; } kSeen[] = {
        {"s_mug", "Someone is being robbed, right in front of you."}, {"s_brawl", "Two people are fighting in the street."}, {"s_snatch", "That one just grabbed a purse and is running."},
        {"s_thief", "That car is being stolen."}, {"s_racer", "That car is way over the limit."}, {"s_hurt", "Someone is on the ground, and a friend is waving at you."},
        {"s_drunk", "That car can't keep its lane."}, {"s_stuck", "A car broke down, and the driver could use a hand."}, {"s_crash", "Two cars hit each other, and somebody is hurt."}};
    for (const auto& s : kSeen) if (streetIs(*c, s.line)) say(c->kind->title, s.what, c->kind->scene == Scene::Hurt || c->stuck ? Tone::Info : Tone::Bad, 6);
    if (!c->stuck) radio(streetIs(*c, "s_drunk") ? "reckless" : streetIs(*c, "s_crash") ? "s_hurt" : c->kind->line);
    if (streetIs(*c, "s_snatch")) runAway(*c);
}

void updateStreet(double dt) {
    if (!g_street) {
        if (caseBusy()) g_nextStreet = std::max(g_nextStreet, g_clock + 40);
        if (!g_duty || !S.street) { g_nextStreet = -1; return; }
        if (g_nextStreet < 0) g_nextStreet = g_clock + 60 + randomInt(80);
        if (g_call && g_call->phase != Phase::Offer) g_nextStreet = std::max(g_nextStreet, g_clock + 45);  // some quiet after a case
        float home;
        if (g_clock < g_nextStreet || G.open || M.open || (stationNear(posOf(me()), &home), home < 70)) return;
        g_nextStreet = g_clock + 100 + randomInt(140);
        beginStreet(chooseStreet());
        return;
    }
    Call& c = *g_street;
    if (!g_duty || (g_call && g_call->phase != Phase::Offer)) { dropStreet(); return; }
    if (!exists(c.ped) || isDown(c.ped)) { dropStreet(); return; }
    const Vector3 here = posOf(me()), at = posOf(c.ped);
    const double age = g_clock - c.t0;
    c.away = dist3(here, at);
    if (c.away > 340 || (age > 150 && !inSight(at))) { dropStreet(); return; }
    updateWrecks(c);
    if (c.frozen) {
        if (g_clock - c.orderAt > 0.4) c.orderAt = g_clock, c.frozen = !settle(c.ped, c.spot, c.away);
        if (c.frozen) return;
        c.orderAt = -10;
    }
    updateExtras(c, c.away, dt);
    const Extra* other = c.extras.empty() ? nullptr : &c.extras[0];
    const bool thief = streetIs(c, "s_thief"), inside = vehicleOf(c.ped).valid();
    weave(c);
    if (c.kind->scene == Scene::Hurt) lieDown(c);
    else if (streetIs(c, "s_mug") && other && exists(other->ped)) {
        if (c.away < 120 && g_clock - c.orderAt > 7) {
            c.orderAt = g_clock;
            if (personOf(c.ped).gun == 2) { if (c.outs++ == 0) arm(c.ped, kPistol, 30); menace(c.ped, other->ped); }
            else TASK::TASK_TURN_PED_TO_FACE_ENTITY(c.ped, other->ped, 6000, 0, 0, 0), suspectSays(c.ped, "fight");
        }
    } else if (thief && c.away < 85) {
        if (!inside) {
            if (g_clock - c.orderAt > 8) c.orderAt = g_clock, enter(c.ped, c.wheels, -1, 1.6f), VEHICLE::SET_VEHICLE_ALARM(c.wheels, TRUE);
        } else if (!c.halted) {
            c.halted = true;
            VEHICLE::SET_VEHICLE_ENGINE_ON(c.wheels, TRUE, TRUE, FALSE);
            TASK::TASK_VEHICLE_DRIVE_WANDER(c.ped, c.wheels, 17.0f, kReckless, FALSE);
        }
    }
    if (streetIs(c, "s_racer") && inside) {  // comes the player's way first
        c.top = std::max(c.top, speedOf(c.wheels));
        if (c.away < 45) tearOff(c);
        // One order that follows the player along: given anew, any driving order brakes the car to a stop first.
        else if (!c.halted && g_clock - c.orderAt > 40) c.orderAt = g_clock, TASK::TASK_VEHICLE_MISSION_PED_TARGET(c.ped, c.wheels, me(), 4, 30.0f, kReckless, 6.0f, 0.0f, TRUE);
    }
    if (g_call) return;  // dispatch is waiting for an answer
    const float far_ = exists(c.wheels) || !c.things.empty() ? 65.0f : 50.0f;
    float x, y;
    const bool see = c.away < 14 || (c.away < far_ && toScreen(vec(at.x, at.y, at.z + 0.6f), &x, &y) && inView(x, y) && ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(me(), exists(c.wheels) && inside ? Entity(c.wheels) : Entity(c.ped), FALSE, FALSE));
    if (!see || (thief && !inside && c.away > 25)) c.nearSince = -1;
    else if (c.nearSince < 0) c.nearSince = g_clock;
    else if (g_clock - c.nearSince > 0.5) c.nearSince = -1, noticeStreet();
}
