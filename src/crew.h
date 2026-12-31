// Several suspects in one case. The case has one main suspect, whom its phase is about; the others are extras who fight, run
// or give up on their own, and take the main one's place whenever the player is busy with them. Included once, inside the
// plugin's namespace; job fiber only (the questions at the top are asked by the HUD too).

bool isMate(const Extra& e) { return e.role == Role::Hostile && exists(e.ped) && !isDown(e.ped); }
bool inCuffs(const Extra& e) { return isMate(e) && (e.mood == Mood::Held || e.mood == Mood::Aboard); }
bool loose(const Extra& e) { return isMate(e) && e.mood != Mood::Held && e.mood != Mood::Aboard && e.mood != Mood::Gone; }
int looseOnes(const Call& c) { int n = 0; for (const Extra& e : c.extras) n += loose(e); return n; }
int heldOnes(const Call& c) { int n = 0; for (const Extra& e : c.extras) n += inCuffs(e); return n; }

// The hands-up clip on one of the extras: raised, then held there. Each has settings of their own, as the game may still
// read them after the call.
alignas(16) AnimParams g_extraAnim[6];
void handsUp(Extra& e, size_t i) {
    if (e.hands == 2 || PED::IS_PED_RAGDOLL(e.ped)) { if (e.hands == 2 && PED::IS_PED_RAGDOLL(e.ped)) e.hands = 0; return; }
    const uint32_t dict = kHandsDict[PED::IS_PED_MALE(e.ped) ? 0 : 1];
    AnimParams& a = g_extraAnim[i % std::size(g_extraAnim)];
    if (e.hands == 0) {
        STREAMING::REQUEST_ANIM_DICT(int(dict));
        if (STREAMING::HAS_ANIM_DICT_LOADED(int(dict))) playClip(e.ped, a, dict, kHandsUp, 2667, false), e.hands = 1, e.handAt = g_clock;
    } else if (g_clock - e.handAt > 2.55) {
        playClip(e.ped, a, dict, kHandsIdle, -1, true);
        e.hands = 2;
    }
}

