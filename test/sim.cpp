#include "world.h"

static bool playedAny(const char* start) { for (const std::string& s : w.played) if (s.rfind(start, 0) == 0) return true; return false; }
static bool drew(const char* part) { for (const Draw& d : g_draws) if (d.text.find(part) != std::string::npos) return true; return false; }

static unsigned g_seed = 1;
static void start(bool keepIni = false, bool newGame = false) {
    rng().seed(g_seed++);
    if (!g_fibers.empty()) DllMain(GetModuleHandleW(nullptr), DLL_PROCESS_DETACH, nullptr);
    if (newGame) for (const wchar_t* v : kOwnOutfitVar) SetEnvironmentVariableW(v, nullptr);  // the whole game, not only the plugin
    delete g_call;
    delete g_street;
    g_call = g_street = nullptr, g_nextStreet = -1, g_streetPast.clear();
    g_chat = Chatter{};
    g_badge = Badge{}, g_calmed.clear();
    g_case = Case{}, g_wanted.clear(), g_goals.clear(), g_tally = Tally{}, g_lookupCount = 0;
    for (GateState& s : g_gates) s = GateState{};
    S = Settings{}, C = Career{}, U = Uniform{}, M = Menu{}, G = Garage{};
    g_clock = 0, g_nextCall = -1, g_duty = false, g_oldMaxWanted = -1, g_fade = g_fadeNow = 0, g_atStation = -1, g_stationCrew = 0;
    g_radio = Channel{}, g_decks.clear(), g_toasts.clear(), g_banner = Banner{}, g_work.clear(), g_litter.clear();
    g_recent.clear(), g_keys.clear(), g_blips.clear(), g_myCar = Entity{}, g_way = Waypoint{}, g_repeatKey = 0, g_prompt = {};
    memset(g_held, 0, sizeof g_held);
    g_units.clear(), g_goHome.clear(), g_people.clear(), g_carBook.clear(), g_lookups.clear(), g_court.clear(), g_ahead = Ahead{}, g_lastStopped = Entity{}, g_hit = Entity{}, g_shift = Career{}, g_partner = Partner{}, g_airReady = g_blockReady = 0, g_places.clear(), g_litByMod = false, g_unitsNext = g_readNext = 0;
    g_log.clear();
    if (!keepIni) {
        w = World{};
        Ent p;
        p.pos = vec(-6200, 3100, 6.2f), p.outfit = 7;
        w.ents[1] = p;
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring d = path;
        d.resize(d.find_last_of(L"\\/") + 1);
        DeleteFileW((d + L"Signal21.ini").c_str());
    }
    g_pieceCalls = {fakeRecord, fakeIsBody};
    DllMain(GetModuleHandleW(nullptr), DLL_PROCESS_ATTACH, nullptr);
    run(0.3);
    S.street = false;  // only in the tests that are about it
}
static void knowLooks() { g_outfitCalls = {fakeList, fakeId, fakeRequest}; }
static const Station& toDesk(int i = 9) {
    player().in = 0;
    player().pos = vec(kStations[i].x, kStations[i].y, kStations[i].z);
    run(0.2);
    return kStations[i];
}
static void select(const char* label) {  // with the arrow keys, as a player does
    for (int i = 0; i < 30; ++i) {
        const auto items = buildPage(M.stack.back().first);
        const int at = M.stack.back().second;
        if (at < int(items.size()) && items[size_t(at)].label == label) { press(VK_RETURN); return; }
        press(VK_DOWN);
    }
    ++g_failures;
    printf("  FAIL %s: no menu row \"%s\"\n", g_test, label);
}
static void signOn(int station = 9) {
    toDesk(station);
    CHECK(g_prompt.act == Act::Desk);
    press('E');
    CHECK(M.open && M.stack.back().first == Page::Station);
    select("Start shift");
    run(3);
    CHECK(g_duty);
}
static void openIt() {
    if (!M.open) press('E');
    select("Garage");
    run(3);
}
static bool takeOne() {
    openIt();
    CHECK(G.open);
    press(VK_RETURN);
    run(2.5);
    return player().in != 0;
}
static bool drive(float x, float y, float speed = 40, float stopAt = 4) {
    Ent& v = w.ents[player().in];
    for (int i = 0; i < 60000; ++i) {
        const float d = dist2(v.pos.x, v.pos.y, x, y);
        if (d <= stopAt || !g_call) break;
        const float s = std::min(d, speed * 0.033f);
        v.pos.x += (x - v.pos.x) / d * s, v.pos.y += (y - v.pos.y) / d * s;
        v.speed = speed;
        frame();
    }
    v.speed = 0;
    run(0.3);
    return g_call != nullptr;
}
static void leave() { player().pos = offset(w.ents[player().in], vec(-2, 0, 0)); player().in = 0; frame(); }
static Ent& suspect() { return w.ents[int(g_call->ped.a)]; }
static void walkTo(const Vector3& to, float stop, float speed = 6) {
    for (int i = 0; i < 3000 && dist2(player().pos.x, player().pos.y, to.x, to.y) > stop; ++i) {
        const float d = dist2(player().pos.x, player().pos.y, to.x, to.y), s = std::min(d, speed * 0.033f);
        player().pos.x += (to.x - player().pos.x) / d * s, player().pos.y += (to.y - player().pos.y) / d * s, player().pos.z = to.z;
        player().heading = std::atan2(-(to.x - player().pos.x), to.y - player().pos.y);
        frame();
    }
}
static void offer(int kind) { post([kind] { offerCall(kind); }); run(0.3); }
// To the point where the suspect stands in front of the player on foot. ROLL decides how they'll take it.
static bool toSuspect(float roll) {
    if (!g_call) offer(0);
    if (!g_call) return false;
    CHECK(g_prompt.act == Act::Accept);
    press('E');
    CHECK(g_call && g_call->phase == Phase::Driving);
    g_call->roll = roll;
    if (!drive(g_call->store->x, g_call->store->y, 40, 60) || !g_call->hasSpot) return false;
    if (!drive(g_call->spot.x - 14, g_call->spot.y, 20, 1)) return false;
    run(3);
    if (!g_call || (g_call->phase != Phase::Search && g_call->phase != Phase::GivingUp)) return false;
    leave();
    walkTo(suspect().pos, 9);
    run(0.2);
    return g_call != nullptr;
}
static void book() {  // from hands up to the cell
    walkTo(suspect().pos, 1.5f);
    for (int i = 0; i < 200 && g_call && g_prompt.act != Act::Cuff; ++i) frame();
    CHECK(g_prompt.act == Act::Cuff);
    press('E');
    run(9);
    CHECK(g_call && g_call->phase == Phase::Custody && suspect().cuffed);
    if (!g_call) return;
    const Ent& car = w.ents[int(g_myCar.a)];
    walkTo(offset(car, vec(-3, 0, 0)), 1, 1.5f);
    run(1);
    CHECK(g_prompt.act == Act::Load);
    press('E');
    run(12);
    CHECK(g_call && g_call->phase == Phase::Seated && suspect().in == int(g_myCar.a) && suspect().seat == 2);
    player().in = int(g_myCar.a), player().seat = -1;
    run(0.2);
    const Station& s = kStations[stationNear(player().pos)];
    drive(s.cx, s.cy, 40, 8);
    CHECK(g_prompt.act == Act::Book);
    const int ped = int(g_call->ped.a);
    press('E');
    run(2);
    CHECK(!g_call && !w.ents.count(ped));
}

// ---------------------------------------------------------------------------------------------- tests

