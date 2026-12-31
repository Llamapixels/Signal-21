// Work the officer picks for themselves: the detective's cases, the warrant board, prisoner transfers and the goals of a
// shift. Included once, inside the plugin's namespace; job fiber only, except the questions the menu and the HUD ask.

enum File { kNoFile = 0, kCaseFile = 1, kWarrantFile = 2, kTransferFile = 3 };

const CallKind kServe = {"Warrant", "wanted", "Drive to where they were seen", Scene::Hunt, "", 0, 0.46f, 0.36f, false, 240, 0, 0};
const CallKind kServeArmed = {"Warrant, may be armed", "wanted", "Drive to where they were seen", Scene::Hunt, "", 0, 0.34f, 0.30f, true, 330, 0, 0};
const CallKind kTransfer = {"Prisoner transfer", "", "", Scene::Lone, "Ambushing an officer", 120, 0.20f, 0.25f, true, 160, 0, 0};

// ---------------------------------------------------------------------------------------------- goals of the shift

struct Tally { float walked = 0; int booked = 0; } g_tally;
struct Goal { const char* name; const char* what; int need, pay; int (*have)(); };
const Goal kGoals[] = {
    {"Write tickets", "Traffic stops with something to fine.", 3, 220, [] { return C.tickets - g_shift.tickets; }},
    {"Make arrests", "Anyone in handcuffs with a reason counts.", 3, 300, [] { return C.arrests - g_shift.arrests; }},
    {"Close calls", "Any call or case that ends well.", 4, 320, [] { return C.calls - g_shift.calls; }},
    {"Stop people or cars", "Pull cars over, or stop someone on foot.", 5, 200, [] { return C.stops - g_shift.stops; }},
    {"Run names and plates", "Through dispatch, during a stop.", 6, 180, [] { return g_lookupCount; }},
    {"Walk your beat", "Yards on foot, on duty.", 900, 200, [] { return int(g_tally.walked * 1.094f); }},
    {"Book suspects yourself", "Drive them to a station instead of calling transport.", 2, 240, [] { return g_tally.booked; }},
    {"Serve a warrant", "Pick one from the warrant board.", 1, 250, [] { return C.served - g_shift.served; }},
    {"Deliver a prisoner", "Ask for a prisoner transfer at a station.", 1, 250, [] { return C.delivered - g_shift.delivered; }},
    {"Solve a case", "Take one at the detective desk.", 1, 400, [] { return C.solved - g_shift.solved; }},
};
constexpr int kGoalCount = int(std::size(kGoals)), kGoalsAShift = 3;
struct ShiftGoal { int which; bool done; };
std::vector<ShiftGoal> g_goals;
int goalsDone() { int n = 0; for (const ShiftGoal& g : g_goals) n += g.done; return n; }

long long payOut(int base) {  // into the wallet, by the player's settings; 0 when it's full
    const long long pay = std::llround(double(base) * kPayMults[S.pay] * (1 + 0.08 * rankIndex()));
    if (moneyGet(VH_MONEY_WALLET) < 0 || !(moneyAdd(VH_MONEY_WALLET, pay) || moneyAdd(VH_MONEY_CHECKING, pay))) return 0;
    C.earned += pay;
    return pay;
}
void newGoals() {
    g_tally = Tally{}, g_lookupCount = 0;
    g_goals.clear();
    while (int(g_goals.size()) < kGoalsAShift) {
        const int i = deal("goals", kGoalCount);
        bool twice = false;
        for (const ShiftGoal& g : g_goals) twice = twice || g.which == i;
        if (!twice) g_goals.push_back({i, false});
    }
}
void updateGoals() {
    static Vector3 last;
    const Vector3 here = posOf(me());
    const float d = dist2(here.x, here.y, last.x, last.y);
    if (!vehicleOf(me()).valid() && d < 9) g_tally.walked += d;
    last = here;
    for (ShiftGoal& g : g_goals) {
        const Goal& k = kGoals[g.which];
        if (g.done || k.have() < k.need) continue;
        g.done = true;
        const long long pay = payOut(k.pay);
        const bool all = goalsDone() == int(g_goals.size());
        const int rank = rankIndex();
        if (all) ++C.calls;
        saveCareer();
        sound(L"done");
        say("Goal reached: " + std::string(k.name), (pay ? "+" + money(pay) + ". " : std::string()) + (all ? "That was the last one: it counts as an extra call toward your next rank." : fmt("%d of %d this shift.", goalsDone(), int(g_goals.size()))), Tone::Good, 7);
        if (rankIndex() > rank) banner("Promoted", kRanks[rankIndex()].name, "All goals of the shift reached", Tone::Good);
    }
}

// ---------------------------------------------------------------------------------------------- going after somebody by name

