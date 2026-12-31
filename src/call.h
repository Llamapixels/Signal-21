// Calls and stops: everything between meeting a suspect and closing the case. Included once, inside the plugin's
// namespace; job fiber only. There is one case at a time, whether dispatch sent it or the player began it.

enum class Phase { Offer, Driving, Search, PullOver, Talking, Care, Standoff, Fleeing, Running, Fighting, GivingUp, Custody, Loading, Seated, Handover };
enum class End { Booked, Transport, Down, Lost, Late, Cancelled, Quiet, Handled, Released };
enum class Scene { Lone, Brawl, Talk, Car, Shootout, Hurt, Dispute, Hunt, Alarm, Heist, Hostage };

// QUIT and RUN are the shares of people who give up and who run; the rest fight.
struct CallKind {
    const char* title; const char* line; const char* go;  // on the card, dispatch's words, what to do on the way
    Scene scene;
    const char* crime; int months;  // what they are booked for besides what the officer finds out
    float quit, run;
    bool armed;
    int pay, rank, weight;
    bool shop = false;  // happens at the store itself; the others can be anywhere in the streets around it
};
const CallKind kKinds[] = {
    {"Armed robbery", "call", "Drive to the store", Scene::Lone, "Armed robbery", 60, 0.34f, 0.40f, true, 200, 0, 5, true},
    {"Person with a gun", "gun", "Drive to the scene", Scene::Lone, "Brandishing a firearm", 24, 0.32f, 0.26f, true, 210, 0, 4},
    {"Fight in progress", "brawl", "Drive to the scene", Scene::Brawl, "Battery", 6, 0.55f, 0.33f, false, 170, 0, 4},
    {"Suspicious person", "odd", "Drive to the scene", Scene::Talk, "", 0, 0.80f, 0.17f, false, 120, 0, 4},
    {"Wanted person", "wanted", "Drive to the last sighting", Scene::Talk, "", 0, 0.45f, 0.40f, true, 180, 0, 3},
    {"Drunk and disorderly", "rowdy", "Drive to the scene", Scene::Talk, "", 0, 0.72f, 0.14f, false, 120, 0, 4},
    {"Stolen vehicle", "stolen", "Follow the tracker", Scene::Car, "", 0, 0.22f, 0.70f, false, 220, 0, 5},
    {"Reckless driver", "reckless", "Find the car", Scene::Car, "Reckless driving", 1, 0.68f, 0.30f, false, 170, 0, 5},
    {"Officer needs help", "help", "Get to the officers", Scene::Shootout, "Attempted murder of an officer", 240, 0, 0.12f, true, 320, 1, 3},
    {"Person down", "hurt", "Drive to the scene", Scene::Hurt, "", 0, 1, 0, false, 150, 0, 3},
    {"Shoplifter", "shoplift", "Drive to the store", Scene::Lone, "Theft", 3, 0.30f, 0.65f, false, 140, 0, 4, true},
    {"Vehicle break-in", "carbreak", "Drive to the scene", Scene::Lone, "Vehicle burglary", 9, 0.34f, 0.56f, false, 160, 0, 4},
    {"Disturbance", "dispute", "Drive to the scene", Scene::Dispute, "Battery", 6, 0.78f, 0.17f, false, 150, 0, 5},
    {"Suspect at large", "hunt", "Drive to the search area", Scene::Hunt, "Robbery", 36, 0.36f, 0.50f, false, 230, 0, 5},
    {"Burglar alarm", "alarm", "Drive to the store", Scene::Alarm, "Burglary", 18, 0.40f, 0.52f, false, 150, 0, 4, true},
    {"Robbery crew", "crew", "Drive to the store", Scene::Heist, "Armed robbery", 60, 0.26f, 0.44f, true, 340, 1, 4, true},
    {"Armed and on the road", "armed", "Follow the tracker", Scene::Car, "Armed robbery", 60, 0.34f, 0.60f, true, 300, 1, 4},
    {"Hostage situation", "hostage", "Drive to the scene", Scene::Hostage, "Taking a hostage", 120, 0.50f, 0.25f, true, 380, 1, 3},
};
// What the player runs into on patrol, without a call. In street.h.
const CallKind kStreetKinds[] = {
    {"Mugging", "s_mug", "", Scene::Lone, "Robbery", 30, 0.28f, 0.60f, false, 150, 0, 4},
    {"Street fight", "s_brawl", "", Scene::Brawl, "Battery", 6, 0.50f, 0.40f, false, 130, 0, 4},
    {"Purse snatcher", "s_snatch", "", Scene::Lone, "Robbery", 18, 0, 1, false, 140, 0, 4},
    {"Car thief", "s_thief", "", Scene::Car, "", 0, 0.25f, 0.70f, false, 170, 0, 4},
    {"Street racer", "s_racer", "", Scene::Car, "Street racing", 1, 0.55f, 0.44f, false, 130, 0, 4},
    {"Someone needs help", "s_hurt", "", Scene::Hurt, "", 0, 1, 0, false, 110, 0, 3},
    {"Drunk driver", "s_drunk", "", Scene::Car, "Reckless driving", 1, 0.80f, 0.18f, false, 150, 0, 4},
    {"Stranded driver", "s_stuck", "", Scene::Talk, "", 0, 0.96f, 0.03f, false, 110, 0, 4},
    {"Car crash", "s_crash", "", Scene::Hurt, "", 0, 1, 0, false, 160, 0, 3},
};
constexpr int kStreetCount = int(std::size(kStreetKinds));
constexpr int kKindCount = int(std::size(kKinds));
const CallKind kTrafficStop = {"Traffic stop", "stop", "", Scene::Car, "", 0, 0.75f, 0.2f, false, 0, 0, 0};
const CallKind kStreetStop = {"Street stop", "stop", "", Scene::Talk, "", 0, 0.75f, 0.2f, false, 0, 0, 0};

enum class Role { Hostile, Victim, Officer, Bystander };
// What a suspect besides the main one is up to.
enum class Mood { Wait, Ride, Fight, Run, Yield, Held, Aboard, Gone };
struct Extra {
    Ped ped; Role role; Vector3 spot; bool frozen; double at; unsigned cause = 0; std::string who;
    Mood mood = Mood::Wait;
    float roll = 0, away = 1e9f;
    double stamina = 30, next = -10, downSince = -1, farSince = -1, handAt = 0, nearBy = -1;
    int hands = 0, seat = -9;
    bool burst = false;  // shooting out of the car right now
};
bool isTalk(const CallKind& k) { return k.scene == Scene::Talk || k.scene == Scene::Dispute; }

struct Call {
    Phase phase = Phase::Offer;
    const CallKind* kind = &kKinds[0];
    const Store* store = nullptr;         // none when the player began it
    double t0 = 0, since = 0, limit = 0;  // offered, this phase began, how long to get there
    float straight = 0, away = 0;         // metres at the start, and to the suspect now
    Vector3 spot, road;
    bool hasSpot = false, frozen = false, onScene = false, fired = false, gaveUpOnce = false, cuffing = false;
    Ped ped;
    bool ours = true;   // we placed them; false: one of the game's own people
    int tries = 0;
    double triedAt = -10, orderAt = -10, nextTalk = 0, farSince = -1, aimed = 0, walkSince = -1, downSince = -1;
    float roll = 0;     // how they take it: gives up, runs or fights
    double stamina = 40;
    int hands = 0;      // the hands-up clip: 0 to load, 1 raising, 2 held
    Vehicle car;        // the one that takes them in
    int seat = 1;
    int marker = 0;
    Vehicle wheels;     // the one they drive
    std::string why;    // the reason for a stop
    unsigned cause = 0; // what there is against them
    double boltAt = -1, bailAt = -1, slowSince = -1, tiredAt = 0, closeSince = -1, outAt = -1;
    int outs = 0;  // times they rammed their way out
    bool halted = false, asked = false, out = false, consent = false, refused = false;
    int ticket = 0;
    Vector3 pull;
    std::vector<Extra> extras;
    std::vector<std::string> notes;  // the officer's notebook, newest last
    std::string who;                 // their name once it's known
    bool hidden = false, nobody = false;  // the officer doesn't know where they are yet; nobody is there at all
    const Known* look = nullptr;          // the description dispatch gave
    double hintAt = 0, nearSince = -1, airSince = -1;
    bool witnessed = false;               // the player saw it happen; nobody sent them
    int downs = 0, gone = 0;              // of several suspects: dead, and away
    bool fired_ = false, ram = false, walkedUp = false;  // they shot from the car; units may ram; the officer is at the window
    double spunAt = -10, spinUntil = -1;  // turned round by a hit in the rear
    float spin = 0;
    int spins = 0;
    float tension = 0.45f, trust = 0;     // with a hostage: hostage.h
    int temper = 0, words[8] = {};
    bool saved = false, harmed = false;   // what became of the hostage
    Ped hostage;
    float top = 0;  // the fastest a street racer went, before and after the player saw them
    double breachAt = -1;                 // SWAT is on the way in
    double sniffAt = -1;                  // the dog was asked to go round the car
    int file = 0;                         // work the player picked: which kind, in cases.h
    bool named = false, innocent = false; // they are known by name, as AS; and it's the wrong person
    Person as;
    int dest = -1;                        // the station a prisoner has to go to
    float ambushAt = -1;                  // metres into the drive
    bool warned = false;
    bool hood = false;                    // of the car that broke down: up
    int crash = 0;                        // two cars at the scene: 1 they still have to meet, 2 on their way, 3 they did
    double crashAt = 0;
    float apart = 1e9f;
    int moved = 0, strays = 0;            // how often the ambush changed roads; and found none to follow
    bool stuck = false, fixed = false, tried = false;  // their car broke down; it runs again; the officer had a look
    double swerveAt = 0;                  // a drunk driver in the lane
    float swerve = 0;
    std::vector<Entity> things;           // wrecks and the like, put away with the case
};
Call* g_call = nullptr;
Call* g_street = nullptr;  // something going on near the player that they haven't noticed yet
bool live(const Call& c) { return g_call == &c || g_street == &c; }
std::deque<const Store*> g_recent;
bool byDispatch() { return g_call && g_call->store; }

// Units on the way, in units.h.
enum class Job { Transport, Backup, Medics, Impound, Air, Roadblock, Swat, Dog };
bool sendUnit(Job job, const Vector3& to, Entity subject);
bool unitComing(Job job);
bool unitNear(const Vector3& p, float r);
bool airOver(const Vector3& p);   // the helicopter has them in view
void policeCars(std::vector<Vehicle>* out);  // the units in the chase
bool personPageOpen();            // in menu.h
bool partnerWith();               // in partner.h: riding along right now
void noticeStreet();              // in street.h
void workOver(int file, End how, bool held, bool wrong, const std::string& name);  // in cases.h
void askStreet(int which);

// Several suspects in one case, in crew.h.
bool isMate(const Extra& e);      // one of them, alive
bool loose(const Extra& e);
bool inCuffs(const Extra& e);
int looseOnes(const Call& c);     // both without the main one
int heldOnes(const Call& c);
void stirAll(Call& c, bool atGunpoint);
void morale(Call& c, float share);
bool nextSuspect(Call& c, bool down);
void chooseFocus(Call& c);
void updateMate(Call& c, Extra& e, size_t i, double dt);
void updateStandoff(Call& c, double dt, bool aiming, bool onFoot);  // in hostage.h
void menace(Ped a, Ped b);
void handsUp(Extra& e, size_t i);
void inCustody(Call& c);
void beginStandoff(Call& c);

// The settings PLAY_ENTITY_SCRIPTED_ANIM reads (the first 8 bytes are the struct's header). Layout from VISE's notes on the
// native's code and from ViceHook's animation page. A duration of 0 ends the clip on its first tick.
struct AnimParams {
    uint64_t header = 0;
    uint32_t dict = 0, clip = 0;
    float phase = 0, rate = 1, weight = 1;
    uint32_t filter = 0;
    float blendIn = 0.2f, blendOut = 0.2f;  // seconds
    int32_t duration = -1;                  // -1: until stopped
    uint32_t sync[2] = {}, extra = 0;
    uint64_t flags = 1;                     // loop
    uint64_t flags2 = 1, ik = 0x8000;       // as the game's scripts and ViceHook fill them in
    float blendInOverride = -1;
    uint8_t rest[0xAC] = {};
};
static_assert(offsetof(AnimParams, rate) == 0x14 && offsetof(AnimParams, blendIn) == 0x20 && offsetof(AnimParams, duration) == 0x28 &&
              offsetof(AnimParams, flags) == 0x38 && offsetof(AnimParams, blendInOverride) == 0x50 && sizeof(AnimParams) == 0x100);
alignas(16) AnimParams g_suspectAnim, g_officerAnim;  // the game may read them after the call
void playClip(Ped p, AnimParams& a, uint32_t dict, uint32_t clip, int ms, bool loop) {
    a = AnimParams{};
    a.dict = dict, a.clip = clip, a.duration = ms, a.flags = loop ? 1 : 0;
    TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, Any(&a));
}
constexpr uint32_t kHandsDict[2] = {0x4E8AA0C8u, 0x9B529090u}, kHandsUp = 0xDA8F5F53u, kHandsIdle = 0x4C633D07u;
constexpr uint32_t kCuffDict = 0xF89EC4E3u, kCuffSuspect = 0x9BD7A810u, kCuffOfficer = 0x70DE28ADu;

// Knocks someone off their feet, with the settings block the game's own scripts pass (0x80 bytes).
struct RagdollRequest { uint32_t kind; int32_t minMs, maxMs, mode; uint8_t rest[0x70]; };
bool goLimp(Ped ped, int ms, int maxMs) {
    alignas(16) RagdollRequest r{0x4349E22Bu, ms, maxMs, 0, {}};
    return vh::invoke<BOOL>(0x54B629567F80CD9Aull, ped, Any(&r)) != 0;
}

bool isDown(Ped p) { return dead(p) || PED::IS_PED_FATALLY_INJURED(p) || PED::IS_PED_DEAD_OR_DYING(p, TRUE); }

