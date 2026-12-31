// The partner: an officer who rides along, walks with the player, helps in a chase or a fight and does the papers at a stop.
// Included once, inside the plugin's namespace; job fiber only.

struct Partner {
    Ped ped;
    std::string name;
    double told = -10, apartAt = -1, next = 0;
    int marker = 0;
} g_partner;

bool partnerWith() { return exists(g_partner.ped) && !isDown(g_partner.ped); }
bool partnerNear(const Vector3& p, float r) { return partnerWith() && !vehicleOf(g_partner.ped).valid() && dist3(posOf(g_partner.ped), p) < r; }
void partnerGone() {
    if (g_partner.marker) mapMarkerRemove(g_partner.marker);
    if (exists(g_partner.ped)) g_litter.push_back({g_partner.ped, -1});
    g_partner = Partner{};
}
void sendPartnerHome() {
    if (!exists(g_partner.ped)) return;
    const Ped p = g_partner.ped;
    if (vehicleOf(p).valid()) TASK::TASK_LEAVE_ANY_VEHICLE(p, 0, 0);
    else TASK::CLEAR_PED_TASKS(p, TRUE, FALSE), TASK::TASK_WANDER_STANDARD(p, 10.0f, 10);
    say("Partner", g_partner.name + " heads back to the station.", Tone::Info, 4);
    partnerGone();
}
int seatFor(Vehicle v) {  // beside the driver, or in the back when there's room to spare
    for (int s : {0, 1, 2}) if (VEHICLE::IS_VEHICLE_SEAT_FREE(v, s)) return s;
    return -9;
}
void callPartner() {  // waits
    if (!g_duty || partnerWith()) return;
    const Ped p = me();
    const Vector3 from = offsetOf(p, 1.5f, -7, 0);
    Vector3 at = from, near_;
    if (pavementNear(from, &near_) && dist3(near_, from) < 12) at = near_;
    float z;
    if (groundZ(at.x, at.y, at.z, &z)) at.z = z;
    const uint64_t* uniform = kCrews[g_stationCrew].model;
    const int sex = randomInt(2);
    Ped o;
    if (!spawnPed(uniform[sex] ? uniform[sex] : uniform[1 - sex], at, headingOf(p), &o) || !exists(o)) { say("Partner", "Nobody is free right now. Try again in a moment.", Tone::Bad); return; }
    if (!g_duty) { deleteEntity(o); return; }
    calm(o);
    PED::SET_PED_CAN_RAGDOLL(o, TRUE);
    arm(o, kPistol, 200);
    WEAPON::SET_CURRENT_PED_WEAPON(o, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
    g_partner = Partner{};
    g_partner.ped = o;
    g_partner.name = "Officer " + std::string(pick(kLast));
    log("made: partner " + idOf(o));
    say("Partner", g_partner.name + " rides with you now.", Tone::Good);
}

// Somebody from the traffic a stop holds up, going at an officer with a wrench: the game does that. They calm down and go back,
// unless the player hit them first. Whoever belongs to a case is left alone, and so is anyone with a gun.
void keepThePeace() {
    static double next = 0;
    static Entity last;
    static double lastAt = -100;
    if (!g_duty || g_clock < next) return;
    next = g_clock + 0.5;
    const Ped p = me();
    std::vector<Ped> ours = {p};
    if (partnerWith()) ours.push_back(g_partner.ped);
    for (const Unit& u : g_units) for (const Ped o : u.crew) if (exists(o)) ours.push_back(o);
    for (const Entity e : around(posOf(p), 30, What::People)) {
        if (e == p || isDown(e) || ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) || !PED::IS_PED_IN_MELEE_COMBAT(e) || ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(e, p, TRUE, FALSE)) continue;
        bool atUs = false;
        for (const Ped o : ours) atUs = atUs || PED::IS_PED_IN_COMBAT(e, o);
        if (!atUs) continue;
        log("peace: someone from the traffic is sent off");
        TASK::CLEAR_PED_TASKS(e, TRUE, FALSE);
        if (e == last && g_clock - lastAt < 25) TASK::TASK_FLEE_PED(e, p, 18, 0);  // back again: now they really leave
        last = e, lastAt = g_clock;
    }
}

void updatePartner() {
    Partner& a = g_partner;
    if (!a.ped.valid() || g_clock < a.next) return;
    a.next = g_clock + 0.25;
    if (!exists(a.ped)) { log("partner: the game removed them"); partnerGone(); return; }
    if (!g_duty) { sendPartnerHome(); return; }
    if (isDown(a.ped)) {
        radio("officerdown");
        say("Officer down", a.name + " is hurt. Call an ambulance.", Tone::Bad, 8);
        partnerGone();
        return;
    }
    const Ped p = me(), o = a.ped;
    const Vehicle mine = vehicleOf(p), theirs = vehicleOf(o);
    const Vector3 here = posOf(p), at = posOf(o);
    const float away = dist3(here, at);
    if (mine.valid()) {
        if (theirs == mine) {
            a.apartAt = -1;
            if (a.marker) mapMarkerRemove(a.marker), a.marker = 0;
            return;
        }
        if (a.apartAt < 0) a.apartAt = g_clock, a.told = -10;
        const int seat = seatFor(mine);
        if (seat == -9) {
            if (away > 160) say("Partner", "No seat for " + a.name + ".", Tone::Info), partnerGone();
            return;
        }
        const double apart = g_clock - a.apartAt;
        if ((away > 28 || apart > 9) && !G.open) {
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(o, FALSE, FALSE);
            PED::SET_PED_INTO_VEHICLE(o, mine, seat);
            a.apartAt = g_clock;
        } else if (g_clock - a.told > 6) {
            a.told = g_clock;
            WEAPON::SET_CURRENT_PED_WEAPON(o, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
            enter(o, mine, seat, 2.0f);
        }
        return;
    }
    if (a.apartAt >= 0) a.apartAt = -1, a.told = -10;
    if (!a.marker) a.marker = mapMarkerAddForEntity(o, VH_MARKER_FRIENDLY);
    if (theirs.valid()) {
        if (g_clock - a.told > 4) a.told = g_clock, TASK::TASK_LEAVE_ANY_VEHICLE(o, 0, 0);
        return;
    }
    const bool active = g_call && exists(g_call->ped) && !g_call->hidden && g_call->kind->scene != Scene::Hurt;
    const Phase ph = active ? g_call->phase : Phase::Offer;
    if (active && ph >= Phase::Talking && ph <= Phase::Handover && ph != Phase::Fleeing && dist3(at, posOf(g_call->ped)) < 120) {
        officerActs(o, a.told, 0.5f);
        return;
    }
    if (away > 55 && g_clock - a.told > 3) {  // lost them on the way: catches up out of view
        const Vector3 to = offsetOf(p, 1, -9, 0);
        float z;
        if (groundZ(to.x, to.y, here.z - 1, &z)) ENTITY::SET_ENTITY_COORDS(o, vec(to.x, to.y, z), FALSE, FALSE, FALSE, FALSE, -1), a.told = -10;
    }
    if (g_clock - a.told > (away > 9 ? 2 : 4) && away > 3.2f) {
        a.told = g_clock;
        WEAPON::SET_CURRENT_PED_WEAPON(o, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
        TASK::TASK_GO_TO_ENTITY(o, p, -1, 2.0f, away > 8 ? 3.0f : 1.4f);
    }
}