// A person the player went looking for: searched for by description, like a suspect at large. Accepted right away.
bool beginHunt(const CallKind& kind, const Person& as, const Known* look, const Store& where, int file, bool innocent) {
    if (g_call || !g_duty) return false;
    forgetStrangers();
    const Vector3 here = posOf(me());
    Call* c = new Call;
    c->kind = &kind;
    c->store = placeAt(where.x, where.y, where, std::string("Near ") + where.name);
    c->look = looksKnown() ? look : nullptr, c->hidden = c->look != nullptr;
    c->file = file, c->named = true, c->innocent = innocent, c->as = as;
    c->t0 = c->since = g_clock;
    c->straight = c->away = dist2(here.x, here.y, where.x, where.y);
    c->limit = 420 + c->straight / 5;
    c->roll = innocent ? 0.0f : float(randomInt(1000)) / 1000;
    c->stamina = 22 + randomInt(24);
    c->who = as.name;
    g_call = c, g_nextCall = -1;
    log(fmt("work: looking for %s near %s, %.0f m away", as.name.c_str(), where.name, double(c->straight)));
    acceptCall();
    return true;
}
const Store* farStore(const Vector3& from, float least) {  // a shop to be found near, not one already used lately
    const Store* s = nullptr;
    for (int i = 0; i < 12; ++i) {
        s = chooseStore(from);
        if (!s) return nullptr;
        g_recent.push_back(s);
        if (g_recent.size() > 8) g_recent.pop_front();
        if (dist2(s->x, s->y, from.x, from.y) >= least) break;
    }
    return s;
}

// ---------------------------------------------------------------------------------------------- the warrant board

struct Wanted { Person as; const Known* look; const char* what; int months; bool armed; const Store* where; };
std::vector<Wanted> g_wanted;
constexpr int kBoard = 5;
void stockWarrants() {
    static const struct { const char* what; bool armed; } kFor[] = {{"burglary", false}, {"armed robbery", true}, {"grand theft auto", false}, {"failure to appear", false}, {"assault", false}, {"drug trafficking", true},
                                                                     {"fraud", false}, {"probation violation", false}, {"attempted murder", true}, {"kidnapping", true}};
    while (int(g_wanted.size()) < kBoard) {
        const Known& k = kKnown[deal("wanted looks", int(std::size(kKnown)))];
        const auto& f = kFor[deal("wanted for", int(std::size(kFor)))];
        const Store* s = farStore(posOf(me()), 250);
        if (!s) return;
        Person p = makePerson(k.male, 12);
        p.warrant = f.what, p.nervous = true, p.gun = f.armed ? 2 : 0, p.alcohol = 0;
        g_wanted.push_back({p, &k, f.what, 0, f.armed, s});
    }
}
void freshWarrants() {  // the board is about the part of the map the player works in
    const Vector3 here = posOf(me());
    const size_t before = g_wanted.size();
    g_wanted.erase(std::remove_if(g_wanted.begin(), g_wanted.end(), [&](const Wanted& k) { return dist2(k.where->x, k.where->y, here.x, here.y) > 4500; }), g_wanted.end());
    if (g_wanted.size() < before || before < size_t(kBoard)) stockWarrants();
}
void serveWarrant(int i) {
    if (i < 0 || i >= int(g_wanted.size()) || g_call || !g_duty) return;
    const Wanted w = g_wanted[size_t(i)];
    if (beginHunt(w.armed ? kServeArmed : kServe, w.as, w.look, *w.where, kWarrantFile, false)) {
        say(w.as.name, std::string("Wanted for ") + w.what + ". " + (looksKnown() ? described(*w.look) + "." : "Marked on your map once you're there."), w.armed ? Tone::Bad : Tone::Info, 8);
        push("d_wanted");
    }
}

// ---------------------------------------------------------------------------------------------- detective cases

// What a suspect is known for. A clue at the scene gives away one of these; the witness saw whether it was a man or a woman.
enum Trait { kShoe, kHand, kSmokes, kDrives, kLives, kLikes, kTraits };
const char* const kTraitNames[kTraits] = {"Shoe size", "Writes", "Smokes", "Drives", "Lives in", "Known for"};
const char* const kTraitValues[kTraits][6] = {
    {"8", "9", "10", "11", "12", "13"},
    {"Right-handed", "Left-handed"},
    {"Redwood", "Debonaire", "Sphynx", "Doesn't smoke"},
    {"Blue pickup", "Black sedan", "White van", "Red coupe", "Yellow SUV"},
    {"Little Cuba", "Ocean Beach", "Southside", "Hamlet", "Rockridge", "Belville"},
    {"Has a brown dog", "Owns a boat", "Plays guitar", "Surfs", "Coaches baseball"},
};
constexpr int kTraitSize[kTraits] = {6, 2, 4, 5, 6, 5};
const char* const kColours[] = {"Blue", "Black", "White", "Red", "Yellow"};           // of the cars above
const char* const kPictures[] = {"a brown dog", "a small boat", "a guitar", "a surfboard", "a kids' baseball team"};  // on a phone, for the last trait

