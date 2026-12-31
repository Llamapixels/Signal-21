// Who people are: names, licenses, warrants, what they carry; and what is known of their cars. Included once, inside the
// plugin's namespace. All of it is made up when somebody is first looked at, and stays theirs for the shift.

enum class License { Valid, Expired, Suspended, None };
const char* const kLicenseNames[] = {"Valid", "Expired", "Suspended", "No license"};

// What someone can be booked or fined for: a bit each.
enum Cause : unsigned { kWarrant = 1, kWeapon = 2, kDrugs = 4, kDrunk = 8, kStolenCar = 16, kBadLicense = 32, kFled = 64, kAssault = 128, kCrime = 256, kStolenGoods = 512, kOpenDrink = 1024, kDrunkPublic = 2048 };
struct Charge { unsigned bit; const char* name; int pay; int months; };
const Charge kCharges[] = {
    {kWarrant, "Outstanding warrant", 180, 8},   {kWeapon, "Illegal firearm", 170, 18},   {kDrugs, "Possession", 130, 6},
    {kDrunk, "Driving under the influence", 150, 6}, {kStolenCar, "Stolen vehicle", 260, 24}, {kBadLicense, "Driving while suspended", 80, 2},
    {kFled, "Evading police", 130, 12},          {kAssault, "Assault on an officer", 170, 24}, {kStolenGoods, "Stolen property", 140, 10},
    {kDrunkPublic, "Drunk in public", 90, 1},
};
constexpr unsigned kArrestable = kWarrant | kWeapon | kDrugs | kDrunk | kStolenCar | kBadLicense | kFled | kAssault | kCrime | kStolenGoods | kDrunkPublic;

struct Person {
    std::string name, home, birth;
    bool male = true;
    int age = 30;
    License license = License::Valid;
    const char* warrant = nullptr;  // what for
    const char* past = nullptr;     // earlier trouble
    float alcohol = 0;              // 0.08 is the limit
    const char* drug = nullptr;     // in their pocket
    bool high = false;
    int gun = 0;                    // 1: licensed, 2: not
    bool nervous = false;
    bool idSeen = false, nameRun = false, frisked = false, breath = false, swab = false;
    int part = 0;                   // in a dispute: 1 started it, 2 was hit
    const char* story = nullptr; const char* marks = nullptr;  // what they say happened, and what can be seen on them
    bool heard = false, looked = false;
};
struct CarRecord {
    bool stolen = false, registered = true, insured = true;
    const char* find = nullptr;     // what a search turns up
    unsigned findCause = 0;
    std::string owner;
    bool run = false, searched = false, read = false;
};

const char* const kMen[] = {"Marcus", "Diego", "Tyler", "Andre", "Luis", "Kevin", "Brandon", "Hector", "Wade", "Terrence", "Curtis", "Rafael", "Dwayne", "Colt", "Nico", "Earl", "Javier", "Shane", "Omar", "Travis", "Leon", "Mateo", "Gary", "Derrick", "Ray", "Felix", "Cody", "Vince", "Alonzo", "Walt"};
const char* const kWomen[] = {"Tasha", "Maria", "Brittany", "Keisha", "Rosa", "Amber", "Destiny", "Carmen", "Shelby", "Yolanda", "Crystal", "Valeria", "Monique", "Savannah", "Ines", "Darlene", "Camila", "Jade", "Latoya", "Paige", "Elena", "Tiffany", "Gloria", "Renee", "Bianca", "Dana", "Marisol", "Heather", "Simone", "Kayla"};
const char* const kLast[] = {"Alvarez", "Boone", "Castillo", "Dawkins", "Espinoza", "Fletcher", "Guidry", "Hargrove", "Ibarra", "Jeffers", "Kowalski", "Landry", "Mercado", "Nash", "Ortega", "Pruitt", "Quintero", "Rollins", "Sandoval", "Tolliver", "Underwood", "Valdez", "Whitlock", "Yates", "Zamora", "Beckett", "Crenshaw", "Delgado", "Everly", "Fontaine", "Gaines", "Holloway", "Jimenez", "Kessler", "Lozano", "McBride", "Navarro", "Osborne", "Prather", "Reyes", "Stokes", "Truitt", "Vickers", "Weems"};
const char* const kTowns[] = {"Little Cuba", "Ocean Beach", "Downtown", "Southside", "Hamlet", "Key Lento", "Port Gellhorn", "Ambrosia", "Belville", "Capri", "Watson Bay", "Rockridge", "Washington Island", "Emerald Springs"};
const char* const kWarrants[] = {"failure to appear", "burglary", "assault", "unpaid fines", "grand theft auto", "probation violation", "drug trafficking", "armed robbery", "fraud"};
const char* const kPasts[] = {"One arrest for petty theft", "Two arrests, no convictions", "Conviction for possession", "Conviction for assault", "Several traffic fines", "Served time for burglary"};
const char* const kDrugNames[] = {"a bag of pills", "a small bag of cocaine", "a bag of weed", "a vial of something clear", "a few wraps of meth"};

template <class T, size_t N> T pick(const T (&l)[N]) { return l[randomInt(int(N))]; }
bool chance(float share) { return float(randomInt(10000)) < share * 10000; }