// A shop for the next call. Out in the country few are in range: there a place from a while ago comes again before the drive gets
// long, and when it has to be long, it's to one of the three closest.
const Store* chooseStore(const Vector3& p) {
    const Range& r = kRanges[S.distance];
    const struct { float lo, hi; size_t fresh; } bands[] = {{r.lo, r.hi, 8}, {r.lo * 0.6f, r.hi * 1.6f, 8}, {r.lo * 0.6f, r.hi * 1.6f, 2}, {150, 1e9f, 2}};
    for (const auto& b : bands) {
        std::vector<const Store*> list;
        const auto lately = g_recent.end() - std::ptrdiff_t(std::min(g_recent.size(), b.fresh));
        for (const Store& s : kStores) {
            const float d = dist2(p.x, p.y, s.x, s.y);
            if (d >= b.lo && d <= b.hi && std::find(lately, g_recent.end(), &s) == g_recent.end()) list.push_back(&s);
        }
        if (list.empty()) continue;
        if (b.hi > 1e8f) {
            std::sort(list.begin(), list.end(), [&](const Store* a, const Store* c) { return dist2(p.x, p.y, a->x, a->y) < dist2(p.x, p.y, c->x, c->y); });
            list.resize(std::min(list.size(), size_t(3)));
        }
        return list[size_t(randomInt(int(list.size())))];
    }
    return nullptr;
}
int estimatePay(const Call& c) { return c.store ? int(float(c.kind->pay) + clampf(c.straight * 0.05f, 0, 200)) + (c.saved && !c.harmed ? 150 : 0) : 0; }

void mark(Call& c, int id) {
    if (c.marker) mapMarkerRemove(c.marker);
    c.marker = id;
}
void reveal(Call& c) {  // found: from here on they are on the map
    if (!c.hidden) return;
    c.hidden = false;
    if (exists(c.ped)) mark(c, mapMarkerAddForEntity(c.ped, VH_MARKER_OBJECTIVE));
    clearWaypoint();
    log("call: found them");
}
void setPhase(Call& c, Phase p) {
    c.phase = p, c.since = g_clock;
    if (p >= Phase::Talking) reveal(c);
}

int chooseKind() {
    int total = 0;
    static std::deque<int> last;
    const auto fits = [&](int i) { return (kKinds[i].scene != Scene::Hunt || looksKnown()) && unlocked(kKinds[i].rank) && std::find(last.begin(), last.end(), i) == last.end(); };
    for (int i = 0; i < kKindCount; ++i) if (fits(i)) total += kKinds[i].weight;
    int at = randomInt(std::max(1, total)), chosen = 0;
    for (int i = 0; i < kKindCount; ++i) if (fits(i) && (at -= kKinds[i].weight) < 0) { chosen = i; break; }
    last.push_back(chosen);
    if (last.size() > 4) last.pop_front();
    return chosen;
}
// Somewhere in the streets instead of right at a shop's door, so that calls don't all begin at the same places.
struct Place { Store s; std::string name; };
std::deque<Place> g_places;
const Store* placeAt(float x, float y, const Store& by, const std::string& name) {
    g_places.push_back({by, name});
    Place& p = g_places.back();
    p.s.x = x, p.s.y = y, p.s.name = p.name.c_str();
    if (g_places.size() > 24) g_places.pop_front();
    return &p.s;
}
void offerCall(int which, const Store* here_ = nullptr) {
    if (g_call || !g_duty) return;
    const Vector3 here = posOf(me());
    const Store* s = here_ ? here_ : chooseStore(here);
    if (!s) return;
    if (!here_) g_recent.push_back(s);
    if (g_recent.size() > 8) g_recent.pop_front();
    forgetStrangers();
    Call* c = new Call;
    c->kind = &kKinds[which >= 0 && which < kKindCount ? which : chooseKind()];
    if (!here_ && !c->kind->shop && chance(0.6f)) {
        const float a = float(randomInt(628)) / 100, r = 60 + float(randomInt(90));
        s = placeAt(s->x + r * std::cos(a), s->y + r * std::sin(a), *s, std::string("Near ") + s->name);
    }
    c->store = s;
    if (c->kind->scene == Scene::Hunt) c->look = looksKnown() ? &kKnown[randomInt(int(std::size(kKnown)))] : nullptr, c->hidden = c->look != nullptr;
    if (c->kind->scene == Scene::Alarm) c->hidden = true, c->nobody = chance(0.4f);
    c->t0 = c->since = g_clock;
    c->straight = c->away = dist2(here.x, here.y, s->x, s->y);
    c->limit = 180 + c->straight / 6;
    c->roll = float(randomInt(1000)) / 1000;
    c->stamina = 22 + randomInt(24);
    g_call = c;
    g_nextCall = -1;
    sound(L"offer");
    g_radio.next.clear();
    push(c->kind == &kKinds[0] ? std::string("d_call_") + s->voice : std::string("d_") + c->kind->line);
    if (c->look) radioText(std::string("Suspect is a ") + (c->look->male ? "man" : "woman") + ". " + char(toupper(c->look->words[0])) + (c->look->words + 1) + ".");
    log(fmt("call: %s at %s, %.0f m away", c->kind->title, s->name, double(c->straight)));
    log(fmt("made: place %.1f %.1f", double(s->x), double(s->y)));
}
// Now and then something happens right where the player drives.
void offerNear() {
    static const char* const kLines[] = {"brawl", "dispute", "hurt", "rowdy", "carbreak", "odd"};
    const Vector3 here = posOf(me());
    const char* line = pick(kLines);
    for (int i = 0; i < 12; ++i) {
        Vector3 n;
        float h;
        if (!someRoad(here, 230, &n, &h) || dist2(n.x, n.y, here.x, here.y) < 100 || std::fabs(n.z - here.z) > 12) continue;
        const Store* by = &kStores[0];
        for (const Store& s : kStores) if (dist2(s.x, s.y, n.x, n.y) < dist2(by->x, by->y, n.x, n.y)) by = &s;
        for (int k = 0; k < kKindCount; ++k) if (!strcmp(kKinds[k].line, line)) { offerCall(k, placeAt(n.x, n.y, *by, "Just up the street")); return; }
    }
    offerCall(-1);
}
void offerAny() {
    if (chance(0.2f)) offerNear();
    else offerCall(-1);
}

void note(Call& c, const std::string& what) {
    if (std::find(c.notes.begin(), c.notes.end(), what) == c.notes.end()) c.notes.push_back(what);
    log("note: " + what);
}

// How a case ends: money, the career, a word on the radio, and everything put away.
int fineOf(const Call& c, std::string* what = nullptr);
void endCall(End how) {
    if (!g_call) return;
    Call* c = g_call;
    g_call = nullptr;
    mark(*c, 0);
    clearWaypoint();
    const bool held = how == End::Booked || how == End::Transport;
    struct Caught { std::string name; unsigned cause; };
    std::vector<Caught> others;
    if (held) for (const Extra& e : c->extras) if (inCuffs(e)) others.push_back({personOf(e.ped).name, e.cause & kArrestable});
    std::vector<Ped> forget;  // deleted once their record has been read
    if (exists(c->ped)) {
        ENTITY::SET_ENTITY_INVINCIBLE(c->ped, FALSE);
        if (how == End::Booked) forget.push_back(c->ped);
        else if (how != End::Transport) {  // the transport unit has them now
            if (c->ours) g_litter.push_back({c->ped, -1});
            else letGoOf(c->ped);
        }
    }
    if (exists(c->wheels) && !(c->wheels == g_myCar)) {
        if (c->ours) g_litter.push_back({c->wheels, -1});
        else letGoOf(c->wheels);
    }
    for (const Extra& e : c->extras) {
        if (!exists(e.ped)) continue;
        if (inCuffs(e) && how == End::Booked) forget.push_back(e.ped);
        else if (!(inCuffs(e) && how == End::Transport && vehicleOf(e.ped).valid())) g_litter.push_back({e.ped, -1});
    }
    for (const Entity e : c->things) if (exists(e)) g_litter.push_back({e, -1});
    C.down += c->downs;

    if (c->saved && exists(c->hostage) && isDown(c->hostage)) c->harmed = true;
    const float share = how == End::Booked ? 1.0f : how == End::Transport ? 0.7f : how == End::Down ? 0.5f : how == End::Handled ? 0.6f : 0;
    const unsigned cause = c->cause & kArrestable;
    const bool wrong = held && exists(c->ped) && personOf(c->ped).part == 2, nothing = held && others.empty() && (!cause || wrong);  // the one who was hit
    const bool onlyFine = nothing && exists(c->ped) && fineOf(*c) > 0;
    const int rank = rankIndex();
    int causes = held ? causePay(cause) : 0;
    for (const Caught& o : others) causes += causePay(o.cause);
    long long pay = nothing ? 0 : std::llround((float(estimatePay(*c)) + float(causes)) * share * (1 + 0.08f * float(rank)) * kPayMults[S.pay]);
    pay += std::llround(float(c->ticket) * kPayMults[S.pay]);
    const std::string name = c->who.empty() ? "The suspect" : c->who;
    if (nothing) {
        ++C.complaints;
        sound(L"no");
        banner("Released without charge", name + (wrong ? " was the one who got hit" : onlyFine ? " was due a ticket, not jail" : " did nothing wrong"), "A complaint goes on your record", Tone::Bad);
        saveCareer();
    } else if (pay > 0) {
        const bool paid = moneyGet(VH_MONEY_WALLET) >= 0 && (moneyAdd(VH_MONEY_WALLET, pay) || moneyAdd(VH_MONEY_CHECKING, pay));
        if (c->store || held || how == End::Down) ++C.calls;
        if (c->file == 1 && held) C.calls += 2;  // a case is worth three calls
        if (how == End::Down) ++C.down;
        else if (held) C.arrests += int(c->file != 3) + int(others.size());  // a prisoner of the station's is no arrest
        if (paid) C.earned += pay;
        log(fmt("call over: %s, pay %lld %s", how == End::Booked ? "booked" : how == End::Transport ? "transport" : how == End::Down ? "suspect down" : "handled", pay, paid ? "given" : "not taken by the wallet"));
        sound(L"done");
        const int now = rankIndex();
        std::string body = paid ? "+" + money(pay) : "Your wallet is full";
        if (held) body = listCauses(cause, c->kind->crime) + "  " + body;
        banner(how == End::Down ? (c->saved ? "The hostage is safe" : "Call closed") : held && !others.empty() ? fmt("%d suspects in custody", 1 + int(others.size())) : held && c->file == 3 ? "Prisoner delivered" : held ? "Suspect in custody" : c->ticket ? "Ticket written" : "Call handled", body,
               now > rank ? std::string("Promoted to ") + kRanks[now].name : now + 1 < kRankCount ? fmt("%d more call%s to %s", kRanks[now + 1].calls - C.calls, kRanks[now + 1].calls - C.calls == 1 ? "" : "s", kRanks[now + 1].name) : "", Tone::Good);
        if (held && c->file != 3) sendToCourt(c->who.empty() ? personOf(c->ped).name : c->who, cause, c->kind->months);
        for (const Caught& o : others) sendToCourt(o.name, o.cause, c->kind->months);
        saveCareer();
    } else if (how == End::Down) {
        ++C.down;
        saveCareer();
        banner("Suspect down", "No pay for this one", "", Tone::Info);
    } else if (how == End::Lost) {
        ++C.lost;
        saveCareer();
        sound(L"no");
        banner("Suspect got away", "No pay for this one", "", Tone::Bad);
    } else if (how == End::Late) {
        say("Call over", "It took too long. Another unit has it.", Tone::Bad);
    } else if (how == End::Cancelled) {
        say("Call cancelled", "Dispatch sent someone else.");
    }
    switch (how) {
    case End::Booked: case End::Transport:
        radio(nothing ? "nograce" : how == End::Booked ? "booked" : "loaded");
        if (pay > 0 && chance(0.35f)) answer("good");
        break;
    case End::Down: radio("down"); break;
    case End::Lost: radio(c->phase == Phase::Fleeing ? "lostcar" : "lost"); break;
    case End::Late: radio(c->kind == &kKinds[0] ? "late" : "cancel"); break;
    case End::Cancelled: radio("cancel"); break;
    case End::Handled: radio(c->kind->scene == Scene::Hurt ? "saved" : "handled"); break;
    case End::Released: radio("clear"); break;
    default: break;
    }
    if (g_duty && S.autoCall) g_nextCall = g_clock + 35 + randomInt(35);
    if (g_litByMod) post([] { if (g_litByMod && !g_call) setLights(g_myCar, false, true); });
    const int file = c->file;
    for (const Ped p : forget) deleteEntity(p);
    delete c;
    workOver(file, how, held && !nothing, nothing, name);
}

void acceptCall() {
    if (!g_call || g_call->phase != Phase::Offer) return;
    Call& c = *g_call;
    setPhase(c, Phase::Driving);
    c.t0 = g_clock;
    const Vector3 here = posOf(me());
    mark(c, mapMarkerAdd(vec(c.store->x, c.store->y, here.z), VH_MARKER_OBJECTIVE));
    setWaypoint(c.store->x, c.store->y, here.z);
    sound(L"ok");
    radio("ack");
}