struct Crime { const char* name; const char* charge; int months; const char* story[2]; int pay; bool armed, body; const char* proof; };
const Crime kCrimes[] = {
    {"Burglary", "Burglary", 30, {"Someone broke in after closing and emptied the register. Nobody noticed until this morning.", "The back door was forced overnight and the safe is gone."}, 520, false, false, " still had what was taken."},
    {"Robbery", "Armed robbery", 72, {"Someone with a gun robbed the owner outside and walked off. The officers got here too late.", "The day's takings were robbed at gunpoint on the way to the bank."}, 640, true, false, " still had the money, and no way to explain it."},
    {"Assault", "Aggravated assault", 48, {"Someone was hit from behind and is still in the hospital. They remember nothing.", "A guard was beaten and left on the ground. Doctors say they'll make it."}, 560, false, false, " had blood on their shoes, and no way to explain it."},
    {"Homicide", "Murder", 300, {"Someone was found dead on the sidewalk early this morning. No wallet, no phone.", "One shot, one victim, and nobody heard a thing. That's what they say, anyway."}, 900, true, true, " had the victim's phone, and no way to explain it."},
    {"Hit and run", "Leaving the scene of a crash", 24, {"Someone on a bike was hit by a car. The driver got out, looked around and left.", "A parked car was rammed with its owner inside. The driver walked away."}, 540, false, false, " never got the dents out of the car. They fit."},
};
CallKind kCaseArrest[] = {  // the arrest at the end of each; its crime and pay come from the table above
    {"Case: Burglary", "wanted", "Drive to where they were seen", Scene::Hunt, "Burglary", 30, 0.50f, 0.38f, false, 520, 0, 0},
    {"Case: Robbery", "wanted", "Drive to where they were seen", Scene::Hunt, "Armed robbery", 72, 0.34f, 0.32f, true, 640, 0, 0},
    {"Case: Assault", "wanted", "Drive to where they were seen", Scene::Hunt, "Aggravated assault", 48, 0.36f, 0.30f, false, 560, 0, 0},
    {"Case: Homicide", "wanted", "Drive to where they were seen", Scene::Hunt, "Murder", 300, 0.30f, 0.32f, true, 900, 0, 0},
    {"Case: Hit and run", "wanted", "Drive to where they were seen", Scene::Hunt, "Leaving the scene of a crash", 24, 0.58f, 0.36f, false, 540, 0, 0},
};
constexpr int kCrimeCount = int(std::size(kCrimes));
static_assert(std::size(kCaseArrest) == std::size(kCrimes));

struct Suspect { Person as; const Known* look; int is[kTraits]; const char* alibi; bool sure, out; };
struct Clue { int trait; bool found; Vector3 at; Object thing, marker; };
struct Case {
    bool open = false;
    unsigned seed = 0;
    int crime = 0, culprit = 0, mistakes = 0;
    const Store* where = nullptr;
    std::string number;
    std::vector<Suspect> people;
    std::vector<Clue> clues;
    bool heard = false, seen = false;  // the witness; the officer has been there
    // what stands there while the player is near
    bool built = false;
    Vector3 spot;
    double triedAt = -10, begun = 0;
    int tries = 0, marker = 0;
    Ped witness;
    std::vector<Entity> things;
} g_case;
int g_caseLook = 0;  // the suspect whose page is open

int cluesFound() { int n = 0; for (const Clue& c : g_case.clues) n += c.found; return n; }
bool sceneDone() { return g_case.open && g_case.heard && cluesFound() == int(g_case.clues.size()); }
bool sameSex(const Suspect& a, const Suspect& b) { return a.look->male == b.look->male; }
bool fitsClue(const Case& k, const Suspect& s, const Clue& c) { return s.is[c.trait] == k.people[size_t(k.culprit)].is[c.trait]; }
bool fitsAll(const Case& k, const Suspect& s) {
    bool all = sameSex(s, k.people[size_t(k.culprit)]);
    for (const Clue& c : k.clues) all = all && fitsClue(k, s, c);
    return all && !s.sure;
}
std::string clueText(int trait, int v) {
    switch (trait) {
    case kShoe: return std::string("A shoe print in the dirt, clear as day. Size ") + kTraitValues[kShoe][v] + ".";
    case kHand: return v ? "A handwritten list, the ink smeared from left to right. A left-hander wrote it." : "A handwritten list, clean, with the letters leaning right. A right-hander wrote it.";
    case kSmokes: return std::string("A pack of ") + kTraitValues[kSmokes][v] + " cigarettes, half full. Nobody here smokes those.";
    case kDrives: return std::string(kColours[v]) + " paint, scraped off on a traffic cone. It's fresh.";
    case kLives: return std::string("A receipt from a cafe in ") + kTraitValues[kLives][v] + ", an hour older than the crime.";
    default: return std::string("A phone, locked. The picture on it shows ") + kPictures[v] + ".";
    }
}
std::string clueShort(int trait, int v) {
    switch (trait) {
    case kShoe: return std::string("Size ") + kTraitValues[kShoe][v];
    case kHand: return kTraitValues[kHand][v];
    case kSmokes: return kTraitValues[kSmokes][v];
    case kDrives: return std::string(kColours[v]) + " paint";
    case kLives: return kTraitValues[kLives][v];
    default: return std::string("Picture of ") + kPictures[v];
    }
}
const char* const kClueNames[kTraits] = {"Shoe print", "Handwriting", "Cigarettes", "Paint on a cone", "Cafe receipt", "Lost phone"};

