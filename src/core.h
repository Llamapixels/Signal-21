// Settings file, messages, sounds and the voices. Included once, inside the plugin's namespace.

void saveSettings() {
    const std::string k = keyLabel(S.menuKey);
    WritePrivateProfileStringW(L"keys", L"menu", std::wstring(k.begin(), k.end()).c_str(), g_ini.c_str());
    iniSet(L"keys", L"pad_combo", S.padCombo);
    iniSet(L"settings", L"auto_dispatch", S.autoCall);
    iniSet(L"settings", L"protect", S.protect);
    iniSet(L"settings", L"police_access", S.access);
    iniSet(L"settings", L"auto_uniform", S.autoUniform);
    iniSet(L"settings", L"auto_equip", S.autoGuns);
    iniSet(L"settings", L"hud", S.hud);
    iniSet(L"settings", L"subtitles", S.subtitles);
    iniSet(L"settings", L"map_markers", S.blips);
    iniSet(L"settings", L"all_unlocked", S.unlocked);
    iniSet(L"settings", L"plate_reader", S.reader);
    iniSet(L"settings", L"radar", S.radar);
    iniSet(L"settings", L"partner", S.partner);
    iniSet(L"settings", L"street_crime", S.street);
    iniSet(L"settings", L"distance", S.distance);
    iniSet(L"settings", L"pay", S.pay);
    iniSet(L"settings", L"radio_volume", S.radio);
    iniSet(L"settings", L"chatter_volume", S.chatter);
    iniSet(L"settings", L"sound_volume", S.sound);
    iniSet(L"settings", L"menu_right", S.right);
    iniSet(L"settings", L"menu_size", S.size);
    iniSet(L"gear", L"uniform", S.uniform + 1);
    iniSet(L"gear", L"uniform_look_m", S.look[0]);
    iniSet(L"gear", L"uniform_look_f", S.look[1]);
    iniSet(L"gear", L"weapons", S.guns);
    iniSet(L"gear", L"car", S.car);
    iniSet(L"gear", L"livery", S.livery);
}
void saveCareer() {
    iniSet(L"career", L"calls", C.calls);
    iniSet(L"career", L"arrests", C.arrests);
    iniSet(L"career", L"lost", C.lost);
    iniSet(L"career", L"down", C.down);
    iniSet(L"career", L"stops", C.stops);
    iniSet(L"career", L"tickets", C.tickets);
    iniSet(L"career", L"warnings", C.warnings);
    iniSet(L"career", L"complaints", C.complaints);
    iniSet(L"career", L"earned", C.earned);
    iniSet(L"career", L"cases_solved", C.solved);
    iniSet(L"career", L"warrants_served", C.served);
    iniSet(L"career", L"prisoners_delivered", C.delivered);
}
void loadAll() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_module, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/") + 1);
    g_ini = g_dir + L"Signal21.ini";
    const auto flag = [](const wchar_t* key, bool def) { return iniInt(L"settings", key, def, 0, 1) != 0; };
    S.menuKey = iniKey(L"menu", VK_F6);
    if (S.menuKey == 0) S.menuKey = VK_F6;
    S.padCombo = iniInt(L"keys", L"pad_combo", 1, 0, 1) != 0;
    S.autoCall = flag(L"auto_dispatch", true);
    S.reader = flag(L"plate_reader", true);
    S.radar = flag(L"radar", true);
    S.partner = flag(L"partner", false);
    S.street = flag(L"street_crime", true);
    S.protect = flag(L"protect", true);
    S.access = flag(L"police_access", true);
    S.autoUniform = flag(L"auto_uniform", true);
    S.autoGuns = flag(L"auto_equip", true);
    S.hud = flag(L"hud", true);
    S.subtitles = flag(L"subtitles", true);
    S.blips = flag(L"map_markers", true);
    S.unlocked = flag(L"all_unlocked", false);
    S.right = flag(L"menu_right", false);
    S.size = iniInt(L"settings", L"menu_size", 100, 60, 140);
    S.distance = iniInt(L"settings", L"distance", 1, 0, int(std::size(kRanges)) - 1);
    S.pay = iniInt(L"settings", L"pay", 1, 0, int(std::size(kPayMults)) - 1);
    S.radio = iniInt(L"settings", L"radio_volume", 3, 0, int(std::size(kVolumes)) - 1);
    S.chatter = iniInt(L"settings", L"chatter_volume", 3, 0, int(std::size(kChatter)) - 1);
    S.sound = iniInt(L"settings", L"sound_volume", 2, 0, int(std::size(kVolumes)) - 1);
    S.uniform = iniInt(L"gear", L"uniform", 0, 0, kCrewCount) - 1;
    S.look[0] = iniInt(L"gear", L"uniform_look_m", 0, 0, 999);
    S.look[1] = iniInt(L"gear", L"uniform_look_f", 0, 0, 999);
    int standard = 0;
    for (int i = 0; i < kGunCount; ++i) if (kGuns[i].standard) standard |= 1 << i;
    S.guns = iniInt(L"gear", L"weapons", standard, 0, (1 << kGunCount) - 1);
    S.car = iniInt(L"gear", L"car", 0, 0, kCarCount - 1);
    S.livery = iniInt(L"gear", L"livery", 0, 0, looksIn(kCars[S.car]) - 1);
    C.calls = int(iniLong(L"career", L"calls"));
    C.arrests = int(iniLong(L"career", L"arrests"));
    C.lost = int(iniLong(L"career", L"lost"));
    C.down = int(iniLong(L"career", L"down"));
    C.stops = int(iniLong(L"career", L"stops"));
    C.tickets = int(iniLong(L"career", L"tickets"));
    C.warnings = int(iniLong(L"career", L"warnings"));
    C.complaints = int(iniLong(L"career", L"complaints"));
    C.earned = iniLong(L"career", L"earned");
    C.solved = int(iniLong(L"career", L"cases_solved"));
    C.served = int(iniLong(L"career", L"warrants_served"));
    C.delivered = int(iniLong(L"career", L"prisoners_delivered"));
}
int rankIndex() {
    int r = 0;
    for (int i = 0; i < kRankCount; ++i) if (C.calls >= kRanks[i].calls) r = i;
    return r;
}
bool unlocked(int rank) { return S.unlocked || rankIndex() >= rank; }