// Everything the menu draws is inside its panel, whatever its size and side. The panel is the largest thing on screen.
static void checkInPanel() {
    float x0 = 1, x1 = 0, y0 = 1, y1 = 0;
    size_t at = g_draws.size();
    for (size_t i = 0; i < g_draws.size(); ++i) {
        const Draw& d = g_draws[i];
        if (d.kind != 'p') continue;
        float a0 = 1, a1 = 0, b0 = 1, b1 = 0;
        for (size_t k = 0; k < d.v.size(); k += 2) a0 = std::min(a0, d.v[k]), a1 = std::max(a1, d.v[k]), b0 = std::min(b0, d.v[k + 1]), b1 = std::max(b1, d.v[k + 1]);
        if ((a1 - a0) * (b1 - b0) > (x1 - x0) * (y1 - y0) || at == g_draws.size()) x0 = a0, x1 = a1, y0 = b0, y1 = b1, at = i;
    }
    CHECK(at < g_draws.size() && x0 > 0 && x1 < 1 && y0 > 0 && y1 < 1);
    CHECK(std::fabs((x1 - x0) * g_aspect - (0.52f * float(S.size) / 100 + 0.0022f * float(S.size) / 100)) < 0.002f);
    int texts = 0;
    for (size_t i = at + 1; i < g_draws.size(); ++i) {
        const Draw& d = g_draws[i];
        if (d.kind != 't') continue;
        const float wide = getTextWidth(d.text.c_str(), d.v[2]), l = d.v[0] - (d.align == 2 ? wide : d.align == 1 ? wide / 2 : 0);
        const bool in = l > x0 && l + wide < x1 && d.v[1] > y0 && d.v[1] + d.v[2] * 1.2f < y1;
        CHECK(in);
        if (!in) printf("    outside the menu at %d%%: %s\n", S.size, d.text.c_str());
        ++texts;
    }
    CHECK(texts > 3);
}
static void testSize() {
    start();
    signOn();
    for (int right = 0; right < 2; ++right) {
        S.right = right != 0;
        for (int size = 60; size <= 140; size += 20) {
            S.size = size;
            for (int page = 0; page < kPageCount; ++page) {
                if (Page(page) == Page::Person || Page(page) == Page::Standoff) continue;  // close themselves when there is nobody to talk to
                openAt(Page(page));
                run(0.5);
                checkInPanel(), checkOnScreen();
                if (page == 4) M.stack.back().second = 99, run(0.5), checkInPanel();
            }
        }
    }
    S.right = false, S.size = 100;
    openAt(Page::Main);
    press(VK_OEM_PLUS);
    CHECK(S.size == 110 && M.open && g_blocked.count(VK_OEM_PLUS));
    for (int i = 0; i < 9; ++i) press(VK_SUBTRACT);
    CHECK(S.size == 60);
    run(0.5);
    shot("k_size_60");
    S.size = 140;
    run(0.5);
    shot("k_size_140");
    S.size = 60, saveSettings();
    M.open = false;
    run(0.5);
    press(VK_OEM_PLUS);
    CHECK(S.size == 60 && !g_blocked.count(VK_OEM_PLUS));  // the keys are the game's again
    start(true);
    CHECK(S.size == 60);
    S.size = 100, saveSettings();
    signOn();
    openIt();
    run(2);
    checkInPanel();
    S.right = true, S.size = 130;
    run(0.3);
    checkInPanel(), checkOnScreen();
    S.right = false, S.size = 100, saveSettings();
    G.leave = true;
    run(4);
}
static void testMenu() {
    {  // a long career, every step longer than the one before
        const int had = C.calls;
        for (int i = 2; i < kRankCount; ++i) CHECK(kRanks[i].calls - kRanks[i - 1].calls > kRanks[i - 1].calls - kRanks[i - 2].calls);
        C.calls = 5;
        CHECK(!strcmp(kRanks[rankIndex()].name, "Officer") && kRanks[kRankCount - 1].calls >= 500);
        C.calls = had;
    }
    start();
    CHECK(int(w.markers.size()) == kStationCount || (run(1.2), int(w.markers.size()) == kStationCount));
    press(VK_F6);
    run(0.5);
    CHECK(M.open && drew("Go to a station") && !drew("Request a call"));
    CHECK(g_blocked.count(VK_UP) && !g_blocked.count('W'));
    checkOnScreen();
    shot("1_menu_off_duty");
    press(VK_RETURN);
    run(0.3);
    CHECK(w.way && std::fabs(w.wayAt.x - kStations[9].x) < 1);
    CHECK(!M.open);
    press(VK_F6);
    select("Settings");
    run(0.5);
    checkOnScreen();
    shot("2_settings");
    CHECK(S.autoCall);
    press(VK_RETURN);
    CHECK(!S.autoCall);
    press(VK_DOWN), press(VK_RIGHT);
    CHECK(S.distance == 2);
    press(VK_LEFT), press(VK_LEFT);
    CHECK(S.distance == 0);
    for (int i = 0; i < 9; ++i) press(VK_DOWN);
    run(0.4);
    shot("3_settings_scrolled");
    press(VK_BACK), press(VK_BACK);
    run(0.5);
    CHECK(!M.open);
    start(true);
    CHECK(!S.autoCall && S.distance == 0 && S.guns != 0);
    for (int page = 0; page < kPageCount; ++page) { openAt(Page(page)); run(0.4); checkOnScreen(); CHECK(!buildPage(Page(page)).empty()); }
}
static void testStation() {
    start();
    toDesk();
    player().pos.y -= 9;
    run(0.4);
    shot("4_desk_ring");
    toDesk();
    CHECK(g_prompt.act == Act::Desk && g_prompt.text == "Sign on" && g_blocked.count('E'));
    shot("5_desk_prompt");
    press('E');
    run(0.5);
    shot("6_station_off_duty");
    player().weapons = {111};
    select("Start shift");
    run(1);
    shot("7_signed_on");
    run(3);
    CHECK(g_duty && w.policeIgnore && w.maxWanted == 0);
    CHECK(player().outfit == uint32_t(kCrews[11].model[0]));  // Port Gellhorn's
    CHECK(player().body == 1);  // still the same person
    CHECK(player().weapons.count(kPistol) && player().weapons.count(111));
    CHECK(player().ammo[kPistol ^ 0x55u] == 120);
    CHECK(playedAny("d_on"));
    CHECK(M.open);
    select("Locker");
    run(0.5);
    shot("8_locker");
    checkOnScreen();
    press(VK_BACK);
    select("Uniform");
    run(0.5);
    shot("9_uniform");
    press(VK_UP), press(VK_UP);
    M.stack.back().second = 1;
    press(VK_RIGHT);
    run(2);
    CHECK(S.uniform == 0 && player().outfit == uint32_t(kCrews[0].model[0]) && player().body == 1);
    press(VK_BACK);
    select("End shift");
    run(3);
    CHECK(!g_duty && player().outfit == 7 && player().body == 1 && !w.policeIgnore && w.maxWanted == 5 && player().weapons.count(111));
    CHECK(int(w.outfits.size()) <= 1);
    // no uniform when their own clothes can't come back
    start();
    w.outfitWorks = false;
    signOn();
    CHECK(player().outfit == 7);
}
static void testGarage() {
    start();
    signOn();
    openIt();
    CHECK(G.open && w.scriptCam && exists(G.car) && player().frozen);
    CHECK(ent(G.car)->frozen && ent(G.car)->look == kCars[0].looks[0]);
    checkOnScreen();
    shot("a_garage");
    press(VK_RIGHT);
    run(1.5);
    CHECK(G.livery == 1 && ent(G.car)->look == kCars[0].looks[1]);
    press(VK_DOWN), press(VK_DOWN);
    run(2);
    CHECK(G.at == 2 && ent(G.car)->model == kCars[2].model);
    int cars = 0;
    for (auto& [id, e] : w.ents) cars += e.type == 2;
    CHECK(cars == 1);
    while (G.at != 10) press(VK_DOWN);
    run(1);
    CHECK(!unlocked(kCars[10].rank));
    shot("b_garage_locked");
    press(VK_RETURN);
    run(1);
    CHECK(G.open && !player().in);
    while (G.at != 3) press(VK_UP);
    press(VK_RETURN);  // at once, before it has loaded
    run(4);
    CHECK(!G.open && !w.scriptCam && w.cam == 0 && !player().frozen);
    CHECK(player().in && ent(g_myCar)->model == kCars[3].model && !ent(g_myCar)->frozen && ent(g_myCar)->lock == 1 && player().seat == -1);
    CHECK(S.car == 3);
    run(1);
    shot("c_car_taken");
    // another one: the first goes back
    const int first = int(g_myCar.a);
    toDesk();
    CHECK(takeOne());
    CHECK(int(g_myCar.a) != first && !w.ents.count(first));
    // backing out: no car left behind, the player free
    toDesk();
    openIt();
    press(VK_BACK);
    run(2);
    CHECK(!G.open && !player().frozen && !w.scriptCam);
    // everything that can go wrong
    for (int trouble = 0; trouble < 6; ++trouble) {
        start();
        signOn();
        if (trouble == 0) w.vehSpawnFails = true;
        if (trouble == 1) w.camWorks = false;
        if (trouble == 2) w.occupied = true;
        if (trouble == 3) w.warpWorks = false;
        if (trouble == 4) w.thinLook = true;
        if (trouble == 5) w.lineOfSight = false;
        openIt();
        CHECK(G.open);
        if (trouble == 0) { run(0.5); shot("d_garage_failed"); }
        press(VK_RETURN);
        run(8);
        if (trouble == 0) { CHECK(G.open && !player().in && drew("didn't load")); w.vehSpawnFails = false; press(VK_RETURN); run(5); CHECK(player().in); }
        else if (trouble == 3) CHECK(!G.open && !player().in && exists(g_myCar) && ent(g_myCar)->lock == 1 && !ent(g_myCar)->frozen && w.way);
        else CHECK(player().in && !G.open);
        if (trouble == 4) CHECK(ent(g_myCar)->parts.size() >= 100);
        CHECK(!player().frozen && !w.scriptCam && g_fade == 0);
    }
}
static void testArrest() {
    start();
    signOn();
    CHECK(takeOne());
    CHECK(g_nextCall > 0);
    for (int i = 0; i < 1200 && !g_call; ++i) frame();  // dispatch calls by itself
    run(0.6);
    CHECK(g_call && g_call->phase == Phase::Offer);
    checkOnScreen();
    post([] { endCall(End::Cancelled); });
    run(0.5);
    offer(0);
    run(4);
    CHECK(playedAny("d_call_"));
    checkOnScreen();
    shot("e_offer");
    CHECK(toSuspect(0.1f));
    if (!g_call) return;
    shot("f_search");
    CHECK(g_prompt.act == Act::Order);
    press('E');
    run(1.6);
    CHECK(g_call->phase == Phase::GivingUp && suspect().clip == kHandsUp);
    run(2.5);
    CHECK(suspect().clip == kHandsIdle);
    shot("g_hands_up");
    const long long before = w.wallet;
    book();
    CHECK(C.arrests == 1 && w.wallet > before && w.wallet - before >= 200);
    run(0.8);
    shot("h_booked");
    CHECK(int(w.markers.size()) == kStationCount && !player().frozen);
    run(8);
    CHECK(playedAny("d_cuffed") && playedAny("d_booked"));
    CHECK(g_nextCall > g_clock);
    // cancelling: at once on the way there, but asked twice with somebody in handcuffs
    offer(0);
    press('E');
    run(0.5);
    openAt(Page::Main), run(0.3), select("Cancel call"), run(0.5);
    CHECK(!g_call);
    offer(0);
    CHECK(toSuspect(0.1f));
    if (!g_call) return;
    press('E');
    run(4);
    walkTo(suspect().pos, 1.3f);
    run(0.4);
    press('E');
    run(7);
    CHECK(g_call && g_call->phase == Phase::Custody);
    openAt(Page::Main), run(0.3), select("Cancel call"), run(0.5);
    CHECK(g_call && M.open);
    shot("h_cancel");
    run(6);
    select("Cancel call"), run(0.5);
    CHECK(g_call && g_call->phase == Phase::Custody);
    select("Press again to cancel"), run(0.5);
    CHECK(!g_call);
}
static void testChase() {
    start();
    signOn();
    takeOne();
    CHECK(toSuspect(0.5f));
    press('E');
    run(2);
    CHECK(g_call && g_call->phase == Phase::Running && suspect().task == Do::Flee);
    shot("i_pursuit");
    CHECK(!w.said.empty());
    for (int i = 0; i < 2000 && g_call && g_prompt.act != Act::Tackle; ++i) {
        const Vector3 to = suspect().pos;
        const float d = std::max(0.01f, dist2(player().pos.x, player().pos.y, to.x, to.y));
        player().pos.x += (to.x - player().pos.x) / d * std::min(d, 0.22f), player().pos.y += (to.y - player().pos.y) / d * std::min(d, 0.22f);
        frame();
        if (g_call->phase != Phase::Running) break;
    }
    if (g_prompt.act == Act::Tackle) press('E');
    run(4);
    CHECK(g_call && g_call->phase == Phase::GivingUp);
    if (g_call) book();
    CHECK(C.arrests == 1);
    // one that gets away
    offer(0);
    CHECK(toSuspect(0.5f));
    press('E');
    run(80);
    CHECK(!g_call && C.lost == 1);
}
static void testFight() {
    start();
    signOn();
    takeOne();
    CHECK(toSuspect(0.99f));
    w.aiming = true;
    player().heading = std::atan2(-(suspect().pos.x - player().pos.x), suspect().pos.y - player().pos.y);
    run(2);
    CHECK(g_call && g_call->phase == Phase::Fighting && suspect().weapons.count(kPistol));
    shot("j_shots_fired");
    suspect().dead = true;
    run(1);
    CHECK(!g_call && C.down == 1 && C.arrests == 0);
    w.aiming = false;
    // wounded, they stop; then transport
    player().in = int(g_myCar.a), player().seat = -1;
    CHECK(toSuspect(0.8f));
    press('E');
    run(1.5);
    CHECK(g_call && g_call->phase == Phase::Fighting);
    suspect().health = 60;
    run(4);
    CHECK(g_call && g_call->phase == Phase::GivingUp);
    walkTo(suspect().pos, 1.5f);
    run(3);
    press('E');
    run(9);
    CHECK(g_call && g_call->phase == Phase::Custody);
    press(VK_F6);
    run(0.4);
    shot("k_menu_custody");
    select("Request transport");
    run(3);
    CHECK(g_call && g_call->phase == Phase::Handover && g_units.size() == 1 && !g_units[0].lights);
    shot("l_transport_coming");
    const int prisoner = int(g_call->ped.a), unit = int(g_units[0].car.a);
    for (int i = 0; i < 3000 && g_call; ++i) frame();
    CHECK(!g_call && C.arrests == 1 && w.ents[prisoner].in == unit && w.ents[prisoner].seat == 2);
    for (int i = 0; i < 900 && !g_units.empty(); ++i) frame();
    CHECK(g_units.empty() && w.ents.count(unit) && w.ents[unit].speed > 5);  // drives off, and is put away far from the player
    player().in = 0, player().pos.x += 900;
    run(3);
    CHECK(!w.ents.count(unit) && !w.ents.count(prisoner));
}
static bool toCustody() {
    if (!toSuspect(0.1f)) return false;
    press('E');
    run(5);
    walkTo(suspect().pos, 1.5f);
    run(0.5);
    press('E');
    run(9);
    return g_call && g_call->phase == Phase::Custody;
}
static void testTransport() {  // however it goes wrong, the case ends and the player is paid
    for (int t = 0; t < 7; ++t) {
        start();
        signOn(), takeOne();
        CHECK(toCustody());
        if (!g_call) continue;
        if (t == 6) w.shore = player().pos.x + 150;  // on a beach: they come across it
        if (t == 0) w.roads = false;
        if (t == 1) w.vehSpawnFails = true;
        if (t == 2) w.pedSpawnFails = true;
        if (t == 3) w.enterWorks = false;   // nobody gets in by themselves
        post(requestTransport);
        run(3);
        if (t < 3) { CHECK(!g_call && C.arrests == 1); continue; }
        CHECK(g_units.size() == 1);
        if (t == 4) w.carsDrive = false;    // the unit never moves
        if (t == 5) { run(2); w.ents[int(g_units[0].car.a)].dead = true; }
        bool crossed = false;
        if (t == 6) for (int i = 0; i < 3000 && g_call && !g_units.empty() && g_units[0].leg == Leg::Coming; ++i) crossed = crossed || g_units[0].open, frame();
        if (t == 6) CHECK(crossed && !g_units.empty() && g_units[0].leg == Leg::Work && dist3(posOf(g_units[0].car), player().pos) < 25);
        for (int i = 0; i < 4500 && g_call; ++i) frame();
        CHECK(!g_call && C.arrests == 1);
        if (g_call) printf("  transport trouble %d: phase %d\n", t, int(g_call->phase));
        w.carsDrive = w.enterWorks = true;
        run(40);
        CHECK(g_units.empty());
    }
}