// Makes up a case from a number, always the same one from the same number, so a case survives the end of the game. The
// clues and the alibis together leave exactly one suspect; no clue does that alone.
Case makeCase(unsigned seed, const Store* where) {
    const std::mt19937 before = rng();
    rng().seed(seed);
    Case k;
    k.open = true, k.seed = seed, k.where = where;
    k.crime = randomInt(kCrimeCount);
    k.number = fmt("26-%04d", 1000 + randomInt(9000));
    static const char* const kVague[] = {"Home alone. Nobody can confirm it", "Says they were driving around", "Says they were asleep", "Won't say where they were", "Says they were at a bar. Can't name it"};
    static const char* const kSure[] = {"At work. Two coworkers confirm it", "In the hospital overnight. Records confirm it", "Held at another station that night"};
    for (int tries = 0; tries < 4000; ++tries) {
        k.people.clear(), k.clues.clear();
        std::vector<int> looks;
        while (looks.size() < 5) {
            const int l = randomInt(int(std::size(kKnown)));
            if (std::find(looks.begin(), looks.end(), l) == looks.end()) looks.push_back(l);
        }
        for (int l : looks) {
            Suspect s;
            s.look = &kKnown[l], s.out = false, s.sure = chance(0.15f);
            s.as = makePerson(s.look->male, 12);
            s.as.warrant = s.as.drug = nullptr, s.as.gun = 0, s.as.alcohol = 0, s.as.high = false;
            for (int t = 0; t < kTraits; ++t) s.is[t] = randomInt(std::min(3, kTraitSize[t])) + (kTraitSize[t] > 3 ? int(seed >> t) % (kTraitSize[t] - 2) : 0);
            s.alibi = s.sure ? pick(kSure) : pick(kVague);
            k.people.push_back(s);
        }
        bool twice = false;
        for (size_t a = 0; a < 5; ++a) for (size_t b = a + 1; b < 5; ++b) twice = twice || k.people[a].as.name == k.people[b].as.name;
        k.culprit = randomInt(5);
        Suspect& guilty_ = k.people[size_t(k.culprit)];
        if (guilty_.sure || twice) continue;
        std::vector<int> traits;
        for (int t = 0; t < kTraits; ++t) if (t != kSmokes || guilty_.is[t] != 3) traits.push_back(t);
        std::shuffle(traits.begin(), traits.end(), rng());
        for (int i = 0; i < 4; ++i) k.clues.push_back({traits[size_t(i)], false, {}, {}, {}});
        if (chance(0.5f)) {  // somebody all of it points to as well, who really was somewhere else
            Suspect& other = k.people[size_t((k.culprit + 1 + randomInt(4)) % 5)];
            if (!sameSex(other, guilty_)) continue;
            for (int t = 0; t < kTraits; ++t) other.is[t] = guilty_.is[t];
            other.sure = true, other.alibi = pick(kSure);
        }
        int fit = 0, women = 0;
        bool fair = true;
        for (const Suspect& s : k.people) fit += fitsAll(k, s), women += !s.look->male;
        for (const Clue& c : k.clues) {  // none of them gives it away, and each of them says something
            int n = 0;
            for (const Suspect& s : k.people) n += fitsClue(k, s, c);
            fair = fair && n >= 2 && n <= 4;
        }
        if (fit == 1 && fair && women > 0 && women < 5) break;
    }
    Suspect& g = k.people[size_t(k.culprit)];
    g.as.nervous = true, g.as.gun = kCrimes[k.crime].armed ? 2 : 0;
    rng() = before;
    return k;
}
void saveCase() {
    const Case& k = g_case;
    unsigned found = 0, out = 0;
    for (size_t i = 0; i < k.clues.size(); ++i) found |= unsigned(k.clues[i].found) << i;
    for (size_t i = 0; i < k.people.size(); ++i) out |= unsigned(k.people[i].out) << i;
    iniSet(L"case", L"number", k.open ? (long long)k.seed : 0);
    iniSet(L"case", L"place", k.open ? (long long)(k.where - kStores) : 0);
    iniSet(L"case", L"found", (long long)(found | unsigned(k.heard) << 8 | unsigned(k.seen) << 9));
    iniSet(L"case", L"cleared", out);
    iniSet(L"case", L"mistakes", k.mistakes);
}
void loadCase() {
    const long long seed = iniLong(L"case", L"number"), place = iniLong(L"case", L"place"), found = iniLong(L"case", L"found"), out = iniLong(L"case", L"cleared");
    if (seed <= 0 || place < 0 || place >= (long long)std::size(kStores)) return;
    g_case = makeCase(unsigned(seed), &kStores[place]);
    for (size_t i = 0; i < g_case.clues.size(); ++i) g_case.clues[i].found = found >> i & 1;
    for (size_t i = 0; i < g_case.people.size(); ++i) g_case.people[i].out = out >> i & 1;
    g_case.heard = found >> 8 & 1, g_case.seen = found >> 9 & 1;
    g_case.mistakes = int(iniLong(L"case", L"mistakes"));
    log("case: " + g_case.number + " is still open");
}