void yield(Extra& e) {
    log("crew: one of them gives up");
    e.mood = Mood::Yield, e.hands = 0, e.next = -10, e.downSince = e.farSince = e.nearBy = -1;
    WEAPON::SET_CURRENT_PED_WEAPON(e.ped, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
    TASK::CLEAR_PED_TASKS(e.ped, TRUE, FALSE);
    suspectSays(e.ped, "giveup");
}
// One of them has noticed the police and makes up their mind.
void stir(Call& c, Extra& e, bool atGunpoint) {
    const float quit = std::min(0.95f, c.kind->quit * (atGunpoint ? 1.45f : 1.0f)), rest = std::max(0.01f, 1 - c.kind->quit);
    e.roll = float(randomInt(1000)) / 1000;
    e.stamina = 18 + randomInt(24), e.next = -10, e.downSince = e.farSince = -1, e.burst = false;
    if (e.roll < quit) { yield(e); return; }
    e.mood = e.roll < quit + (1 - quit) * c.kind->run / rest ? Mood::Run : Mood::Fight;
    e.cause |= e.mood == Mood::Run ? kFled : kAssault;
    log(e.mood == Mood::Run ? "crew: one of them runs" : "crew: one of them fights");
}
void stirAll(Call& c, bool atGunpoint) {
    for (Extra& e : c.extras) if (isMate(e) && (e.mood == Mood::Wait || e.mood == Mood::Ride)) stir(c, e, atGunpoint);
}
void morale(Call& c, float share) {  // seeing one of them down or in handcuffs
    for (Extra& e : c.extras) if (isMate(e) && e.mood == Mood::Fight && e.away < 60 && chance(share)) yield(e);
}
void cuffMate(Call& c, Extra& e) {  // by an officer of a unit, or the partner
    e.mood = Mood::Held, e.next = -10;
    TASK::CLEAR_PED_TASKS(e.ped, TRUE, FALSE);
    PED::SET_ENABLE_HANDCUFFS(e.ped, TRUE, FALSE);
    Person& w = personOf(e.ped);
    pockets(w, e.cause);
    e.who = w.name;
    const int more = looseOnes(c) + (c.phase >= Phase::Fleeing && c.phase <= Phase::GivingUp);
    log("crew: an officer handcuffs one");
    say(w.name, more ? fmt("In handcuffs. %d more to go.", more) : "In handcuffs.", Tone::Good, 4);
    morale(c, 0.3f);
}

Mood moodOf(const Call& c) {  // the main one's, in the words of the others
    return c.phase == Phase::Fighting ? Mood::Fight : c.phase == Phase::Running ? Mood::Run : c.phase == Phase::GivingUp ? Mood::Yield : c.phase >= Phase::Custody ? Mood::Held : Mood::Wait;
}
// The main suspect and one of the others change places.
void trade(Call& c, size_t i) {
    Extra& e = c.extras[i];
    const Mood was = moodOf(c);
    const Phase now = e.mood == Mood::Run ? Phase::Running : e.mood == Mood::Yield ? Phase::GivingUp : e.mood == Mood::Fight ? Phase::Fighting : Phase::Custody;
    std::swap(c.ped, e.ped), std::swap(c.cause, e.cause), std::swap(c.who, e.who), std::swap(c.roll, e.roll), std::swap(c.stamina, e.stamina);
    std::swap(c.spot, e.spot), std::swap(c.frozen, e.frozen), std::swap(c.hands, e.hands), std::swap(c.downSince, e.downSince);
    e.mood = was, e.next = -10, e.farSince = c.farSince = -1, e.nearBy = -1, c.walkSince = -1, c.aimed = 0;
    setPhase(c, now);
    c.orderAt = -10;
    if (now == Phase::Custody) c.nextTalk = g_clock + 3;
    mark(c, mapMarkerAddForEntity(c.ped, now == Phase::Custody ? VH_MARKER_FRIENDLY : VH_MARKER_OBJECTIVE));
}
// The one the player deals with is the case's main suspect: whoever is much closer than the one before, and somebody who is
// still free once that one is in handcuffs.
void chooseFocus(Call& c) {
    if (c.extras.empty() || c.cuffing) return;
    const bool held = c.phase == Phase::Custody;
    const bool parked = c.phase == Phase::Seated && !vehicleOf(me()).valid();  // out again to deal with somebody else
    if (!held && !parked && c.phase != Phase::Running && c.phase != Phase::Fighting && c.phase != Phase::GivingUp) return;
    int best = -1;
    float least = 1e9f;
    for (size_t i = 0; i < c.extras.size(); ++i) {
        const Extra& e = c.extras[i];
        if (!loose(e) || e.frozen || e.mood < Mood::Fight || vehicleOf(e.ped).valid()) continue;
        const float cost = e.away - (e.mood == Mood::Yield ? 8.0f : 0.0f);
        if (cost < least) least = cost, best = int(i);
    }
    if (best >= 0 && parked && c.extras[size_t(best)].away < 12) { trade(c, size_t(best)); return; }
    if (best >= 0 && !parked && (held || (c.extras[size_t(best)].away < 7 && c.extras[size_t(best)].away + 2.5f < c.away))) trade(c, size_t(best));
}
// The main one is out of the case, DOWN or gone. Another takes their place; false when there is nobody left.
bool nextSuspect(Call& c, bool down) {
    int best = -1;
    float least = 1e9f;
    for (size_t i = 0; i < c.extras.size(); ++i) {
        const Extra& e = c.extras[i];
        if (!isMate(e) || e.mood == Mood::Gone || (!down && e.mood == Mood::Ride)) continue;  // gone together
        const float cost = e.away + (inCuffs(e) ? 1e5f : 0);
        if (cost < least) least = cost, best = int(i);
    }
    if (best < 0) return false;
    Extra& e = c.extras[size_t(best)];
    if (e.mood == Mood::Wait || e.mood == Mood::Ride) stir(c, e, false);
    if (e.mood == Mood::Aboard) e.mood = Mood::Held;
    const Ped old = c.ped;
    trade(c, size_t(best));
    c.extras.erase(c.extras.begin() + best);
    if (exists(old)) g_litter.push_back({old, -1});
    const bool more = c.phase != Phase::Custody;
    if (down) ++c.downs, say("Suspect down", more ? "There are more of them." : "The others are in handcuffs.", more ? Tone::Bad : Tone::Info, 4);
    else ++c.gone, say("One got away", more ? "The others are still here." : "You still have the others.", Tone::Bad, 4);
    if (down) morale(c, 0.35f);
    return true;
}

// Leaning out of the car and shooting: a few seconds at a time, and seldom a hit.
void shootFromCar(Call& c, Extra& e) {
    if (!c.kind->armed || g_clock < e.next) return;
    if (g_clock - c.since < 6) { e.next = c.since + 6 + randomInt(4); return; }
    if (e.burst) {
        e.burst = false, e.next = g_clock + 4 + randomInt(6);
        TASK::CLEAR_PED_TASKS(e.ped, TRUE, FALSE);
        return;
    }
    if (e.away > 48) { e.next = g_clock + 1; return; }
    arm(e.ped, kPistol, 90);
    PED::SET_PED_ACCURACY(e.ped, 6);
    TASK::TASK_DRIVE_BY(e.ped, me(), Vehicle{}, vec(0, 0, 0), 70.0f, 70, FALSE, Hash(0xC6EE6B4Cu));
    e.burst = true, e.next = g_clock + 3.5, e.cause |= kAssault;
    if (!c.fired_) c.fired_ = true, log("chase: shots from the car"), radio("shotscar");
}
void updateMate(Call& c, Extra& e, size_t i, double dt) {
    const Ped p = me();
    const Vector3 at = posOf(e.ped);
    e.away = dist3(posOf(p), at);
    const Vehicle in = vehicleOf(e.ped);
    const bool limp = PED::IS_PED_RAGDOLL(e.ped) != 0, due = g_clock > e.next;
    if (in.valid() && (e.mood == Mood::Fight || e.mood == Mood::Run || e.mood == Mood::Yield)) {
        if (due) e.next = g_clock + 3, TASK::TASK_LEAVE_ANY_VEHICLE(e.ped, 0, 0);
        return;
    }
    if (e.mood == Mood::Fight || e.mood == Mood::Run) {  // knocked over: on their feet again they have had enough
        if (limp) { if (e.downSince < 0) e.downSince = g_clock; return; }
        if (e.downSince >= 0) {
            const bool stunned = g_clock - e.downSince > 1.2;
            e.downSince = -1, e.next = -10;
            if (stunned && (e.away < 14 || unitNear(at, 9))) { yield(e); return; }
        }
    }
    switch (e.mood) {
    case Mood::Wait:
        if (c.phase > Phase::Fleeing && c.phase <= Phase::Custody) stir(c, e, false);
        else if (c.phase == Phase::Fleeing && c.away > 40) stir(c, e, false);  // left behind
        break;
    case Mood::Ride:
        if (c.phase == Phase::Fleeing && in == c.wheels) shootFromCar(c, e);
        else if (!in.valid()) stir(c, e, false);
        break;
    case Mood::Fight: {
        const int most = ENTITY::GET_ENTITY_MAX_HEALTH(e.ped, FALSE), now = ENTITY::GET_ENTITY_HEALTH(e.ped);
        if (most > 0 && now * 2 < most && e.roll < 0.85f) { yield(e); break; }
        if (!due || e.away > 95) break;
        e.next = g_clock + 5;
        if (PED::IS_PED_IN_COMBAT(e.ped, p)) break;
        if (c.kind->armed) arm(e.ped, kPistol, 90);
        Ped target = p;
        if (e.away > 45) for (const Extra& o : c.extras) if (o.role == Role::Officer && exists(o.ped) && !isDown(o.ped)) target = o.ped;
        attack(e.ped, target);
        break;
    }
    case Mood::Run: {
        const bool chased = unitNear(at, 25);
        if (due) e.next = g_clock + 8, PED::SET_PED_FLEE_ATTRIBUTES(e.ped, 2, FALSE), TASK::TASK_FLEE_PED(e.ped, p, 18, 0);
        TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(e.ped, 3.0f);
        if (e.away < 30 || chased) e.stamina -= dt;
        if (e.stamina <= 0 && (e.away < 22 || unitNear(at, 12))) { yield(e); break; }
        if (e.away < 190 || unitNear(at, 90) || airOver(at)) { e.farSince = -1; break; }
        if (e.farSince < 0) e.farSince = g_clock;
        else if (g_clock - e.farSince > 9) {
            log("crew: one of them is gone");
            e.mood = Mood::Gone, ++c.gone;
            say("One got away", c.phase == Phase::Custody && !looseOnes(c) ? "You still have the others." : "Get the others.", Tone::Bad, 4);
        }
        break;
    }
    case Mood::Yield:
        handsUp(e, i);
        if (e.away < 60 || unitNear(at, 25)) e.farSince = -1;
        else if (e.farSince < 0) e.farSince = g_clock;
        else if (g_clock - e.farSince > 5) e.mood = Mood::Run, e.next = -10, e.stamina = 15, e.farSince = -1;
        break;
    case Mood::Held:  // follows once nobody else is left, and waits until then
        if (limp || !due) break;
        e.next = g_clock + 3;
        if (c.phase == Phase::Custody && in.valid()) TASK::TASK_LEAVE_ANY_VEHICLE(e.ped, 0, 0);
        else if (c.phase == Phase::Custody && !looseOnes(c) && e.away > 5 && e.away < 90) TASK::TASK_GO_TO_ENTITY(e.ped, p, -1, 2.4f + 0.9f * float(i), e.away > 10 ? 2.0f : 1.2f);
        else if (c.phase != Phase::Loading && c.phase != Phase::Seated && c.phase != Phase::Handover) TASK::TASK_STAND_STILL(e.ped, 5000);
        break;
    default: break;
    }
}
std::vector<Extra*> prisoners(Call& c) {  // the ones besides the main suspect
    std::vector<Extra*> l;
    for (Extra& e : c.extras) if (inCuffs(e)) l.push_back(&e);
    return l;
}
