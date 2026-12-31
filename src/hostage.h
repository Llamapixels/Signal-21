// Someone holds a gun on somebody else. The officer talks them down, or the SWAT team goes in. Included once, inside the
// plugin's namespace; job fiber only.

// How they take what is said depends on who they are: scared, angry or cold. The notebook shows it before anything is said.
const char* const kTempers[] = {"Voice is shaking, keeps looking at the road", "Shouts at everyone, waves the gun about", "Calm. Short answers, eyes on the officer"};
struct Words { const char* label; const char* desc; float calm[3], trust[3]; const char* heard[3]; };
const Words kWords[] = {
    {"Ask for their name", "Makes them a person, not a suspect.", {-0.06f, -0.02f, -0.02f}, {0.15f, 0.09f, 0.05f},
     {"Gives a first name, barely loud enough", "Shouts the name back", "Says names don't matter today"}},
    {"Ask what happened", "Lets them get it off their chest.", {-0.05f, -0.15f, 0.04f}, {0.12f, 0.24f, 0.02f},
     {"Never meant for it to go this far", "Goes on about being cheated out of a job", "Won't explain a thing"}},
    {"Promise nobody rushes in", "Shows them you're not a threat.", {-0.19f, -0.04f, -0.05f}, {0.18f, 0.04f, 0.07f},
     {"Breathes slower, lowers the gun a little", "Doesn't believe a word of it", "Nods, but the gun stays up"}},
    {"Offer a deal", "Something in return for the hostage.", {-0.04f, 0.10f, -0.13f}, {0.10f, -0.03f, 0.26f},
     {"Asks if that would really help", "Gets louder at the word deal", "Listens. Wants to know what's in it for them"}},
    {"Ask how the hostage is", "Reminds them that somebody else is scared too.", {-0.05f, -0.03f, -0.02f}, {0.14f, 0.08f, 0.05f},
     {"Looks at the hostage and says sorry", "Says the hostage is fine, for now", "Won't say, and looks away"}},
};
constexpr int kWordCount = int(std::size(kWords));

Extra* hostageOf(Call& c) {
    for (Extra& e : c.extras) if (e.role == Role::Victim) return &e;
    return nullptr;
}
bool facingOff() { return g_call && g_call->phase == Phase::Standoff && exists(g_call->ped); }
bool swatHere();  // in units.h
float swatFrom(const Vector3& at);
constexpr double kBreachMax = 12;  // they act from where they are by then