void clearScene() {  // the officers pack up
    for (const Entity e : g_case.things) if (exists(e)) deleteEntity(e);
    for (Clue& c : g_case.clues) c.thing = c.marker = Object{};
    g_case.things.clear();
    g_case.witness = Ped{};
    g_case.built = false, g_case.tries = 0;
    if (g_case.marker) mapMarkerRemove(g_case.marker), g_case.marker = 0;
}
void routeToScene() {
    if (!g_case.open) return;
    const Store& s = *g_case.where;
    const float z = posOf(me()).z;
    setWaypoint(s.x, s.y, z);
    if (!g_case.marker) g_case.marker = mapMarkerAdd(g_case.built ? g_case.spot : vec(s.x, s.y, z), VH_MARKER_OBJECTIVE);
}
void openCase() {  // the player takes the next one
    if (!g_duty || g_case.open) return;
    const Store* s = farStore(posOf(me()), 300);
    if (!s) return;
    g_case = makeCase(1 + unsigned(rng()() % 2000000000u), s);
    g_case.begun = g_clock;
    saveCase();
    routeToScene();
    sound(L"ok");
    radio("ack");
    say(std::string(kCrimes[g_case.crime].name) + ", case " + g_case.number, kCrimes[g_case.crime].story[g_case.seed & 1], Tone::Info, 10);
    log(fmt("case: %s at %s, culprit %d", kCrimes[g_case.crime].name, s->name, g_case.culprit));
}
void dropCase() {
    if (!g_case.open) return;
    clearScene();
    clearWaypoint();
    g_case = Case{};
    saveCase();
    say("Case handed over", "Another detective takes it from here.");
}

// What lies there, by its name in the game's files (the key is the MurmurHash3 of it).
constexpr uint64_t kEvidenceSign = 0x9847A0FBEE7B5A8Cull, kCone = 0x3505FBFE0F42198Full, kNotepad = 0x5B104C577539CAC5ull, kReceipt = 0xE5C27859943BBBB2ull, kPhone = 0xFB17B352B1F20CB8ull,
                   kCovered = 0xC27054E1487EB389ull;