// ---------------------------------------------------------------------------------------------- messages

enum class Tone { Info, Good, Bad };
struct Toast { std::string title, body; Tone tone; double at, until; };
std::deque<Toast> g_toasts;
struct Banner { std::string title, body, note; Tone tone = Tone::Good; double at = -100, until = -100; } g_banner;

void say(const std::string& title, const std::string& body, Tone tone = Tone::Info, double secs = 5) {
    log(title + " - " + body);
    if (!g_toasts.empty() && g_toasts.back().title == title) g_toasts.pop_back();
    g_toasts.push_back({title, body, tone, g_clock, g_clock + secs});
    while (g_toasts.size() > 2) g_toasts.pop_front();
}
void banner(const std::string& title, const std::string& body, const std::string& note, Tone tone) {
    log(title + " - " + body + " " + note);
    g_banner = {title, body, note, tone, g_clock, g_clock + 6};
}
void sound(const wchar_t* name, float scale = 1) {
    const float v = kVolumes[S.sound] * scale;
    if (v > 0) audioPlay((g_dir + L"Signal21\\sound\\" + name + L".wav").c_str(), v, FALSE);
}

// The next of n things, from a shuffled deck whose used cards go to the bottom, so nothing comes twice in a row.
std::map<std::string, std::vector<int>> g_decks;
int deal(const std::string& deck, int n) {
    std::vector<int>& d = g_decks[deck];
    if (int(d.size()) != n) {
        d.clear();
        for (int i = 0; i < n; ++i) d.push_back(i);
        std::shuffle(d.begin(), d.end(), rng());
    }
    const auto at = d.begin() + randomInt(std::max(1, n / 2));
    const int card = *at;
    d.erase(at);
    d.push_back(card);
    return card;
}