// A gun held on somebody, standing still: on the way to a point behind them at no speed at all, or the arms come down on arrival.
void menace(Ped a, Ped b) {
    const Vector3 at = posOf(a), it = posOf(b);
    const float dx = it.x - at.x, dy = it.y - at.y, d = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
    TASK::TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD(a, vec(at.x - dx / d * 3, at.y - dy / d * 3, at.z), vec(it.x, it.y, it.z + 0.45f), 0.0f, 0.5f, 0, 0, Hash(0), Entity{});
}
void beginStandoff(Call& c) {
    c.tension = 0.42f, c.trust = 0;
    c.orderAt = -10;
    arm(c.ped, kPistol, 60);
    PED::SET_PED_ACCURACY(c.ped, 25);
    note(c, kTempers[c.temper]);
    log("hostage: the officer is here");
}
void freeHostage(Call& c, bool safe) {
    Extra* h = hostageOf(c);
    if (!h || !exists(h->ped) || isDown(h->ped)) return;
    h->role = Role::Bystander, h->at = g_clock + 1e6;
    TASK::CLEAR_PED_TASKS(h->ped, TRUE, FALSE);
    if (safe && !vehicleOf(me()).valid()) TASK::TASK_GO_TO_ENTITY(h->ped, me(), -1, 3.5f, 3.0f);
    else TASK::TASK_FLEE_PED(h->ped, c.ped, 18, 0);
    c.saved = true;
    c.hostage = h->ped;
    suspectSays(h->ped, "scared");
    log(safe ? "hostage: let go" : "hostage: runs");
}
void breakDown(Call& c) {  // it goes wrong
    log("hostage: they have had enough");
    say("They've had enough", "Get the hostage out of there.", Tone::Bad, 5);
    freeHostage(c, false);
    fight(c);
}
void letGoOfHostage(Call& c) {
    freeHostage(c, true);
    say("The hostage is out", "They let them go.", Tone::Good, 5);
    radio("freed");
    if (chance(0.55f + 0.4f * c.trust)) giveUp(c);
    else runAway(c);
}
// Something is said, and it takes them a moment.
bool speak(double secs) {
    Call* const c = g_call;
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(me(), c->ped, 1200, 0, 0, 0);
    WAIT(DWORD(secs * 1000));
    return g_call == c && facingOff();
}
void sayWords(int i) {  // waits
    if (!facingOff() || !speak(2.4)) return;
    Call& c = *g_call;
    const Words& w = kWords[i];
    const float worth = 1.0f / float(1 << std::min(3, c.words[i]));  // said again it means less
    ++c.words[i];
    const float calm = w.calm[c.temper], trust = w.trust[c.temper];
    c.tension = clampf(c.tension + (calm < 0 ? calm * worth : calm), 0, 1);
    c.trust = clampf(c.trust + (trust > 0 ? trust * worth : trust), 0, 1);
    note(c, worth < 0.6f ? (calm < 0 ? "Has heard that before" : w.heard[c.temper]) : w.heard[c.temper]);
    sound(L"tick");
}
float releaseChance(const Call& c) { return clampf((c.trust - 0.2f) * 1.9f - std::max(0.0f, c.tension - 0.35f), 0, 0.97f); }
void askRelease() {  // waits
    if (!facingOff() || !speak(3)) return;
    Call& c = *g_call;
    if (chance(releaseChance(c))) { letGoOfHostage(c); return; }
    c.tension = clampf(c.tension + 0.12f, 0, 1), c.trust = std::max(0.0f, c.trust - 0.04f);
    note(c, "Won't let them go yet");
    sound(L"no", 0.7f);
}
void orderDrop() {  // waits
    if (!facingOff() || !speak(1.6)) return;
    Call& c = *g_call;
    if (chance(clampf(c.trust * 0.7f + (c.temper == 0 ? 0.2f : 0) - c.tension * 0.35f, 0, 0.9f))) { letGoOfHostage(c); return; }
    c.tension = clampf(c.tension + 0.26f, 0, 1);
    note(c, "Holds the gun tighter");
    sound(L"no", 0.7f);
}
void sendSwatIn() {  // waits
    if (!facingOff()) return;
    if (!swatHere()) { say("SWAT", "The team isn't in position yet."); return; }
    Call& c = *g_call;
    if (c.breachAt > 0) return;
    c.breachAt = g_clock;
    log(fmt("hostage: SWAT goes in from %.0f m", double(swatFrom(posOf(c.ped)))));
    radio("breach");
    say("SWAT", "They're moving in. Stay back.", Tone::Info, 4);
}
void breach(Call& c) {  // the team is on them
    const bool clean = chance(0.5f + 0.25f * c.trust + 0.3f * (1 - c.tension));
    log(clean ? "hostage: SWAT took them down" : "hostage: SWAT went in and it turned into a fight");
    freeHostage(c, false);
    if (clean && goLimp(c.ped, 2600, 3000)) {
        giveUp(c);
        say("SWAT has them", "Make the arrest.", Tone::Good, 4);
    } else fight(c);
}

void updateStandoff(Call& c, double dt, bool aiming, bool onFoot) {
    Extra* h = hostageOf(c);
    if (!h || !exists(h->ped)) { fight(c); return; }
    if (isDown(h->ped)) {
        if (!c.harmed) c.harmed = true, say("The hostage is hit", "Stop them.", Tone::Bad, 5), note(c, "The hostage was hit");
        fight(c);
        return;
    }
    if (c.frozen || h->frozen) return;
    float rise = 0.0016f;  // nobody can stand like this for ever
    const Vehicle mine = exists(g_myCar) ? g_myCar : Vehicle{};
    static double nextEar = 0;
    static bool loud = false;
    if (g_clock > nextEar || nextEar > g_clock + 2) nextEar = g_clock + 1, loud = mine.valid() && dist3(posOf(mine), posOf(c.ped)) < 70 && lit(mine) && vehicleOf(me()) == mine;
    if (loud) rise += 0.010f;
    if (aiming) rise += 0.030f;
    if (onFoot && c.away < 5) rise += 0.060f;
    if (!onFoot && c.away < 14) rise += 0.020f;
    c.tension = clampf(c.tension + rise * float(dt), 0, 1);
    if (c.breachAt > 0) {
        const double t = g_clock - c.breachAt;
        const float gap = swatFrom(posOf(c.ped));
        if ((t > 1.2 && gap < 3.2f) || t > kBreachMax) { breach(c); return; }
        if (gap > 900) c.breachAt = -1;  // the team is gone
        c.tension = std::min(c.tension, 0.99f);  // it's decided by how they do, not by the clock
    }
    if (c.tension >= 1) { breakDown(c); return; }
    if (PED::IS_PED_RAGDOLL(c.ped)) {  // a stun gun, or a good shot at the arm
        freeHostage(c, false);
        giveUp(c);
        return;
    }
    if (g_clock - c.orderAt > 25) c.orderAt = g_clock, menace(c.ped, h->ped);
    if (!onFoot || c.away > 9) h->hands = h->hands == 2 && g_clock - h->handAt > 40 ? 0 : h->hands;
}