const uint64_t kPacks[] = {0x8C1460D37D550A37ull, 0x46FF34C7B78B6EE3ull, 0x3154B7B492AD0441ull};  // Redwood, Debonaire, Sphynx
uint64_t thingOf(int trait, int v) {
    switch (trait) {
    case kHand: return kNotepad;
    case kSmokes: return kPacks[std::clamp(v, 0, 2)];
    case kDrives: return kCone;
    case kLives: return kReceipt;
    case kLikes: return kPhone;
    default: return 0;  // a print in the dirt: only the sign beside it
    }
}
bool lay(uint64_t model, const Vector3& at, float heading, Object* out) {  // waits
    Object o;
    if (!model || !spawnObject(model, at, &o) || !exists(o)) return false;
    takeOver(o);
    face(o, heading);
    ENTITY::SET_ENTITY_COORDS(o, at, FALSE, FALSE, FALSE, FALSE, -1);
    ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
    g_case.things.push_back(o);
    *out = o;
    return true;
}
bool stand(uint64_t model, const Vector3& at, float heading, Ped* out) {  // waits
    if (!placePed(model, at, heading, out)) return false;
    g_case.things.push_back(*out);
    Vector3 spot = at;
    for (int i = 0; i < 10 && !settle(*out, spot, dist3(posOf(me()), at)); ++i) WAIT(150);
    face(*out, heading);
    return true;
}
// The scene at the side of the road: a patrol car with its lights on, an officer, the witness, and the clues along the
// pavement. Waits.
void buildScene() {
    Case& k = g_case;
    k.triedAt = g_clock;
    ++k.tries;
    const unsigned seed = k.seed;
    const auto still = [&] { return g_case.open && g_case.seed == seed && g_duty; };
    const Vector3 here = posOf(me()), place = vec(k.where->x, k.where->y, here.z);
    Vector3 road;
    float h = 0;
    if (!roadBy(place, 130, &road, &h)) return;
    const Vector3 spot = besideRoad(road, h);
    float z;
    if (!findGround(spot.x, spot.y, spot.z, &z)) return;  // not loaded yet
    k.spot = vec(spot.x, spot.y, z);
    const float ux = -std::sin(h), uy = std::cos(h), rx = std::cos(h), ry = std::sin(h);  // along the road, and across it
    const auto on = [&](float along, float across, Vector3* at) {  // on the ground there, or closer in when that's no good
        for (float f : {1.0f, 0.6f, 0.3f}) {
            float g;
            const float x = k.spot.x + (ux * along + rx * across) * f, y = k.spot.y + (uy * along + ry * across) * f;
            if (!findGround(x, y, k.spot.z, &g) || std::fabs(g - k.spot.z) > 1.3f || flooded(x, y, g)) continue;
            *at = vec(x, y, g);
            return true;
        }
        return false;
    };
    k.built = true;
    log(fmt("case: scene at %.1f %.1f %.1f, road %.1f %.1f", double(k.spot.x), double(k.spot.y), double(k.spot.z), double(road.x), double(road.y)));
    const float side = (k.spot.x - road.x) * rx + (k.spot.y - road.y) * ry < 0 ? -1.0f : 1.0f;  // the spot's side of the road
    const float alongs[] = {-8.5f, -4.2f, 3.8f, 8.0f};
    for (size_t i = 0; i < k.clues.size() && still(); ++i) {
        Clue& c = k.clues[i];
        const float across = -side * (0.45f + 0.45f * float(std::sin(double(seed % 97) + 2.1 * double(i))));  // on the road's side of the pavement: there may be a wall
        if (!on(alongs[i % 4], across, &c.at)) c.at = vec(k.spot.x + ux * (float(i) - 1.5f), k.spot.y + uy * (float(i) - 1.5f), k.spot.z);
        if (c.found) continue;
        lay(kEvidenceSign, c.at, h, &c.marker);
        if (!still()) return;
        const uint64_t thing = thingOf(c.trait, k.people[size_t(k.culprit)].is[c.trait]);
        if (thing) lay(thing, vec(c.at.x + ux * 0.28f, c.at.y + uy * 0.28f, c.at.z), h + 0.9f * float(i), &c.thing);
    }
    Vector3 at;
    Object o;
    if (still() && kCrimes[k.crime].body && on(0.4f, 0.6f, &at)) lay(kCovered, at, h + 0.4f, &o);
    for (int i = 0; i < 2 && still(); ++i) if (on(i ? 11.0f : -11.0f, -side * 1.6f, &at)) lay(kCone, at, h, &o);
    // the officer and the witness, facing each other
    Ped officer;
    const uint64_t* uniform = kCrews[g_stationCrew].model;
    if (still() && on(-12.8f, 0, &at)) stand(kSuspects[(seed >> 3) % std::size(kSuspects)], at, h, &k.witness);
    if (still() && on(-14.7f, 0.2f, &at)) stand(uniform[seed & 1] ? uniform[seed & 1] : uniform[0], at, h + kPi, &officer);
    if (!still()) return;
    if (exists(k.witness)) face(k.witness, h + kPi);
    if (exists(officer)) face(officer, h);
    // the car, on the spot's side, clear of the lane
    const int which = int(seed >> 5) % 4;
    const Vector3 curb = vec(road.x + rx * side * 2.8f + ux * 13, road.y + ry * side * 2.8f + uy * 13, road.z + 0.5f);
    Vehicle v;
    if (!MISC::IS_POSITION_OCCUPIED(curb, 2.2f, FALSE, TRUE, FALSE, FALSE, FALSE, Entity{}, FALSE) && spawnVehicle(kCars[which].model, curb, side > 0 ? h : h + kPi, &v) && exists(v)) {
        takeOver(v);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
        dress(v, kCars[which].looks[0]);
        glow(v, 3);
        k.things.push_back(v);
    }
    if (g_case.marker) mapMarkerRemove(g_case.marker);
    g_case.marker = mapMarkerAdd(k.spot, VH_MARKER_OBJECTIVE);
    log(fmt("case: %d things at the scene, witness %s", int(k.things.size()), exists(k.witness) ? idOf(k.witness).c_str() : "missing"));
}
int clueNear() {  // the one at the player's feet
    if (!g_case.built || vehicleOf(me()).valid()) return -1;
    const Vector3 here = posOf(me());
    int best = -1;
    float least = 1.9f;
    for (size_t i = 0; i < g_case.clues.size(); ++i) {
        const Clue& c = g_case.clues[i];
        const float d = dist2(c.at.x, c.at.y, here.x, here.y);
        if (!c.found && d < least && std::fabs(c.at.z - here.z) < 2.5f) least = d, best = int(i);
    }
    return best;
}
bool witnessNear() { return g_case.built && !g_case.heard && exists(g_case.witness) && !isDown(g_case.witness) && !vehicleOf(me()).valid() && dist3(posOf(g_case.witness), posOf(me())) < 2.8f; }
void afterClue() {
    saveCase();
    if (sceneDone()) say("That's everything", "Open the case file and compare the suspects with what you found.", Tone::Good, 8);
}
void lookAtClue() {  // waits
    const int i = clueNear();
    if (i < 0) return;
    const Ped p = me();
    const unsigned seed = g_case.seed;
    WEAPON::SET_CURRENT_PED_WEAPON(p, kUnarmed, TRUE, 0, FALSE, FALSE, 4);
    const Vector3 at = g_case.clues[size_t(i)].at;
    face(p, headingTo(posOf(p), at));
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, kTendScenario, -1, TRUE, 0, ENTITY::GET_ENTITY_HEADING(p), FALSE);
    WAIT(3200);
    if (me() == p) TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
    if (!g_case.open || g_case.seed != seed) return;
    Clue& c = g_case.clues[size_t(i)];
    c.found = true;
    for (const Object o : {c.thing, c.marker}) if (exists(o)) deleteEntity(o);  // bagged
    sound(L"ok");
    say(fmt("Evidence %d of %d: %s", cluesFound(), int(g_case.clues.size()), kClueNames[c.trait]), clueText(c.trait, g_case.people[size_t(g_case.culprit)].is[c.trait]), Tone::Good, 9);
    afterClue();
}
std::string witnessText() { return g_case.people[size_t(g_case.culprit)].look->male ? "Saw a man leave in a hurry. He was alone." : "Saw a woman leave in a hurry. She was alone."; }
void hearWitness() {  // waits
    if (!witnessNear()) return;
    const unsigned seed = g_case.seed;
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(g_case.witness, me(), 4000, 0, 0, 0);
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(me(), g_case.witness, 1500, 0, 0, 0);
    WAIT(2200);
    if (!g_case.open || g_case.seed != seed) return;
    g_case.heard = true;
    sound(L"ok");
    say("The witness", witnessText(), Tone::Good, 8);
    afterClue();
}
void bringIn(int i) {  // the player has made up their mind
    if (!g_case.open || g_call || !g_duty || i < 0 || i >= int(g_case.people.size())) return;
    const Suspect& s = g_case.people[size_t(i)];
    if (s.out) return;
    const Store* where = farStore(posOf(me()), 250);
    if (!where) return;
    if (beginHunt(kCaseArrest[g_case.crime], s.as, s.look, *where, kCaseFile, i != g_case.culprit)) {
        g_caseLook = i;
        say(s.as.name, "Last seen near " + std::string(where->name) + ". " + (looksKnown() ? described(*s.look) + "." : ""), Tone::Info, 8);
    }
}
bool caseBusy() {  // the player is on the way to the scene or at it: dispatch leaves them alone
    if (!g_case.open || sceneDone()) return false;
    return (!g_case.seen && g_clock - g_case.begun < 600 && g_case.begun > 0) || g_case.built;
}
void updateCase() {
    if (!g_case.open) return;
    if (!g_duty) { if (g_case.built) clearScene(); return; }
    const Vector3 here = posOf(me());
    const float d = g_case.built ? dist2(g_case.spot.x, g_case.spot.y, here.x, here.y) : dist2(g_case.where->x, g_case.where->y, here.x, here.y);
    if (g_case.built) {
        if (d > 230 || (g_call && g_call->phase != Phase::Offer && d > 120)) { clearScene(); return; }
        if (!g_case.seen && d < 30) {
            g_case.seen = true;
            clearWaypoint();
            saveCase();
            radio("scene");
            say("Crime scene", "Talk to the witness and look at everything that's marked.", Tone::Info, 7);
        }
        return;
    }
    if (sceneDone() || (g_call && g_call->phase != Phase::Offer) || d > 130 || g_case.tries >= 25 || g_clock - g_case.triedAt < 1.5) return;
    buildScene();
}

