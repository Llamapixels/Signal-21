// The uniform: only the clothes of the game's own police officers, on the player's own body. Face, hair, skin and build stay
// theirs. The code that finds the officers' outfits is from the EMS mod.

// Every ped model in the game comes with a list of outfits, and each is a whole person: face, skin, hair and clothes. A new
// ped gets the first one, so copying a spawned officer only ever gives the same one. The game keeps the lists for itself;
// these three functions of its code read them. Found by VISE (MIT, see NOTICE.md), checked byte by byte before use.
struct OutfitCalls {
    const void* (*list)(uint64_t model) = nullptr;                      // a count at +4, and at +8 the entries, 32 bytes each
    void* (*id)(void* out, uint64_t model, uint32_t outfit) = nullptr;  // 12 bytes
    void (*request)(void* out, const void* id, uint8_t owner, const void* context, const void* onLoaded, const void* onFailed) = nullptr;
} g_outfitCalls;
struct OutfitRequest { uint64_t lo = 0; uint32_t hi = 0; };  // the outfit is the low half of lo

bool matches(const uint8_t* at, const char* pattern) {
    for (const char* c = pattern; *c; ++at) {
        if (*c == ' ') ++c;
        if (*c == '?') { ++c; continue; }
        char hex[3] = {c[0], c[1], 0};
        if (*at != uint8_t(strtoul(hex, nullptr, 16))) return false;
        c += 2;
    }
    return true;
}
// Looks through the game's code; false (and all three empty) unless every piece is as expected. No C++ objects in here.
bool findOutfitCalls(const uint8_t* base, OutfitCalls* out) {
    static const char* const kUser =  // MISC::_REQUEST_OUTFIT_FROM_MODEL's own code, which uses all three
        "41 57 41 56 56 57 53 48 83 EC 40 44 89 CE 4C 89 C7 89 D3 49 89 CE E8 ? ? ? ? 48 85 C0 74 ? 8B 48 04 48 85 C9 74 ? 48 8B 40 08 48 C1 E1 05 "
        "31 D2 39 1C 10 74 ? 48 83 C2 20 48 39 D1 75 ? 89 F1 48 83 C4 40 5B 5F 5E 41 5E 41 5F E9 ? ? ? ? 4C 8D 7C 24 34 4C 89 F2 41 89 D8 4C 89 F9 E8";
    constexpr uint32_t kSeenAt = 0x3E98E80, kUserSize = 0x180;  // build 1.0.2.1
    *out = OutfitCalls{};
    if (!base) return false;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* text = IMAGE_FIRST_SECTION(nt);
        const uint32_t from = text->VirtualAddress, to = from + text->Misc.VirtualSize;
        if (to < from + kUserSize) return false;
        uint32_t user = 0;
        if (kSeenAt >= from && kSeenAt < to - kUserSize && matches(base + kSeenAt, kUser)) user = kSeenAt;
        for (uint32_t a = from; !user && a < to - kUserSize; ++a) if (base[a] == 0x41 && base[a + 1] == 0x57 && matches(base + a, kUser)) user = a;
        if (!user) return false;
        const auto target = [&](uint32_t at) {  // of the call whose distance is at AT; 0 when it leaves the code
            const int64_t t = int64_t(at) + 4 + *reinterpret_cast<const int32_t*>(base + at);
            return t >= from && t < int64_t(to) - kUserSize ? uint32_t(t) : 0u;
        };
        const uint32_t list = target(user + 0x17), id = target(user + 0x61), task = target(user + 0x7E);
        if (!list || !id || !task) return false;
        const uint32_t request = target(task + 0x158);
        if (!request || !matches(base + list, "56 57 53 48 83 EC 20 48 8B 3D ? ? ? ? 48 85 FF 0F 94 C0 48 85 C9 0F 94 C2 08 C2") ||
            !matches(base + id, "56 48 83 EC 20 48 89 CE 48 B8 00 00 00 00 00 00 03 FF 44 89 01 48 89 41 04 45 85 C0 74") ||
            !matches(base + task, "41 57 41 56 41 55 41 54 56 57 53 48 81 EC 10 01 00 00") ||
            !matches(base + request, "56 57 48 83 EC 78 4C 89 C8 4C 8B 8C 24 B8 00 00 00 48 89 CF 48 8B 8C 24 B0 00 00 00 48 89 D6")) return false;
        out->list = reinterpret_cast<decltype(out->list)>(base + list);
        out->id = reinterpret_cast<decltype(out->id)>(base + id);
        out->request = reinterpret_cast<decltype(out->request)>(base + request);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = OutfitCalls{};
        return false;
    }
}
// The outfits a model comes with: how many are in OUT, 0 for none, -1 after a fault (then never asked again).
int outfitsOf(uint64_t model, uint32_t* out, int cap) {
    if (!g_outfitCalls.list) return 0;
    __try {
        const auto* l = static_cast<const uint8_t*>(g_outfitCalls.list(model));
        if (!l) return 0;
        const uint32_t count = *reinterpret_cast<const uint32_t*>(l + 4);
        const uint8_t* entries = *reinterpret_cast<const uint8_t* const*>(l + 8);
        if (!count || count > 4096 || !entries) return 0;
        int n = 0;
        for (uint32_t i = 0; i < count && n < cap; ++i) {
            const uint32_t outfit = *reinterpret_cast<const uint32_t*>(entries + i * 32);
            if (outfit) out[n++] = outfit;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_outfitCalls = OutfitCalls{};
        return -1;
    }
}
// Asks the game to load one of them. Each one it takes has to be released.
bool requestOutfit(uint64_t model, uint32_t outfit, OutfitRequest* out) {
    if (!g_outfitCalls.request) return false;
    __try {
        alignas(16) uint8_t id[16] = {}, got[16] = {};
        alignas(32) const uint8_t none[32] = {};
        g_outfitCalls.id(id, model, outfit);
        g_outfitCalls.request(got, id, 6, none, none, none);  // 6: what the game's own scripts pass
        if (memcmp(got, id, 12) || memcmp(got, &outfit, 4)) return false;
        memcpy(&out->lo, got, 8);
        memcpy(&out->hi, got + 8, 4);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_outfitCalls = OutfitCalls{};
        return false;
    }
}
bool outfitLoaded(const OutfitRequest& q) { return vh::invoke<BOOL>(0xFCB8DFE9665755DBull, q.lo, q.hi) != 0; }       // _HAS_OUTFIT_REQUEST_LOADED
bool wearOutfit(Ped p, const OutfitRequest& q) { return vh::invoke<BOOL>(0x33E80177B03DA5B6ull, p, q.lo, q.hi, 0) != 0; }  // _APPLY_OUTFIT_REQUEST_TO_PED
void dropOutfit(OutfitRequest& q) {
    if (q.lo) vh::invoke<void>(0x73D9CF64D8561193ull, q.lo, q.hi);  // _RELEASE_OUTFIT_REQUEST
    q = OutfitRequest{};
}

// An outfit the game keeps for us (outfitSave's) is a list of pieces, and that covers the whole person: body, face, hair and
// clothes. Every piece has a category, and the game's own table says for each whether it is the body or something worn.
struct Piece { uint32_t kit = 0, variant = 0; bool operator==(const Piece& o) const { return kit == o.kit && variant == o.variant; } };
struct PieceCalls {
    const uint8_t* (*record)(uint32_t outfit) = nullptr;  // null when it's gone; its pieces: a count at +0x4C, the list at +0x50
    uint8_t (*isBody)(uint32_t category) = nullptr;
} g_pieceCalls;
bool findPieceCalls(const uint8_t* base, PieceCalls* out) {
    constexpr uint32_t kRecord = 0x2772490, kIsBody = 0x11D6060;  // build 1.0.2.1; every byte is compared first
    *out = PieceCalls{};
    if (!base) return false;
    __try {
        if (!matches(base + kRecord, "0F B7 C1 3B 05 ? ? ? ? 73 21 C1 E0 07 48 8D 15 ? ? ? ? C1 E9 10 48 8D 54 10 08 31 C0 44 0F B7 42 78 44 39 C1 48 0F 44 C2 C3 31 C0 C3") ||
            !matches(base + kIsBody, "56 0F B7 15 ? ? ? ? 48 85 D2 74 4F 4C 8B 05 ? ? ? ? 49 89 D1 4C 89 C0 4D 89 CA 49 D1 EA 4F 8D 1C 92 4C 89 D6 48 F7 D6 4E 8D 5C D8 28 4C 01 CE "
                                     "41 39 4B D8 49 0F 43 F2 49 0F 42 C3 49 89 F1 48 85 F6 7F D4 48 8D 14 92 49 8D 14 D0 48 39 D0 74 09 39 08 75 05 8A 40 20 EB 02 31 C0 5E C3")) return false;
        out->record = reinterpret_cast<decltype(out->record)>(base + kRecord);
        out->isBody = reinterpret_cast<decltype(out->isBody)>(base + kIsBody);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = PieceCalls{};
        return false;
    }
}
int readPieces(uint32_t outfit, Piece* out, int cap) {
    if (!g_pieceCalls.record) return 0;
    __try {
        const uint8_t* r = g_pieceCalls.record(outfit);
        if (!r) return 0;
        const uint32_t count = *reinterpret_cast<const uint32_t*>(r + 0x4C);
        const Piece* list = *reinterpret_cast<const Piece* const*>(r + 0x50);
        if (!count || count > uint32_t(cap) || !list) return 0;
        memcpy(out, list, count * sizeof(Piece));
        return int(count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pieceCalls = PieceCalls{};
        return 0;
    }
}
uint32_t categoryOf(uint32_t kit) { return vh::invoke<uint32_t>(0xDD880D8F2B9452E2ull, kit); }                        // _GET_KIT_CATEGORY
bool addPiece(uint32_t outfit, Piece k) { return vh::invoke<BOOL>(0x702229C7017811F7ull, outfit, uint64_t(k.variant) << 32 | k.kit) != 0; }  // _INSERT_OUTFIT_COLLECTION_ITEM
bool takePiece(uint32_t outfit, Piece k) { return vh::invoke<BOOL>(0x015459341C6A1F83ull, outfit, k.kit) != 0; }       // _REMOVE_OUTFIT_COLLECTION_ITEM
// What is worn in an outfit: everything but the body. BODY gets how many pieces that is.
std::vector<Piece> clothesOf(uint32_t outfit, int* body = nullptr) {
    Piece all[256];
    std::vector<Piece> worn;
    const int n = readPieces(outfit, all, int(std::size(all)));
    int kept = 0;
    for (int i = 0; i < n; ++i) {
        const uint32_t category = categoryOf(all[i].kit);
        if (category && !g_pieceCalls.isBody(category)) worn.push_back(all[i]);
        else ++kept;  // one the game can't name stays where it is
    }
    if (body) *body = kept;
    return worn;
}

// The story has two leads, a man and a woman, and the player can become the other one at any moment, also while the game
// loads something for us. So everything about clothes is kept per lead, and never put on the other.
int sexOf(Ped p) { return PED::IS_PED_MALE(p) ? 0 : 1; }
struct Lead {
    uint32_t own = 0;                  // their own clothes, while in uniform
    bool worn = false, before = false; // in uniform now; has been
    Ped ped;                           // who it was put on: the game may make them anew
    OutfitRequest held;                // keeps the uniform loaded while it's worn
    uint32_t mix = 0;                  // their own body in it, as put on
    std::vector<Piece> clothes;        // the pieces of it
    std::vector<Piece> mine;           // and of their own
    int checks = 0;                    // how often looked, since they got here, whether the game was left in uniform
    double checkAt = 0;
    void letGo() {
        dropOutfit(held);
        if (mix) outfitRelease(mix);
        mix = 0;
        clothes.clear();
    }
};
struct Look {
    std::string name;
    uint64_t model = 0;
    uint32_t outfit = 0;  // one of the model's; 0: what a spawned one wears
};
struct Uniform { Lead lead[2]; std::vector<Look> looks[2]; bool listed[2] = {false, false}; int crew[2] = {-1, -1}; } U;

int crewNow() { return S.uniform >= 0 ? S.uniform : g_stationCrew; }
uint64_t crewModel(int crew, int sex) { return kCrews[crew].model[sex] ? kCrews[crew].model[sex] : kCrews[kDefaultCrew].model[sex]; }
// The looks of the chosen uniform: everyone the game has in it, or one when its lists can't be read (yet).
std::vector<Look>& looksOf(int sex) {
    std::vector<Look>& looks = U.looks[sex];
    if (U.crew[sex] != crewNow()) {
        looks.clear();
        U.crew[sex] = crewNow(), U.listed[sex] = false;
    }
    if (U.listed[sex] || (!looks.empty() && !g_outfitCalls.list)) return looks;
    std::vector<Look> found;
    const Crew& c = kCrews[crewNow()];
    const uint64_t model = crewModel(crewNow(), sex);
    uint32_t outfits[64];
    const int n = outfitsOf(model, outfits, int(std::size(outfits)));
    if (n < 0) log("uniform: reading the game's outfit lists failed; not trying again");
    for (int i = 0; i < n; ++i) found.push_back({fmt(n > 1 ? "%s, style %d" : "%s", c.name, i + 1), model, outfits[i]});
    if (!found.empty()) {
        looks = found;
        U.listed[sex] = true;
        log(fmt("uniform: %s has %d looks (%s)", c.name, int(found.size()), sex ? "female" : "male"));
    } else if (looks.empty()) {
        looks.push_back({c.name, model, 0});
    }
    return looks;
}
int lookNow(int sex) { return std::clamp(S.look[sex], 0, int(looksOf(sex).size()) - 1); }
Lead& leadNow() {
    const Ped p = me();
    return U.lead[p.valid() ? sexOf(p) : 0];
}
Ped g_shiftPed;        // who went on duty
int g_shiftSex = 0;

void protect(bool on) {
    const Ped p = me();
    if (!p.valid()) return;
    if (on) {
        if (g_oldMaxWanted < 0) g_oldMaxWanted = PLAYER::GET_MAX_WANTED_LEVEL();
        PLAYER::SET_POLICE_IGNORE_PLAYER(p, TRUE);
        vh::invoke<void>(0xE34DDDDEB5DCE9F9ull, p, TRUE);  // what Menyoo sets for "never wanted"; on its own it holds nobody back (measured)
        PLAYER::SET_MAX_WANTED_LEVEL(0);
        PLAYER::CLEAR_PLAYER_WANTED_LEVEL(p);
    } else if (g_oldMaxWanted >= 0) {
        PLAYER::SET_POLICE_IGNORE_PLAYER(p, FALSE);
        vh::invoke<void>(0xE34DDDDEB5DCE9F9ull, p, FALSE);
        PLAYER::SET_MAX_WANTED_LEVEL(g_oldMaxWanted > 0 ? g_oldMaxWanted : 5);
        g_oldMaxWanted = -1;
    }
}

// The player's own clothes are known by an id the game keeps. The id survives a plugin reload in this process's
// environment, so a reload in uniform can still give the clothes back.
const wchar_t* const kOwnOutfitVar[2] = {L"PATROL_ASI_OWN_OUTFIT_M", L"PATROL_ASI_OWN_OUTFIT_F"};

const char* const kSomeoneElse = "the player became someone else";
const char* const kOwnNotKept = "your own clothes couldn't be saved first";

// An officer to take the clothes from. Their pieces only exist while one is loaded, so they stay, unseen, until the player
// is dressed.
struct Donor {
    Ped ped;
    uint64_t model = 0;
    ~Donor() { if (ped.valid()) deleteEntity(ped); }
    bool be(uint64_t m, Ped near_) {
        if (ped.valid() && model == m && exists(ped)) return true;
        if (ped.valid()) deleteEntity(ped);
        ped = Ped{}, model = m;
        if (!spawnPed(m, offsetOf(near_, 0, -5, 0.2f), 0, &ped)) { ped = Ped{}; return false; }
        ENTITY::SET_ENTITY_VISIBLE(ped, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(ped, TRUE);
        return true;
    }
};
const char* const kSame = "the same clothes again";

// The game saves the player as they are, so also in uniform, and at its next start that would pass for their own clothes.
// So the pieces of both are written down when a uniform goes on: the last few, as an older save can come back.
constexpr int kKept = 4;
struct Kept { std::vector<Piece> worn, mine; };
std::wstring clothesKey(bool worn, int sex, int i) { return (worn ? L"uniform_" : L"own_") + std::wstring(sex ? L"f" : L"m") + (i ? std::to_wstring(i + 1) : L""); }
std::wstring piecesText(const std::vector<Piece>& l) {
    std::wstring s;
    for (const Piece& k : l) {
        wchar_t one[24];
        swprintf(one, 24, L"%08X:%X ", k.kit, k.variant);
        s += one;
    }
    return s;
}
std::vector<Piece> piecesOf(const wchar_t* key) {
    wchar_t text[2048] = {};
    GetPrivateProfileStringW(L"clothes", key, L"", text, 2048, g_ini.c_str());
    std::vector<Piece> l;
    Piece k;
    int n = 0;
    for (const wchar_t* at = text; swscanf_s(at, L"%X:%X%n", &k.kit, &k.variant, &n) == 2 && l.size() < 64; at += n) l.push_back(k);
    return l;
}
std::vector<Kept> keptClothes(int sex) {
    std::vector<Kept> l;
    for (int i = 0; i < kKept; ++i) {
        Kept k{piecesOf(clothesKey(true, sex, i).c_str()), piecesOf(clothesKey(false, sex, i).c_str())};
        if (!k.worn.empty()) l.push_back(std::move(k));
    }
    return l;
}
bool sameUniform(const std::vector<Piece>& on, const std::vector<Piece>& worn) {  // a cap may come and go
    size_t same = 0;
    for (const Piece& k : on) same += size_t(std::count(worn.begin(), worn.end(), k));
    return !worn.empty() && same + 1 >= worn.size() && on.size() <= worn.size() + 1;
}
void writeClothes(int sex, const std::vector<Piece>& worn, std::vector<Piece> mine) {
    std::vector<Kept> l = keptClothes(sex);
    for (size_t i = 0; i < l.size(); ++i)
        if (l[i].worn == worn) {
            if (sameUniform(mine, worn)) mine = l[i].mine;  // those aren't their own
            l.erase(l.begin() + ptrdiff_t(i--));
        }
    l.insert(l.begin(), {worn, std::move(mine)});
    for (int i = 0; i < kKept; ++i) {
        const bool any = i < int(l.size());
        WritePrivateProfileStringW(L"clothes", clothesKey(true, sex, i).c_str(), any ? piecesText(l[size_t(i)].worn).c_str() : nullptr, g_ini.c_str());
        WritePrivateProfileStringW(L"clothes", clothesKey(false, sex, i).c_str(), any ? piecesText(l[size_t(i)].mine).c_str() : nullptr, g_ini.c_str());
    }
}
// Once the player is there, still in a uniform of last time? Then it counts as worn, and their own clothes are put together
// again from the list. The game has somebody else stand in until the save is there, and another save can be loaded at any
// time: so it's looked at anew, a few times, whenever the player is suddenly elsewhere. Called once a second.
void recallUniform() {
    static Ped last;
    static Vector3 lastAt;
    const Ped p = me();
    if (!p.valid() || !g_pieceCalls.record || getHookFeature("outfitApply") != 1) return;
    const int sex = sexOf(p);
    Lead& l = U.lead[sex];
    const Vector3 at = posOf(p);
    if (!(p == last) || dist3(at, lastAt) > 250) l.checks = 0, l.checkAt = g_clock + 1;
    last = p, lastAt = at;
    if (l.checks >= 4 || g_clock < l.checkAt || g_duty) return;
    const std::vector<Kept> kept = keptClothes(sex);
    if (kept.empty()) return;
    const uint32_t now = outfitSave(p);
    if (!now) return;
    int body = 0;
    const std::vector<Piece> on = clothesOf(now, &body);
    if (body < 5) { outfitRelease(now); return; }  // not all there yet
    static const int kWaits[] = {2, 5, 12, 0};
    l.checkAt = g_clock + kWaits[l.checks++];
    const auto it = std::find_if(kept.begin(), kept.end(), [&](const Kept& k) { return sameUniform(on, k.worn); });
    if (it == kept.end() || l.worn) {
        outfitRelease(now);
        if (it != kept.end()) { l.ped = p; return; }  // nothing new
        if (l.checks == 1) log(fmt("uniform: none on (%d pieces)", int(on.size())));
        if (!l.worn) return;
        if (l.own) outfitRelease(l.own);  // another save, in other clothes
        l.own = 0, l.worn = false;
        l.letGo();
        return;
    }
    l.checks = 4;
    const std::vector<Piece>& mine = it->mine;
    size_t in = 0;
    for (const Piece& k : on) takePiece(now, k);
    for (const Piece& k : mine) in += addPiece(now, k);
    log(fmt("uniform: still on from last time; %d of %d pieces of their own clothes found", int(in), int(mine.size())));
    if (in * 2 < mine.size()) { outfitRelease(now); return; }  // most of it is gone: a wardrobe has to do
    l.own = now, l.worn = l.before = true, l.ped = p, l.clothes = on, l.mine = mine;
}

// Puts the clothes of a look on. Waits for the game to load them. Null when they're on, else what went wrong; then the
// player wears what they wore. With SKIPSAME, clothes that are on already count as wrong.
const char* wearLook(Ped p, Lead& l, const Look& look, Donor& donor, bool skipSame) {
    if (!donor.be(look.model, p)) return "there was nobody to take it from";
    struct Hold {  // let go of on every way out
        OutfitRequest q;
        uint32_t outfit = 0, mix = 0;
        ~Hold() { dropOutfit(q); if (outfit) outfitRelease(outfit); if (mix) outfitRelease(mix); }
    } h;
    if (look.outfit) {
        if (!requestOutfit(look.model, look.outfit, &h.q)) return "the game didn't take the request";
        for (const double until = g_clock + 5; !outfitLoaded(h.q) && g_clock < until && me() == p;) WAIT(0);
        if (me() != p) return kSomeoneElse;
        if (!outfitLoaded(h.q)) return "it didn't load in 5 s";
        if (!wearOutfit(donor.ped, h.q)) return "the officer didn't put it on";
        WAIT(50);
    }
    std::vector<Piece> clothes;
    for (const double until = g_clock + 3; me() == p;) {  // a new officer needs a moment before they are dressed
        h.outfit = outfitSave(donor.ped);
        clothes = h.outfit ? clothesOf(h.outfit) : std::vector<Piece>{};
        if (clothes.size() >= 3 || g_clock >= until) break;
        if (h.outfit) outfitRelease(h.outfit), h.outfit = 0;
        WAIT(100);
    }
    if (me() != p) return kSomeoneElse;
    if (clothes.size() < 2) return "the officer's clothes couldn't be read";
    if (skipSame && l.worn && l.ped == p && clothes == l.clothes) return kSame;
    if (!l.worn) {  // what the player wears right now, so after every wait
        if (l.own) outfitRelease(l.own);
        l.own = outfitSave(p);
        l.mine = l.own ? clothesOf(l.own) : std::vector<Piece>{};
    }
    if (!l.own) return kOwnNotKept;
    h.mix = outfitSave(p);
    int body = 0, in = 0;
    const std::vector<Piece> old = h.mix ? clothesOf(h.mix, &body) : std::vector<Piece>{};
    if (body < 5) return "the player's own body couldn't be read";
    for (const Piece& k : old) takePiece(h.mix, k);
    for (const Piece& k : clothes) in += addPiece(h.mix, k);
    int bodyNow = 0;
    const int wornNow = int(clothesOf(h.mix, &bodyNow).size());
    log(fmt("uniform: %d body pieces kept (%d), %d of their own off, %d of %d on (%d)", body, bodyNow, int(old.size()), in, int(clothes.size()), wornNow));
    if (in < int(clothes.size()) || bodyNow != body) return "the pieces didn't fit together";
    if (!outfitApply(p, h.mix)) return "the game didn't put it on";
    l.letGo();
    l.held = h.q, h.q = OutfitRequest{};
    l.mix = h.mix, h.mix = 0;
    l.clothes = clothes;
    writeClothes(sexOf(p), clothes, l.mine);
    return nullptr;
}
// Puts the uniform on, or changes its look when already worn: STEP looks further (0: the chosen one). Looks this game
// doesn't give, and with a step those with the same clothes, are passed over.
void wearUniform(int stepBy = 0, bool again = false) {
    const Ped p = me();
    if (!p.valid()) return;
    const int sex = sexOf(p), dir = stepBy < 0 ? -1 : 1;
    Lead& l = U.lead[sex];
    if (l.worn && l.ped == p && !stepBy && !again) return;
    if (getHookFeature("outfitApply") != 1 || !g_pieceCalls.record) {
        log("uniform: clothes can't be changed piece by piece on this ViceHook or game build");
        say("Uniform", "Uniforms don't work on this ViceHook or game build.", Tone::Bad);
        return;
    }
    const char* wrong = nullptr;
    Donor donor;
    const int n = int(looksOf(sex).size());
    int look = (lookNow(sex) + stepBy + n) % n;
    for (int tries = 0; tries < (stepBy ? n : std::min(n, 4)); ++tries, look = (look + dir + n) % n) {
        const Look k = looksOf(sex)[size_t(look)];  // a copy: the list may be read anew while this waits
        wrong = wearLook(p, l, k, donor, stepBy != 0);
        if (me() != p) { log("uniform: the player became someone else; left as it was"); if (wrong) return; }
        if (wrong) {
            log(fmt("uniform: %s (%08X) isn't on: %s", k.name.c_str(), k.outfit, wrong));
            if (wrong == kOwnNotKept || !g_pieceCalls.record) break;  // no other look would do better
            continue;
        }
        l.worn = l.before = true;
        l.ped = p;
        log(fmt("uniform: %s is on (outfit %08X)", k.name.c_str(), k.outfit));
        S.look[sex] = look;
        saveSettings();
        say("Uniform", k.name, Tone::Good, 3);
        return;
    }
    if (l.worn) {
        say("Uniform", wrong == kSame ? "This uniform has no other style." : "The other styles didn't load. You keep this one.", Tone::Info);
        return;
    }
    if (l.own) outfitRelease(l.own), l.own = 0;
    say("Uniform", wrong == kOwnNotKept ? "Your own clothes couldn't be saved, so the uniform stays off. Try again in a moment."
                                        : "The uniform didn't load. Try again in a moment, outside.", Tone::Bad);
}
void ownClothes() {
    const Ped p = me();
    if (!p.valid()) return;
    Lead& l = U.lead[sexOf(p)];
    if (!l.worn) return;
    const bool ok = l.own && outfitApply(p, l.own);
    if (!ok && l.ped == p) {
        say("Uniform", "Your own clothes didn't load. Try again, or change at a wardrobe.", Tone::Bad, 6);
        return;
    }
    if (l.own) outfitRelease(l.own);  // not ok: the game made them anew since, in clothes of its own
    l.own = 0;
    l.worn = false;
    l.letGo();
    if (ok) say("Uniform", "Back in your own clothes.", Tone::Info, 3);
}