// ---- a player who works any case by themselves
static void glide(Vector3 to, float stop, float speed) {
    Ent& e = player().in ? w.ents[player().in] : player();
    const float d = dist2(e.pos.x, e.pos.y, to.x, to.y);
    e.speed = 0;
    if (d > 0.3f) e.heading = std::atan2(-(to.x - e.pos.x), to.y - e.pos.y);
    if (d <= stop) return;
    const float s = std::min(d - stop, speed * 0.033f);
    e.pos.x += (to.x - e.pos.x) / d * s, e.pos.y += (to.y - e.pos.y) / d * s, e.speed = speed;
    if (!player().in && d < 40) e.pos.z = to.z;  // on foot they stand on the same ground
}
static void intoCar() { if (!player().in) player().in = int(g_myCar.a), player().seat = -1; }
static int entityOf(Entity e) { return int(e.a); }
// WHAT: 0 let everyone go, 1 ticket or warn, 2 arrest and transport, 3 arrest and drive them in
static bool work(int what, double most = 800) {
    static const double kAct = 0.4;
    double next = 0;
    int asked = 0;
    for (double t = 0; t < most && g_call; t += 0.033) {
        Call& c = *g_call;
        const bool theirs = exists(c.wheels) && !c.stuck && c.phase <= Phase::Fleeing;
        Ent* v = theirs ? &w.ents[entityOf(c.wheels)] : nullptr;
        const Vector3 him = exists(c.ped) ? posOf(c.ped) : c.hasSpot ? c.spot : c.store ? vec(c.store->x, c.store->y, 5) : player().pos;
        if (c.nobody && c.phase == Phase::Search && dist2(c.spot.x, c.spot.y, player().pos.x, player().pos.y) < 35) { if (player().in) leave(); glide(c.spot, 5, 6); frame(); continue; }
        bool act = g_clock > next;
        if (exists(g_myCar)) w.ents[entityOf(g_myCar)].siren = c.phase <= Phase::Fleeing;
        switch (c.phase) {
        case Phase::Offer: if (act) press('E'); break;
        case Phase::Driving: case Phase::Search: case Phase::PullOver: case Phase::Fleeing:
            if (v) {
                intoCar();
                const Vector3 back = offset(*v, vec(0, -11, 0));
                glide(back, 1, 60);
                if (dist2(back.x, back.y, player().pos.x, player().pos.y) < 9) w.ents[player().in].heading = v->heading;
            } else if (c.away > 40) intoCar(), glide(him, 30, 45);
            else {
                if (player().in) leave();
                glide(him, 1.4f, 6);
                if (act && hiding() && g_prompt.act == Act::Stop) press('E');
            }
            break;
        case Phase::Standoff:
            if (player().in && c.away < 40) leave();
            glide(him, 12, player().in ? 40.0f : 6.0f);
            if (!act || c.away > 26 || !g_work.empty()) break;
            if (!M.open) { CHECK(g_prompt.act == Act::Calm); press('E'); run(0.2); }
            if (g_call != &c || !facingOff()) break;
            if (what == 0) post(orderDrop);
            else if (c.trust > 0.6f || asked > 7) post(askRelease);
            else { static const int kBest[3][3] = {{2, 0, 4}, {1, 0, 4}, {3, 2, 0}}; post([i = kBest[c.temper][asked % 3]] { sayWords(i); }); ++asked; }
            next = g_clock + 4;
            break;
        case Phase::Care: if (player().in) leave(); glide(him, 2, 6); if (act && g_prompt.act == Act::Medics) press('E'); break;
        case Phase::Talking: {
            if (player().in) leave();
            glide(him, 1.6f, 5);
            if (!act || c.away > 3 || !g_work.empty()) break;
            if (asked == 0 && !M.open) { CHECK(g_prompt.act == Act::Talk); press('E'); run(0.2); }
            if (g_call != &c || !talking()) break;
            void (*const steps[])() = {askId, runName, runCar, [] { ask(0); }, [] { ask(1); }, [] { ask(2); }, breathTest, drugTest, orderOut, patDown, searchCar};
            if (asked < int(std::size(steps))) { post(steps[asked++]); next = g_clock + 2; if (asked == 9 && exists(c.wheels)) next += 3; break; }
            M.open = false;
            post(what == 0 ? letGo : what == 1 ? (fineOf(c) ? giveTicket : giveWarning) : arrestThem);
            next = g_clock + 4;
            break;
        }
        case Phase::Running: if (player().in) leave(); glide(him, 1.0f, 7); if (act && g_prompt.act == Act::Tackle) press('E'); break;
        case Phase::Fighting: if (player().in) leave(); glide(him, 8, 5); if (t > 20 && act) { suspect().health = 60; if (c.kind->scene == Scene::Shootout || c.roll > 0.84f) suspect().dead = true; } break;
        case Phase::GivingUp: if (player().in) leave(); glide(him, 1.4f, 5); if (act && g_prompt.act == Act::Cuff) press('E'), next = g_clock + 9; break;
        case Phase::Custody:
            for (const Toast& o : g_toasts) if (o.title == "Not enough seats") what = 2;
            if (what != 2) glide(offset(w.ents[entityOf(g_myCar)], vec(-3, 0, 0)), 0.8f, 3.0f);
            if (!act) break;
            if (what == 2) { post(requestTransport); next = g_clock + 5; break; }
            if (g_prompt.act == Act::Load) press('E'), next = g_clock + 14;
            break;
        case Phase::Seated: {
            intoCar();
            static int to = 0;
            static const Call* whose = nullptr;
            if (whose != &c || c.since > g_clock - 0.1) whose = &c, to = stationNear(player().pos);
            const Station& s = kStations[c.dest >= 0 ? c.dest : to];
            glide(vec(s.cx, s.cy, s.cz), 4, 50);
            if (dist2(player().pos.x, player().pos.y, s.cx, s.cy) < 8) w.ents[player().in].speed = 0;
            if (act && g_prompt.act == Act::Book) press('E'), next = g_clock + 4;
            break;
        }
        default: break;
        }
        if (act && next <= g_clock) next = g_clock + kAct;
        frame();
        if ((int(t * 30) & 63) == 0) checkOnScreen();
    }
    if (exists(g_myCar)) w.ents[entityOf(g_myCar)].siren = false;
    if (g_call && most > 100) {
        float sd = 0; const int sn = stationNear(player().pos, &sd);
        printf("  station %d %.0f m, speed %.1f, fade %.2f, car %d, z %.1f\n", sn, double(sd), double(w.ents[player().in].speed), double(g_fadeNow), int(g_call->car.a), double(kStations[sn].cz));
        const Vector3 p = player().pos;
        printf("  at %.0f %.0f %.0f, in %d of %d, prompt %d, menu %d, suspect in %d %.0f m, work %d, clock %.0f next %.0f\n", p.x, p.y, p.z, player().in, int(g_myCar.a), int(g_prompt.act), M.open, exists(g_call->ped) ? suspect().in : -1, double(g_call->away), int(g_work.size()), g_clock, next);
    }
    return !g_call;
}
static void testKinds() {
    for (int k = 0; k < kKindCount; ++k) {
        for (int go = 0; go < 6; ++go) {
            start();
            knowLooks();
            C.calls = 1000;
            signOn(), takeOne();
            if (go == 5) { post(callPartner); run(2); CHECK(partnerWith()); }
            offer(k);
            CHECK(g_call && g_call->kind == &kKinds[k]);
            if (!g_call) continue;
            g_call->roll = float(go) / 5 * 0.98f;
            if (go == 0) { run(0.4); shot(fmt("m_kind_%02d", k).c_str()); }
            const bool done = work(go % 4);
            CHECK(done);
            if (!done) {
                printf("  kind %s, try %d: stuck in phase %d, %.0f m away\n", kKinds[k].title, go, int(g_call->phase), double(g_call->away));
                for (size_t i = g_log.size() > 8 ? g_log.size() - 8 : 0; i < g_log.size(); ++i) printf("      %s\n", g_log[i].c_str());
                return;
            }
            run(45);
            CHECK(g_units.empty() && !player().frozen);
        }
    }
}
static int traffic(float x, float y, float speed, float heading = 0) {  // one of the game's own cars, with a driver
    Ent v;
    v.type = 2, v.model = 1, v.pos = vec(x, y, 5), v.heading = heading, v.speed = speed;
    const int id = w.next++;
    w.ents[id] = v;
    Ent d;
    d.model = 2, d.in = id, d.seat = -1, d.task = Do::Wander, d.pace = speed;
    w.ents[w.next++] = d;
    return id;
}
static int walker(float x, float y) { Ent d; d.model = 2, d.pos = vec(x, y, player().pos.z); w.ents[w.next] = d; return w.next++; }
static void testStops() {
    for (int go = 0; go < 24; ++go) {
        start();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        Ent& mine = w.ents[player().in];
        mine.pos = vec(-5000, 3000, 5), mine.heading = 0, mine.speed = 14;
        const int v = traffic(-5000, 3014, 14);
        for (int i = 0; i < 60; ++i) mine.pos.y += 14 * 0.033f, frame();
        M.open = false;
        CHECK(!g_call);  // no lights, no stop
        Person& who = personOf(ref(v + 1));
        who = Person{}, who.name = "Test Person", who.home = "Hamlet", who.birth = "01/01/1990";
        CarRecord& r = carOf(ref(v));
        r = CarRecord{}, r.owner = who.name;
        if (go % 6 == 1) r.insured = false;
        if (go % 6 == 2) who.alcohol = 0.14f;
        if (go % 6 == 3) who.warrant = "burglary", who.nervous = true;
        if (go % 6 == 4) r.stolen = true;
        if (go % 6 == 5) who.gun = 2, r.find = "a bag of pills under the seat", r.findCause = kDrugs;
        CHECK(!M.open);
        if (go % 2 == 0) {  // with the prompt: lights without the siren
            w.hornMiss = go % 4 == 0 ? 0 : 2;
            for (int i = 0; i < 60 && g_prompt.act != Act::PullOver; ++i) mine.pos.y += 14 * 0.033f, frame();
            CHECK(g_prompt.act == Act::PullOver);
            press('E');
            for (int i = 0; i < 80 && !g_call; ++i) mine.pos.y += 14 * 0.033f, frame();
            CHECK(mine.siren && mine.muted);
        } else mine.siren = true;
        for (int i = 0; i < 90 && !g_call; ++i) mine.pos.y += 14 * 0.033f, frame();
        CHECK(g_call && !g_call->store && g_call->wheels == ref(v));
        if (!g_call) return;
        if (go == 0) {
            g_call->boltAt = -1;
            run(0.5);
            shot("n_pulling_over");
            for (int i = 0; i < 900 && g_call->phase == Phase::PullOver; ++i) mine.pos.y += std::max(0.0f, std::min(12 * 0.033f, w.ents[v].pos.y - 11 - mine.pos.y)), frame();
            CHECK(g_call->phase == Phase::Talking && w.ents[v].speed < 0.1f);
            const auto can = [](const char* label) { for (const Item& it : buildPage(Page::Person)) if (it.label == label) return it.enabled; return false; };
            CHECK(!can("Ask for ID") && !can("Arrest") && can("Run the car") && can("Let them go"));  // from the patrol car only what the radio can do
            leave();
            run(1);
            mine.siren = false;  // the game darkens the bar when the driver is out
            run(1);
            CHECK(mine.siren && mine.muted);  // and it comes back, silent
            walkTo(vec(w.ents[v].pos.x - 1.6f, w.ents[v].pos.y, 5), 0.3f);
            run(0.3);
            CHECK(g_prompt.act == Act::Talk);
            press('E');
            run(0.5);
            CHECK(M.open && M.stack.back().first == Page::Person);
            CHECK(can("Ask for ID") && can("Arrest"));
            checkInPanel();
            shot("o_driver");
            select("Ask for ID");
            run(1.5);
            select("Run their name");
            run(1);
            CHECK(g_call->who == "Test Person" && who.nameRun && !g_lookups.empty() && g_lookups[0].what == "Test Person");
            checkInPanel();
            shot("p_driver_checked");
        }
        const long long before = w.wallet;
        const int arrests = C.arrests, complaints = C.complaints;
        const bool done = work(go < 12 ? 1 : 2);
        CHECK(done);
        if (!done) { printf("  stop %d stuck in phase %d\n", go, int(g_call->phase)); return; }
        CHECK(C.stops == 1);
        if (C.arrests > arrests) CHECK(w.wallet > before && C.complaints == complaints);
        if (go >= 12 && go % 6 == 0 && C.arrests == arrests && !C.lost) CHECK(C.complaints == 1 && w.wallet == before);  // nothing against them
        run(40);
        CHECK(g_units.empty());
    }
    // someone on foot
    for (int go = 0; go < 4; ++go) {
        start();
        signOn(), takeOne();
        player().in = 0;
        S.autoCall = false, g_nextCall = -1;
        player().pos = vec(-5000, 3000, 6), player().heading = 0;
        const int p = walker(-5000, 3002);
        M.open = false;
        run(0.6);
        CHECK(g_prompt.act == Act::Stop);
        if (go == 0) shot("q_stop_them");
        press('E');
        run(1);
        CHECK(g_call && g_call->phase == Phase::Talking && w.ents[p].mission);
        g_call->boltAt = -1;
        if (go == 3) { post([] { giveWarning(); }); run(1); CHECK(!g_call && w.ents.count(p) && !w.ents[p].mission && C.warnings == 1); continue; }
        w.ents[entityOf(g_myCar)].pos = vec(-4990, 3000, 5);
        const bool done = !g_call || work(go);
        CHECK(done);
    }
}
static void testUnits() {
    start();  // an ambulance for a stranger, then the impound crew
    signOn();
    S.autoCall = false, g_nextCall = -1;
    player().pos = vec(-5000, 3000, 6);
    const int hurt = walker(-4996, 3003);
    w.ents[hurt].dead = true;
    post(requestMedics);
    run(3);
    CHECK(g_units.size() == 1 && w.ents[entityOf(g_units[0].car)].siren);
    shot("r_ambulance_coming");
    CHECK(!w.ents[entityOf(g_units[0].car)].muted);
    for (int i = 0; i < 4000 && !g_units.empty() && g_units[0].leg == Leg::Coming; ++i) frame();
    run(0.5);
    CHECK(!g_units.empty() && w.ents[entityOf(g_units[0].car)].siren && w.ents[entityOf(g_units[0].car)].muted);  // there: lit but silent
    for (int i = 0; i < 4000 && !g_units.empty(); ++i) frame();
    CHECK(g_units.empty());
    const int v = traffic(-4997, 3000, 0);
    w.ents.erase(v + 1);
    post(requestImpound);
    run(3);
    CHECK(g_units.size() == 1);
    for (int i = 0; i < 4000 && !g_units.empty(); ++i) frame();
    CHECK(g_units.empty() && w.ents[v].speed > 5);
    // a third and fourth patrol: at most three come
    for (int i = 0; i < 5; ++i) post(requestBackup), run(2);
    CHECK(g_units.size() == 3);
    run(60);
    CHECK(g_units.empty());
    // the helicopter and the roadblock only come when there is somebody to come for
    post(requestAir), post(requestBlock);
    run(2);
    CHECK(g_units.empty());
    // the shift ends while they are on their way
    post(requestBackup);
    run(2);
    post([] { setDuty(false, -1); });
    run(40);
    CHECK(g_units.empty() && !g_duty);
    // backup in a car chase
    start();
    C.calls = 1000;
    signOn(), takeOne();
    offer(6);
    g_call->roll = 0.5f;
    CHECK(work(2, 1) == false);
    for (int i = 0; i < 40 && g_call && g_call->phase != Phase::Fleeing; ++i) work(2, 2);
    CHECK(g_call && g_call->phase == Phase::Fleeing);
    post(requestBackup);
    run(1);
    work(2, 12);
    CHECK(!g_units.empty() && g_units[0].chasing);
    shot("s_pursuit_with_backup");
    CHECK(work(2));
}
static void toChase() {  // behind a car that runs
    start();
    knowLooks();
    C.calls = 1000;
    signOn(), takeOne();
    offer(6);
    g_call->roll = 0.5f;
    for (int i = 0; i < 40 && g_call && g_call->phase != Phase::Fleeing; ++i) work(2, 2);
    CHECK(g_call && g_call->phase == Phase::Fleeing);
}
static void testAir() {
    toChase();
    if (!g_call) return;
    g_call->tiredAt = 1e9;
    intoCar();
    run(3);
    CHECK(g_prompt.act == Act::Help && g_prompt.text == "Call for backup" && g_prompt.key == 'B');
    press('B');
    run(2);
    CHECK(unitComing(Job::Backup) && g_prompt.text == "Call the air unit");
    press('B');
    run(2);
    CHECK(unitComing(Job::Air) && g_prompt.text == "Call a roadblock");
    shot("t_air_called");
    for (int i = 0; i < 1500 && g_call && !airOver(posOf(g_call->ped)); ++i) frame();
    CHECK(g_call && airOver(posOf(g_call->ped)));
    run(40);  // the player is left far behind, but the helicopter isn't
    CHECK(g_call && g_call->phase == Phase::Fleeing && g_call->away > 500);
    shot("t_air_overhead");
    post([] { endCall(End::Quiet); });
    player().in = 0;
    run(90);
    CHECK(g_units.empty());
    // the game won't make the helicopter
    toChase();
    w.vehSpawnFails = true;
    post(requestAir);
    run(2);
    CHECK(!unitComing(Job::Air) && drew("Can't take off"));
}
static void testBlock() {
    int popped = 0;
    for (int go = 0; go < 6; ++go) {
        toChase();
        if (!g_call) return;
        g_call->tiredAt = 1e9;
        const int v = entityOf(g_call->wheels);
        w.ents[v].pos = vec(player().pos.x, player().pos.y + 40, 5), w.ents[v].heading = 0;
        if (go == 4) w.vehSpawnFails = true;
        if (go == 5) w.roads = false;
        post(requestBlock);
        run(1.2);
        if (go >= 4) { CHECK(!unitComing(Job::Roadblock)); w.vehSpawnFails = false; run(3); continue; }
        if (!unitComing(Job::Roadblock)) { CHECK(drew("No good place")); continue; }
        Unit* u = nullptr;
        for (Unit& x : g_units) if (exists(x.strip)) u = &x;
        CHECK(u != nullptr);
        if (!u) continue;
        const int strip = entityOf(u->strip);
        const Vector3 at = u->stripAt, dir = u->dir;
        if (go == 0) shot("u_roadblock");
        // straight over it, 60 m to 60 m, or past it 9 m to the side
        const float side = go == 3 ? 9.0f : 1.0f;
        for (int i = -60; i < 60 && g_call; ++i) { w.ents[v].pos = vec(at.x + dir.x * float(i) + dir.y * side, at.y + dir.y * float(i) - dir.x * side, 5); frame(); }
        CHECK((w.ents[v].flat == 4) == (go != 3));
        popped += w.ents[v].flat == 4;
        run(1);
        CHECK(!w.ents.count(strip));
        CHECK(unitComing(Job::Backup) || !g_call || g_call->phase != Phase::Fleeing);  // they join the chase
        if (g_call) { g_call->tiredAt = std::min(g_call->tiredAt, g_clock + 20); CHECK(work(2)); }
        player().in = 0;
        run(70);
        CHECK(g_units.empty());
    }
    CHECK(popped > 0);
}
static void testPartner() {
    start();
    signOn(), takeOne();
    S.autoCall = false, g_nextCall = -1;
    leave();
    post(callPartner);
    run(1);
    CHECK(partnerWith());
    const int o = entityOf(g_partner.ped);
    intoCar();
    run(12);
    CHECK(w.ents[o].in == int(g_myCar.a) && w.ents[o].seat == 0);
    leave();
    run(8);
    CHECK(!w.ents[o].in);
    player().pos.x += 20;
    run(12);
    CHECK(dist3(w.ents[o].pos, player().pos) < 6);
    player().pos.x += 300;
    run(10);
    CHECK(dist3(w.ents[o].pos, player().pos) < 25);
    openAt(Page::Main);
    run(0.3);
    CHECK(drew("Send your partner home"));
    M.open = false;
    // no room for them: they stay behind, and go home once the player is far away
    w.seats = 0;
    intoCar();
    w.ents[player().in].pos.x += 900;
    run(3);
    CHECK(!partnerWith());
    w.seats = 1;
    // hurt
    leave();
    post(callPartner);
    run(1);
    CHECK(partnerWith());
    w.ents[entityOf(g_partner.ped)].dead = true;
    run(1);
    CHECK(!partnerWith());
    // the shift ends
    post(callPartner);
    run(1);
    CHECK(partnerWith());
    post([] { setDuty(false, 0); });
    run(4);
    CHECK(!partnerWith() && !exists(g_partner.ped));
}
static int kindOf(const char* line) { for (int i = 0; i < kKindCount; ++i) if (!strcmp(kKinds[i].line, line)) return i; return -1; }
static void testDetective() {
    // two sides of a story: the right one, the wrong one, and nobody
    for (int go = 0; go < 6; ++go) {
        start();
        signOn(), takeOne();
        offer(kindOf("dispute"));
        g_call->roll = 0.1f;
        for (int i = 0; i < 200 && g_call && g_call->phase != Phase::Talking; ++i) work(2, 0.5);
        CHECK(g_call && g_call->phase == Phase::Talking && g_call->extras.size() == 1);
        if (!g_call || g_call->extras.empty()) return;
        M.open = false;
        if (player().in) leave();
        const auto toThem = [&] { player().pos = vec(suspect().pos.x - 1.2f, suspect().pos.y, 6); run(0.3); };
        toThem();
        const Ped first = g_call->ped;
        CHECK(!(g_call->cause & kCrime));
        openAt(Page::Person);
        run(0.3);
        CHECK(drew("What happened?"));
        checkInPanel();
        if (go == 0) shot("v_dispute");
        post(hearStory), run(2), post(lookOver), run(2);
        CHECK(!(g_call->cause & kCrime) && personOf(first).heard);
        const Ped other = g_call->extras[0].ped;
        M.open = false;
        player().pos = vec(posOf(other).x + 0.8f, posOf(other).y, 6);
        run(0.4);
        CHECK(g_call->ped == other && g_call->extras[0].ped == first);
        post(hearStory), run(2), post(lookOver), run(2);
        CHECK(g_call->cause & kCrime && g_call->extras[0].cause & kCrime);
        CHECK(personOf(first).part + personOf(other).part == 3);
        if (go == 0) shot("v_dispute_both");
        const long long before = w.wallet;
        if (go < 2 && g_call->phase == Phase::Running) continue;  // now and then one of them bolts
        if (go < 2) { post(giveWarning); run(1); CHECK(!g_call && w.wallet > before); continue; }
        const int want = go % 2 ? 1 : 2;
        if (personOf(g_call->ped).part != want) { player().pos = vec(posOf(first).x - 0.8f, posOf(first).y, 6); run(0.4); CHECK(g_call->ped == first); }
        g_call->boltAt = -1;
        const int complaints = C.complaints;
        post([] { giveUp(*g_call); });
        run(4);
        CHECK(work(2));
        CHECK(C.complaints == complaints + (want == 2) && (w.wallet > before) == (want == 1));
    }
    // somebody in the crowd
    for (int go = 0; go < 6; ++go) {
        start();
        knowLooks();
        signOn(), takeOne();
        offer(kindOf("hunt"));
        run(0.5);
        CHECK(g_call && g_call->look && g_call->hidden);
        if (!g_call || !g_call->look) return;
        if (go == 0) shot("w_hunt_offer");
        press('E');
        g_call->roll = go % 2 ? 0.6f : 0.1f;
        CHECK(drive(g_call->store->x, g_call->store->y, 40, 60) && g_call->hasSpot);
        drive(g_call->spot.x - 10, g_call->spot.y, 20, 1);
        run(3);
        CHECK(g_call && g_call->phase == Phase::Search && exists(g_call->ped) && g_call->hidden);
        if (!g_call || !exists(g_call->ped)) return;
        CHECK(suspect().outfit == g_call->look->outfit && drew(g_call->look->male ? "Man," : "Woman,"));
        if (go == 0) shot("w_hunt_search");
        if (go == 4) {  // the helicopter finds them
            post(requestAir);
            run(1);
            for (int i = 0; i < 1500 && g_call && g_call->hidden; ++i) frame();
            CHECK(g_call && !g_call->hidden);
        } else if (go == 5) {  // nobody finds them
            run(345);
            CHECK(!g_call && C.lost == 1);
            continue;
        } else {
            leave();
            player().pos = vec(suspect().pos.x + 500, suspect().pos.y, 6), player().heading = 0;
            const int no = walker(player().pos.x, player().pos.y + 2);
            run(0.6);
            CHECK(g_prompt.act == Act::Stop && g_prompt.text == "Check this person");
            press('E');
            run(0.5);
            CHECK(g_call && g_call->hidden && drew("Not them") && w.ents.count(no));
            player().pos = vec(suspect().pos.x, suspect().pos.y - 2, 6);
            run(0.6);
            if (g_call->hidden) { CHECK(g_prompt.act == Act::Stop); press('E'); run(0.5); }
            CHECK(g_call && !g_call->hidden && g_call->phase == (go % 2 ? Phase::Running : Phase::GivingUp));
        }
        CHECK(work(2));
    }
    // an alarm with nobody there, and one with
    for (int go = 0; go < 4; ++go) {
        start();
        signOn(), takeOne();
        offer(kindOf("alarm"));
        g_call->nobody = go < 2, g_call->roll = 0.1f;
        const long long before = w.wallet;
        CHECK(work(2));
        CHECK(w.wallet > before && C.arrests == (go < 2 ? 0 : 1));
    }
    // right beside the player
    start();
    signOn(), takeOne();
    w.ents[player().in].pos = vec(-5000, 3000, 5);
    run(0.2);
    post(offerNear);
    run(0.5);
    CHECK(g_call && g_call->store && g_call->straight < 260);
    // the radar
    start();
    signOn(), takeOne();
    S.autoCall = false, g_nextCall = -1;
    Ent& mine = w.ents[player().in];
    mine.pos = vec(-5000, 3000, 5), mine.heading = 0, mine.speed = 14;
    traffic(-5000, 3014, 14);
    for (int i = 0; i < 60; ++i) mine.pos.y += 14 * 0.033f, frame();
    CHECK(drew("Radar") && drew("31 mph"));
    shot("x_radar");
}
// Several suspects: every one of them ends up arrested, dead or away, and the case always ends.
static void testCrew() {
    int most = 0, chases = 0;
    bool boarded = false;  // sometimes one of them is spooked first, and the driver leaves without them
    for (int go = 0; go < 10; ++go) {
        start();
        C.calls = 1000;
        signOn(), takeOne();
        offer(kindOf("crew"));
        press('E');
        drive(g_call->store->x, g_call->store->y, 40, 90);
        run(4);
        CHECK(g_call && exists(g_call->wheels) && g_call->extras.size() == 2);
        if (!g_call || g_call->extras.size() != 2) return;
        const Ped him = g_call->ped, a = g_call->extras[0].ped, b = g_call->extras[1].ped;
        g_call->roll = float(go) / 10;
        if (!boarded) {
            drive(posOf(him).x - 30, posOf(him).y, 30, 2);
            run(2);
            shot("y_crew_car");
            for (int i = 0; i < 900 && g_call && g_call->phase == Phase::Search; ++i) frame();
            boarded = g_call && g_call->phase == Phase::Fleeing && ent(a)->in == entityOf(g_call->wheels) && ent(b)->in == ent(a)->in;
            CHECK(!boarded || ent(a)->seat != ent(b)->seat);
            if (boarded) for (int i = 0; i < 700 && g_call; ++i) { const Ent& v = w.ents[entityOf(g_call->wheels)]; glide(offset(v, vec(0, -14, 0)), 1, 60); frame(); }
            CHECK(!boarded || (ent(a)->shots > 0 && ent(b)->shots > 0 && g_call->fired_));
            if (boarded) shot("y_crew_chase");
        }
        const int arrests = C.arrests, down = C.down;
        const long long before = w.wallet;
        const bool done = work(2 + go % 2, 900);
        CHECK(done);
        if (!done) { printf("  crew %d: phase %d, %d loose, %d held\n", go, int(g_call->phase), looseOnes(*g_call), heldOnes(*g_call)); return; }
        most = std::max(most, C.arrests - arrests);
        chases += C.lost;
        CHECK(C.arrests - arrests + C.down - down <= 3);
        if (C.arrests > arrests) CHECK(w.wallet > before && int(g_court.size()) == std::min(6, C.arrests - arrests));
        run(45);
        CHECK(g_units.empty() && !player().frozen);
    }
    CHECK(most >= 2);
    // three people with their hands up: one after another, into one car
    start();
    C.calls = 1000;
    signOn(), takeOne();
    offer(kindOf("crew"));
    press('E');
    drive(g_call->store->x, g_call->store->y, 40, 90);
    run(4);
    leave();
    player().pos = vec(posOf(g_call->ped).x + 9, posOf(g_call->ped).y, 6);
    post([] { TASK::TASK_LEAVE_ANY_VEHICLE(g_call->ped, 0, 0); });
    run(0.5);
    if (g_call->phase < Phase::GivingUp) post([] { giveUp(*g_call); });
    run(1);
    for (Extra& e : g_call->extras) if (e.mood != Mood::Yield) yield(e);
    run(5);
    CHECK(g_call && looseOnes(*g_call) == 2 && drew("3 at large"));
    shot("y_crew_hands_up");
    for (int i = 0; i < 3; ++i) {
        CHECK(g_call && g_call->phase == Phase::GivingUp);
        walkTo(suspect().pos, 1.3f);
        run(0.4);
        CHECK(g_prompt.act == Act::Cuff);
        press('E');
        run(7);
    }
    CHECK(g_call && g_call->phase == Phase::Custody && heldOnes(*g_call) == 2 && looseOnes(*g_call) == 0 && drew("3 in handcuffs"));
    if (!g_call) return;
    w.ents[entityOf(g_myCar)].pos = vec(player().pos.x + 3, player().pos.y, 5);
    run(0.5);
    CHECK(g_prompt.act == Act::Load);
    press('E');
    run(14);
    CHECK(g_call->phase == Phase::Seated && heldOnes(*g_call) == 2);
    int inside = 0;
    for (auto& [id, o] : w.ents) inside += o.type == 1 && o.in == entityOf(g_myCar);
    CHECK(inside == 3);
    shot("y_crew_seated");
    const int before = C.arrests;
    CHECK(work(3));
    run(1.5);
    CHECK(C.arrests == before + 3 && drew("3 suspects in custody"));
    shot("y_crew_booked");
    inside = 0;
    for (auto& [id, o] : w.ents) inside += o.type == 1 && o.in == entityOf(g_myCar) && id != w.player;
    CHECK(inside == 0);
    CHECK(boarded);
}
static void testHostage() {
    int saved = 0, broke = 0;
    for (int go = 0; go < 15; ++go) {
        start();
        C.calls = 1000;
        signOn(), takeOne();
        offer(kindOf("hostage"));
        press('E');
        drive(g_call->store->x, g_call->store->y, 40, 60);
        if (g_call->hasSpot) drive(g_call->spot.x - 20, g_call->spot.y, 20, 2);
        run(4);
        CHECK(g_call && g_call->phase == Phase::Standoff && g_call->extras.size() == 1);
        if (!g_call || g_call->extras.empty()) return;
        const int h = entityOf(g_call->extras[0].ped);
        CHECK(w.ents[h].clip == kHandsIdle && suspect().weapons.count(kPistol));
        leave();
        walkTo(suspect().pos, 12);
        run(0.3);
        CHECK(g_prompt.act == Act::Calm);
        g_call->temper = go % 3;
        if (go == 0) {
            press('E');
            run(0.5);
            CHECK(M.open && M.stack.back().first == Page::Standoff);
            checkInPanel(), checkOnScreen();
            shot("z_hostage");
            select("Promise nobody rushes in");
            run(3);
            CHECK(g_call->trust > 0.1f && g_call->words[2] == 1);
            shot("z_hostage_talked");
            M.open = false;
            run(0.1);
        }
        if (go == 12) { w.ents[h].dead = true; run(1); CHECK(g_call && g_call->phase == Phase::Fighting && g_call->harmed); }
        if (go >= 13) {  // the team goes in; the second time their truck won't start
            w.truckLocked = go == 14;
            post(sendSwatIn);
            run(1);
            CHECK(g_call->phase == Phase::Standoff);  // nobody there yet
            post(requestSwat);
            run(2);
            CHECK(unitComing(Job::Swat) && g_units[0].crew.size() == 4 && w.ents[entityOf(g_units[0].car)].model == kSwatTruck);
            shot("z_swat_coming");
            for (int i = 0; i < 3000 && !swatHere(); ++i) g_call->tension = 0.3f, frame();
            CHECK(swatHere());
            CHECK((w.ents[entityOf(g_units[0].car)].model == kSwatTruck) == (go == 13));
            { int trucks = 0; for (const auto& [i, o] : w.ents) trucks += o.model == kSwatTruck; CHECK(trucks == (go == 13)); }
            run(6);  // out of the truck, or up on its roof
            w.ents[entityOf(g_units[0].crew[2])].pos = vec(posOf(g_units[0].car).x, posOf(g_units[0].car).y, posOf(g_units[0].car).z + 3.3f);
            run(0.5);
            CHECK(posOf(g_units[0].crew[2]).z - posOf(g_units[0].car).z < 2);
            for (const Ped o : g_units[0].crew) { const Vector3 at = posOf(g_call->ped); w.ents[entityOf(o)].pos = vec(at.x + 14, at.y + 2, at.z); }
            post(sendSwatIn);
            run(0.6);
            CHECK(g_call->phase == Phase::Standoff && g_call->breachAt > 0);  // not before they get there
            float reached = 1000;
            int frames = 0;
            for (; frames < 900 && g_call && g_call->phase == Phase::Standoff; ++frames) reached = swatFrom(posOf(g_call->ped)), frame();
            CHECK(g_call && g_call->phase != Phase::Standoff && g_call->saved);
            CHECK(reached < 3.6f && frames > 30);
        }
        const bool done = work(go < 4 ? 0 : 2);
        CHECK(done);
        if (!done) { printf("  hostage %d: phase %d\n", go, int(g_call->phase)); return; }
        saved += playedAny("d_") && !w.ents[h].dead;
        for (const std::string& l : g_log) broke += l.find("had enough") != std::string::npos && l.find("hostage") != std::string::npos;
        run(45);
        CHECK(g_units.empty() && !player().frozen);
    }
    CHECK(saved > 9 && broke > 0);
}
// Drives or walks towards whatever happens up the road until it's seen.
static void testPeace() {
    start();
    S.autoCall = S.street = S.reader = false;
    signOn(), takeOne();
    run(1);
    const Vector3 at = player().pos;
    int id[4];
    for (int i = 0; i < 4; ++i) {  // one with a wrench, one the player hit first, one with a gun, one of a case
        Entity e;
        spawnPed(kSuspects[0], vec(at.x + 4 + float(i), at.y + 5, at.z), 0, &e);
        id[i] = entityOf(e);
        Ent& a = w.ents[id[i]];
        a.task = Do::Combat, a.melee = i != 2, a.hitByMe = i == 1, a.mission = i == 3;
    }
    run(1.2);
    for (int i = 0; i < 4; ++i) CHECK((w.ents[id[i]].task == Do::Combat) == (i > 0));
    w.ents[id[0]].task = Do::Combat;  // comes back: runs off this time
    run(1.2);
    CHECK(w.ents[id[0]].task == Do::Flee);
}
static int chatPlayed(const char* start) { int n = 0; for (const std::string& s : w.played) n += s.rfind(start, 0) == 0; return n; }
static void testChatter() {
    // every line has its recording, and every follow-up something it follows
    for (const TalkLine& t : kTalk) CHECK(fileThere((g_dir + L"Signal21\\voice\\" + std::wstring(t.line.id, t.line.id + strlen(t.line.id)) + L".mp3").c_str()));
    for (const VoiceLine& v : kReplies) CHECK(fileThere((g_dir + L"Signal21\\voice\\" + std::wstring(v.id, v.id + strlen(v.id)) + L".mp3").c_str()));
    CHECK(!followsUp(0) && talkCount() > 40);
    start();
    S.autoCall = S.street = S.reader = false;
    run(60);
    CHECK(chatPlayed("c_") == 0);  // off duty there is no radio
    signOn(), takeOne();  // the first talk may begin in here already
    int overlaps = 0;
    for (int i = 0; i < 30000; ++i) { frame(); overlaps += g_chat.id > 0 && g_radio.now && g_radio.id > 0; }
    CHECK(overlaps == 0);
    std::vector<int> begun;  // talks, in the order they came
    for (const std::string& s : w.played) { int a = 0, b = 0; if (sscanf_s(s.c_str(), "c_%d_%d", &a, &b) == 2 && b == 1) begun.push_back(a - 1); }
    CHECK(begun.size() > 14 && begun.size() < 60);
    for (size_t i = 0; i < begun.size(); ++i) {
        const auto before = begun.begin() + std::ptrdiff_t(i);
        if (followsUp(begun[i])) CHECK(std::find(begun.begin(), before, begun[i] - 1) != before);
        for (size_t k = i > 12 ? i - 12 : 0; k < i; ++k) CHECK(begun[k] != begun[i]);
    }
    CHECK(!drew("Fourteen, traffic stop"));  // background: no subtitles
    // dispatch comes first: the others stop within a moment
    for (int i = 0; i < 6000 && g_chat.id <= 0; ++i) frame();
    CHECK(g_chat.id > 0);
    radio("stop");
    run(0.5);
    CHECK(g_chat.id <= 0 && g_chat.next.empty() && g_radio.now);
    run(6);
    // silence while the player is in trouble
    offer(0);
    press('E');
    run(1);
    CHECK(g_call != nullptr);
    if (!g_call) return;
    g_call->phase = Phase::Search;
    CHECK(holdTheAir());
    g_call->phase = Phase::Driving;
    CHECK(!holdTheAir());
    post([] { endCall(End::Quiet); });
    run(1);
    // a unit that comes says so, with its name on screen; nobody does when none can
    S.autoCall = false;
    w.played.clear();
    post(requestBackup);
    bool named = false;
    for (int i = 0; i < 400; ++i) { frame(); named |= drew("Unit 14"); }
    CHECK(chatPlayed("r_backup") == 1 && named);
    // a call nobody answers goes to someone else
    run(30);
    w.played.clear();
    offer(0);
    for (int i = 0; i < 900; ++i) frame();
    CHECK(!g_call && chatPlayed("r_take") == 1);
    // the volumes: each step louder, none as loud as dispatch
    float last = 0;
    for (int v = 1; v < int(std::size(kChatter)); ++v) {
        S.chatter = v;
        CHECK(chatterVolume() > last && chatterVolume() < kVolumes[S.radio]);
        last = chatterVolume();
    }
    for (int i = 0; i < 6000 && g_chat.id <= 0; ++i) frame();
    CHECK(g_chat.id > 0 && g_volumes[g_chat.id] == chatterVolume());
    S.chatter = 1, frame(), frame();
    CHECK(g_chat.id > 0 && g_volumes[g_chat.id] == chatterVolume());  // changes as it plays
    S.chatter = 0;
    run(0.6);
    w.played.clear();
    run(150);
    CHECK(chatPlayed("c_") == 0 && g_chat.id <= 0);
    post(requestBackup);
    run(8);
    CHECK(chatPlayed("r_") == 0);
    // in the menu: heard as it's set, also off duty; kept in the file
    start();
    openAt(Page::Settings);
    run(0.3);
    select("Radio chatter");
    run(0.3);
    CHECK(S.chatter == 0 && g_chat.id <= 0);
    for (int v = 1; v < 4; ++v) { press(VK_RIGHT); run(0.3); CHECK(S.chatter == v && g_chat.id > 0 && g_volumes[g_chat.id] == chatterVolume()); }
    shot("zt_chatter");
    checkOnScreen();
    run(12);
    CHECK(g_chat.id <= 0 && g_chat.next.empty());
    S.chatter = 3;
    loadAll();
    CHECK(S.chatter == 3);
    S.radio = 0;
    CHECK(chatterVolume() == 0);
}