// Where the suspect stands: the pavement by the road nearest the store. The game only knows it from nearby.
bool planSpot(Call& c, const Vector3& at) {
    const float d = dist2(at.x, at.y, c.store->x, c.store->y);
    Vector3 road, spot;
    float h = 0;
    const Vector3 place = vec(c.store->x, c.store->y, at.z);
    const bool known = (roadNear(place, &road, &h) && dist2(road.x, road.y, place.x, place.y) < 120) || (roadBy(place, 130, &road, &h) && dist2(road.x, road.y, place.x, place.y) < 140);
    if (!known) {
        if (d > 90) return false;  // it may load closer by
        if (!roadNear(at, &road, &h)) road = offsetOf(me(), 0, 30, 0);
    }
    spot = besideRoad(road, h);
    c.spot = spot, c.road = road, c.hasSpot = true;
    mark(c, mapMarkerAdd(spot, VH_MARKER_OBJECTIVE));
    setWaypoint(road.x, road.y, road.z);
    log(fmt("call: suspect at %.1f %.1f %.1f, planned from %.0f m", double(spot.x), double(spot.y), double(spot.z), double(d)));
    return true;
}
// Someone on the pavement, held still until the ground under them has loaded, or they would fall through the world. Waits.
bool placePed(uint64_t model, const Vector3& at, float heading, Ped* out) {
    if (!spawnPed(model, at, heading, out)) return false;
    calm(*out);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(*out, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(*out, TRUE);
    return true;
}
bool flooded(float x, float y, float z) {  // more than knee deep
    alignas(16) float top[4] = {-1e6f};
    return WATER::GET_WATER_HEIGHT_NO_WAVES(vec(x, y, z + 1), Any(uintptr_t(top))) && top[0] > z + 0.5f;
}
// Puts them on the ground once it's there, on the closest dry land should it be under water. The height from afar is only a guess.
bool settle(Ped p, Vector3& spot, float away) {
    if (away > 80 && !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(p)) return false;
    float z;
    if (!findGround(spot.x, spot.y, spot.z, &z)) return false;
    if (flooded(spot.x, spot.y, z)) {
        bool dry = false;
        for (float r = 8; r < 90 && !dry; r += 9) for (int k = 0; k < 8 && !dry; ++k) {
            const float x = spot.x + r * std::cos(float(k) * kPi / 4), y = spot.y + r * std::sin(float(k) * kPi / 4);
            float g;
            if (findGround(x, y, spot.z + 25, &g) && !flooded(x, y, g)) spot = vec(x, y, g), z = g, dry = true;
        }
        log(dry ? "place: moved out of the water" : "place: water all around");
    }
    if (std::fabs(posOf(p).z - 1 - z) > 0.35f) ENTITY::SET_ENTITY_COORDS(p, vec(spot.x, spot.y, z), FALSE, FALSE, FALSE, FALSE, -1);
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    spot.z = z;
    return true;
}
void addExtra(Call& c, uint64_t model, float dx, float dy, Role role) {  // waits
    const Vector3 at = vec(c.spot.x + dx, c.spot.y + dy, c.spot.z);
    Ped p;
    if (placePed(model, at, float(randomInt(628)) / 100, &p)) c.extras.push_back({p, role, at, true, -10});
}
void addMate(Call& c, float dx, float dy, Mood mood) {  // one more suspect, on foot. Waits.
    const size_t n = c.extras.size();
    addExtra(c, kSuspects[randomInt(int(std::size(kSuspects)))], dx, dy, Role::Hostile);
    if (c.extras.size() == n) return;
    c.extras.back().mood = mood, c.extras.back().cause = kCrime;
    if (c.kind->armed) personOf(c.extras.back().ped).gun = 2;
}
void addRider(Call& c, int seat) {  // one more suspect, in the car. Waits.
    Ped p;
    const Vector3 at = posOf(c.wheels);
    if (!spawnPed(kSuspects[randomInt(int(std::size(kSuspects)))], vec(at.x, at.y, at.z + 2), 0, &p) || !exists(p)) return;
    calm(p);
    PED::SET_PED_INTO_VEHICLE(p, c.wheels, seat);
    if (!live(c) || !(vehicleOf(p) == c.wheels)) { deleteEntity(p); return; }
    Extra e{p, Role::Hostile, at, false, -10};
    e.mood = Mood::Ride, e.seat = seat, e.cause = kCrime;
    personOf(p).gun = 2;
    c.extras.push_back(e);
}
void spawnSuspect(Call& c) {  // waits
    c.triedAt = g_clock;
    ++c.tries;
    const Scene scene = c.kind->scene;
    const Vector3 centre = c.spot;
    if (scene == Scene::Hunt && c.look) {  // somewhere around there, not at the marker
        for (int i = 0; i < 16; ++i) {
            Vector3 n, on;
            float h;
            if (!someRoad(centre, 120, &n, &h) || dist2(n.x, n.y, centre.x, centre.y) < 35 || std::fabs(n.z - centre.z) > 8) continue;
            on = besideRoad(n, h);
            c.spot = on;
            break;
        }
    }
    Ped ped;
    const int any = c.named ? 2 * randomInt(3) + int(!c.as.male) : randomInt(int(std::size(kSuspects)));  // men and women take turns in that list
    if (!placePed(kSuspects[c.look ? c.look->model : any], c.spot, float(randomInt(628)) / 100, &ped)) { c.spot = centre; return; }
    if (c.look && !wearKnown(ped, *c.look)) log("call: the described clothes didn't load; shown on the map instead"), c.look = nullptr, c.hidden = false;
    if (!live(c) || !exists(ped)) { deleteEntity(ped); return; }
    c.ped = ped;
    c.frozen = true;
    Person& who = personOf(ped);
    if (*c.kind->crime && scene != Scene::Dispute && !c.innocent) c.cause |= kCrime;
    if (c.named) who = c.as;
    else if (!strcmp(c.kind->line, "wanted")) who.warrant = chance(0.8f) ? pick(kWarrants) : nullptr, who.nervous = true;
    if (!strcmp(c.kind->line, "rowdy")) who.alcohol = 0.11f + float(randomInt(140)) / 1000, PED::_SET_PED_DRUNKNESS(ped, TRUE, 0.8f);
    if (!strcmp(c.kind->line, "odd") && chance(0.45f)) { if (chance(0.5f)) who.drug = pick(kDrugNames); else who.warrant = pick(kWarrants); who.nervous = true; }
    if (!strcmp(c.kind->line, "gun")) who.gun = 2;
    if (scene == Scene::Dispute) {
        addExtra(c, kSuspects[randomInt(int(std::size(kSuspects)))], 1.7f, 0.3f, Role::Victim);
        const int story = randomInt(int(std::size(kStories)));
        const bool first = chance(0.5f);
        const auto tell = [&](Person& w, bool began) {
            w.part = began ? 1 : 2;
            w.story = began ? kStories[story].starter : kStories[story].victim;
            w.marks = chance(0.25f) ? pick(kNoMarks) : began ? pick(kStarterMarks) : pick(kVictimMarks);
            w.warrant = nullptr, w.gun = 0;
        };
        tell(who, first || c.extras.empty());
        if (!c.extras.empty()) {  // at least one of them shows what happened
            Person& other = personOf(c.extras[0].ped);
            tell(other, !first);
            if (std::find(std::begin(kNoMarks), std::end(kNoMarks), who.marks) != std::end(kNoMarks)) other.marks = other.part == 1 ? pick(kStarterMarks) : pick(kVictimMarks);
        }
    }
    if (scene == Scene::Hunt && c.look) for (int i = 0; i < 2; ++i) addExtra(c, kSuspects[7 + randomInt(3)], centre.x - c.spot.x + 6 - 11 * float(i), centre.y - c.spot.y + 3 * float(i), Role::Bystander);
    if (c.kind->scene == Scene::Brawl) addExtra(c, kSuspects[randomInt(int(std::size(kSuspects)))], 1.3f, 0.4f, Role::Victim);
    if (c.kind->scene == Scene::Shootout) {
        for (int i = 0; i < 2; ++i) addMate(c, 2.5f + 2 * float(i), 1.5f - 3 * float(i), Mood::Fight);
        const uint64_t* m = kCrews[g_stationCrew].model;
        for (int i = 0; i < 2; ++i) if (m[i]) addExtra(c, m[i], -11 - 2 * float(i), 4 - 5 * float(i), Role::Officer);
    }
    const auto line = [&](const char* s) { return !strcmp(c.kind->line, s); };
    if (scene == Scene::Hostage) {
        who.gun = 2, c.temper = randomInt(3);
        addExtra(c, kSuspects[randomInt(int(std::size(kSuspects)))], 1.25f, 0, Role::Victim);
    }
    if (line("s_mug")) who.gun = chance(0.3f) ? 2 : 0;
    if (line("s_mug") || line("s_snatch")) addExtra(c, kSuspects[randomInt(int(std::size(kSuspects)))], 1.5f, 0.3f, Role::Victim);
    if (line("s_hurt") || line("s_crash")) addExtra(c, kSuspects[randomInt(int(std::size(kSuspects)))], 1.4f, 0.8f, Role::Victim);
    if (!c.hidden && !c.witnessed) mark(c, mapMarkerAddForEntity(ped, VH_MARKER_OBJECTIVE));
    log(fmt("call: suspect spawned, %d others", int(c.extras.size())));
    log("made: person " + idOf(c.ped));
}
uint64_t plainCar() {
    static const int kRides[] = {1, 2, 3, 4, 6, 7, 9, 11, 13};  // the plain versions of these models
    return kCars[kRides[randomInt(int(std::size(kRides)))]].model;
}
// The car dispatch is after: on the road out of the player's sight, already driving. Waits.
void spawnWheels(Call& c) {
    c.triedAt = g_clock;
    ++c.tries;
    const Vector3 here = posOf(me());
    Vector3 at;
    float h;
    if (!startPoint(here, 110, c.witnessed ? 190.0f : 260.0f, &at, &h)) return;
    Vehicle v;
    if (!spawnVehicle(plainCar(), vec(at.x, at.y, at.z + 0.5f), h, &v) || !exists(v)) return;
    takeOver(v);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
    Ped p;
    if (!spawnPed(kSuspects[randomInt(int(std::size(kSuspects)))], vec(at.x, at.y, at.z + 2), h, &p) || !exists(p)) { deleteEntity(v); return; }
    calm(p);
    PED::SET_PED_INTO_VEHICLE(p, v, -1);
    WAIT(150);
    if (!live(c) || !(vehicleOf(p) == v)) {
        deleteEntity(p), deleteEntity(v);
        return;
    }
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    c.ped = p, c.wheels = v, c.hasSpot = true;
    Person& who = personOf(p);
    const bool crew = !strcmp(c.kind->line, "armed"), racer = !strcmp(c.kind->line, "s_racer"), drunk = !strcmp(c.kind->line, "s_drunk"), stolen = crew || !strcmp(c.kind->line, "stolen");
    if (crew) {
        c.why = "Armed robbery suspects", c.cause |= kCrime | kStolenCar, who.gun = 2;
        for (int seat = 0; seat < 1 + int(chance(0.5f)); ++seat) addRider(c, seat);
    } else if (stolen) c.why = "Stolen vehicle", c.cause |= kStolenCar;
    else if (racer) c.why = "Street racing", c.cause |= kCrime;
    else {
        c.why = drunk ? "Swerving all over the road" : "Reckless driving", c.cause |= kCrime;
        if (drunk || chance(0.7f)) who.alcohol = 0.09f + float(randomInt(150)) / 1000;
        if (drunk) PED::_SET_PED_DRUNKNESS(p, TRUE, 0.8f);  // it shows once they get out
        PED::SET_DRIVER_ABILITY(p, 0.1f);
    }
    CarRecord& r = carOf(v);
    r.stolen = stolen;
    if (stolen) r.owner = fullName(chance(0.5f));
    PED::SET_DRIVER_AGGRESSIVENESS(p, stolen ? 0.4f : 1.0f);
    TASK::TASK_VEHICLE_DRIVE_WANDER(p, v, stolen ? 15.0f : racer ? 34.0f : drunk ? 14.0f : 23.0f, stolen ? 1074528293 : racer ? kReckless : 0, FALSE);
    if (!c.witnessed) mark(c, mapMarkerAddForEntity(v, VH_MARKER_OBJECTIVE)), clearWaypoint();
    log(fmt("call: their car is on the road at %.1f %.1f %.1f, %.0f m away", double(at.x), double(at.y), double(at.z), double(dist3(at, here))));
    log("made: car " + idOf(v) + ", driver " + idOf(p));
}

// A crew at a store: the driver waits at the curb with the engine running, the others are still by the door. Waits.
void spawnCrew(Call& c) {
    c.triedAt = g_clock;
    ++c.tries;
    Vector3 road = c.road;
    float h = 0;
    if (!roadNear(c.road, &road, &h)) road = c.road;
    if ((c.spot.x - road.x) * std::cos(h) + (c.spot.y - road.y) * std::sin(h) < 0) h += kPi;  // the store to their right
    Vehicle v;
    if (!spawnVehicle(plainCar(), vec(road.x + std::cos(h) * 2.4f, road.y + std::sin(h) * 2.4f, road.z + 0.5f), h, &v) || !exists(v)) return;
    takeOver(v);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(v, TRUE);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
    Ped p;
    if (!spawnPed(kSuspects[randomInt(int(std::size(kSuspects)))], vec(road.x, road.y, road.z + 2), h, &p) || !exists(p)) { deleteEntity(v); return; }
    calm(p);
    PED::SET_PED_INTO_VEHICLE(p, v, -1);
    WAIT(150);
    if (!live(c) || !(vehicleOf(p) == v)) { deleteEntity(p), deleteEntity(v); return; }
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    brake(p, v);
    c.ped = p, c.wheels = v;
    c.cause |= kCrime, c.why = "Getaway car";
    personOf(p).gun = 2;
    CarRecord& r = carOf(v);
    r.stolen = true, r.owner = fullName(chance(0.5f));
    for (int i = 0; i < 2; ++i) addMate(c, 1.2f * float(i), 1.0f - 1.6f * float(i), Mood::Wait);
    mark(c, mapMarkerAddForEntity(v, VH_MARKER_OBJECTIVE));
    log(fmt("call: a crew of %d at the store", 1 + int(c.extras.size())));
    log("made: car " + idOf(v) + ", driver " + idOf(p));
}

void runAway(Call& c) {
    if (c.phase == Phase::Running) return;
    log("call: the suspect runs");
    c.cause |= kFled;
    setPhase(c, Phase::Running);
    TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE);
    PED::SET_PED_FLEE_ATTRIBUTES(c.ped, 2, FALSE);  // on foot, not back to a car
    TASK::TASK_FLEE_PED(c.ped, me(), 18, 0);
    c.orderAt = g_clock, c.walkSince = -1;
    suspectSays(c.ped, "run");
    radio("run");
}
void giveUp(Call& c) {
    if (c.phase == Phase::GivingUp) return;
    log("call: the suspect gives up");
    setPhase(c, Phase::GivingUp);
    c.hands = 0, c.orderAt = -10, c.gaveUpOnce = true, c.downSince = -1;
    WEAPON::SET_CURRENT_PED_WEAPON(c.ped, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
    PED::SET_PED_MOVE_RATE_OVERRIDE(c.ped, 1);
    PED::_SET_PED_DRUNKNESS(c.ped, FALSE, 0);
    TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE);
    suspectSays(c.ped, "giveup");
    morale(c, 0.3f);
}
void fight(Call& c) {
    const bool gun = c.kind->armed || personOf(c.ped).gun == 2;
    log(gun ? "call: the suspect pulls a gun" : "call: the suspect swings at the officer");
    setPhase(c, Phase::Fighting);
    c.cause |= kAssault;
    TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE);
    if (gun) arm(c.ped, kPistol, 60);
    attack(c.ped, me());
    c.orderAt = g_clock;
    suspectSays(c.ped, "fight");
    if (gun) radio("shots");
}
// The suspect has noticed the officer. A gun pointed at them makes giving up more likely.
void react(Call& c, bool atGunpoint) {
    const float quit = std::min(0.95f, c.kind->quit * (atGunpoint ? 1.45f : 1.0f)), rest = std::max(0.01f, 1 - c.kind->quit);
    if (c.roll < quit) giveUp(c);
    else if (c.roll < quit + (1 - quit) * c.kind->run / rest) runAway(c);
    else fight(c);
    stirAll(c, atGunpoint);
}
// In their car: gone.
void driveOff(Call& c) {
    if (c.phase == Phase::Fleeing || !exists(c.wheels) || !exists(c.ped)) return;
    log("call: the driver takes off");
    setPhase(c, Phase::Fleeing);
    c.cause |= kFled;
    c.orderAt = g_clock, c.bailAt = c.slowSince = c.farSince = -1;
    c.tiredAt = g_clock + 60 + randomInt(80);
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(c.wheels, FALSE, FALSE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(c.wheels, TRUE, TRUE, FALSE);
    PED::SET_DRIVER_ABILITY(c.ped, 0.8f);
    PED::SET_DRIVER_AGGRESSIVENESS(c.ped, 1.0f);
    TASK::TASK_VEHICLE_MISSION_PED_TARGET(c.ped, c.wheels, me(), 8, 34.0f, kReckless, 500.0f, 0.0f, TRUE);
    suspectSays(c.ped, "run");
    mark(c, mapMarkerAddForEntity(c.wheels, VH_MARKER_OBJECTIVE));
    clearWaypoint();
    radio("chase");
    const Vehicle mine = vehicleOf(me());
    if (mine.valid() && VEHICLE::IS_VEHICLE_SIREN_ON(mine)) VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(mine, FALSE);
}
// Someone with something to hide has had enough of the questions.
void maybeBolt(Call& c, float share) {
    if (c.boltAt < 0 && c.phase == Phase::Talking && chance(share)) c.boltAt = g_clock + 0.6 + float(randomInt(12)) / 10;
}
// Something the car can be searched for. How they drove isn't: that takes their OK, or the dog.
bool searchable(const Call& c) {
    const bool onlyDriving = !strcmp(c.kind->line, "reckless") || !strcmp(c.kind->line, "s_racer") || !strcmp(c.kind->line, "s_drunk");
    return c.cause & kArrestable & ~(onlyDriving ? unsigned(kCrime) : 0u);
}
bool guilty(const Call& c) {
    const Person& w = personOf(c.ped);
    return w.part == 1 || w.warrant || w.drug || w.gun == 2 || w.alcohol >= 0.08f || (exists(c.wheels) && carOf(c.wheels).stolen);
}
void bolt(Call& c) {
    c.boltAt = -1;
    if (vehicleOf(c.ped).valid()) { driveOff(c); return; }
    if (c.roll > 0.93f) fight(c);
    else runAway(c);
}
void beginTalk(Call& c);
void orderHands() {
    if (!g_call || !exists(g_call->ped)) return;
    Call& c = *g_call;
    if (c.phase == Phase::Search) {
        WAIT(350);
        if (g_call != &c || !exists(c.ped) || c.phase != Phase::Search) return;
        if (isTalk(*c.kind)) beginTalk(c);
        else react(c, WEAPON::IS_PED_ARMED(me(), 4));
    }
}
void tackle() {
    if (!g_call || g_call->phase != Phase::Running || !exists(g_call->ped)) return;
    Call& c = *g_call;
    if (!goLimp(c.ped, 2200, 2600)) log("call: the tackle didn't take them down");
    c.stamina = 0;
    c.downSince = g_clock;
}

// Going through somebody's pockets on arrest: what turns up is added to CAUSE and put into words.
std::string pockets(Person& w, unsigned& cause) {
    std::string turned;
    const auto add = [&](unsigned bit, const std::string& what) { if (!(cause & bit)) turned += (turned.empty() ? "" : ", ") + what; cause |= bit; };
    w.idSeen = w.frisked = true;
    if (w.gun == 2) add(kWeapon, "an unlicensed pistol");
    if (w.drug) add(kDrugs, w.drug);
    if (w.warrant) add(kWarrant, std::string("a warrant for ") + w.warrant);
    return turned;
}
void inCustody(Call& c) {  // the main one is in handcuffs
    const Ped s = c.ped;
    TASK::CLEAR_PED_TASKS(s, TRUE, FALSE);  // the hands come down from the hands-up clip, and go behind the back
    PED::SET_ENABLE_HANDCUFFS(s, TRUE, FALSE);
    c.hands = 0;
    Person& w = personOf(s);
    c.who = w.name;
    const std::string turned = pockets(w, c.cause);
    if (!turned.empty()) say("Found on " + w.name, turned, Tone::Info, 7), c.notes.push_back("On arrest: " + turned);
    if (const int more = looseOnes(c)) say("One in handcuffs", fmt("%d more to go.", more), Tone::Good, 4);
    setPhase(c, Phase::Custody);
    c.orderAt = -10;
    c.nextTalk = g_clock + 3;
    mark(c, mapMarkerAddForEntity(s, VH_MARKER_FRIENDLY));
    sound(L"ok");
    radio("cuffed");
}
// Hands behind the back: officer and suspect play the two halves of one of the game's own arrests. Waits about 6 s.
void cuff() {
    if (!g_call || g_call->phase != Phase::GivingUp || !exists(g_call->ped)) return;
    Call& c = *g_call;
    const Ped p = me(), s = c.ped;
    bool hurry = false;  // no time for it by the book while the others shoot
    for (const Extra& e : c.extras) hurry = hurry || (isMate(e) && e.mood == Mood::Fight && e.away < 60);
    c.cuffing = true;
    WEAPON::SET_CURRENT_PED_WEAPON(p, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
    STREAMING::REQUEST_ANIM_DICT(int(kCuffDict));
    bool loaded = false;
    for (int i = 0; i < 40 && !(loaded = STREAMING::HAS_ANIM_DICT_LOADED(int(kCuffDict)) != 0); ++i) WAIT(50);
    if (me() != p || !exists(s)) { c.cuffing = false; return; }
    if (hurry) {
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(p, s, 500, 0, 0, 0);
        WAIT(900);
    } else if (loaded) {
        const float h = headingOf(p);
        const Vector3 at = offsetOf(p, 0, 0.46f, 0);  // right in front, facing away: tried out with tools/cuff
        float feet = at.z - 1;  // SET_ENTITY_COORDS takes the ground, GET_ENTITY_COORDS gives the hips
        groundZ(at.x, at.y, at.z - 1, &feet);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(s, FALSE, FALSE);
        ENTITY::SET_ENTITY_COORDS(s, vec(at.x, at.y, feet), FALSE, FALSE, FALSE, FALSE, -1);
        face(s, h);
        for (const Ped q : {p, s}) ENTITY::FREEZE_ENTITY_POSITION(q, TRUE), ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(q, q == p ? s : p, FALSE);
        WAIT(0);
        if (me() == p && exists(s)) face(s, h);
        playClip(s, g_suspectAnim, kCuffDict, kCuffSuspect, 6030, false);
        playClip(p, g_officerAnim, kCuffDict, kCuffOfficer, 6030, false);
        for (const double until = g_clock + 5.9; g_clock < until && me() == p && exists(s) && !isDown(s);) WAIT(0);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        if (exists(s)) ENTITY::FREEZE_ENTITY_POSITION(s, FALSE);
    } else {
        log("call: the cuffing clips didn't load; cuffed without them");
        WAIT(1200);
    }
    if (g_call != &c) return;
    c.cuffing = false;
    if (exists(s)) inCustody(c);
}

Vehicle carFor(const Vector3& here) {  // what the suspect can ride in: the patrol car, or the last car the player drove
    if (exists(g_myCar) && !dead(g_myCar) && dist3(posOf(g_myCar), here) < 12) return g_myCar;
    const Vehicle last = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    return exists(last) && !dead(last) && dist3(posOf(last), here) < 12 ? last : Vehicle{};
}
void loadSuspect() {
    if (!g_call || g_call->phase != Phase::Custody || !exists(g_call->ped)) return;
    Call& c = *g_call;
    c.car = carFor(posOf(me()));
    if (!c.car.valid()) return;
    std::vector<int> seats;
    for (int seat : {2, 1, 0}) if (VEHICLE::IS_VEHICLE_SEAT_FREE(c.car, seat)) seats.push_back(seat);
    const int people = 1 + heldOnes(c);
    if (seats.empty()) { say("No free seat", "Use another car, or request transport."); return; }
    if (int(seats.size()) < people) { say("Not enough seats", fmt("You have %d people in handcuffs. Request transport.", people), Tone::Info, 6); return; }
    c.seat = seats[0];
    setPhase(c, Phase::Loading);
    TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE);
    TASK::TASK_ENTER_VEHICLE(c.ped, c.car, 10000, c.seat, 1.0f, 1);
    size_t next = 1;
    for (Extra& e : c.extras) {
        if (!inCuffs(e)) continue;
        e.seat = seats[next++], e.mood = Mood::Held;
        TASK::CLEAR_PED_TASKS(e.ped, TRUE, FALSE);
        TASK::TASK_ENTER_VEHICLE(e.ped, c.car, 10000, e.seat, 1.0f, 1);
    }
}
void routeToBooking() {
    const Station& s = kStations[g_call && g_call->dest >= 0 ? g_call->dest : stationNear(posOf(me()))];
    setWaypoint(s.cx, s.cy, s.cz);
}
void bookSuspect() {  // waits
    if (!g_call || g_call->phase != Phase::Seated) return;
    g_fade = 1;
    WAIT(450);
    if (g_call) endCall(End::Booked);
    WAIT(250);
    g_fade = 0;
}
// The van really comes: units.h drives it here, seats the prisoner and closes the case. Should no road lead to the player,
// the case closes at once instead, so a call can never hang.
void requestTransport() {  // waits
    if (!g_call || (g_call->phase != Phase::Custody && g_call->phase != Phase::Seated)) return;
    Call& c = *g_call;
    if (c.dest >= 0) { say("Prisoner transfer", "You are the transport this time.", Tone::Info, 4); return; }
    radio("van");
    if (exists(c.ped)) {
        if (c.phase == Phase::Seated) TASK::TASK_LEAVE_ANY_VEHICLE(c.ped, 0, 0);
        else TASK::TASK_STAND_STILL(c.ped, 120000);
    }
    for (Extra& e : c.extras) if (inCuffs(e)) {
        if (vehicleOf(e.ped).valid()) TASK::TASK_LEAVE_ANY_VEHICLE(e.ped, 0, 0);
        else TASK::TASK_STAND_STILL(e.ped, 120000);
        e.mood = Mood::Held;
    }
    setPhase(c, Phase::Handover);
    c.orderAt = -10;
    clearWaypoint();
    if (sendUnit(Job::Transport, posOf(c.ped), c.ped)) {
        answer("van");
        say("Transport requested", heldOnes(c) ? "Wait here with the suspects." : "Wait here with the suspect.");
        return;
    }
    log("transport: no road for it here; closed at once");
    if (g_call == &c) {
        if (exists(c.ped)) g_litter.push_back({c.ped, -1});
        endCall(End::Transport);
    }
}
void requestBackup() {
    if (!g_duty) return;
    radio("backup");
    if (sendUnit(Job::Backup, g_call && exists(g_call->ped) ? posOf(g_call->ped) : posOf(me()), g_call ? g_call->ped : Ped{})) answer("backup");
    else say("Backup", "No unit can reach you here.", Tone::Bad);
}
void requestMedics() {
    if (!g_duty) return;
    Ped patient;
    if (g_call && g_call->phase == Phase::Care) patient = g_call->ped;
    else for (const Entity e : around(posOf(me()), 25, What::People)) if (!(e == me()) && isDown(e)) { patient = e; break; }
    radio("medics");
    if (sendUnit(Job::Medics, exists(patient) ? posOf(patient) : posOf(me()), patient)) answer("medics");
    else say("Ambulance", "It can't reach you here.", Tone::Bad);
}
Entity g_hit;  // the car the plate reader found
// What is in front of the player: the car they follow, or the person they walk up to.
struct Ahead { Vehicle car; double since = -1, readAt = 0, seen = 0; bool offer = false; float top = 0; Ped person; } g_ahead;
struct GoingHome { Ped ped; Vehicle car; double at; };  // on their way back to their car after a stop
std::vector<GoingHome> g_goHome;
void updateGoingHome() {
    for (size_t i = g_goHome.size(); i-- > 0;) {
        const GoingHome h = g_goHome[i];
        const bool in = exists(h.ped) && exists(h.car) && vehicleOf(h.ped) == h.car;
        if (in && g_clock - h.at > 2) TASK::TASK_VEHICLE_DRIVE_WANDER(h.ped, h.car, 14.0f, 1074528293, FALSE);
        if ((in && g_clock - h.at > 2) || !exists(h.ped) || !exists(h.car) || g_clock - h.at > 30) g_goHome.erase(g_goHome.begin() + std::ptrdiff_t(i));
    }
}
Vehicle g_lastStopped;  // the car of the last stop, for impounding after the case is closed
void requestImpound() {
    if (!g_duty) return;
    Vehicle v = g_call && exists(g_call->wheels) ? g_call->wheels : g_lastStopped;
    if (!exists(v) || dist3(posOf(v), posOf(me())) > 60) {
        v = Vehicle{};
        float best = 14;
        for (const Entity e : around(posOf(me()), 14, What::Cars)) {
            const float d = dist3(posOf(e), posOf(me()));
            if (d < best && !(e == g_myCar) && !exists(driverOf(e))) best = d, v = e;
        }
    }
    if (!exists(v)) { say("Impound", "Stand next to an empty car."); return; }
    if (exists(driverOf(v))) { say("Impound", "Someone is still in it. Get them out first."); return; }
    takeOver(v);
    radio("tow");
    if (sendUnit(Job::Impound, posOf(v), v)) answer("tow");
    else say("Impound", "No unit can reach you here.", Tone::Bad);
}

// ---------------------------------------------------------------------------------------------- stops

Call* beginCase(const CallKind& kind, Ped who, Vehicle car) {
    forgetStrangers();
    Call* c = new Call;
    c->kind = &kind;
    c->ped = who, c->wheels = car;
    c->ours = false;
    c->t0 = c->since = g_clock;
    c->roll = float(randomInt(1000)) / 1000;
    c->stamina = 20 + randomInt(24);
    c->hasSpot = true;
    g_call = c;
    g_nextCall = -1;
    ++C.stops;
    calm(who);
    if (exists(car)) takeOver(car);
    return c;
}

// The road ahead of a car: a place at its edge to stop at, a little right of where the car drives now.
Vector3 kerbAhead(Vehicle v, float ahead) {
    const Vector3 at = posOf(v), f = facing(v), far_ = offsetOf(v, 0, ahead, 0);
    Vector3 n0, n1;
    float h0, h1;
    if (roadNear(at, &n0, &h0) && roadNear(far_, &n1, &h1) && dist2(n1.x, n1.y, far_.x, far_.y) < 16 && dist2(n0.x, n0.y, at.x, at.y) < 16) {
        const float h = headingOf(v);
        if (std::cos(h0 - h) < 0) h0 += kPi;
        if (std::cos(h1 - h) < 0) h1 += kPi;
        const float side = (at.x - n0.x) * std::cos(h0) + (at.y - n0.y) * std::sin(h0);  // how far right of the line it drives
        const float s = clampf(side, -3, 9) + 2.4f;
        return vec(n1.x + std::cos(h1) * s, n1.y + std::sin(h1) * s, n1.z);
    }
    return vec(far_.x + f.y * 2.2f, far_.y - f.x * 2.2f, at.z);
}
const char* const kReasons[] = {"Broken tail light", "Ran a red light", "Rolled through a stop sign", "Swerving in the lane", "No signal on a lane change", "Following too closely"};

void stopCar(Vehicle v, float topSpeed) {  // the player's lights are on behind it
    const Ped d = driverOf(v);
    if (!exists(d) || d == me()) return;
    if (!g_call && g_street && g_street->wheels == v) noticeStreet();
    const bool wanted = g_call && g_call->wheels == v;
    if (g_call && !wanted) return;
    Call& c = wanted ? *g_call : *beginCase(kTrafficStop, d, v);
    CarRecord& r = carOf(v);
    const Person& who = personOf(d);
    if (!wanted) {
        c.why = r.read && r.stolen ? "Plate reader: stolen" : r.read && who.warrant ? "Plate reader: owner is wanted" : r.read && !r.registered ? "Expired registration"
                : mph(topSpeed) > 58 ? fmt("Speeding, %d mph", int(mph(topSpeed))) : pick(kReasons);
        c.kind = &kTrafficStop;
        const float share = (r.stolen ? 0.55f : 0) + (who.warrant ? 0.25f : 0) + (who.gun == 2 ? 0.15f : 0) + (who.drug || who.alcohol >= 0.08f ? 0.10f : 0) + 0.03f;
        if (chance(share)) c.boltAt = g_clock + 1.2 + randomInt(4);
        radio("stop");
    } else if (c.roll >= c.kind->quit) {
        c.boltAt = g_clock + 0.8 + randomInt(3);
    }
    note(c, c.why);
    setPhase(c, Phase::PullOver);
    c.orderAt = -10, c.slowSince = -1;
    mark(c, mapMarkerAddForEntity(v, VH_MARKER_OBJECTIVE));
    clearWaypoint();
    log(fmt("stop: %s, %s", c.why.c_str(), wanted ? "the car of the call" : "from traffic"));
}
void pullOver() {  // the prompt: lights on, no siren, and the car in front has to stop
    const Ahead a = g_ahead;
    const Vehicle mine = vehicleOf(me());
    if (!exists(a.car) || !mine.valid()) return;
    setLights(mine, true, false);
    if (exists(a.car)) stopCar(a.car, a.top);
    g_ahead = Ahead{};
}
void beginTalk(Call& c) {
    if (c.phase == Phase::Talking) return;
    setPhase(c, Phase::Talking);
    c.orderAt = -10;
    if (!vehicleOf(c.ped).valid()) TASK::CLEAR_PED_TASKS(c.ped, TRUE, FALSE);
    mark(c, mapMarkerAddForEntity(c.ped, VH_MARKER_OBJECTIVE));
    if (c.store && isTalk(*c.kind) && c.roll >= c.kind->quit) c.boltAt = g_clock + 1 + randomInt(14);
}
bool hiding() { return g_call && g_call->hidden && g_call->phase == Phase::Search && g_call->kind->scene == Scene::Hunt; }
std::string described(const Known& k) { return std::string(k.male ? "Man, " : "Woman, ") + k.words; }
void stopWalker(Ped p) {
    if (hiding() && exists(p) && !isDown(p)) {  // is it who they're looking for?
        Call& c = *g_call;
        if (p == c.ped) { reveal(c); react(c, WEAPON::IS_PED_ARMED(me(), 4)); return; }
        sound(L"no", 0.7f);
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(p, me(), 1500, 0, 0, 0);
        say("Not them", "Looking for: " + described(*c.look) + ".", Tone::Info, 6);
        return;
    }
    if (g_call || !g_duty || !exists(p) || isDown(p)) return;
    Call& c = *beginCase(kStreetStop, p, Vehicle{});
    const Person& who = personOf(p);
    sound(L"ok");
    beginTalk(c);
    if (chance(0.02f + (who.warrant ? 0.35f : 0) + (who.drug ? 0.15f : 0) + (who.gun == 2 ? 0.25f : 0))) c.boltAt = g_clock + 0.8 + randomInt(6);
    log("stop: someone on foot");
    log("made: person " + idOf(p));
}

bool isPatrolCar(Vehicle v) {
    if (v == g_myCar) return true;
    const uint64_t m = modelOf(v);
    for (const Car& c : kCars) if (c.model == m) return true;
    return false;
}
// Looks around for that a few times a second.
void watchAhead() {
    const Ped p = me();
    const Vehicle mine = vehicleOf(p);
    g_ahead.person = Ped{};
    g_ahead.offer = false;
    if (!g_duty || G.open) { g_ahead = Ahead{}; return; }
    const Vector3 here = posOf(p), f = facing(mine.valid() ? Entity(mine) : Entity(p));
    if (!mine.valid()) {
        g_ahead.car = Vehicle{}, g_ahead.since = -1;
        if (g_call && !hiding()) return;
        float best = 1e9f;
        for (const Entity e : around(here, 4, What::People)) {
            if (e == p || isDown(e) || vehicleOf(e).valid() || (ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) && !hiding()) || !PED::IS_PED_HUMAN(e) || isPolice(e)) continue;
            const Vector3 at = posOf(e);
            const float dx = at.x - here.x, dy = at.y - here.y, d = std::max(0.01f, std::hypot(dx, dy));
            if (d > 3 || std::fabs(at.z - here.z) > 1.5f || (f.x * dx + f.y * dy) / d < 0.55f || d >= best) continue;
            best = d, g_ahead.person = e;
        }
        return;
    }
    const bool hunting = g_call && exists(g_call->wheels) && !g_call->stuck && (g_call->phase == Phase::Driving || g_call->phase == Phase::Search);
    if ((g_call && !hunting) || !(driverOf(mine) == p)) { g_ahead.car = Vehicle{}, g_ahead.since = -1; return; }
    Vehicle found;
    float best = 1e9f;
    // the car of a call is known, so it needn't be right in front: bends and other lanes count too
    const float far_ = hunting ? 48.0f : 34.0f;
    for (const Entity e : around(vec(here.x + f.x * far_ * 0.5f, here.y + f.y * far_ * 0.5f, here.z), far_ * 0.6f, What::Cars, 24)) {
        if (e == mine) continue;
        const Vector3 at = posOf(e);
        const float dx = at.x - here.x, dy = at.y - here.y, along = dx * f.x + dy * f.y, side = std::fabs(dx * f.y - dy * f.x);
        const bool wanted = hunting && e == g_call->wheels;
        if (along < 3 || along > far_ || side > (wanted ? 4.5f + 0.2f * along : 3.6f) || (!wanted && hunting) || along >= best || std::fabs(at.z - here.z) > 5) continue;
        const Vector3 g = facing(e);
        if (g.x * f.x + g.y * f.y < (wanted ? 0.45f : 0.7f)) continue;
        const Ped d = driverOf(e);
        if (!exists(d) || isDown(d) || isPolice(d)) continue;
        best = along, found = e;
    }
    if (!exists(found)) { if (g_ahead.since >= 0 && g_clock - g_ahead.readAt > 1.5) g_ahead.car = Vehicle{}, g_ahead.since = -1; return; }
    if (!(found == g_ahead.car)) g_ahead.car = found, g_ahead.since = g_ahead.seen = g_clock, g_ahead.top = 0;
    g_ahead.readAt = g_clock;
    g_ahead.top = std::max(g_ahead.top, speedOf(found));
    const bool sought = hunting ? found == g_call->wheels : found == g_hit;
    g_ahead.offer = isPatrolCar(mine) && (!hunting || sought) && best < (hunting ? 45 : 26) && g_clock - g_ahead.seen > (sought ? 0.4 : 2.5) && (sought || speedOf(found) > 2);
    if (!VEHICLE::IS_VEHICLE_SIREN_ON(mine)) g_ahead.since = g_clock;
    else if (g_clock - g_ahead.since > 1.3 && (!hunting || found == g_call->wheels)) stopCar(found, g_ahead.top), g_ahead = Ahead{};
}
// The plate reader in the patrol car: looks at the cars around and speaks up when one of them is wanted.
double g_readNext = 0;
void readPlates() {
    const Vehicle mine = vehicleOf(me());
    if (!g_duty || !S.reader || g_call || !mine.valid() || !(mine == g_myCar)) return;
    if (g_clock < g_readNext) return;
    g_readNext = g_clock + 1.5;
    const Vector3 at = offsetOf(mine, 0, 14, 0);
    for (const Entity e : around(at, 22, What::Cars, 16)) {
        if (e == mine || (g_carBook.count(e.b) && carOf(e).read)) continue;
        const Ped d = driverOf(e);
        if (!exists(d) || d == me() || isPolice(d)) continue;
        CarRecord& r = carOf(e);
        r.read = true;
        const Person& who = personOf(d);
        const std::string what = r.stolen ? "Reported stolen" : who.warrant ? "Owner is wanted for " + std::string(who.warrant) : !r.registered && chance(0.5f) ? "Registration expired" : "";
        if (what.empty()) continue;
        sound(L"offer", 0.7f);
        say("Plate reader", what + ". Get behind it and pull it over.", r.registered && !r.stolen ? Tone::Info : Tone::Bad, 8);
        logLookup("Plate reader", what, r.owner, true);
        g_hit = e;
        g_readNext = g_clock + 25;
        return;
    }
}