// ---------------------------------------------------------------------------------------------- voices

// Dispatch and the units that come to the player, saying one line after another. The player never speaks: Lucia and Jason have
// voices of their own. Suspects use the game's lines (suspectSays).
struct Channel {
    std::deque<const VoiceLine*> next;
    const VoiceLine* now = nullptr;
    int id = 0;
    double at = 0, until = -1, quietUntil = 0;
} g_radio;

double talkTime(const char* s) { return 0.9 + 0.058 * double(strlen(s)); }
const VoiceLine* findLine(const std::string& key) {  // one of the versions of a line: KEY_1, KEY_2 ...
    std::vector<const VoiceLine*> fits;
    const auto look = [&](const VoiceLine& v) { if (strncmp(v.id, key.c_str(), key.size()) == 0 && v.id[key.size()] == '_' && isdigit(uint8_t(v.id[key.size() + 1]))) fits.push_back(&v); };
    for (const VoiceLine& v : kVoice) look(v);
    if (fits.empty()) for (const VoiceLine& v : kReplies) look(v);
    if (fits.empty()) { log("no voice line " + key); return nullptr; }
    return fits[size_t(deal(key, int(fits.size())))];
}
void push(const std::string& key) {
    if (const VoiceLine* v = findLine(key)) g_radio.next.push_back(v);
}
// Dispatch over the radio. News replaces what hasn't been said yet.
void radio(const char* what) {
    g_radio.next.clear();
    push(std::string("d_") + what);
}

// Dispatch answers a records check: words made up on the spot, so there can be no recording.
void radioText(const std::string& what) {
    static std::deque<std::string> kept;
    static std::deque<VoiceLine> lines;
    kept.push_back(what);
    lines.push_back({"", kept.back().c_str()});
    if (kept.size() > 24 && !g_radio.now && g_radio.next.empty()) while (kept.size() > 12) kept.pop_front(), lines.pop_front();
    g_radio.next.push_back(&lines.back());
}
bool recorded(const VoiceLine* v) { return v->id[0] != 0; }
float chatterVolume() { return kChatter[S.chatter] * kVolumes[S.radio]; }
// The unit that is coming, after what dispatch said. Louder than the rest: this one is about the player.
void answer(const char* what) {
    if (chatterVolume() > 0) push(std::string("r_") + what);
}
int playVoice(const VoiceLine& v, float volume) {
    const std::wstring file = g_dir + L"Signal21\\voice\\" + std::wstring(v.id, v.id + strlen(v.id)) + L".mp3";
    return audioPlay(file.c_str(), volume, FALSE);
}

void someoneTakesIt();
// Other officers talking to dispatch in the background. Gives way to anything meant for the player; chatter.h starts it.
struct Chatter {
    std::deque<const VoiceLine*> next;
    int id = 0;
    float volume = 0;
    double until = 0, at = -1, quietUntil = 0, fadeAt = -1;  // at: the next talk
    int follow = -1;  // a talk that follows up on an earlier one, and when it's due
    double followAt = 0;
} g_chat;
void hushChatter() {
    g_chat.next.clear();
    if (g_chat.id > 0 && g_chat.fadeAt < 0) g_chat.fadeAt = g_clock;
}