static void testStreet() {
    for (int k = 0; k < kStreetCount; ++k) for (int go = 0; go < 4; ++go) {
        start();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        w.ents[player().in].pos = vec(-5000, 3000, 5), w.ents[player().in].heading = 0;
        run(0.2);
        if (go == 0) openAt(Page::Calls), run(0.3), select(kStreetKinds[k].title);
        else post([k] { askStreet(k); });
        run(3);
        CHECK(g_street != nullptr && !g_call);
        if (!g_street) return;
        const Ped him = g_street->ped;
        CHECK(!inSight(posOf(him)));
        const size_t marks = w.markers.size();
        if (go == 3) {  // the player drives off: it's as if nothing had been there
            w.ents[player().in].pos.x += 900;
            run(3);
            CHECK(!g_street && !g_call && C.lost == 0 && w.markers.size() == marks && !w.ents.count(entityOf(him)));
            continue;
        }
        if (go == 0 && !strcmp(kStreetKinds[k].line, "s_racer")) {  // comes to the player, who does nothing
            float near_ = 1e9f;
            for (int i = 0; i < 1200 && g_street; ++i) near_ = std::min(near_, g_street->away), frame();
            CHECK(near_ < 60);
        }
        for (int i = 0; i < 2500 && !g_call; ++i) {
            if (!g_street) break;
            const Vector3 to = posOf(him);
            glide(vec(to.x, to.y - 12, to.z), 2, 14);
            frame();
        }
        CHECK(g_call && g_call->ped == him && g_call->witnessed && !g_street);
        if (!g_call) return;
        if (go == 0) { run(0.5); shot(fmt("zs_street_%d", k).c_str()); checkOnScreen(); }
        g_call->roll = float(go) / 4;
        const bool done = work(go == 1 ? 1 : 2);
        CHECK(done);
        if (!done) { printf("  street %s: phase %d\n", kStreetKinds[k].title, int(g_call->phase)); return; }
        if (!strcmp(kStreetKinds[k].line, "s_racer")) CHECK(C.complaints == 0 && w.wallet > 0);  // racing is a reason to arrest them
        run(45);
        CHECK(g_units.empty() && !player().frozen);
    }
    // by itself, and not while a case is on; an accepted call ends it
    start();
    signOn(), takeOne();
    S.street = true, S.autoCall = false, g_nextCall = -1;
    w.ents[player().in].pos = vec(-5000, 3000, 5);
    for (int i = 0; i < 12000 && !g_street; ++i) frame();
    CHECK(g_street != nullptr && g_clock > 55);
    offer(0);
    if (g_call && g_call->phase == Phase::Offer) press('E');
    run(1);
    CHECK(g_call && !g_street);
    run(1);
    post([] { endCall(End::Quiet); });
    S.autoCall = false;
    run(1);
    for (int i = 0; i < 12000 && !g_street; ++i) frame();
    CHECK(g_street != nullptr);
    // with dispatch calling all the time and nobody answering, the player still runs into things
    int seen = 0, offers = 0;
    for (int go = 0; go < 4; ++go) {
        start();
        signOn(), takeOne();
        S.street = S.autoCall = true;
        w.ents[player().in].pos = vec(-5000, 3000, 5);
        bool was = false;
        for (int i = 0; i < 9000 && !(g_call && g_call->witnessed); ++i) {
            const bool now = g_call && !g_call->witnessed;
            offers += now && !was, was = now;
            if (g_street && !g_call) { const Vector3 to = posOf(g_street->ped); glide(vec(to.x, to.y - 12, to.z), 2, 14); }
            frame();
        }
        seen += g_call && g_call->witnessed;
    }
    CHECK(seen == 4 && offers > 2);
    g_unload();
    CHECK(!g_street && w.markers.empty());
}
// A scene planned into a lake moves ashore.
static void testLake() {
    start();
    signOn(), takeOne();
    offer(1);
    press('E');
    w.lake = 30;
    const float x = g_call->store->x, y = g_call->store->y;
    for (int far_ = 600; far_ > 200 && !g_call->hasSpot; far_ -= 5) drive(x, y, float(far_), 60);
    CHECK(g_call->hasSpot && !exists(g_call->ped));
    w.lakeAt = g_call->spot;
    drive(g_call->spot.x - 30, g_call->spot.y, 40, 30);
    run(3);
    CHECK(g_call && exists(g_call->ped) && dist2(posOf(g_call->ped).x, posOf(g_call->ped).y, w.lakeAt.x, w.lakeAt.y) >= 29 && !g_call->frozen);
    post([] { endCall(End::Quiet); });  // the simulated ground is as high as one looks, so they stand in the air here
    run(1);
    CHECK(!g_call);
    w.lake = 0;
}
static void testDog() {
    // tracking somebody who hides
    start();
    knowLooks();
    signOn(), takeOne();
    offer(kindOf("hunt"));
    press('E');
    g_call->roll = 0.5f;
    drive(g_call->store->x, g_call->store->y, 40, 60), drive(g_call->spot.x - 10, g_call->spot.y, 20, 1);
    run(3);
    CHECK(g_call && g_call->hidden);
    leave();
    player().pos.x -= 45;
    post(requestDog);
    run(2);
    CHECK(unitComing(Job::Dog));
    for (int i = 0; i < 3500 && !dogHere(); ++i) frame();
    CHECK(dogHere());
    if (!dogHere()) return;
    run(1);
    if (!g_units[0].scent) printf("  dog: exists %d, handler in %d, step %d, frozen %d, phase %d, hidden %d\n", exists(g_units[0].dog), w.ents[entityOf(g_units[0].crew[0])].in, g_units[0].step, g_call->frozen, int(g_call->phase), g_call->hidden);
    CHECK(g_units[0].scent && drew("Follow the dog"));
    shot("zk_dog_tracks");
    const int dog = entityOf(g_units[0].dog);
    for (int i = 0; i < 4000 && g_call && g_call->hidden; ++i) glide(w.ents[dog].pos, 4, 5), frame();
    CHECK(g_call && !g_call->hidden && g_call->phase == Phase::Running);
    for (int i = 0; i < 900 && g_call && g_call->phase == Phase::Running; ++i) frame();
    CHECK(g_call && g_call->phase == Phase::GivingUp);  // the dog runs faster
    CHECK(work(2));
    run(45);
    CHECK(g_units.empty());
    run(3);
    player().in = 0, player().pos.x += 900;
    run(3);
    CHECK(!w.ents.count(dog));
    // drugs in a car
    for (int go = 0; go < 2; ++go) {
        start();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        Ent& mine = w.ents[player().in];
        mine.pos = vec(-5000, 3000, 5), mine.heading = 0, mine.speed = 14;
        const int v = traffic(-5000, 3014, 14);
        Person& who = personOf(ref(v + 1));
        who = Person{}, who.name = "Test Person";
        CarRecord& r = carOf(ref(v));
        r = CarRecord{}, r.owner = who.name;
        if (go == 0) r.find = "a bag of pills under the seat", r.findCause = kDrugs;
        mine.siren = true;
        for (int i = 0; i < 90 && !g_call; ++i) mine.pos.y += 14 * 0.033f, frame();
        CHECK(g_call != nullptr);
        if (!g_call) return;
        g_call->boltAt = -1;
        for (int i = 0; i < 900 && g_call->phase == Phase::PullOver; ++i) frame();
        leave();
        player().pos = vec(w.ents[v].pos.x - 1.6f, w.ents[v].pos.y, 5);
        post(requestDog);
        for (int i = 0; i < 3500 && !dogHere(); ++i) frame();
        CHECK(dogHere() && g_call && g_call->phase == Phase::Talking);
        openAt(Page::Person);
        run(0.3);
        select("Let the dog check the car");
        unsigned round = 0;  // which corners of the car it has been to
        for (int i = 0; i < 900; ++i) {
            frame();
            const Vector3 a = posOf(g_units[0].dog), b = w.ents[v].pos;
            if (std::fabs(a.x - b.x) > 1 && std::fabs(a.y - b.y) > 1.8f && dist2(a.x, a.y, b.x, b.y) < 5) round |= 1u << ((a.x > b.x) + 2 * (a.y > b.y));
        }
        CHECK(round == 15);
        CHECK(g_call && g_call->sniffAt < 0 && g_call->consent == (go == 0) && drew(go == 0 ? "sits down" : "no alert"));
        if (go == 0) shot("zk_dog_car");
    }
}
static void testStop2() {  // the harder stops: ramming, and a drawn gun
    int spun = 0;
    for (int go = 0; go < 4; ++go) {
        start();
        C.calls = 1000;
        signOn(), takeOne();
        offer(6);
        g_call->roll = 0.5f;
        for (int i = 0; i < 40 && g_call && g_call->phase != Phase::Fleeing; ++i) work(2, 2);
        CHECK(g_call && g_call->phase == Phase::Fleeing);
        if (!g_call) return;
        g_call->tiredAt = 1e9;
        intoCar();
        run(4);
        const int v = entityOf(g_call->wheels);
        const float side = go == 0 ? 1.4f : go == 1 ? -1.4f : go == 2 ? 0 : 8.0f;
        for (int i = 0; i < 30 && g_call && g_call->spunAt < 0; ++i) { Ent& mine = w.ents[player().in]; mine.pos = offset(w.ents[v], vec(side, -2.7f, 0)), mine.speed = w.ents[v].speed; frame(); }
        if (g_call && go < 2 && !g_call->spins) printf("  no spin: phase %d, speed %.1f, gap %.1f, clock %.1f spunAt %.1f in %d\n", int(g_call->phase), double(w.ents[v].speed), double(dist3(w.ents[v].pos, w.ents[player().in].pos)), g_clock, g_call->spunAt, player().in);
        run(1.2);
        CHECK((g_call->spins > 0) == (go < 2));
        if (go < 2) { CHECK(std::fabs(w.ents[v].turned) > 1.5f && (w.ents[v].turned < 0) == (go == 0)); ++spun; }
        if (go == 0) { CHECK(drew("Spun out")); shot("zr_spun_out"); }
        g_call->tiredAt = g_clock + 20;
        CHECK(work(2));
    }
    CHECK(spun == 2);
    // robbers in a car, stopped and ordered out
    int gave = 0;
    for (int go = 0; go < 8; ++go) {
        start();
        C.calls = 1000;
        signOn(), takeOne();
        offer(kindOf("armed"));
        press('E');
        for (int i = 0; i < 160 && g_call && !(g_call->phase == Phase::Talking || g_call->phase == Phase::Fleeing); ++i) { if (g_call) g_call->roll = 0.1f; work(2, 1); if (g_call && g_call->phase == Phase::PullOver) g_call->boltAt = -1; if (g_call && g_call->phase == Phase::Talking) break; }
        CHECK(g_call && !g_call->extras.empty());
        if (!g_call || g_call->phase != Phase::Talking) { if (g_call) CHECK(work(2)); continue; }
        M.open = false;
        g_call->roll = float(go) / 8;
        if (vehicleOf(g_call->ped).valid()) {
            player().in = 0, player().pos = offset(w.ents[entityOf(g_call->wheels)], vec(0, -12, 0)), player().heading = w.ents[entityOf(g_call->wheels)].heading;
            w.aiming = true;
            run(0.6);
            if (g_call && g_call->phase == Phase::Talking) {
                CHECK(g_prompt.act == Act::Out);
                if (go == 0) shot("zr_gunpoint");
                press('E');
                run(3);
                gave += g_call && g_call->phase == Phase::GivingUp;
                CHECK(!g_call || g_call->phase != Phase::Talking);
            }
            w.aiming = false;
        }
        CHECK(work(2));
    }
    CHECK(gave > 3);
}
static void testTrouble() {
    for (int t = 0; t < 9; ++t) {
        start();
        signOn();
        takeOne();
        if (t == 0) w.pedSpawnFails = true;
        if (t == 1) w.roads = false;
        if (t == 2) w.pavement = false;
        if (t == 3) w.animLoads = false;
        if (t == 4) w.enterWorks = false;
        if (t == 5) w.ragdolls = false;
        if (t == 6) w.walletCap = 0;
        if (t == 7) w.seats = false;
        const bool there = toSuspect(0.1f);
        if (there != (t != 0)) printf("  trouble %d, seed %u: phase %d, store %s\n", t, g_seed - 1, g_call ? int(g_call->phase) : -1, g_call ? g_call->store->name : "-");
        CHECK(there == (t != 0));
        if (!there) { run(30); CHECK(!g_call); continue; }
        press('E');
        run(6);
        if (t == 7) {
            walkTo(suspect().pos, 1.5f), run(0.5), press('E'), run(9);
            walkTo(offset(w.ents[int(g_myCar.a)], vec(-3, 0, 0)), 1, 1.5f);
            run(1), press('E'), run(1);
            CHECK(g_call && g_call->phase == Phase::Custody);
            continue;
        }
        if (t == 8) {  // the player dies
            player().dead = true;
            run(1);
            CHECK(!g_call && g_duty);
            continue;
        }
        if (t == 3) { CHECK(g_call->hands == 0); g_call->hands = 1; }  // the plain hands-up task instead
        book();
        CHECK(C.arrests == 1);
        if (t == 6) CHECK(w.checking > 0);
    }
    // the other lead: the shift ends, and their clothes stay
    start();
    signOn();
    Ent other;
    other.pos = player().pos, other.female = true, other.outfit = 9;
    w.ents[2] = other;
    w.player = 2;
    run(2);
    CHECK(!g_duty && w.ents[2].outfit == 9);
    // a reload in the middle of the garage and of a call
    start();
    signOn();
    openIt();
    g_unload();
    CHECK(!w.scriptCam && !player().frozen && w.markers.empty());
    start();
    signOn(), takeOne(), toSuspect(0.1f);
    const int ped = int(g_call->ped.a);
    g_unload();
    CHECK(!w.ents.count(ped) && w.markers.empty() && !w.policeIgnore);
}
static void toClue(size_t i) { player().pos = vec(g_case.clues[i].at.x + 0.9f, g_case.clues[i].at.y, g_case.clues[i].at.z + 1); run(0.3); }
static bool toScene() {  // from anywhere, by car, then on foot
    const Store& s = *g_case.where;
    intoCar();
    for (int i = 0; i < 9000 && !g_case.built; ++i) glide(vec(s.x, s.y, 5), 20, 50), frame();
    CHECK(g_case.built);
    if (!g_case.built) return false;
    run(4);  // everything placed
    leave();
    player().pos = vec(g_case.spot.x + 6, g_case.spot.y, g_case.spot.z + 1);
    run(1);
    return g_case.seen;
}
static void searchScene() {
    for (size_t i = 0; i < g_case.clues.size(); ++i) {
        if (g_case.clues[i].found) continue;
        toClue(i);
        const int before = cluesFound();
        CHECK(g_prompt.act == Act::Clue);
        press('E');
        run(4.5);
        CHECK(cluesFound() == before + 1);
    }
    CHECK(exists(g_case.witness));
    player().pos = posOf(g_case.witness), player().pos.x += 1.4f;
    run(0.4);
    CHECK(g_prompt.act == Act::Witness);
    press('E');
    run(3);
    CHECK(g_case.heard && sceneDone());
}
static bool arrestNamed(int i) {  // names a suspect and brings them in
    g_caseLook = i;
    openAt(Page::Case);
    run(0.2);
    select(g_case.people[size_t(i)].as.name.c_str());
    run(0.3);
    checkInPanel();
    select("Bring them in");
    run(1);
    CHECK(g_call && g_call->file == kCaseFile && g_call->hidden && g_call->phase == Phase::Driving);
    if (!g_call) return false;
    if (!g_call->innocent) g_call->roll = 0.1f;
    return work(3);
}
static void testWork() {
    // every case can be solved, by exactly one name, and never with a single clue
    start();
    int alibis = 0;
    std::set<int> crimes;
    for (unsigned seed = 1; seed <= 3000; ++seed) {
        const Case k = makeCase(seed * 7919u, &kStores[seed % std::size(kStores)]);
        int fit = 0, all = 0;
        for (const Suspect& s : k.people) {
            fit += fitsAll(k, s);
            bool points = sameSex(s, k.people[size_t(k.culprit)]);
            for (const Clue& c : k.clues) points = points && fitsClue(k, s, c);
            all += points;
        }
        CHECK(fit == 1 && fitsAll(k, k.people[size_t(k.culprit)]) && k.people.size() == 5 && k.clues.size() == 4);
        alibis += all > 1;
        crimes.insert(k.crime);
        std::set<int> kinds;
        for (const Clue& c : k.clues) {
            const int v = k.people[size_t(k.culprit)].is[c.trait];
            int n = 0;
            for (const Suspect& s : k.people) { CHECK(s.is[c.trait] >= 0 && s.is[c.trait] < kTraitSize[c.trait]); n += s.is[c.trait] == v; }
            CHECK(n >= 2 && n <= 4 && !clueText(c.trait, v).empty() && !(c.trait == kSmokes && v == 3));
            kinds.insert(c.trait);
        }
        CHECK(kinds.size() == 4);
        const Case again = makeCase(seed * 7919u, k.where);
        CHECK(again.culprit == k.culprit && again.number == k.number && again.people[2].as.name == k.people[2].as.name && again.clues[3].trait == k.clues[3].trait);
        if (g_failures) return;
    }
    CHECK(alibis > 900 && alibis < 2600 && int(crimes.size()) == kCrimeCount);

    // one from start to end, with a mistake on the way and the game closed in between
    for (int go = 0; go < 4; ++go) {
        start();
        knowLooks();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        M.open = false;
        press(VK_F6);
        select("Assignments");
        run(0.3);
        if (go == 0) shot("y_work"), checkOnScreen();
        select("Detective case");
        run(0.5);
        CHECK(g_case.open && !g_case.seen && w.way && caseBusy());
        if (!g_case.open) return;
        if (go == 0) shot("y_case_new"), checkOnScreen();
        CHECK(toScene());
        if (!g_case.built) return;
        CHECK(int(g_case.things.size()) >= 9 && w.ents[int(g_case.things.back().a)].type == 2);
        for (const Clue& c : g_case.clues) CHECK(exists(c.marker) && w.ents[int(c.marker.a)].model == kEvidenceSign && exists(c.thing) == (c.trait != kShoe));
        if (go == 0) player().pos = vec(g_case.spot.x, g_case.spot.y, g_case.spot.z + 1), player().heading = 0, run(0.3), shot("y_scene"), checkOnScreen();
        if (go == 1) {  // away and back again: what was found stays found
            toClue(0);
            press('E');
            run(4.5);
            CHECK(cluesFound() == 1);
            const std::vector<Entity> had = g_case.things;
            player().pos.x += 400;
            run(1);
            CHECK(!g_case.built);
            for (const Entity e : had) CHECK(!exists(e));
            player().pos.x -= 400;
            run(4);
            CHECK(g_case.built && cluesFound() == 1 && !exists(g_case.clues[0].marker));
        }
        searchScene();
        openAt(Page::Case);
        run(0.4);
        if (go == 0) shot("y_case"), checkOnScreen();
        checkInPanel();
        M.open = false;
        if (go == 2) {  // the game is closed and started again
            const std::string number = g_case.number, name = g_case.people[1].as.name;
            const int culprit = g_case.culprit;
            g_case.people[size_t((culprit + 1) % 5)].out = true;
            saveCase();
            start(true);
            knowLooks();
            CHECK(g_case.open && g_case.number == number && g_case.culprit == culprit && g_case.people[1].as.name == name && sceneDone() && g_case.people[size_t((culprit + 1) % 5)].out);
            for (auto i = w.ents.begin(); i != w.ents.end();) if (i->second.type == 1 && i->first != w.player) i = w.ents.erase(i); else ++i;
            signOn(), takeOne();
            S.autoCall = false, g_nextCall = -1;
        }
        const int calls = C.calls, solved = C.solved, complaints = C.complaints;
        if (go == 0 || go == 3) {
            const int wrong = (g_case.culprit + 2) % 5;
            CHECK(arrestNamed(wrong));
            CHECK(g_case.open && g_case.people[size_t(wrong)].out && C.complaints == complaints + 1 && C.solved == solved && C.calls == calls);
            run(3);
        }
        if (go == 3) {  // got away: another try
            post([] { bringIn(g_case.culprit); });
            run(1);
            CHECK(g_call != nullptr);
            post([] { endCall(End::Lost); });
            run(1);
            CHECK(g_case.open && !g_case.people[size_t(g_case.culprit)].out);
        }
        const std::string who = g_case.people[size_t(g_case.culprit)].as.name;
        openAt(Page::Case), select(who.c_str()), run(0.3);
        if (go == 0) shot("y_suspect"), checkOnScreen();
        CHECK(arrestNamed(g_case.culprit));
        CHECK(!g_case.open && C.solved == solved + 1 && C.calls == calls + 3);
        CHECK(iniLong(L"case", L"number") == 0);
        if (go == 0) run(0.5), shot("y_solved");
    }
    // dispatch leaves the player alone at the scene, and calls again later
    start();
    signOn(), takeOne();
    S.autoCall = true;
    post(openCase);
    run(0.5);
    g_nextCall = g_clock + 1;
    run(20);
    CHECK(!g_call && g_nextCall > 0);
    post(dropCase);
    run(1);
    CHECK(!g_case.open && w.markers.size() == size_t(kStationCount) + size_t(0));
    for (int i = 0; i < 4000 && !g_call; ++i) frame();
    CHECK(g_call != nullptr);
    // off duty and unloaded, nothing of a scene stays behind
    for (int go = 0; go < 2; ++go) {
        start();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        post(openCase);
        run(0.5);
        toScene();
        const std::vector<Entity> had = g_case.things;
        CHECK(had.size() > 6);
        if (go) g_unload();
        else post([] { setDuty(false, 0); }), run(2);
        for (const Entity e : had) CHECK(!w.ents.count(int(e.a)));
    }
    // a scene where little can be placed
    for (int go = 0; go < 3; ++go) {
        start();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        post(openCase);
        run(0.5);
        if (go == 0) w.vehSpawnFails = true;
        if (go == 1) w.pedSpawnFails = true;
        if (go == 2) w.occupied = true;
        toScene();
        CHECK(g_case.seen);
        for (size_t i = 0; i < g_case.clues.size(); ++i) { toClue(i); press('E'); run(4.5); }
        CHECK(cluesFound() == 4);
        if (go == 1) {  // no witness came: they can still be heard once there is one
            w.pedSpawnFails = false;
            player().pos.x += 400, run(1), player().pos.x -= 400, run(4);
            CHECK(exists(g_case.witness));
        }
    }

    // the warrant board
    for (int go = 0; go < kBoard; ++go) {
        start();
        knowLooks();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        CHECK(int(g_wanted.size()) == kBoard);
        openAt(Page::Warrants);
        run(0.3);
        if (go == 0) shot("y_warrants"), checkOnScreen();
        const Wanted one = g_wanted[size_t(go)];
        select(one.as.name.c_str());
        run(1);
        CHECK(g_call && g_call->file == kWarrantFile && g_call->phase == Phase::Driving && g_call->hidden && g_call->kind->armed == one.armed);
        if (!g_call) return;
        g_call->roll = 0.02f;
        CHECK(work(go % 2 ? 2 : 3));
        CHECK(C.served == 1 && C.arrests == 1 && C.complaints == 0);
        for (const Wanted& k : g_wanted) CHECK(k.as.name != one.as.name);
        openAt(Page::Main), run(1);
    }

    // prisoner transfers
    for (int go = 0; go < 6; ++go) {
        start();
        signOn();
        M.open = false;
        run(0.3);
        press('E');
        select("Assignments");
        select("Prisoner transfer");
        run(0.5);
        CHECK(!g_call && drew("Take a car from the garage first"));
        CHECK(takeOne());
        S.autoCall = false, g_nextCall = -1;
        w.ents[player().in].pos = vec(kStations[9].cx, kStations[9].cy, kStations[9].cz);
        post([] { beginTransfer(9); });
        run(1.5);
        CHECK(g_call && g_call->file == kTransferFile && g_call->phase == Phase::Custody && g_call->dest != 9 && w.ents[int(g_call->ped.a)].cuffed);
        if (!g_call) return;
        const int dest = g_call->dest;
        g_call->ambushAt = go >= 2 ? 300.0f : -1.0f;
        if (go == 0) shot("y_transfer"), checkOnScreen();
        post(requestTransport);
        run(1);
        CHECK(g_call && g_call->phase == Phase::Custody && g_units.empty());
        leave();
        const long long before = w.wallet;
        if (go < 2) {
            CHECK(work(3));
            CHECK(C.delivered == 1 && C.arrests == 0 && C.calls == 1 && w.wallet > before && dist2(player().pos.x, player().pos.y, kStations[dest].cx, kStations[dest].cy) < 30);
            continue;
        }
        for (int i = 0; i < 1200 && g_call && g_call->phase != Phase::Seated; ++i) work(3, 0.2);
        CHECK(g_call && g_call->phase == Phase::Seated && w.wayAt.x == kStations[dest].cx);
        if (!g_call) return;
        intoCar();
        // the station next door is no good
        w.ents[player().in].pos = vec(kStations[9].cx, kStations[9].cy, kStations[9].cz);
        run(0.4);
        CHECK(g_prompt.act != Act::Book);
        for (int i = 0; i < 4000 && g_call && g_call->extras.empty(); ++i) glide(vec(kStations[dest].cx, kStations[dest].cy, 5), 4, 30), frame();
        run(0.6);
        CHECK(g_call && g_call->extras.size() == 2 && exists(g_call->wheels));
        if (!g_call || g_call->extras.empty()) return;
        const Vector3 them = posOf(g_call->extras[0].ped);
        CHECK(dist3(them, player().pos) > 45);
        if (go == 4) {  // another road first: they try again on that one
            const Ped first = g_call->extras[0].ped;
            w.ents[player().in].pos.x += 400;
            for (int i = 0; i < 4000 && g_call && (g_call->extras.empty() || g_call->extras[0].ped == first); ++i) glide(vec(kStations[dest].cx, kStations[dest].cy, 5), 4, 30), frame();
            run(0.6);
            CHECK(!exists(first) && g_call && g_call->extras.size() == 2 && exists(g_call->wheels) && g_call->moved == 1);
            if (!g_call || g_call->extras.empty()) return;
            const Vector3 now = posOf(g_call->extras[0].ped);
            for (int i = 0; i < 3000 && dist3(now, player().pos) > 40; ++i) glide(now, 20, 25), frame();
        }
        if (go == 2) {  // straight past them
            CHECK(work(3));
            CHECK(C.delivered == 1 && C.arrests == 0);
            continue;
        }
        for (int i = 0; go != 4 && i < 3000 && dist3(them, player().pos) > 40; ++i) glide(them, 20, 25), frame();
        run(0.5);
        CHECK(g_call->warned && drew("Ambush"));
        if (go == 3) shot("y_ambush"), checkOnScreen();
        w.ents[player().in].speed = 0;
        leave();
        if (go < 5) for (const Extra& e : g_call->extras) w.ents[int(e.ped.a)].dead = true;
        else for (Extra& e : g_call->extras) yield(e);  // both hands up: they come along
        run(1);
        CHECK(g_call != nullptr);
        if (go == 5) {  // on foot to them: the case turns to whoever is nearest
            const Ped first = g_call->ped;
            for (int i = 0; i < 600 && g_call && g_call->phase == Phase::Seated; ++i) glide(posOf(g_call->extras[0].ped), 1.4f, 5), frame();
            CHECK(g_call && g_call->phase == Phase::GivingUp && !(g_call->ped == first) && exists(first) && vehicleOf(first) == g_myCar);
            for (int i = 0; i < 1500 && g_call && (looseOnes(*g_call) || g_call->phase == Phase::GivingUp); ++i) {
                if (g_call->phase == Phase::GivingUp) work(3, 0.2);
                else { for (const Extra& e : g_call->extras) if (loose(e)) { glide(posOf(e.ped), 1.4f, 5); break; } frame(); }
            }
            CHECK(g_call && !looseOnes(*g_call));
        }
        const bool done = work(3, 1500);
        CHECK(done);
        if (!done) { printf("  transfer %d: phase %d\n", go, int(g_call->phase)); return; }
        CHECK(C.delivered == 1 && C.arrests == (go < 5 ? 0 : 2));
    }

    // goals of the shift
    start();
    signOn(), takeOne();
    CHECK(int(g_goals.size()) == kGoalsAShift && goalsDone() == 0);
    openAt(Page::Goals);
    run(0.3);
    shot("y_goals"), checkOnScreen();
    g_goals = {{0, false}, {4, false}, {5, false}};
    const long long before = w.wallet;
    C.tickets += 3;
    run(1.5);
    CHECK(g_goals[0].done && w.wallet == before + 220);
    g_lookupCount = 6;
    M.open = false;
    leave();
    const int calls = C.calls;
    for (int i = 0; i < 400 && !g_goals[2].done; ++i) player().pos.x += 5, run(1);
    CHECK(goalsDone() == 3 && C.calls == calls + 1);
    run(5);
    CHECK(C.calls == calls + 1);

    // a breakdown: towed, repaired on the spot, or stolen
    for (int go = 0; go < 24; ++go) {
        start();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        w.ents[player().in].pos = vec(-5000, 3000, 5), w.ents[player().in].heading = 0;
        run(0.2);
        int which = 0;
        while (strcmp(kStreetKinds[which].line, "s_stuck")) ++which;
        post([which] { askStreet(which); });
        run(3);
        CHECK(g_street && g_street->stuck);
        if (!g_street) return;
        const Vehicle car = g_street->wheels;
        const Ped him = g_street->ped;
        if (go % 3 == 2) carOf(car).stolen = true;
        for (int i = 0; i < 2500 && !g_call && g_street; ++i) glide(vec(posOf(him).x, posOf(him).y - 12, 5), 2, 14), frame();
        CHECK(g_call && g_call->stuck);
        if (!g_call) return;
        g_call->roll = 0;
        leave();
        player().pos = vec(posOf(him).x + 1.4f, posOf(him).y, 6);
        run(1);
        CHECK(g_call && g_call->phase == Phase::Talking && !fineOf(*g_call));
        openAt(Page::Person);
        run(0.3);
        if (go == 0) shot("y_stuck");
        const long long had = w.wallet;
        select(go % 3 == 0 ? "Call a tow truck" : "Look under the hood");
        run(6);
        if (go % 3 == 0) {
            CHECK(!g_call && w.wallet > had && !g_units.empty());
            run(60);
            CHECK(g_units.empty());
        } else if (go % 3 == 2) CHECK(g_call && g_call->tried && !g_call->fixed);
        else if (!g_call) { run(4); CHECK(w.wallet > had && vehicleOf(him) == car); }
        else CHECK(g_call->tried && !g_call->fixed);
    }

    // a crash: the cars meet when the player is near enough, and are wrecks when they get there
    for (int go = 0; go < 6; ++go) {
        start();
        signOn(), takeOne();
        S.autoCall = false, g_nextCall = -1;
        w.ents[player().in].pos = vec(-5000, 3000, 5), w.ents[player().in].heading = 0;
        run(0.2);
        int which = 0;
        while (strcmp(kStreetKinds[which].line, "s_crash")) ++which;
        post([which] { askStreet(which); });
        run(3);
        CHECK(g_street && g_street->things.size() >= 2);
        if (!g_street) return;
        const Entity one = g_street->things[0], two = g_street->things[1];
        const Vector3 road = g_street->road;
        if (dist3(road, player().pos) > 130) CHECK(g_street->crash == 1 && w.ents[int(one.a)].dent == 0);
        for (int i = 0; i < 2500 && dist3(road, player().pos) > 60; ++i) glide(road, 2, 25), frame();
        run(3);
        CHECK(w.ents[int(one.a)].dent > 8 && w.ents[int(two.a)].dent > 8 && dist3(posOf(one), posOf(two)) < 6);
        CHECK(w.ents[int(one.a)].engine < 1 && w.ents[int(two.a)].engine < 1);
        CHECK((g_street && g_street->crash == 3) || (g_call && g_call->crash == 3));
    }
}
static int officer(float dx, float dy) { const int o = walker(player().pos.x + dx, player().pos.y + dy); w.ents[o].group = kCopGroup; return o; }
static void testBadge() {  // what the uniform means to the officers, the gates and the cars around
    start();
    signOn();
    M.open = false;
    CHECK(!w.record);
    player().pos = vec(-1290, -1424, 4.5f);
    const int near_ = officer(3, 0), angry = officer(5, 0), far_ = officer(70, 0), passer = walker(player().pos.x - 4, player().pos.y);
    w.ents[angry].task = Do::Combat;
    w.record = true, w.stars = 2;
    run(1.5);
    CHECK(w.ents[near_].deaf && w.ents[angry].deaf && !w.ents[far_].deaf && !w.ents[passer].deaf);
    CHECK(w.ents[angry].task == Do::Nothing && !w.record && w.stars == 0);
    player().pos.x -= 200;  // gone: they're the game's again
    run(1.5);
    CHECK(!w.ents[near_].deaf && g_calmed.empty());
    player().pos.x += 200;
    run(1.5);
    CHECK(w.ents[near_].deaf);
    S.protect = false;
    run(1.5);
    CHECK(!w.ents[near_].deaf);
    S.protect = true;
    run(1.5);
    CHECK(w.ents[near_].deaf);
    g_unload();
    CHECK(!w.ents[near_].deaf && !w.ents[angry].deaf);

    // gates: on foot from close by, by car from further off, shut and locked again behind the player
    start();
    signOn();
    M.open = false;
    const auto door = [](int i) -> World::Door& { return w.doors[kGates[i].id]; };
    player().pos = vec(kGates[0].x + 20, kGates[0].y, kGates[0].z);
    run(1);
    CHECK(door(0).locked && door(0).ratio == 0);
    door(1).deaf = 2;  // the first orders are lost on one of them
    player().pos.x -= 15;
    run(8);
    CHECK(!door(0).locked && door(0).ratio > 0.97f && door(0).held && door(1).ratio > 0.97f && door(1).held);  // both wings
    run(20);
    CHECK(door(0).ratio > 0.97f && door(1).ratio > 0.97f);
    CHECK(door(4).locked);
    player().pos.x += 60;
    run(4);
    CHECK(door(0).locked && door(0).ratio == 0 && !door(0).held && door(1).locked);
    toDesk();
    CHECK(takeOne());
    Ent& car = w.ents[player().in];
    const auto facing = [&](float dx, float dy) { car.pos = vec(kGates[25].x + dx, kGates[25].y + dy, kGates[25].z), car.heading = std::atan2(-(-dx), -dy); };
    facing(30, 0);
    car.heading += kPi;  // driving away from it
    car.speed = 20;
    run(0.6);
    CHECK(door(25).ratio == 0);
    facing(30, 0);
    run(3.6);
    CHECK(door(25).ratio > 0.97f && door(26).ratio > 0.97f);
    S.access = false;
    run(3.6);
    CHECK(door(25).ratio == 0 && door(25).locked);
    S.access = true;
    run(3.6);
    CHECK(door(25).ratio > 0.97f);
    g_unload();
    CHECK(door(25).to == 0 && door(25).locked && door(26).locked);
    start();  // one that was driven through is left alone; one that wasn't locked stays so
    signOn();
    M.open = false;
    door(0).broken = true, door(1).locked = false;
    player().pos = vec(kGates[0].x + 3, kGates[0].y, kGates[0].z);
    run(4);
    CHECK(door(0).ratio == 0 && door(1).ratio > 0.97f);
    player().pos.x += 80;
    run(6);
    CHECK(door(0).locked && !door(1).locked && door(1).ratio == 0);

    // cars: a parked police car is unlocked, others aren't, and on duty it becomes the patrol car
    const auto parked = [](float dx, bool police) { Ent c; c.type = 2, c.model = 5, c.pos = player().pos, c.pos.x += dx, c.lock = 7, c.police = police; w.ents[w.next] = c; return w.next++; };
    const int cop = parked(4, true), other = parked(-4, false);
    run(1);
    CHECK(w.ents[cop].lock == 1 && w.ents[other].lock == 7);
    player().in = cop, player().seat = -1;
    run(5);
    CHECK(int(g_myCar.a) == cop && w.ents[cop].mission && w.ents[cop].started);
    leave();
    player().in = other, player().seat = -1;
    run(5);
    CHECK(int(g_myCar.a) == cop && !w.ents[other].started);

    // the game was left in uniform: at its next start it's still known as one, and so are their own clothes
    for (int go = 0; go < 3; ++go) {
        start();
        player().outfit = 7;
        if (go == 2) signOn(), run(3), M.open = false;
        else post([] { wearUniform(); }), run(3);
        const uint32_t uniform = player().outfit;
        CHECK(leadNow().worn && uniform != 7);
        if (go == 1) player().outfit = 7;  // they changed at home
        start(true, true);
        run(2.5);
        CHECK(leadNow().worn == (go != 1) && player().outfit == (go == 1 ? 7 : uniform));
        if (go != 1) post(ownClothes), run(2);
        CHECK(player().outfit == 7 && !leadNow().worn);
        player().outfit = uniform;
        start(true, true);
        run(2.5);
        CHECK(leadNow().worn);  // an older save, from before they changed back
        post(ownClothes), run(2);
        CHECK(player().outfit == 7 && !leadNow().worn);
    }
    // the game shows somebody before the save is there; and another save can be loaded later
    start();
    player().outfit = 7;
    post([] { wearUniform(); }), run(3);
    const uint32_t kept_ = player().outfit;
    player().outfit = 20;
    start(true, true);
    run(4);
    CHECK(!leadNow().worn);
    player().outfit = kept_, player().pos.x += 3000;
    run(5);
    CHECK(leadNow().worn);
    player().outfit = 20, player().pos.x -= 3000;
    run(5);
    CHECK(!leadNow().worn && !leadNow().own);
    player().outfit = kept_, player().pos.x += 3000;
    run(5);
    CHECK(leadNow().worn);
    post(ownClothes), run(2);
    CHECK(player().outfit == 7 && !leadNow().worn);
    // two uniforms in a row, then a save from the first one
    start();
    player().outfit = 7;
    S.uniform = 0;
    post([] { wearUniform(); }), run(3);
    const uint32_t one = player().outfit;
    S.uniform = 1;
    post([] { wearUniform(0, true); }), run(3);
    const uint32_t second = player().outfit;
    CHECK(one != 7 && second != 7 && one != second && keptClothes(sexOf(me())).size() == 2);
    player().outfit = one;
    start(true, true);
    run(2.5);
    CHECK(leadNow().worn);
    post([] { wearUniform(0, true); }), run(3);  // and on again from there: their own clothes stay known
    for (const Kept& k : keptClothes(sexOf(me()))) CHECK(!sameUniform(k.mine, k.worn));
    post(ownClothes), run(2);
    CHECK(player().outfit == 7 && !leadNow().worn);
    // without a shift: the uniform alone is enough, unless the police are after them
    start();
    toDesk();
    press(VK_F6);
    select("Uniform");
    select("Put uniform on");
    run(3);
    CHECK(!g_duty && leadNow().worn && player().outfit != 7);
    M.open = false;
    const int o = officer(4, 0);
    player().pos = vec(kGates[25].x + 3, kGates[25].y, kGates[25].z);
    w.ents[o].pos = player().pos;
    run(4);
    CHECK(w.ents[o].deaf && door(25).ratio > 0.97f);
    w.stars = 2;
    run(4);
    CHECK(!w.ents[o].deaf && door(25).ratio == 0 && w.stars == 2);
    w.stars = 0;
    run(1);
    CHECK(w.ents[o].deaf);
    openAt(Page::Uniform);
    run(0.2);
    select("Wear your own clothes");
    run(3);
    CHECK(!leadNow().worn && player().outfit == 7 && !w.ents[o].deaf && door(25).locked);
    // signing on somewhere else changes to that department's
    openAt(Page::Uniform);
    select("Put uniform on");
    run(3);
    const uint32_t first = player().outfit;
    toDesk(0);
    M.open = false;
    run(0.3);
    press('E');
    select("Start shift");
    run(3);
    CHECK(g_duty && player().outfit == uint32_t(kCrews[kStations[0].crew].model[0]) && player().outfit != first);
}
static void testLines() {  // every line can be found by the name the code uses
    start();
    for (const Store& s : kStores) CHECK(findLine(std::string("d_call_") + s.voice));
    for (const char* k : {"on", "off", "ack", "scene", "run", "shots", "cuffed", "booked", "van", "down", "lost", "late", "cancel", "gun", "brawl", "odd", "wanted", "rowdy", "stolen", "reckless", "help", "hurt", "shoplift", "carbreak", "chase", "bail", "stop", "clear", "handled", "backup", "medics", "tow", "loaded", "nograce", "lostcar", "saved", "dispute", "hunt", "alarm", "sighting", "air", "airspot", "airfuel", "block", "spiked", "officerdown", "crew", "armed", "hostage", "s_mug", "s_brawl", "s_snatch", "s_thief", "s_racer", "s_hurt", "swat", "breach", "k9", "scent", "dogspot", "shotscar", "freed"}) CHECK(findLine(std::string("d_") + k));
    for (const Station& s : kStations) CHECK(s.crew >= 0 && s.crew < kCrewCount);
}
static void testTaps() {  // on the pad a call takes two quick taps, everything else one
    start();
    toDesk(0);
    press(VK_GAMEPAD_DPAD_RIGHT);
    CHECK(M.open);
    M.open = false;
    signOn(0);
    run(3);
    M.open = false;
    offer(0);
    CHECK(g_call && g_prompt.act == Act::Accept);
    const auto waiting = [] { return g_call && g_call->phase == Phase::Offer; };
    press(VK_GAMEPAD_DPAD_RIGHT);
    CHECK(waiting() && actKey() == "D-pad right twice");
    run(1);
    press(VK_GAMEPAD_DPAD_RIGHT);  // too late to be the second
    CHECK(waiting());
    run(1);
    keyDown(VK_GAMEPAD_DPAD_RIGHT), keyUp(VK_GAMEPAD_DPAD_RIGHT), keyDown(VK_GAMEPAD_DPAD_RIGHT), keyUp(VK_GAMEPAD_DPAD_RIGHT);  // one press, read twice
    run(0.7);
    CHECK(waiting());
    press(VK_GAMEPAD_DPAD_RIGHT);
    run(0.2);
    press(VK_GAMEPAD_DPAD_RIGHT);
    CHECK(g_call && g_call->phase == Phase::Driving);
    post([] { endCall(End::Cancelled); });
    run(1);
    offer(0);
    CHECK(waiting());
    press('E');  // the keyboard: once
    CHECK(g_call && g_call->phase == Phase::Driving);
}
static void testRoom() {  // full weapon slots, and a police record that won't go away
    for (const uint32_t hook : {24u << 8, 38u << 8 | 1}) {
        start();
        w.hook = hook;
        toDesk(0);
        w.noRoom = {kGuns[0].key, kGuns[1].key};
        signOn(0);
        run(3);
        const auto told = [] { for (const auto& n : g_toasts) if (n.title == "Locker") return n.body; return std::string(); };
        CHECK(told() == "The game held back the Klose K17 and Coil Shocker. You can carry two handguns and two long guns: if you're full, drop one and pick Take gear.");
        CHECK(ent(me())->weapons.count(kGuns[2].key) && !ent(me())->weapons.count(kGuns[0].key));
        g_toasts.clear();
        post([] { equip(false, true); });  // the car is serviced: not told again
        run(2);
        CHECK(told().empty());
        w.noRoom.clear();
        post([] { equip(true); });
        run(2);
        CHECK(told() == "Geared up. Ammo and health are full.");
        CHECK(ent(me())->weapons.count(kGuns[0].key) && ent(me())->weapons.count(kGuns[1].key));
    }
    start();
    signOn();
    M.open = false;
    run(2);
    w.wipes = 0, w.record = w.recordStays = true;
    run(60);
    CHECK(w.wipes >= 5 && w.wipes <= 10);
    w.record = w.recordStays = false;
    run(1);
    w.wipes = 0, w.record = true;  // a new one that does go away is gone at once
    run(1.1);
    CHECK(w.wipes == 1 && !w.record);
}
static void testPlaces() {  // calls stay near, also where there are few shops
    start();
    for (const Station& s : kStations) {
        const Vector3 at = vec(s.x, s.y, s.z);
        g_recent.clear();
        const Store* before = nullptr;
        for (int i = 0; i < 60; ++i) {
            const Store* p = i % 2 ? chooseStore(at) : farStore(at, 300);
            CHECK(p && p != before);
            if (!p) break;
            const float d = dist2(p->x, p->y, at.x, at.y);
            int closer = 0;
            for (const Store& o : kStores) closer += dist2(o.x, o.y, at.x, at.y) < d;
            CHECK(d <= 3520 || closer <= 10);
            if (i % 2) g_recent.push_back(p);  // as offerCall does; farStore does it itself
            if (g_recent.size() > 8) g_recent.pop_front();
            before = p;
        }
    }
}
static void testRandom(int runs, int first) {
    const int keys[] = {VK_F6, 'E', VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_GAMEPAD_A, VK_GAMEPAD_DPAD_RIGHT};
    for (int r = first; r < first + runs; ++r) {
        start();
        S.street = true;
        std::mt19937 dice{unsigned(r)};
        rng().seed(unsigned(r));
        const auto n = [&](int k) { return int(dice() % unsigned(k)); };
        const int before = g_failures;
        for (int i = 0; i < 700; ++i) {
            switch (n(16)) {
            case 14: {
                void (*const jobs[])() = {openCase, openCase, dropCase, lookAtClue, hearWitness, towStuck, tryEngine, routeToScene, stockWarrants, orderOutAimed};
                const int j = n(int(std::size(jobs)) + 3);
                if (j < int(std::size(jobs))) post(jobs[j]);
                else if (j == int(std::size(jobs))) post([i = n(kBoard + 1)] { serveWarrant(i); });
                else if (j == int(std::size(jobs)) + 1) post([i = n(5)] { bringIn(i); });
                else post([i = n(kStationCount)] { beginTransfer(i); });
                break;
            }
            case 15: {  // to the crime scene, by car or on foot, or away from it
                if (!g_case.open || player().frozen) break;
                Vector3& at = player().in ? w.ents[player().in].pos : player().pos;
                if (!n(5)) at.x += 500;
                else if (!g_case.built || player().in) at = vec(g_case.where->x + 18, g_case.where->y, 5);
                else if (!g_case.clues.empty() && n(4)) at = g_case.clues[size_t(n(int(g_case.clues.size())))].at, at.x += 0.8f, at.z += 1;
                else if (exists(g_case.witness)) at = posOf(g_case.witness), at.x += 1.3f;
                break;
            }
            case 0: toDesk(n(kStationCount)); break;
            case 1: if (g_call && exists(g_call->ped)) player().in = 0, player().pos = suspect().pos, player().pos.x += 1.2f; break;
            case 2: if (exists(g_myCar) && !player().frozen) player().in = int(g_myCar.a), player().seat = -1; break;
            case 3: if (g_street && player().in && n(2)) { w.ents[player().in].pos = vec(posOf(g_street->ped).x + 9, posOf(g_street->ped).y - 6, 5); break; } if (g_call && !g_call->extras.empty() && n(2)) { Extra& e = g_call->extras[0]; if (exists(e.ped)) { player().in = 0, player().pos = posOf(e.ped), player().pos.x += 1.1f; if (!n(6)) w.ents[entityOf(e.ped)].dead = true; } break; } if (player().in && g_call && !exists(g_call->ped) && g_call->store) w.ents[player().in].pos = vec(g_call->store->x + 20, g_call->store->y, 5); else if (player().in && g_call && exists(g_call->ped)) w.ents[player().in].pos = vec(posOf(g_call->ped).x + 9, posOf(g_call->ped).y, 5); else if (player().in) traffic(player().pos.x, player().pos.y + 12, 8), w.ents[player().in].siren = n(2); break;
            case 4: if (player().in) { const Station& s = kStations[n(kStationCount)]; w.ents[player().in].pos = vec(s.cx, s.cy, s.cz); } break;
            case 5: if (player().in && !n(3)) leave(); else if (!player().in) walker(player().pos.x - std::sin(player().heading) * 2, player().pos.y + std::cos(player().heading) * 2); break;
            case 6: w.aiming = !n(3); if (g_call && exists(g_call->ped) && !n(8)) suspect().dead = true; break;
            case 7: w.pedSpawnFails = !n(6), w.vehSpawnFails = !n(6), w.animLoads = n(5) != 0, w.occupied = !n(4), w.camWorks = n(5) != 0, w.warpWorks = n(6) != 0, w.enterWorks = n(3) != 0, w.carsDrive = n(5) != 0, w.roads = n(6) != 0; break;
            case 8: if (!n(4) && exists(g_myCar) && player().in != int(g_myCar.a)) { for (auto& [id, o] : w.ents) if (o.in == int(g_myCar.a)) o.in = 0; w.ents.erase(int(g_myCar.a)); } break;
            case 9: if (!n(12)) { w.ents[1].female = !w.ents[1].female; } break;
            case 10: { void (*const jobs[])() = {requestBackup, requestMedics, requestImpound, requestTransport, letGo, giveTicket, arrestThem, askId, orderOut, searchCar, patDown, runName, requestAir, requestBlock, callPartner, hearStory, lookOver, sendPartnerHome, requestSwat, requestDog, askSniff, orderOutAimed, askRelease, orderDrop, sendSwatIn, [] { sayWords(1); }, [] { if (!g_street) beginStreet(randomInt(kStreetCount)); }}; if (g_duty) post(jobs[n(27)]); break; }
            default: press(keys[n(int(std::size(keys)))]);
            }
            run(0.05 + n(20) * 0.08);
            checkOnScreen();
            if (!G.open && !G.busy && g_work.empty() && g_fade == 0 && player().frozen) { run(8); CHECK(!player().frozen || G.open || g_fade > 0 || g_call); }
            if (g_failures > before) { printf("  random shift %d, step %d\n", r, i); return; }
        }
        // it all ends well: a screen left black or a player left frozen would spoil a game
        w.pedSpawnFails = w.vehSpawnFails = w.occupied = w.aiming = false, w.animLoads = w.camWorks = w.warpWorks = w.enterWorks = w.carsDrive = w.roads = true;
        M.open = false;
        if (G.open) G.leave = true;
        run(15);
        CHECK(!G.open && g_fade == 0 && !player().frozen && !w.scriptCam);
        g_unload();
        CHECK(w.markers.empty() && !w.policeIgnore);
        for (const auto& [id, o] : w.ents) CHECK(o.model != kEvidenceSign && o.model != kCone);
        if (g_failures > before) { printf("  random shift %d, at its end\n", r); return; }
    }
}