std::string fullName(bool male) { return std::string(male ? pick(kMen) : pick(kWomen)) + " " + pick(kLast); }
Person makePerson(bool male, int hour) {
    Person p;
    p.male = male;
    p.name = fullName(male);
    p.age = 19 + randomInt(48);
    p.birth = fmt("%02d/%02d/%d", 1 + randomInt(12), 1 + randomInt(28), 2026 - p.age);
    p.home = pick(kTowns);
    p.license = chance(0.07f) ? License::Suspended : chance(0.06f) ? License::Expired : chance(0.03f) ? License::None : License::Valid;
    if (chance(0.06f)) p.warrant = pick(kWarrants);
    if (p.warrant || chance(0.18f)) p.past = pick(kPasts);
    const bool late = hour >= 21 || hour < 5;
    if (chance(late ? 0.22f : 0.06f)) p.alcohol = 0.03f + float(randomInt(150)) / 1000;
    if (chance(0.08f)) p.drug = pick(kDrugNames);
    p.high = chance(p.drug ? 0.6f : 0.03f);
    p.gun = chance(0.03f) ? 2 : chance(0.07f) ? 1 : 0;
    p.nervous = p.warrant || p.drug || p.gun == 2 || p.alcohol >= 0.08f || p.high ? chance(0.8f) : chance(0.2f);
    return p;
}
CarRecord makeCar(const Person& driver) {
    CarRecord c;
    c.stolen = chance(0.03f);
    c.registered = !chance(0.08f);
    c.insured = !chance(0.10f);
    c.owner = c.stolen || chance(0.08f) ? fullName(chance(0.5f)) : driver.name;
    static const struct { const char* what; unsigned cause; float share; } kFinds[] = {
        {"an open bottle in the cup holder", kOpenDrink, 0.06f}, {"a bag of pills under the seat", kDrugs, 0.05f}, {"a pistol with no serial number", kWeapon, 0.03f},
        {"a box of phones with store tags on", kStolenGoods, 0.03f}, {"a brick of cocaine in the trunk", kDrugs, 0.01f}};
    for (const auto& f : kFinds) if (!c.find && chance(f.share)) c.find = f.what, c.findCause = f.cause;
    return c;
}

std::map<uint64_t, Person> g_people;
std::map<uint64_t, CarRecord> g_carBook;
Person& personOf(Ped p) {
    const auto it = g_people.find(p.b);
    if (it != g_people.end()) return it->second;
    return g_people[p.b] = makePerson(PED::IS_PED_MALE(p) != 0, CLOCK::GET_CLOCK_HOURS());
}
CarRecord& carOf(Vehicle v) {
    const auto it = g_carBook.find(v.b);
    if (it != g_carBook.end()) return it->second;
    const Ped d = driverOf(v);
    return g_carBook[v.b] = makeCar(exists(d) ? personOf(d) : makePerson(chance(0.5f), 12));
}
void forgetStrangers() {  // between calls, once the books get thick
    if (g_people.size() > 250) g_people.clear();
    if (g_carBook.size() > 250) g_carBook.clear();
}

// The police computer: what was looked up this shift, newest first.
struct Lookup { std::string what, result, detail; bool bad; };
std::deque<Lookup> g_lookups;
int g_lookupCount = 0;  // this shift
void logLookup(std::string what, std::string result, std::string detail, bool bad) {
    ++g_lookupCount;
    for (size_t i = 0; i < g_lookups.size(); ++i) if (g_lookups[i].what == what) { g_lookups.erase(g_lookups.begin() + std::ptrdiff_t(i)); break; }
    g_lookups.push_front({std::move(what), std::move(result), std::move(detail), bad});
    if (g_lookups.size() > 12) g_lookups.pop_back();
}

std::string listCauses(unsigned cause, const char* crime) {
    std::string s = cause & kCrime && crime && *crime ? crime : "";
    for (const Charge& c : kCharges) if (cause & c.bit) s += (s.empty() ? "" : ", ") + std::string(c.name);
    return s;
}
int causePay(unsigned cause) {
    int n = 0;
    for (const Charge& c : kCharges) if (cause & c.bit) n += c.pay;
    return n;
}

// Weeks later, in minutes: what the court made of an arrest.
struct Verdict { double at; std::string text; bool good; };
std::deque<Verdict> g_court;
void sendToCourt(const std::string& name, unsigned cause, int crimeMonths) {
    int months = cause & kCrime ? crimeMonths : 0;
    for (const Charge& c : kCharges) if (cause & c.bit) months += c.months;
    const bool guilty = chance(0.86f);
    const std::string time = months >= 24 ? fmt("%d years", (months + 6) / 12) : fmt("%d months", std::max(1, months));
    g_court.push_back({g_clock + 90 + randomInt(120), guilty ? name + ": guilty, " + (months <= 2 ? "a fine and probation." : time + " in jail.") : name + ": not guilty.", guilty});
    if (g_court.size() > 6) g_court.pop_front();
}
void courtNews() {
    if (g_court.empty() || g_clock < g_court.front().at) return;
    const Verdict v = g_court.front();
    g_court.pop_front();
    say("Court", v.text, v.good ? Tone::Good : Tone::Info, 7);
}