// ---------------------------------------------------------------------------------------------- talking to someone

bool talking() { return g_call && g_call->phase == Phase::Talking && exists(g_call->ped); }
bool inTheirCar(const Call& c) { return vehicleOf(c.ped).valid(); }
void found(Call& c, unsigned cause, const std::string& title, const std::string& what, bool bad) {
    c.cause |= cause;
    if (c.kind->scene == Scene::Dispute) note(c, c.who.substr(0, c.who.find(' ')) + (c.who.empty() ? "" : ": ") + what);
    else note(c, title + ": " + what);
    if (!S.hud) say(title, what, bad ? Tone::Bad : Tone::Info, 7);  // otherwise it's in the notebook on the card
    sound(bad ? L"no" : L"ok", 0.7f);
}
std::string idLine(const Person& w) { return fmt("Born %s, %s. License: ", w.birth.c_str(), w.home.c_str()) + kLicenseNames[int(w.license)]; }
void lookAt(Call& c) {  // the two turn to each other
    const Ped p = me();
    if (!inTheirCar(c)) TASK::TASK_TURN_PED_TO_FACE_ENTITY(c.ped, p, 2500, 0, 0, 0);
    if (!vehicleOf(p).valid() && c.away < 5) TASK::TASK_TURN_PED_TO_FACE_ENTITY(p, c.ped, 900, 0, 0, 0);
}