constexpr uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) h += uint32_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
static_assert(joaat("FIGHT") == 0x52095082, "the game's own number for this line");
// What a suspect says, in their own voice: the game's lines for any pedestrian, by name. The game picks the recording that
// fits the person, and not everyone has every line, so there is more than one for each moment. False: not a word.
bool tryLines(Ped p, const char* when) {
    static const struct { const char* when; const char* lines[3]; } kSays[] = {
        {"run", {"GENERIC_CURSE_HIGH", "GENERIC_SHOCKED_HIGH", "GENERIC_FRIGHTENED"}},
        {"giveup", {"PLEAD", "GENERIC_FRIGHTENED_HIGH", "COWER"}},
        {"fight", {"FIGHT", "GENERIC_CURSE_HIGH", nullptr}},
        {"cuffed", {"GENERIC_CURSE_HIGH", "FIGHT", nullptr}},
        {"ride", {"GENERIC_CURSE_HIGH", "FIGHT", nullptr}},
        {"scared", {"GENERIC_FRIGHTENED_HIGH", "GENERIC_SHOCKED_HIGH", "COWER"}},
    };
    if (!p.valid() || dead(p)) return false;
    for (const auto& s : kSays) {
        if (strcmp(s.when, when) != 0) continue;
        for (const char* name : s.lines) {
            if (!name) break;
            alignas(8) static uint8_t params[0x60];  // the game's speech record: all zero but the line's hash
            const uint32_t hash = joaat(name);
            memset(params, 0, sizeof params);
            memcpy(params + 0x10, &hash, 4);
            if (AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE(p, Any(reinterpret_cast<uintptr_t>(params)))) {
                log(std::string("suspect says ") + name);
                return true;
            }
        }
    }
    return false;
}
// The game takes no new line while they are speaking: what they were saying is cut short, and the new one tried for a moment.
struct { Ped ped; const char* when = nullptr; double until = 0, next = 0; } g_says;
void suspectSays(Ped p, const char* when) {
    if (!p.valid() || dead(p)) return;
    if (AUDIO::IS_ANY_SPEECH_PLAYING(p)) AUDIO::STOP_CURRENT_PLAYING_SPEECH(p, 0);
    g_says.ped = p, g_says.when = when, g_says.until = g_clock + 2.5, g_says.next = g_clock;
}
void runSuspect() {
    if (!g_says.when || g_clock < g_says.next) return;
    g_says.next = g_clock + 0.15;
    if (!exists(g_says.ped) || dead(g_says.ped) || tryLines(g_says.ped, g_says.when)) { g_says.when = nullptr; return; }
    if (g_clock > g_says.until) log(std::string("suspect has no line for ") + g_says.when), g_says.when = nullptr;
}
void runRadio() {
    Channel& c = g_radio;
    if (c.now) {
        const bool over = c.id > 0 ? audioPlaying(c.id) <= 0 || g_clock > c.until + 6 : g_clock >= c.until;
        if (!over) return;
        c.now = nullptr;
        c.quietUntil = g_clock + 0.18;
    }
    if (c.next.empty() || g_clock < c.quietUntil) return;
    if (g_chat.id > 0) { hushChatter(); return; }  // the others go quiet first
    c.now = c.next.front();
    c.next.pop_front();
    const float v = c.now->who ? std::min(kVolumes[S.radio], chatterVolume() * 1.7f) : kVolumes[S.radio];
    c.at = g_clock, c.until = g_clock + talkTime(c.now->text);
    const bool spoken = recorded(c.now);
    if (!spoken) sound(L"tick", 0.8f);
    c.id = v <= 0 || !spoken ? 0 : playVoice(*c.now, v);
    static bool told = false;
    if (v > 0 && spoken && c.id <= 0 && !told) {
        told = true;
        char why[200] = {};
        audioError(why, sizeof why);
        log(std::string("a voice line didn't play: ") + why);
    }
}
void hush() {
    if (g_radio.now && g_radio.id > 0) audioStop(g_radio.id);
    g_radio = Channel{};
    if (g_chat.id > 0) audioStop(g_chat.id);
    g_chat = Chatter{};
}

// ---------------------------------------------------------------------------------------------- work for the job fiber

std::deque<std::function<void()>> g_work;
void post(std::function<void()> f) {
    if (g_work.size() < 8) g_work.push_back(std::move(f));
}

bool g_duty = false;
int g_oldMaxWanted = -1;