// ---------------------------------------------------------------------------------------------- prisoner transfers

void beginTransfer(int from) {  // waits
    if (g_call || !g_duty) return;
    const Vector3 here = posOf(me());
    if (!exists(g_myCar) || dist3(posOf(g_myCar), here) > 80) { say("Prisoner transfer", "Take a car from the garage first and leave it outside.", Tone::Info, 6); return; }
    std::vector<int> to;
    for (int i = 0; i < kStationCount; ++i) if (i != from && dist2(kStations[i].x, kStations[i].y, kStations[from].x, kStations[from].y) > 400) to.push_back(i);
    std::sort(to.begin(), to.end(), [&](int a, int b) { return dist2(kStations[a].x, kStations[a].y, here.x, here.y) < dist2(kStations[b].x, kStations[b].y, here.x, here.y); });
    const int dest = to[size_t(randomInt(3))];
    const Vector3 by = offsetOf(g_myCar, 2.6f, -1.8f, 0);
    const int model = randomInt(int(std::size(kSuspects)));
    Ped p;
    if (!placePed(kSuspects[model], by, headingOf(g_myCar), &p) || !exists(p)) { say("Prisoner transfer", "They need a moment. Ask again.", Tone::Bad); return; }
    static Store plain{0, 0, "", "", ""};
    Call* c = new Call;
    c->kind = &kTransfer, c->file = kTransferFile, c->dest = dest;
    c->store = placeAt(kStations[dest].cx, kStations[dest].cy, plain, kStations[dest].name);
    c->ped = p, c->spot = by, c->road = by, c->hasSpot = true, c->frozen = true, c->onScene = true;
    c->t0 = c->since = g_clock, c->straight = dist2(here.x, here.y, kStations[dest].cx, kStations[dest].cy);
    Person& w = personOf(p);
    w.warrant = pick(kWarrants), w.gun = 0, w.drug = nullptr, w.idSeen = w.frisked = true;
    c->who = w.name, c->cause = kWarrant;
    if (chance(0.45f)) c->ambushAt = c->straight * (0.35f + 0.3f * float(randomInt(100)) / 100);
    PED::SET_ENABLE_HANDCUFFS(p, TRUE, FALSE);
    g_call = c, g_nextCall = -1;
    c->phase = Phase::Custody, c->orderAt = -10, c->nextTalk = g_clock + 4;
    mark(*c, mapMarkerAddForEntity(p, VH_MARKER_FRIENDLY));
    sound(L"ok");
    say("Prisoner transfer", w.name + " goes to " + kStations[dest].name + ", " + distText(c->straight) + ". They're waiting by your car.", Tone::Info, 8);
    log(fmt("transfer: to %s, %.0f m%s", kStations[dest].name, double(c->straight), c->ambushAt > 0 ? ", with an ambush" : ""));
}
// Friends of the prisoner: a car across the road up ahead and two people with guns behind it. Waits.
void ambush(Call& c) {
    const Vehicle mine = vehicleOf(me());
    if (!mine.valid() || speedOf(mine) < 6) return;
    const Vector3 here = posOf(me());
    Vector3 road;
    float h = 0;
    bool ok = false;
    for (float far_ : {185.0f, 230.0f, 150.0f}) if (!ok) ok = followRoad(mine, far_, &road, &h) && !inSight(road);
    if (!ok && ++c.strays > 3) {  // no road to follow for a while: anywhere ahead, then
        const Vector3 ahead = offsetOf(mine, 0, 190, 0);
        for (int i = 0; i < 24 && !ok; ++i) {
            if (!someRoad(ahead, 80, &road, &h)) continue;
            const float d = dist2(road.x, road.y, here.x, here.y);
            ok = d > 120 && d < 290 && !inSight(road) && std::fabs(road.z - here.z) < 14;
        }
    }
    if (!ok) { c.ambushAt = c.straight - dist2(here.x, here.y, kStations[c.dest].cx, kStations[c.dest].cy) + 60; return; }  // further on, then
    c.ambushAt = -1;
    Vehicle v;
    if (!spawnVehicle(plainCar(), vec(road.x, road.y, road.z + 0.5f), h + kPi / 2, &v) || !exists(v)) return;
    takeOver(v);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(v, TRUE);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
    if (!live(c)) { deleteEntity(v); return; }
    c.wheels = v;
    CarRecord& r = carOf(v);
    r.stolen = true, r.owner = fullName(chance(0.5f));
    const float away_ = headingTo(here, road);  // behind the car, as the player sees it
    c.spot = vec(road.x - std::sin(away_) * 3.2f, road.y + std::cos(away_) * 3.2f, road.z);
    for (int i = 0; i < 2; ++i) addMate(c, std::cos(away_) * (i ? -1.8f : 1.8f), std::sin(away_) * (i ? -1.8f : 1.8f), Mood::Fight);
    log(fmt("transfer: an ambush %.0f m ahead at %.1f %.1f", double(dist2(road.x, road.y, here.x, here.y)), double(road.x), double(road.y)));
}
void updateTransfer() {
    if (!g_call || g_call->file != kTransferFile) return;
    Call& c = *g_call;
    const Vector3 here = posOf(me());
    const Station& s = kStations[c.dest];
    if (c.ambushAt > 0 && c.phase == Phase::Seated && c.straight - dist2(here.x, here.y, s.cx, s.cy) > c.ambushAt) ambush(c);
    if (c.warned || c.extras.empty()) return;
    float near_ = 1e9f;
    for (const Extra& e : c.extras) if (isMate(e)) near_ = std::min(near_, dist3(posOf(e.ped), here));
    if (near_ < 1e8f && near_ > 330) {  // the player took another road: they try again there
        log(fmt("transfer: the player isn't coming past them, %.0f m away", double(near_)));
        for (const Extra& e : c.extras) deleteEntity(e.ped);
        c.extras.clear();
        if (exists(c.wheels)) deleteEntity(c.wheels);
        c.wheels = Vehicle{};
        if (++c.moved <= 3 && dist2(here.x, here.y, s.cx, s.cy) > 500) c.ambushAt = c.straight - dist2(here.x, here.y, s.cx, s.cy) + 20;
        return;
    }
    for (const Extra& e : c.extras) if (isMate(e) && dist3(posOf(e.ped), here) < 75) {
        c.warned = true;
        sound(L"offer");
        say("Ambush", "They want your prisoner back. Fight, or get past them.", Tone::Bad, 7);
        radio("shots");
        return;
    }
}
bool atDestination(const Vector3& here) {  // where the case's prisoner may be handed over
    const Call& c = *g_call;
    if (c.dest >= 0) return std::min(dist3(here, vec(kStations[c.dest].cx, kStations[c.dest].cy, kStations[c.dest].cz)), dist3(here, vec(kStations[c.dest].x, kStations[c.dest].y, kStations[c.dest].z))) < 26;
    float d;
    stationNear(here, &d);
    return d < 26;
}