void askId() {
    if (!talking()) return;
    Call& c = *g_call;
    Person& w = personOf(c.ped);
    lookAt(c);
    WAIT(900);
    if (!talking() || g_call != &c) return;
    w.idSeen = true;
    c.who = w.name;
    const bool bad = w.license != License::Valid && exists(c.wheels);
    found(c, bad && w.license != License::Expired ? kBadLicense : 0, "ID", idLine(w), bad);
}
void runName() {
    if (!talking()) return;
    Call& c = *g_call;
    Person& w = personOf(c.ped);
    if (!w.idSeen) return;
    g_radio.next.clear();
    w.nameRun = true;
    if (w.warrant) {
        radioText("Twenty-one, " + w.name + " has an active warrant for " + w.warrant + ". Use caution.");
        found(c, kWarrant, "Records", "Active warrant: " + std::string(w.warrant), true);
        maybeBolt(c, 0.25f);
    } else {
        radioText("Twenty-one, " + w.name + " comes back clear" + (w.past ? ", with a record." : ". No wants."));
        found(c, 0, "Records", w.past ? "No warrants. " + std::string(w.past) + "." : "No warrants, no record.", false);
    }
    logLookup(w.name, w.warrant ? "Wanted: " + std::string(w.warrant) : "No warrants", w.past ? w.past : "No record", w.warrant != nullptr);
}
void runCar() {
    if (!talking() || !exists(g_call->wheels)) return;
    Call& c = *g_call;
    CarRecord& r = carOf(c.wheels);
    r.run = true;
    g_radio.next.clear();
    if (r.stolen) {
        radioText("Twenty-one, that vehicle is reported stolen. Registered owner is " + r.owner + ".");
        found(c, kStolenCar, "Vehicle", "Reported stolen. Owner: " + r.owner, true);
        maybeBolt(c, 0.3f);
    } else {
        const std::string s = std::string(r.registered ? "Registration valid" : "Registration expired") + (r.insured ? ", insured" : ", no insurance") + ". Owner: " + r.owner;
        radioText(r.registered && r.insured ? "Twenty-one, vehicle comes back clear." : "Twenty-one, that vehicle has a problem with its papers.");
        found(c, 0, "Vehicle", s, !r.registered || !r.insured);
    }
    logLookup("Car of " + r.owner, r.stolen ? "Stolen" : r.registered ? "Registered" : "Registration expired", r.insured ? "Insured" : "No insurance", r.stolen);
}
// Questions. The answers go into the notebook in the officer's words: people here only ever speak in their own voices.
struct Question { const char* ask; const char* label; const char* calm[4]; const char* nervous[3]; };
const Question kQuestions[] = {
    {"What are they doing here?", "Why here", {"On the way home from work", "Meeting a friend nearby", "Out getting food", "Just out for some air"}, {"Can't say where they were headed", "Changes the story halfway through", "Looks around before every answer"}},
    {"Any drinks or drugs today?", "Drinks", {"Says nothing at all today", "Says one beer with lunch", "Says they don't drink", "Laughs and says no"}, {"Slurs a little and says no", "Smells of alcohol. Says no", "Says \"only a couple\""}},
    {"Anything illegal on them?", "Carrying", {"Says no, go ahead and look", "Says no and stays relaxed", "Says only a phone and keys", "Shrugs and says no"}, {"Goes quiet, hands near a pocket", "Asks if they really have to answer", "Says no far too quickly"}},
};
void ask(int q) {
    if (!talking()) return;
    Call& c = *g_call;
    const Person& w = personOf(c.ped);
    lookAt(c);
    const bool tells = q == 1 ? w.alcohol >= 0.05f : w.nervous;  // nerves alone don't make anybody slur
    if (q == 2 && !tells && !w.drug && w.gun != 2) c.consent = true;
    if (q == 1 && !tells && w.high) { found(c, 0, "Drinks", "Says no. Wide eyes, can't stand still", false); return; }
    if (q == 2 && w.gun == 1) { found(c, 0, "Carrying", "Says they carry a gun and have a license for it", false); return; }
    found(c, 0, kQuestions[q].label, tells ? pick(kQuestions[q].nervous) : pick(kQuestions[q].calm), false);
    if (tells && guilty(c)) maybeBolt(c, 0.08f);
}
// A dispute: what each of them says, and what can be seen on them. Both have to be heard before anybody can be charged.
void hearStory() {
    if (!talking() || !personOf(g_call->ped).story) return;
    Call& c = *g_call;
    Person& w = personOf(c.ped);
    lookAt(c);
    WAIT(1100);
    if (!talking() || g_call != &c) return;
    w.heard = true, c.who = w.name;
    found(c, 0, "Statement", w.story, false);
    bool all = true;
    for (const Extra& e : c.extras) if (exists(e.ped) && personOf(e.ped).part) all = all && personOf(e.ped).heard;
    if (!all) return;
    c.cause |= kCrime;
    for (Extra& e : c.extras) e.cause |= kCrime;
}
void lookOver() {
    if (!talking() || !personOf(g_call->ped).marks) return;
    Call& c = *g_call;
    Person& w = personOf(c.ped);
    lookAt(c);
    WAIT(1300);
    if (!talking() || g_call != &c) return;
    w.looked = true;
    if (c.who.empty()) c.who = w.name;
    found(c, 0, "Marks", w.marks, false);
    if (w.part == 1) maybeBolt(c, 0.10f);
}
// The player walked over to the other one: the case is about them now.
void turnTo(Call& c, size_t i) {
    Extra& e = c.extras[i];
    std::swap(c.ped, e.ped), std::swap(c.cause, e.cause), std::swap(c.who, e.who);
    c.boltAt = -1, c.orderAt = e.at = -10;
    mark(c, mapMarkerAddForEntity(c.ped, VH_MARKER_OBJECTIVE));
}
void breathTest() {
    if (!talking()) return;
    Call& c = *g_call;
    Person& w = personOf(c.ped);
    lookAt(c);
    WAIT(1200);
    if (!talking() || g_call != &c) return;
    w.breath = true;
    const bool over = w.alcohol >= 0.08f;
    found(c, over ? (exists(c.wheels) ? kDrunk : kDrunkPublic) : 0, "Breath test", fmt("%.2f. ", double(w.alcohol)) + (over ? "Over the limit" : w.alcohol > 0 ? "Under the limit of 0.08" : "No alcohol"), over);
    if (over) maybeBolt(c, 0.15f);
}
void drugTest() {
    if (!talking()) return;
    Call& c = *g_call;
    Person& w = personOf(c.ped);
    lookAt(c);
    WAIT(1200);
    if (!talking() || g_call != &c) return;
    w.swab = true;
    found(c, w.high ? (exists(c.wheels) ? kDrunk : kDrunkPublic) : 0, "Drug swab", w.high ? "Positive" : "Negative", w.high);
}
void patDown() {
    if (!talking() || inTheirCar(*g_call)) return;
    Call& c = *g_call;
    Person& w = personOf(c.ped);
    lookAt(c);
    if (guilty(c)) maybeBolt(c, 0.18f);
    WAIT(1500);
    if (!talking() || g_call != &c) return;
    w.frisked = true;
    if (w.gun == 2) found(c, kWeapon, "Pat-down", "An unlicensed pistol in the waistband", true);
    else if (w.drug) found(c, kDrugs, "Pat-down", std::string("Found ") + w.drug, true);
    else if (w.gun == 1) found(c, 0, "Pat-down", "A pistol, and a license to carry it", false);
    else found(c, 0, "Pat-down", "Nothing but keys and a phone", false);
}
void searchCar() {
    if (!talking() || !exists(g_call->wheels) || inTheirCar(*g_call)) return;
    Call& c = *g_call;
    if (!searchable(c) && !c.consent && !c.asked) {
        c.asked = true;
        if (guilty(c) || chance(0.35f)) { c.refused = true; found(c, 0, "Search", "They don't agree to a search. You need a reason", false); return; }
        c.consent = true;
    }
    if (!searchable(c) && !c.consent) { say("Search", "They said no. Find a reason first."); return; }
    for (int d : {0, 1, 5}) VEHICLE::SET_VEHICLE_DOOR_OPEN(c.wheels, d, FALSE, FALSE);
    WAIT(2600);
    if (exists(c.wheels)) for (int d : {0, 1, 5}) VEHICLE::SET_VEHICLE_DOOR_SHUT(c.wheels, d, FALSE);
    if (!talking() || g_call != &c) return;
    CarRecord& r = carOf(c.wheels);
    r.searched = true;
    found(c, r.find ? r.findCause : 0, "Search", r.find ? std::string("Found ") + r.find : "Nothing out of place", r.find != nullptr);
    if (r.find) maybeBolt(c, 0.3f);
}
void orderOut() {
    if (!talking() || !inTheirCar(*g_call)) return;
    Call& c = *g_call;
    VEHICLE::SET_VEHICLE_ENGINE_ON(c.wheels, FALSE, FALSE, FALSE);
    TASK::TASK_LEAVE_ANY_VEHICLE(c.ped, 0, 0);
    c.out = true;
    c.orderAt = g_clock + 2;
    note(c, "Out of the car");
    if (guilty(c)) maybeBolt(c, 0.2f);
}
// From behind a drawn gun, at a distance: they come out with their hands up, unless they try something.
bool canOrderOut(const Call& c) {
    return (c.phase == Phase::Talking || c.phase == Phase::PullOver) && c.aimed > 0.25 && c.away > 3.2f && c.away < 36 && exists(c.wheels) && inTheirCar(c) && speedOf(c.wheels) < 1.5f;
}
void orderOutAimed() {  // waits
    if (!g_call || !(g_call->phase == Phase::Talking || g_call->phase == Phase::PullOver) || !exists(g_call->ped) || !exists(g_call->wheels) || !inTheirCar(*g_call)) return;
    Call& c = *g_call;
    WAIT(450);
    if (g_call != &c || !exists(c.ped) || !inTheirCar(c)) return;
    const bool bad = guilty(c) || searchable(c), armed = c.kind->armed || personOf(c.ped).gun == 2;
    c.boltAt = -1;
    if (bad && c.roll > 0.93f) { driveOff(c); return; }  // a gun in the mirror stops nearly everyone
    log("stop: ordered out at gunpoint");
    VEHICLE::SET_VEHICLE_ENGINE_ON(c.wheels, FALSE, FALSE, FALSE);
    TASK::TASK_LEAVE_ANY_VEHICLE(c.ped, 0, 0);
    for (Extra& e : c.extras) if (isMate(e) && e.mood == Mood::Ride) TASK::TASK_LEAVE_ANY_VEHICLE(e.ped, 0, 0);
    for (const double until = g_clock + 4; g_clock < until && g_call == &c && exists(c.ped) && inTheirCar(c);) WAIT(50);
    if (g_call != &c || !exists(c.ped)) return;
    c.out = true;
    if (!bad) {  // nothing to hide: shaken, but fine
        note(c, "Came out with their hands up");
        setPhase(c, Phase::Talking);
        c.orderAt = -10;
        return;
    }
    note(c, "Ordered out at gunpoint");
    if (armed && c.roll > 0.80f) fight(c);
    else if (c.roll > 0.74f) runAway(c);
    else giveUp(c);
    stirAll(c, true);
}
// What a ticket can be written for right now, and what it costs them.
int fineOf(const Call& c, std::string* what) {
    int n = 0;
    const auto add = [&](const char* s, int pay) { n += pay; if (what) *what += (what->empty() ? "" : ", ") + std::string(s); };
    const Person& w = personOf(c.ped);
    if (exists(c.wheels)) {
        const CarRecord& r = carOf(c.wheels);
        if (!c.why.empty() && !r.stolen && c.why.find("Plate") != 0) add(c.why.c_str(), 45);
        if (r.run && !r.registered && c.why != "Expired registration") add("Expired registration", 35);
        if (r.run && !r.insured) add("No insurance", 40);
        if (r.searched && r.findCause == kOpenDrink) add("Open drink", 35);
        if (w.idSeen && w.license == License::Expired) add("Expired license", 30);
    } else if (c.store && isTalk(*c.kind) && w.breath && w.alcohol >= 0.08f) add("Disorderly conduct", 40);
    return n;
}
// The stop is over and they go their own way.
void sendOff(End how) {
    Call& c = *g_call;
    const Ped p = c.ped;
    const Vehicle v = c.wheels;
    g_lastStopped = v;
    PED::_SET_PED_DRUNKNESS(p, FALSE, 0);
    if (c.stuck && !c.fixed) TASK::TASK_STAND_STILL(p, 60000);  // still waiting there, for a friend to pick them up
    else if (exists(v) && !(carOf(v).stolen)) {
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, FALSE, FALSE);
        if (vehicleOf(p) == v) {
            VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
            TASK::TASK_VEHICLE_DRIVE_WANDER(p, v, 14.0f, 1074528293, FALSE);
        } else {
            enter(p, v, -1);
            g_goHome.push_back({p, v, g_clock});
        }
    } else {
        TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
        TASK::TASK_WANDER_STANDARD(p, 10.0f, 10);
    }
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
    for (const Extra& e : c.extras) if (e.role == Role::Victim && exists(e.ped) && !isDown(e.ped)) TASK::CLEAR_PED_TASKS(e.ped, TRUE, FALSE), TASK::TASK_WANDER_STANDARD(e.ped, 10.0f, 10);
    endCall(how);
}
void giveWarning() {
    if (!talking()) return;
    ++C.warnings;
    saveCareer();
    say("Warning given", "They can go.", Tone::Good, 4);
    sendOff(byDispatch() ? End::Handled : End::Released);
}
void giveTicket() {
    if (!talking()) return;
    Call& c = *g_call;
    std::string what;
    c.ticket = fineOf(c, &what);
    if (!c.ticket) return;
    ++C.tickets;
    note(c, "Ticket: " + what);
    WAIT(600);
    if (g_call == &c && exists(c.ped)) sendOff(byDispatch() ? End::Handled : End::Released);
}
// A breakdown: have it towed, or have a look under the hood.
void towStuck() {  // waits
    if (!talking() || !g_call->stuck || !exists(g_call->wheels)) return;
    Call& c = *g_call;
    const Vehicle v = c.wheels;
    VEHICLE::SET_VEHICLE_UNDRIVEABLE(v, FALSE), VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1);  // whoever takes it away has to drive it
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, FALSE, FALSE);
    VEHICLE::SET_VEHICLE_DOOR_SHUT(v, 4, FALSE);
    radio("tow");
    if (!sendUnit(Job::Impound, posOf(v), v)) { say("Tow", "No unit can reach you here.", Tone::Bad); return; }
    if (g_call != &c) return;
    c.wheels = Vehicle{};  // the unit's from here on
    say("Tow on the way", personOf(c.ped).name + " waits with the car.", Tone::Good, 5);
    sendOff(End::Handled);
}
void tryEngine() {  // waits
    if (!talking() || !g_call->stuck || g_call->tried || !exists(g_call->wheels)) return;
    Call& c = *g_call;
    const Vehicle v = c.wheels;
    c.tried = true;
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(me(), v, 3800, 0, 0, 0);
    WAIT(3800);
    if (g_call != &c || !exists(v) || !exists(c.ped)) return;
    if (carOf(v).stolen) { note(c, "Under the hood: the ignition wires are pulled out. That's how a thief starts a car."); say("Under the hood", "The ignition was hot-wired. Run the car.", Tone::Bad, 7); return; }
    if (!chance(0.55f)) { note(c, "Under the hood: needs a garage"); say("Under the hood", "Nothing you can fix here. It needs a tow.", Tone::Info, 6); return; }
    c.fixed = true;
    VEHICLE::SET_VEHICLE_UNDRIVEABLE(v, FALSE), VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1);  // whole is 1 here, not 1000
    VEHICLE::SET_VEHICLE_DOOR_SHUT(v, 4, FALSE);
    say("Under the hood", "A loose cable. It starts again, and they can drive on.", Tone::Good, 6);
    sendOff(End::Handled);
}
void letGo() {
    if (!talking()) return;
    sendOff(byDispatch() ? End::Handled : End::Released);
}
void arrestThem() {
    if (!talking()) return;
    Call& c = *g_call;
    c.boltAt = -1;
    c.who = personOf(c.ped).name;
    if (inTheirCar(c)) {
        for (Extra& e : c.extras) if (isMate(e) && e.mood == Mood::Ride) TASK::TASK_LEAVE_ANY_VEHICLE(e.ped, 0, 0);
        orderOut();
        for (const double until = g_clock + 5; g_clock < until && g_call == &c && exists(c.ped) && inTheirCar(c);) WAIT(50);
        if (g_call != &c || !exists(c.ped)) return;
        c.boltAt = -1;
        if (inTheirCar(c)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(c.ped, FALSE, FALSE);
        WAIT(400);
        if (g_call != &c || !exists(c.ped)) return;
    }
    if (guilty(c) && chance(0.22f)) bolt(c);
    else giveUp(c);
    stirAll(c, false);
}

// ---------------------------------------------------------------------------------------------- the case, tick by tick

void lieDown(Call& c) {  // the patient: limp, and kept there
    if (g_clock - c.orderAt < 9) return;
    c.orderAt = g_clock;
    PED::SET_PED_CAN_RAGDOLL(c.ped, TRUE);
    goLimp(c.ped, 12000, 12000);
    vh::invoke<void>(0xC3085EDD7CED87A3ull, c.ped, 14500);  // no getting up meanwhile
}
void updateExtras(Call& c, float away, double dt) {
    for (size_t i = 0; i < c.extras.size(); ++i) {
        Extra& e = c.extras[i];
        if (!exists(e.ped) || isDown(e.ped)) continue;
        if (e.frozen) {
            if (g_clock - e.at > 0.5) e.at = g_clock, e.frozen = !settle(e.ped, e.spot, dist3(posOf(me()), e.spot));
            if (!e.frozen) e.at = -10;
            continue;
        }
        if (e.role == Role::Hostile) { updateMate(c, e, i, dt); continue; }
        if (g_clock - e.at < 5 || c.frozen) continue;
        const bool active = c.phase == Phase::Driving || c.phase == Phase::Search || c.phase == Phase::Fighting;
        if (e.role == Role::Officer) {
            if (away > 95) continue;
            e.at = g_clock;
            Ped target = active && c.kind->scene == Scene::Shootout ? c.ped : Ped{};
            for (const Extra& o : c.extras) if (isMate(o) && o.mood == Mood::Fight) target = o.ped;
            if (exists(target)) arm(e.ped, kPistol, 200), attack(e.ped, target);
            else TASK::CLEAR_PED_TASKS(e.ped, TRUE, FALSE), WEAPON::SET_CURRENT_PED_WEAPON(e.ped, kUnarmed, TRUE, 0, FALSE, FALSE, 4), e.at = g_clock + 600;
        } else if (e.role == Role::Bystander) {
            e.at = g_clock + 1e6;
            TASK::TASK_WANDER_STANDARD(e.ped, 10.0f, 10);
        } else if (c.kind->scene == Scene::Dispute) {
            e.at = g_clock + 1;
            TASK::TASK_STAND_STILL(e.ped, 12000);
            TASK::TASK_TURN_PED_TO_FACE_ENTITY(e.ped, away < 9 ? me() : c.ped, 3000, 0, 0, 0);
            if (c.phase == Phase::Driving || c.phase == Phase::Search) {  // at each other's throats
                TASK::TASK_TURN_PED_TO_FACE_ENTITY(c.ped, e.ped, 3000, 0, 0, 0);
                if (away < 45) suspectSays(chance(0.5f) ? c.ped : e.ped, "fight");
            }
        } else if (c.kind->scene == Scene::Brawl) {
            e.at = g_clock;
            if (active && c.phase != Phase::Fighting && away > 9 && away < 90) attack(e.ped, c.ped), attack(c.ped, e.ped);
            else TASK::TASK_COWER(e.ped, 8000, me(), 0);
        } else if (c.kind->scene == Scene::Hostage) {
            e.at = g_clock + (e.hands == 2 ? -3 : -4.8);
            if (c.phase == Phase::Driving || c.phase == Phase::Standoff) handsUp(e, i);
        } else if (c.kind->scene == Scene::Hurt) {  // the friend who waved the player down
            e.at = g_clock + 1;
            TASK::TASK_TURN_PED_TO_FACE_ENTITY(e.ped, away < 40 && c.phase != Phase::Care ? me() : c.ped, 4000, 0, 0, 0);
            if (away < 30 && c.phase == Phase::Driving) suspectSays(e.ped, "scared");
        } else {  // robbed in the street
            const bool robbed = c.phase <= Phase::Search && !strcmp(c.kind->line, "s_mug");
            e.at = g_clock + (!robbed ? 2 : e.hands == 2 ? -3 : -4.8);
            if (robbed) handsUp(e, i);
            else if (c.phase >= Phase::GivingUp || away > 30) TASK::TASK_STAND_STILL(e.ped, 9000), TASK::TASK_TURN_PED_TO_FACE_ENTITY(e.ped, c.ped, 4000, 0, 0, 0);
            else TASK::TASK_COWER(e.ped, 8000, c.ped, 0);
        }
    }
}
constexpr float kSteams = 0.93f;  // engine health: whole is 1, and at 0.8 it's dead and burns
// The two cars of a crash drive into each other. Further off than about 140 m the game doesn't let cars roll at all.
void updateWrecks(Call& c) {
    if (c.stuck && !c.hood && exists(c.wheels) && dist3(posOf(me()), posOf(c.wheels)) < 115) {  // nor does a door open that far off
        c.hood = true;
        if (!c.fixed) VEHICLE::SET_VEHICLE_DOOR_OPEN(c.wheels, 4, FALSE, FALSE);
    }
    if (c.crash < 1 || c.crash > 2) return;
    std::vector<Vehicle> cars;
    for (const Entity e : c.things) if (exists(e) && ENTITY::IS_ENTITY_A_VEHICLE(e)) cars.push_back(Vehicle{e});
    const bool both = cars.size() == 2;
    const float apart = both ? dist3(posOf(cars[0]), posOf(cars[1])) : 0;
    if (c.crash == 1) {
        if (dist3(posOf(me()), c.road) > 125) return;
        c.crash = 2, c.crashAt = g_clock, c.apart = apart;
    }
    const double t = g_clock - c.crashAt;
    c.apart = std::min(c.apart, apart);
    const bool met = c.apart < 6.5f || apart > c.apart + 0.4f;
    if (both && !met && t < 4) {
        for (const Vehicle v : cars) if (speedOf(v) < 11) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 13, FALSE);
        return;
    }
    if (t < 2) return;  // they come to rest
    c.crash = 3;
    for (const Vehicle v : cars) {
        VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, kSteams);
        VEHICLE::SET_VEHICLE_UNDRIVEABLE(v, TRUE);
        VEHICLE::SET_VEHICLE_DOOR_OPEN(v, 0, FALSE, FALSE);
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, TRUE, TRUE);
    }
    if (both) log(fmt("street: a crash, the cars %.1f m apart, body %.2f and %.2f", double(apart), double(VEHICLE::GET_VEHICLE_BODY_HEALTH(cars[0])), double(VEHICLE::GET_VEHICLE_BODY_HEALTH(cars[1]))));
}
// From one side of the lane to the other and back.
void weave(Call& c) {
    if (strcmp(c.kind->line, "s_drunk") || c.phase > Phase::Search || !exists(c.wheels) || speedOf(c.wheels) < 6) return;
    if (g_clock > c.swerveAt + 1.5) c.swerveAt = g_clock + 0.1 * randomInt(6), c.swerve = (c.swerve > 0 ? -1.0f : 1.0f) * (0.26f + 0.02f * float(randomInt(8)));
    if (g_clock > c.swerveAt && g_clock < c.swerveAt + 0.55) ENTITY::SET_ENTITY_ANGULAR_VELOCITY(c.wheels, vec(0, 0, c.swerve));
}
// Hit hard on the rear quarter by a police car, theirs swings round and the driver needs a moment.
void updateRam(Call& c) {
    const Vehicle v = c.wheels;
    if (g_clock < c.spinUntil) { ENTITY::SET_ENTITY_ANGULAR_VELOCITY(v, vec(0, 0, c.spin)); return; }
    if (g_clock - c.spunAt < 5 || speedOf(v) < 7) return;
    std::vector<Vehicle> police;
    const Vehicle mine = vehicleOf(me());
    if (mine.valid() && !(mine == v)) police.push_back(mine);
    policeCars(&police);
    const Vector3 it = posOf(v), f = facing(v);
    for (const Vehicle& by : police) {
        const Vector3 at = posOf(by);
        const float dx = at.x - it.x, dy = at.y - it.y, along = dx * f.x + dy * f.y, side = dx * f.y - dy * f.x;  // SIDE is to their right
        if (along > 0.6f || along < -8.5f || std::fabs(side) > 3.6f || std::fabs(side) < 0.4f || !ENTITY::IS_ENTITY_TOUCHING_ENTITY(by, v)) continue;
        c.spin = side > 0 ? -2.8f : 2.8f;  // pushed from the right, the nose comes round to the right
        c.spunAt = g_clock, c.spinUntil = g_clock + 0.8;
        ++c.spins;
        c.orderAt = g_clock - 5.5;  // it takes them 3.5 s to get going again
        c.tiredAt = std::min(c.tiredAt - 12, g_clock + 70 - 22.0 * c.spins);
        TASK::TASK_VEHICLE_TEMP_ACTION(c.ped, v, 6, 3000);
        log(fmt("chase: spun out by %s, %.1f along %.1f to the side", by == mine ? "the player" : "a unit", double(along), double(side)));
        say("Spun out", "Box them in before they get going.", Tone::Good, 4);
        return;
    }
}