static const char* g_only = nullptr;
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    g_mainFiber = ConvertThreadToFiber(nullptr);
    for (int i = 1; i < argc; ++i) if (!strcmp(argv[i], "--shots")) g_shots = true;
    for (int i = 1; i + 1 < argc; ++i) {
        if (!strcmp(argv[i], "--seed")) g_seed = unsigned(atoi(argv[i + 1]));
        if (!strcmp(argv[i], "--only")) g_only = argv[i + 1];
    }
    if (argc > 3 && strcmp(argv[1], "--random") == 0) {
        g_test = "random";
        testRandom(atoi(argv[2]), atoi(argv[3]));
        printf("random %s from %s: %s\n", argv[2], argv[3], g_failures ? "FAILED" : "ok");
        return g_failures != 0;
    }
    const struct { const char* name; void (*f)(); } tests[] = {{"badge", testBadge}, {"work", testWork}, {"chatter", testChatter}, {"peace", testPeace}, {"lines", testLines}, {"taps", testTaps}, {"room", testRoom}, {"places", testPlaces}, {"air", testAir}, {"block", testBlock}, {"partner", testPartner}, {"detective", testDetective}, {"crew", testCrew}, {"hostage", testHostage}, {"street", testStreet}, {"dog", testDog}, {"lake", testLake}, {"stop2", testStop2}, {"menu", testMenu}, {"size", testSize}, {"station", testStation}, {"garage", testGarage}, {"arrest", testArrest}, {"chase", testChase}, {"fight", testFight}, {"trouble", testTrouble}, {"transport", testTransport}, {"kinds", testKinds}, {"stops", testStops}, {"units", testUnits}};
    for (const auto& t : tests) {
        g_test = t.name;
        const int before = g_failures;
        if (g_only && strcmp(g_only, t.name)) continue;
        t.f();
        printf("%-8s %s\n", t.name, g_failures > before ? "FAILED" : "ok");
        if (g_failures > before) for (size_t i = g_log.size() > 40 ? g_log.size() - 40 : 0; i < g_log.size(); ++i) printf("      %s\n", g_log[i].c_str());
    }
    printf("natives without an answer:");
    for (const std::string& s : g_unused) printf(" %s", s.c_str());
    printf("\n%d failures\n", g_failures);
    return g_failures != 0;
}