// ---------------------------------------------------------------------------------------------- how it ended

// From endCall, once the money is given: WRONG when whoever was brought in had done nothing.
void workOver(int file, End how, bool held, bool wrong, const std::string& name) {
    if (how == End::Booked) ++g_tally.booked;
    if (file == kWarrantFile) {
        if (held || how == End::Down) {
            if (held) ++C.served;
            for (size_t i = 0; i < g_wanted.size(); ++i) if (g_wanted[i].as.name == name) { g_wanted.erase(g_wanted.begin() + std::ptrdiff_t(i)); break; }
        }
    } else if (file == kTransferFile) {
        if (held) ++C.delivered;
        else if (how == End::Lost || how == End::Quiet) say("Prisoner lost", "The other station is still waiting for them.", Tone::Bad, 6);
    } else if (file == kCaseFile && g_case.open) {
        Suspect& s = g_case.people[size_t(std::clamp(g_caseLook, 0, int(g_case.people.size()) - 1))];
        const bool right = g_caseLook == g_case.culprit;
        if (held && right) {
            ++C.solved;
            say("Case " + g_case.number + " closed", s.as.name + kCrimes[g_case.crime].proof, Tone::Good, 9);
            clearScene();
            g_case = Case{};
        } else if (how == End::Down && right) {
            say("Case " + g_case.number + " closed", s.as.name + " did it. There won't be a trial.", Tone::Info, 8);
            clearScene();
            g_case = Case{};
        } else if (held || wrong || how == End::Down) {
            s.out = true, ++g_case.mistakes;
            say("Not the one", s.as.name + " can prove where they were. The case is still open.", Tone::Bad, 9);
        } else if (how != End::Quiet) {
            say("The case is still open", s.as.name + " is somewhere else by now. You can try again from the case file.", Tone::Info, 7);
        }
        saveCase();
    }
    saveCareer();
}