// Looking for someone whose clothes are known but not where they are. False when that ended the case.
bool updateHidden(Call& c, const Vector3& at, bool onFoot) {
    const double t = g_clock - c.since;
    if (c.kind->scene == Scene::Alarm) {
        if (c.away < 26) reveal(c);
        return true;
    }
    if (!c.frozen && c.walkSince < 0) c.walkSince = g_clock, TASK::TASK_WANDER_STANDARD(c.ped, 10.0f, 10);
    if (c.aimed > 0.7) { reveal(c); return true; }
    if (!airOver(at)) c.airSince = -1;
    else if (c.airSince < 0) c.airSince = g_clock;
    else if (g_clock - c.airSince > 5) { reveal(c); radio("airspot"); return true; }
    // the nervous ones run as soon as a uniform comes close
    if (!onFoot || c.away > 13) c.nearSince = -1;
    else if (c.nearSince < 0) c.nearSince = g_clock;
    else if (g_clock - c.nearSince > 2.5 && c.roll > c.kind->quit) { reveal(c); runAway(c); return true; }
    if (t > 330) { endCall(End::Lost); return false; }
    if (g_clock > c.hintAt) {  // somebody has seen them again
        c.hintAt = g_clock + 55;
        const float a = float(randomInt(628)) / 100, r = float(randomInt(22));
        mark(c, mapMarkerAdd(vec(at.x + r * std::cos(a), at.y + r * std::sin(a), at.z), VH_MARKER_OBJECTIVE));
        radio("sighting");
    }
    return true;
}

void updateCall(double dt) {
    Call& c = *g_call;
    const Ped p = me();
    const Vector3 here = posOf(p);
    const double t = g_clock - c.since;
    if (dead(p)) { log("call: the officer went down"); endCall(End::Quiet); g_nextCall = g_clock + 60; return; }
    if (c.phase == Phase::Offer) {
        if (t > 22) { g_radio.next.clear(); endCall(End::Quiet); g_nextCall = g_clock + 40; someoneTakesIt(); }
        return;
    }
    const bool there = exists(c.ped);
    const Vector3 at = there ? posOf(c.ped) : c.hasSpot ? c.spot : vec(c.store->x, c.store->y, here.z);
    c.away = there || c.hasSpot ? dist3(here, at) : dist2(here.x, here.y, at.x, at.y);
    const Scene scene = c.kind->scene;
    const float toSpot = c.hasSpot ? dist2(here.x, here.y, c.spot.x, c.spot.y) : 1e9f;

    if (c.phase == Phase::Driving) {
        if (g_clock - c.t0 > c.limit) { endCall(End::Late); return; }
        if (scene == Scene::Car) {
            if (!there && c.away < 700 && g_clock - c.triedAt > 1.5) {
                if (c.tries >= 8) { log("call: no road for the car here"); endCall(End::Late); return; }
                spawnWheels(c);
                return;
            }
            if (there && c.away < 90) setPhase(c, Phase::Search);
        } else {
            if (!c.hasSpot && c.away < 400 && g_clock - c.triedAt > 1) { c.triedAt = g_clock; planSpot(c, here); }
            if (c.hasSpot && !there && !c.nobody && c.away < 220 && g_clock - c.triedAt > 1.5) {
                if (c.tries >= 6) { log("call: nobody could be placed here"); endCall(End::Late); return; }
                if (scene == Scene::Heist) spawnCrew(c);
                else spawnSuspect(c);
                return;
            }
            if (c.nobody ? toSpot < 45 : there && (c.hidden && c.look ? toSpot < 65 : c.away < (scene == Scene::Heist ? 75 : 55))) {
                setPhase(c, scene == Scene::Hurt ? Phase::Care : scene == Scene::Hostage ? Phase::Standoff : Phase::Search);
                clearWaypoint();
                c.hintAt = g_clock + 50;
                radio("scene");
                if (scene == Scene::Shootout) fight(c);
                if (scene == Scene::Hostage) beginStandoff(c);
            }
        }
    }
    if (c.nobody && !there) {  // the wind, a cat, a loose wire
        if (c.phase != Phase::Search) return;
        if (toSpot > 16 || vehicleOf(p).valid()) c.nearSince = -1;
        else if (c.nearSince < 0) c.nearSince = g_clock;
        else if (g_clock - c.nearSince > 7) say("All quiet", "Doors are locked and nobody is here. False alarm.", Tone::Good, 6), endCall(End::Handled);
        if (g_call && t > 150) endCall(End::Late);
        return;
    }
    if (!there) {
        if (c.phase != Phase::Driving) { log("call: the game removed the suspect"); if (!nextSuspect(c, false)) endCall(End::Lost); }
        return;
    }
    if (c.frozen && g_clock - c.orderAt > 0.4) {
        c.orderAt = g_clock;
        if (settle(c.ped, c.spot, c.away)) {
            log(fmt("call: suspect on the ground at %.1f", double(c.spot.z)));
            c.frozen = false;
            c.orderAt = -10;
        }
    }
    updateExtras(c, c.away, dt);
    updateWrecks(c);
    chooseFocus(c);
    if (scene == Scene::Hurt && c.phase <= Phase::Care) {
        if (!c.frozen && c.away < 120) lieDown(c);
        if (dead(c.ped)) { endCall(End::Quiet); return; }
        if (c.phase == Phase::Care && c.away > 140 && !unitComing(Job::Medics)) endCall(End::Quiet);
        return;
    }
    if (isDown(c.ped) && c.phase != Phase::Handover) {
        if (nextSuspect(c, true)) return;
        endCall(End::Down);
        return;
    }
    if (c.phase == Phase::Driving) return;

    const Vehicle inside = vehicleOf(c.ped);
    const bool onFoot = !vehicleOf(p).valid();
    // too far away for too long: gone
    if (c.hidden && c.phase == Phase::Search) {
        if (!updateHidden(c, at, onFoot)) return;
    }
    const bool air = airOver(at);
    const float leash = c.hidden ? 1e9f : air && c.phase >= Phase::Fleeing && c.phase <= Phase::Fighting ? 1500.0f : c.phase == Phase::Fleeing ? 420.0f : c.phase == Phase::Search && scene == Scene::Car ? 1200.0f : c.phase == Phase::Running || c.phase == Phase::Fighting ? 170.0f : 130.0f;
    const bool gone = c.away > leash && !(c.phase >= Phase::Fleeing && c.phase <= Phase::Fighting && unitNear(at, 90));
    if (!gone) c.farSince = -1;
    else if (c.farSince < 0) c.farSince = g_clock;
    else if (g_clock - c.farSince > (c.phase == Phase::Search ? 60 : c.phase == Phase::Fleeing ? 14 : 9) && c.phase != Phase::Seated && c.phase != Phase::Handover) {
        if (c.phase == Phase::Talking || c.phase == Phase::PullOver) sendOff(End::Released);
        else if (!nextSuspect(c, false)) endCall(End::Lost);
        return;
    }

    const Vector3 f = facing(p);
    const float dx = at.x - here.x, dy = at.y - here.y, l = std::max(0.01f, std::hypot(dx, dy));
    const bool aiming = onFoot && c.away < 40 && (f.x * dx + f.y * dy) / l > 0.95f && CAM::IS_AIM_CAM_ACTIVE() && WEAPON::IS_PED_ARMED(p, 4);
    c.aimed = aiming ? c.aimed + dt : 0;
    const bool limp = PED::IS_PED_RAGDOLL(c.ped) != 0;

    switch (c.phase) {
    case Phase::Search:
        if (scene == Scene::Car) {  // watchAhead() sees the player get behind it
            if (!(inside == c.wheels)) runAway(c), stirAll(c, false);  // somebody got them out
            else weave(c);
            break;
        }
        if (scene == Scene::Heist) {  // everyone into the car, and off
            if (!(inside == c.wheels) || c.aimed > 1.0) {
                if (inside.valid()) TASK::TASK_LEAVE_ANY_VEHICLE(c.ped, 0, 0), WAIT(900);
                if (g_call == &c && exists(c.ped)) react(c, c.aimed > 0);
                break;
            }
            bool all = true, near_ = false;
            int seat = 0;
            for (Extra& e : c.extras) {
                if (!isMate(e) || e.mood != Mood::Wait) continue;
                if (vehicleOf(e.ped) == c.wheels) { e.mood = Mood::Ride, ++seat; continue; }
                all = false;
                near_ = near_ || dist3(posOf(e.ped), posOf(c.wheels)) < 14;
                if (!e.frozen && g_clock > e.next) e.next = g_clock + 6, e.seat = seat, enter(e.ped, c.wheels, seat, 2.0f);
                ++seat;
            }
            if (all || t > (near_ ? 21 : 13)) { log(fmt("call: the crew leaves after %.0f s, %s", t, all ? "all in" : "not all in")); driveOff(c); break; }
            break;
        }
        if (c.hidden) break;
        if (isTalk(*c.kind)) {
            if (c.aimed > 0.7) react(c, true);
            else if (onFoot && c.away < 7) beginTalk(c);
        } else if (c.aimed > 0.7) react(c, true);
        else if ((onFoot && c.away < 5) || (c.away < 22 && t > 30)) react(c, false);
        break;
    case Phase::PullOver: {
        if (!exists(c.wheels) || !(inside == c.wheels)) { beginTalk(c); break; }
        if (c.boltAt > 0 && g_clock > c.boltAt) { bolt(c); break; }
        const float speed = speedOf(c.wheels);
        if (t > 0.7 && g_clock - c.orderAt > 7 && speed > 0.6f) {
            c.pull = kerbAhead(c.wheels, 24 + speed * 1.6f);
            TASK::TASK_VEHICLE_DRIVE_TO_COORD(c.ped, c.wheels, c.pull, std::clamp(speed * 0.7f, 7.0f, 13.0f), 0, 0, 0, 3.0f, 9.0f);
            VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(c.wheels, FALSE, TRUE);
            c.orderAt = g_clock;
        }
        if (speed > 0.5f) c.slowSince = -1;
        else if (c.slowSince < 0) c.slowSince = g_clock;
        if (t > 24 && speed > 0.5f && g_clock - c.orderAt > 1.5) brake(c.ped, c.wheels), c.orderAt = g_clock;
        if (t > 2.5 && c.slowSince >= 0 && g_clock - c.slowSince > 1.2) {
            brake(c.ped, c.wheels);
            log("stop: the car has pulled over");
            beginTalk(c);
        }
        break;
    }
    case Phase::Talking:
        if (c.boltAt > 0 && g_clock > c.boltAt && (c.away < 25 || c.store)) { bolt(c); break; }
        if (inside.valid() && onFoot && c.away < 5 && !c.walkedUp) {  // at the window of somebody with a gun and nothing to lose
            c.walkedUp = true;
            if ((c.kind->armed || (personOf(c.ped).gun == 2 && personOf(c.ped).warrant)) && chance(0.45f)) {
                log("stop: they were waiting for the officer");
                TASK::TASK_LEAVE_ANY_VEHICLE(c.ped, 0, 0);
                WAIT(700);
                if (g_call == &c && exists(c.ped)) fight(c), stirAll(c, false);
                break;
            }
        }
        if (c.aimed > 1.2 && !inside.valid()) { react(c, true); break; }
        if (scene == Scene::Dispute && !personPageOpen()) {
            for (size_t i = 0; i < c.extras.size(); ++i)
                if (c.extras[i].role == Role::Victim && exists(c.extras[i].ped) && !isDown(c.extras[i].ped) && dist3(posOf(c.extras[i].ped), here) + 0.7f < c.away) { turnTo(c, i); return; }
        }
        if (partnerWith() && exists(c.wheels) && t > 7 && c.away < 6 && !carOf(c.wheels).run) runCar();  // the partner does the papers
        if (g_clock - c.orderAt > (inside.valid() ? 30 : 6)) {
            c.orderAt = g_clock;
            if (inside.valid()) brake(c.ped, c.wheels);
            else if (!limp) {
                TASK::TASK_STAND_STILL(c.ped, 12000);
                if (c.away < 8) TASK::TASK_TURN_PED_TO_FACE_ENTITY(c.ped, p, 2000, 0, 0, 0);
            }
        }
        break;
    case Phase::Standoff: updateStandoff(c, dt, aiming, onFoot); break;
    case Phase::Fleeing: {
        if (!exists(c.wheels)) { runAway(c); stirAll(c, false); break; }
        if (!(inside == c.wheels)) {  // out and away, or done
            if (c.away > 60) c.roll = c.kind->quit + 0.01f;
            radio("bail");
            react(c, false);
            c.stamina = 16 + randomInt(18);
            break;
        }
        updateRam(c);
        const float speed = speedOf(c.wheels);
        const bool broken = dead(c.wheels) || !VEHICLE::IS_VEHICLE_DRIVEABLE(c.wheels, FALSE, FALSE) || ENTITY::IS_ENTITY_UPSIDEDOWN(c.wheels);
        if (speed > 2) c.slowSince = -1;
        else if (c.slowSince < 0) c.slowSince = g_clock;
        const double slow = c.slowSince < 0 ? 0 : g_clock - c.slowSince;
        if (c.bailAt < 0 && t > 4 && (broken || slow > 9 || (slow > 2.2 && c.away < 11 && c.outs >= 2) || g_clock > c.tiredAt)) {
            log(fmt("chase: they stop (%s)", broken ? "the car is done for" : slow > 2 ? "boxed in or stuck" : "had enough"));
            c.bailAt = g_clock;
            brake(c.ped, c.wheels, 6000);
        }
        if (c.bailAt > 0) {
            if (speed < 3 || g_clock - c.bailAt > 5) {
                TASK::TASK_LEAVE_ANY_VEHICLE(c.ped, 0, 0), c.bailAt = g_clock + 3;
                for (const Extra& e : c.extras) if (isMate(e) && e.mood == Mood::Ride) TASK::TASK_LEAVE_ANY_VEHICLE(e.ped, 0, 0);
            }
        } else if (g_clock - c.spunAt < 3.5) {  // still turned the wrong way
        } else if (slow > 1.5 && t > 3 && c.outs < 2 && g_clock - c.outAt > 5) {
            ++c.outs, c.outAt = g_clock, c.orderAt = g_clock - 7.2;  // back, then on again
            backOut(c.ped, c.wheels);
            log("chase: they back out");
        } else if (g_clock - c.orderAt > 9) {
            c.orderAt = g_clock;
            TASK::TASK_VEHICLE_MISSION_PED_TARGET(c.ped, c.wheels, p, 8, 34.0f, kReckless, 500.0f, 0.0f, TRUE);
        }
        break;
    }
    case Phase::Running: {
        if (limp) { if (c.downSince < 0) c.downSince = g_clock; break; }
        if (inside.valid() && !dead(inside)) {  // back into the car, or into somebody else's
            if (!(inside == c.wheels)) {
                if (exists(c.wheels) && !(c.wheels == g_myCar)) { if (c.ours) g_litter.push_back({c.wheels, -1}); else letGoOf(c.wheels); }
                c.wheels = inside;
                takeOver(inside);
            }
            log("call: the suspect takes a car");
            c.outs = 0;
            driveOff(c);
            break;
        }
        if (c.downSince >= 0) {  // back on their feet after a tackle, a stun gun or a fall
            c.downSince = -1;
            if (c.away < 14 || unitNear(at, 8)) { giveUp(c); break; }
            c.orderAt = -10;
        }
        const float speed = ENTITY::GET_ENTITY_SPEED(c.ped);
        if (g_clock - c.orderAt > 8) TASK::TASK_FLEE_PED(c.ped, p, 18, 0), c.orderAt = g_clock;
        if (speed > 2.4f) c.walkSince = -1;
        else if (c.walkSince < 0) c.walkSince = g_clock;
        if (t > 1.5) TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(c.ped, 3.0f);
        if (c.walkSince >= 0 && g_clock - c.walkSince > 3) PED::SET_PED_MOVE_RATE_OVERRIDE(c.ped, 1.6f);
        if (c.away < 30) c.stamina -= dt;
        else c.stamina = std::min(45.0, c.stamina + dt * 0.4);
        if (c.stamina <= 0 && c.away < 22) giveUp(c);
        else if (c.aimed > 2 && c.away < 15) giveUp(c);
        break;
    }
    case Phase::Fighting: {
        if (limp) { if (c.downSince < 0) c.downSince = g_clock; break; }
        if (c.downSince >= 0) {
            const bool stunned = g_clock - c.downSince > 1.2;
            c.downSince = -1;
            if (stunned && c.away < 14) { giveUp(c); break; }
        }
        const int most = ENTITY::GET_ENTITY_MAX_HEALTH(c.ped, FALSE), now = ENTITY::GET_ENTITY_HEALTH(c.ped);
        if (most > 0 && now * 2 < most && c.roll < 0.85f) { giveUp(c); break; }
        if (g_clock - c.orderAt > 5) {
            c.orderAt = g_clock;
            if (!PED::IS_PED_IN_COMBAT(c.ped, p)) TASK::TASK_COMBAT_PED(c.ped, p, 0, 16, 6000, 0);
        }
        break;
    }
    case Phase::GivingUp: {
        if (limp) { c.hands = 0; break; }
        const uint32_t dict = kHandsDict[PED::IS_PED_MALE(c.ped) ? 0 : 1];
        if (c.hands == 0) {
            STREAMING::REQUEST_ANIM_DICT(int(dict));
            if (STREAMING::HAS_ANIM_DICT_LOADED(int(dict))) {
                playClip(c.ped, g_suspectAnim, dict, kHandsUp, 2667, false);
                c.hands = 1, c.orderAt = g_clock;
            } else if (t > 4 && c.orderAt < c.since) {
                TASK::TASK_HANDS_UP(c.ped, 60000, p, -1, 0);
                c.orderAt = g_clock;
            }
        } else if (c.hands == 1 && g_clock - c.orderAt > 2.55) {
            playClip(c.ped, g_suspectAnim, dict, kHandsIdle, -1, true);
            c.hands = 2;
        }
        if (c.away > 45 && !unitNear(at, 25)) runAway(c);
        break;
    }
    case Phase::Custody:
        if (c.away > 2.6f && g_clock - c.orderAt > 2.5) {
            TASK::TASK_GO_TO_ENTITY(c.ped, p, -1, 1.3f, c.away > 8 ? 2.0f : 1.2f);
            c.orderAt = g_clock;
        }
        if (g_clock > c.nextTalk) c.nextTalk = 1e18, suspectSays(c.ped, "cuffed");
        break;
    case Phase::Loading: {
        if (!exists(c.car)) { setPhase(c, Phase::Custody); break; }
        bool in = inside == c.car && t > 2;
        if (!in && t > 8) {
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(c.ped, FALSE, FALSE);
            PED::SET_PED_INTO_VEHICLE(c.ped, c.car, c.seat);
            WAIT(200);
            in = vehicleOf(c.ped) == c.car;
        }
        for (Extra& e : c.extras) {
            if (!isMate(e) || e.mood != Mood::Held) continue;
            if (t > 8 && !(vehicleOf(e.ped) == c.car)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(e.ped, FALSE, FALSE), PED::SET_PED_INTO_VEHICLE(e.ped, c.car, e.seat);
            if (vehicleOf(e.ped) == c.car && t > 2) e.mood = Mood::Aboard;
            else in = false;
        }
        if (in) {
            setPhase(c, Phase::Seated);
            c.nextTalk = g_clock + 12;
            routeToBooking();
            sound(L"ok");
        } else if (t > 12) {
            log("call: the suspect couldn't get in");
            say("They can't get in", "Move the car a little, or request transport.", Tone::Bad);
            for (Extra& e : c.extras) if (inCuffs(e)) e.mood = Mood::Held;
            setPhase(c, Phase::Custody);
        }
        break;
    }
    case Phase::Seated:
        if (t > 3 && !(inside == c.car)) {
            log("call: the suspect is out of the car");
            for (Extra& e : c.extras) if (inCuffs(e)) e.mood = Mood::Held;
            setPhase(c, Phase::Custody);
            c.orderAt = -10;
            break;
        }
        if (vehicleOf(p) == c.car && g_clock > c.nextTalk) c.nextTalk = g_clock + 28 + randomInt(20), suspectSays(c.ped, "ride");
        break;
    case Phase::Handover:  // units.h does the work; without a unit nothing would ever come
        if (!unitComing(Job::Transport)) {
            log("transport: the unit is gone; closed without it");
            g_litter.push_back({c.ped, -1});
            endCall(End::Transport);
        }
        break;
    default: break;
    }
}
