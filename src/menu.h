// The menu, the garage panel and the HUD. Included once, inside the plugin's namespace; menu fiber only.

enum class Kind { Action, Toggle, Choice, Link, Info };
enum class Page { Main, Station, Locker, Uniform, Career, Settings, Person, Backup, Computer, Calls, Standoff, Work, Case, Suspect, Warrants, Goals };
constexpr int kPageCount = 16;
struct Item {
    Kind kind = Kind::Info;
    std::string label, value, desc;
    bool on = false, enabled = true;
    std::function<void(int)> use;  // 0 select, -1 left, 1 right
};
struct Menu {
    bool open = false;
    std::vector<std::pair<Page, int>> stack{{Page::Main, 0}};
    float shown = 0;  // 0 to 1, the opening slide
    float sel = 0;    // where the highlight is drawn, in rows
    int top = 0;
} M;
std::vector<int> g_keys;  // presses since the last frame
bool g_held[256];
double g_repeatAt = 0;
int g_repeatKey = 0;
int g_atStation = -1;     // the station whose desk the player stands at

bool usingPad() { return getPadKind() != 0 && g_repeatKey >= VK_GAMEPAD_A; }
bool personPageOpen() { return M.open && M.stack.back().first == Page::Person; }
void go(Page p) { M.stack.push_back({p, 0}), M.top = 0, M.sel = 0; }
void openAt(Page p) { M.stack = {{p, 0}}, M.top = 0, M.sel = 0, M.open = true; }
int cycle(int v, int step, int n) { return (v + (step < 0 ? n - 1 : 1)) % n; }

void setDuty(bool on, int station) {  // job fiber; waits
    if (on == g_duty) return;
    g_duty = on;
    if (on) {
        g_shiftPed = me();
        g_shift = C;
        g_lookups.clear();
        newGoals();
        stockWarrants();
        g_shiftSex = g_shiftPed.valid() ? sexOf(g_shiftPed) : 0;
        const bool moved = g_stationCrew != kStations[station].crew;  // already in the uniform of another department
        g_stationCrew = kStations[station].crew;
        if (S.protect) protect(true), wipeHeat(true);
        sound(L"done");
        banner("On duty", kStations[station].name, kRanks[rankIndex()].name, Tone::Good);
        radio("on");
        if (S.autoUniform) wearUniform(0, S.uniform < 0 && moved);
        if (S.autoGuns) equip(false);
        if (S.partner) callPartner();
        if (S.autoCall) g_nextCall = g_clock + 45;  // sooner once a car is taken
    } else {
        if (g_call) endCall(End::Quiet);
        g_nextCall = -1;
        protect(false);
        radio("off");
        const Career d = {C.calls - g_shift.calls, C.arrests - g_shift.arrests, 0, 0, C.stops - g_shift.stops, C.tickets - g_shift.tickets, 0, 0, C.earned - g_shift.earned};
        const auto count = [](int n, const char* one, const char* many) { return fmt("%d %s", n, n == 1 ? one : many); };
        banner("Shift report", count(d.calls, "call", "calls") + ", " + count(d.stops, "stop", "stops") + ", " + count(d.tickets, "ticket", "tickets") + ", " + count(d.arrests, "arrest", "arrests"), money(d.earned) + " earned", Tone::Info);
        ownClothes();
    }
}
// The player became the other lead: the shift was the first one's. Their clothes are still known for when they're back.
void endShiftOfOther() {
    if (g_call) endCall(End::Quiet);
    g_duty = false, g_nextCall = -1;
    partnerGone();
    g_work.clear();
    protect(false);
    if (exists(g_shiftPed)) PLAYER::SET_POLICE_IGNORE_PLAYER(g_shiftPed, FALSE);
    say("Off duty", "You switched character. Sign on again to work as them.");
}

Item action(std::string label, std::string desc, std::function<void()> f, std::string value = "", bool enabled = true) {
    return {Kind::Action, std::move(label), std::move(value), std::move(desc), false, enabled, [f](int) { sound(L"ok", 0.7f); f(); }};
}
Item link(std::string label, std::string desc, Page to, std::string value = "", bool enabled = true) {
    return {Kind::Link, std::move(label), std::move(value), std::move(desc), false, enabled, [to](int) { sound(L"ok", 0.7f); go(to); }};
}
Item toggle(std::string label, std::string desc, bool* v, std::function<void()> then = nullptr) {
    return {Kind::Toggle, std::move(label), "", std::move(desc), *v, true, [v, then](int) {
        *v = !*v;
        saveSettings();
        sound(L"tick");
        if (then) then();
    }};
}
Item choice(std::string label, std::string value, std::string desc, int* v, int n, std::function<void()> then = nullptr) {
    return {Kind::Choice, std::move(label), std::move(value), std::move(desc), false, true, [v, n, then](int s) {
        *v = cycle(*v, s, n);
        saveSettings();
        sound(L"tick");
        if (then) then();
    }};
}
Item info(std::string label, std::string value, std::string desc = "") { return {Kind::Info, std::move(label), std::move(value), std::move(desc), false, true, nullptr}; }

std::string lockText(int rank) { return std::string("Unlocks at ") + kRanks[rank].name; }

std::vector<Item> buildPage(Page page) {
    std::vector<Item> l;
    const int at = g_atStation;
    switch (page) {
    case Page::Main: {
        float d;
        const Station& near_ = kStations[stationNear(posOf(me()), &d)];
        const std::string where = distText(d);
        if (g_duty) {
            const auto close = [](auto f) { return [f] { M.open = false; post(f); }; };
            if (!g_call) {
                l.push_back(action("Request a call", "Ask dispatch for the next job.", close(offerAny)));
                l.push_back(link("Choose a call", "Pick what kind of job you want.", Page::Calls));
                if (g_case.open) l.push_back(link("Case file", std::string(kCrimes[g_case.crime].name) + ", case " + g_case.number + ".", Page::Case, sceneDone() ? "Name a suspect" : g_case.seen ? fmt("%d of %d clues", cluesFound(), int(g_case.clues.size())) : "Go to the scene"));
            } else if (g_call->phase == Phase::Offer) {
                l.push_back(action("Accept call", std::string(g_call->kind->title) + ", " + g_call->store->name + ".", close(acceptCall)));
                l.push_back(action("Decline call", "Dispatch sends another unit.", [] { post([] { if (g_call && g_call->phase == Phase::Offer) endCall(End::Cancelled); }); }));
            } else {
                const Phase ph = g_call->phase;
                if (ph == Phase::Talking) l.push_back(link("Talk to them", "ID, questions, tests, tickets and arrest.", Page::Person));
                if (ph == Phase::Standoff) l.push_back(link("Talk them down", "Calm them, win their trust, get the hostage out.", Page::Standoff));
                if (ph == Phase::Custody || ph == Phase::Seated) { if (g_call->dest < 0) l.push_back(action("Request transport", "A unit drives here and takes them in. You get 70% of the pay.", close(requestTransport))); }
                if (byDispatch() && ((ph == Phase::Driving && !g_call->witnessed) || ph == Phase::Seated)) {
                    l.push_back(action("Set route again", "Puts the route for this call back on the map.", [] {
                        if (!g_call || !g_call->store) return;
                        if (g_call->phase == Phase::Driving) setWaypoint(g_call->hasSpot ? g_call->road.x : g_call->store->x, g_call->hasSpot ? g_call->road.y : g_call->store->y, g_call->hasSpot ? g_call->road.z : posOf(me()).z);
                        else if (g_call->phase == Phase::Seated) routeToBooking();
                    }));
                }
            }
            l.push_back(link("Assignments", "Detective cases, warrants, prisoner transfers and the goals of your shift.", Page::Work, g_goals.empty() ? "" : fmt("%d of %d goals", goalsDone(), int(g_goals.size()))));
            l.push_back(link("Call for backup", "Patrols, the helicopter, a roadblock, an ambulance and more.", Page::Backup));
            l.push_back(action(partnerWith() ? "Send your partner home" : "Ride with a partner", partnerWith() ? g_partner.name + " goes back to the station." : "An officer rides along and helps in chases, fights and stops.", close([] { if (partnerWith()) sendPartnerHome(); else callPartner(); }), partnerWith() ? g_partner.name : ""));
            l.push_back(link("Police computer", "Everyone and everything you looked up this shift.", Page::Computer, g_lookups.empty() ? "" : std::to_string(g_lookups.size())));
        }
        l.push_back(action(g_duty ? "Route to nearest station" : "Go to a station", g_duty ? "For the garage, the locker, or to book a suspect." : "Sign on at any police station. Follow the route and look for the blue ring by the door.",
                           [] { M.open = false; routeToStation(); }, std::string(near_.name) + ", " + where));
        l.push_back(link("Uniform", g_duty ? "Which department and officer you look like." : "Wear it any time, on duty or not.", Page::Uniform, leadNow().worn ? "On" : ""));
        l.push_back(link("Career", "Your rank and record.", Page::Career, kRanks[rankIndex()].name));
        l.push_back(link("Settings", "Calls, sound, uniform and display.", Page::Settings));
        if (g_duty && g_call && g_call->phase != Phase::Offer && g_call->phase != Phase::Handover) {  // down here, where nothing else moves into its place
            if (byDispatch()) {
                static double asked = -10;  // with somebody in handcuffs it takes a second press
                const bool held = g_call->phase >= Phase::Custody || heldOnes(*g_call) > 0, again = held && g_clock - asked < 5 && asked <= g_clock;
                l.push_back(action(again ? "Press again to cancel" : "Cancel call", held ? "Whoever you arrested goes free. No pay." : "Hands the call to another unit. No pay.", [held, again] {
                    if (held && !again) { asked = g_clock; return; }
                    asked = -10, M.open = false;
                    post([] { endCall(End::Cancelled); });
                }));
            } else {
                l.push_back(action("Drop this stop", "They go free. No pay.", [] { M.open = false; post([] { if (g_call && exists(g_call->ped) && g_call->phase <= Phase::Talking) sendOff(End::Released); else endCall(End::Quiet); }); }));
            }
        }
        if (g_duty) l.push_back(action("End shift", "Sign off here and change back into your own clothes. You keep all weapons.", [] { M.open = false; post([] { setDuty(false, 0); }); }));
        break;
    }
    case Page::Station: {
        const int st = at >= 0 ? at : stationNear(posOf(me()));
        if (!g_duty) {
            l.push_back(action("Start shift", "Puts you in uniform and hands you your gear.", [st] { post([st] { setDuty(true, st); }); }));
        } else {
            const std::string car = kCars[S.car].name;
            l.push_back(action("Garage", "Pick a patrol car. One press puts you behind the wheel.", [st] { M.open = false; post([st] { openGarage(st); }); }, exists(g_myCar) ? car : ""));
            l.push_back(link("Locker", "Choose your weapons and refill ammo and health.", Page::Locker));
            l.push_back(link("Assignments", "Detective cases, warrants, prisoner transfers and the goals of your shift.", Page::Work));
        }
        l.push_back(link("Uniform", "Which department and officer you look like.", Page::Uniform, S.uniform < 0 ? "Station's own" : kCrews[S.uniform].name));
        if (g_duty) l.push_back(action("End shift", "Sign off and change back into your own clothes. You keep all weapons.", [] { M.open = false; post([] { setDuty(false, 0); }); }));
        break;
    }
    case Page::Locker:
        l.push_back(action("Take gear", "Hands you everything switched on below, with full ammo and health.", [] { post([] { equip(true); }); }));
        for (int i = 0; i < kGunCount; ++i) {
            const Gun& g = kGuns[i];
            if (!unlocked(g.rank)) {
                l.push_back({Kind::Info, g.name, lockText(g.rank), std::string(g.kind) + ".", false, false, nullptr});
                continue;
            }
            l.push_back({Kind::Toggle, g.name, "", std::string(g.kind) + ". Your own weapons are never taken away.", (S.guns >> i & 1) != 0, true, [i](int) {
                S.guns ^= 1 << i;
                saveSettings();
                sound(L"tick");
            }});
        }
        break;
    case Page::Uniform: {
        const Ped p = me();
        const int sex = p.valid() ? sexOf(p) : 0;
        const bool worn = leadNow().worn;
        const auto rewear = [] { if (leadNow().worn) post([] { wearUniform(0, true); }); };
        l.push_back(action(worn ? "Wear your own clothes" : "Put uniform on",
                           worn ? (g_duty ? "You stay on duty in your own clothes." : "Back into what you wore before.")
                                : g_duty ? "Your own clothes are kept and come back when the shift ends." : "No shift needed. Officers leave you alone while you wear it.",
                           [worn] { post([worn] {
                               if (worn) { ownClothes(); return; }
                               if (!g_duty) g_stationCrew = kStations[stationNear(posOf(me()))].crew;
                               wearUniform();
                           }); }));
        l.push_back({Kind::Choice, "Department", S.uniform < 0 ? "Station's own" : kCrews[S.uniform].name, "Station's own follows the station you sign on at.", false, true, [rewear, sex](int s) {
            S.uniform = cycle(S.uniform + 1, s, kCrewCount + 1) - 1;
            S.look[sex] = 0;
            saveSettings();
            sound(L"tick");
            rewear();
        }});
        const int n = int(looksOf(sex).size());
        if (n > 1) l.push_back({Kind::Choice, "Style", fmt("%d of %d", lookNow(sex) + 1, n), "What officers here wear: hats, glasses, sleeves.", false, true, [sex, n](int s) {
            sound(L"tick");
            if (leadNow().worn) { post([s] { wearUniform(s, true); }); return; }
            S.look[sex] = cycle(lookNow(sex), s, n);
            saveSettings();
        }});
        l.push_back(toggle("Change when signing on", "Off: you start your shift in your own clothes.", &S.autoUniform));
        break;
    }
    case Page::Career: {
        const int r = rankIndex();
        l.push_back(info("Rank", kRanks[r].name));
        l.push_back(info("Next rank", r + 1 < kRankCount ? fmt("%s in %d calls", kRanks[r + 1].name, kRanks[r + 1].calls - C.calls) : "Top rank reached"));
        l.push_back(info("Calls closed", std::to_string(C.calls)));
        l.push_back(info("Arrests", std::to_string(C.arrests)));
        l.push_back(info("Cases solved", std::to_string(C.solved)));
        l.push_back(info("Warrants served", std::to_string(C.served)));
        l.push_back(info("Prisoners delivered", std::to_string(C.delivered)));
        l.push_back(info("Suspects down", std::to_string(C.down)));
        l.push_back(info("Got away", std::to_string(C.lost)));
        l.push_back(info("Stops", std::to_string(C.stops)));
        l.push_back(info("Tickets and warnings", fmt("%d and %d", C.tickets, C.warnings)));
        l.push_back(info("Complaints", std::to_string(C.complaints), "One for every arrest without a reason."));
        l.push_back(info("Earned", money(C.earned)));
        break;
    }
    default: break;
    case Page::Settings:
        l.push_back(toggle("Automatic calls", "Dispatch calls you while you're on duty. Off: request them yourself.", &S.autoCall, [] { if (!S.autoCall) g_nextCall = -1; else if (g_duty && !g_call) g_nextCall = g_clock + 20; }));
        l.push_back(choice("Call distance", kRanges[S.distance].name, "How far away the calls are.", &S.distance, int(std::size(kRanges))));
        l.push_back(choice("Pay", fmt("%gx", double(kPayMults[S.pay])), "Multiplies what you earn.", &S.pay, int(std::size(kPayMults))));
        l.push_back(choice("Radio volume", kVolumeNames[S.radio], "How loud dispatch is.", &S.radio, int(std::size(kVolumes)), [] { if (!g_radio.now) push("d_ack"); }));
        l.push_back(choice("Radio chatter", kVolumes[S.radio] > 0 ? kChatterNames[S.chatter] : "Radio is off", "Other officers talking on the radio, in the background.", &S.chatter, int(std::size(kChatter)), sampleChatter));
        l.back().enabled = kVolumes[S.radio] > 0;
        l.push_back(choice("Menu sounds", kVolumeNames[S.sound], "Clicks and alerts.", &S.sound, int(std::size(kVolumes))));
        l.push_back(toggle("Subtitles", "Shows what's said on the radio and at the scene.", &S.subtitles));
        l.push_back(toggle("Call card", "Shows the current call at the top of the screen.", &S.hud));
        l.push_back(toggle("Stations on the map", "Marks every police station.", &S.blips));
        l.push_back(toggle("Police ignore you", "On duty: no stars and no heat, and officers stay calm around you.", &S.protect, [] { post([] { protect(g_duty && S.protect); }); }));
        l.push_back(toggle("Gates and police cars", "Police gates open for you, and parked police cars are unlocked.", &S.access));
        l.push_back(toggle("Crimes on patrol", "Things happen around you while you drive or walk, without a call.", &S.street));
        l.push_back(toggle("Plate reader", "Your patrol car checks the cars around you and tells you about wanted ones.", &S.reader));
        l.push_back(toggle("Radar", "Shows the speed of the car in front of your patrol car.", &S.radar));
        l.push_back(toggle("Partner at every shift", "An officer rides along from the moment you sign on.", &S.partner));
        l.push_back(toggle("Gear up when signing on", "Hands you your chosen weapons at the start of a shift.", &S.autoGuns));
        l.push_back(toggle("Unlock everything", "All cars and weapons, whatever your rank.", &S.unlocked));
        l.push_back({Kind::Choice, "Menu size", fmt("%d%%", S.size), "Also with - and + while it's open.", false, true, [](int s) {
            if (s == 0 && S.size == kSizeMax) S.size = kSizeMin;
            else sizeStep(s < 0 ? -1 : 1);
            saveSettings();
            sound(L"tick");
        }});
        l.push_back(toggle("Menu on the right", "Moves the menu and the garage panel to the other side.", &S.right));
        break;
    }
    if (page == Page::Calls) {
        for (int i = 0; i < kKindCount; ++i) {
            const CallKind& k = kKinds[i];
            const bool can = unlocked(k.rank);
            l.push_back(action(k.title, can ? "Dispatch sends you one of these." : lockText(k.rank) + ".", [i] { M.open = false; post([i] { offerCall(i); }); }, can ? money(std::llround(float(k.pay) * kPayMults[S.pay])) + "+" : lockText(k.rank), can));
        }
        for (int i = 0; i < kStreetCount; ++i)
            l.push_back(action(kStreetKinds[i].title, "Happens up the road, without a word from dispatch. Keep going until you see it.", [i] { M.open = false; post([i] { askStreet(i); }); }, "On patrol"));
    }
    if (page == Page::Backup) {
        const auto close = [](auto f) { return [f] { M.open = false; post(f); }; };
        const bool held = g_call && (g_call->phase == Phase::Custody || g_call->phase == Phase::Seated);
        l.push_back(action("Patrol unit", "Two officers, lights and siren. They help in a chase or a fight.", close(requestBackup)));
        const bool swat = unlocked(kSwatRank);
        l.push_back(action("SWAT team", !swat ? lockText(kSwatRank) + "." : wantsSwat() ? "Four officers with rifles in an armored truck." : "For armed suspects and hostages.", close(requestSwat), !swat ? lockText(kSwatRank) : swatHere() ? "On scene" : "", swat && wantsSwat()));
        l.push_back(action("K-9 unit", "A dog that tracks people who hide, runs down people who flee, and smells drugs in cars.", close(requestDog), dogHere() ? "On scene" : ""));
        if (wantsBlock() && unitComing(Job::Backup)) l.push_back(action(g_call->ram ? "Stop ramming" : "Let them ram", g_call->ram ? "The units keep their distance again." : "The units in the chase try to spin the car out.", close([] { if (g_call) g_call->ram = !g_call->ram, say("Pursuit", g_call->ram ? "Units may ram the car." : "Units keep their distance.", Tone::Info, 4); for (Unit& u : g_units) u.chasing = false; })));
        l.push_back(action("Air unit", wantsAir() ? "A helicopter that follows your suspect, so they can't get away unseen." : "For when a suspect is on the run or hiding.", close(requestAir), unitComing(Job::Air) ? "Overhead" : "", wantsAir()));
        l.push_back(action("Roadblock", wantsBlock() ? "Two cars and a spike strip across the road ahead of them." : "For when a car is running from you.", close(requestBlock), unitComing(Job::Roadblock) ? "Set up" : "", wantsBlock()));
        l.push_back(action("Prisoner transport", held ? "Takes everyone in handcuffs in. You get 70% of the pay." : "For when you have someone in handcuffs.", close(requestTransport), "", held));
        l.push_back(action("Ambulance", "Medics for someone who is hurt.", close(requestMedics)));
        l.push_back(action("Impound a car", "An officer drives away the car of your last stop, or an empty one beside you.", close(requestImpound)));
    }
    if (page == Page::Standoff) {
        if (!facingOff()) { l.push_back(info("Nobody here", "")); return l; }
        const Call& c = *g_call;
        for (int i = 0; i < kWordCount; ++i) l.push_back(action(kWords[i].label, kWords[i].desc, [i] { post([i] { sayWords(i); }); }, c.words[i] ? "Said" : ""));
        l.push_back(action("Ask them to let the hostage go", "Works once they trust you.", [] { post(askRelease); }));
        l.push_back(action("Order them to drop the gun", "Quick, but it can make things worse.", [] { post(orderDrop); }));
        l.push_back(action("Send SWAT in", swatHere() ? "The calmer they are, the better the chances." : "Call the team first, under Call for backup.", [] { M.open = false; post(sendSwatIn); }, c.breachAt > 0 ? "Going in" : swatHere() ? "Ready" : "", swatHere() && c.breachAt < 0));
        l.push_back(link("Call for backup", "SWAT, patrols, an ambulance and more.", Page::Backup));
    }
    if (page == Page::Work) {
        const bool busy = g_call != nullptr;
        const int st = at >= 0 ? at : stationNear(posOf(me()));
        float d;
        stationNear(posOf(me()), &d);
        l.push_back(link("Shift goals", "Three things to get done this shift, for extra pay.", Page::Goals, g_goals.empty() ? "" : fmt("%d of %d", goalsDone(), int(g_goals.size()))));
        if (g_case.open) l.push_back(link("Case file", std::string(kCrimes[g_case.crime].name) + ", case " + g_case.number + ".", Page::Case, sceneDone() ? "Name a suspect" : fmt("%d of %d clues", cluesFound(), int(g_case.clues.size()))));
        else l.push_back(action("Detective case", "A crime that already happened. Search the scene, work out who did it, and bring them in. Counts as three calls.", [] { M.open = false; post(openCase); }, busy ? "After this call" : "", !busy));
        l.push_back(link("Warrant board", "People with a warrant, and where they were last seen.", Page::Warrants));
        l.push_back(action("Prisoner transfer", d < 60 ? "Drive a prisoner to another station. Their friends may have other plans." : "Ask for one at a station.", [st] { M.open = false; post([st] { beginTransfer(st); }); }, busy ? "After this call" : "", !busy && d < 60));
    }
    if (page == Page::Goals) {
        for (const ShiftGoal& g : g_goals) {
            const Goal& k = kGoals[g.which];
            l.push_back(info(k.name, g.done ? "Done" : fmt("%d of %d", std::clamp(k.have(), 0, k.need), k.need), std::string(k.what) + " Pays " + money(std::llround(float(k.pay) * kPayMults[S.pay])) + "."));
        }
        if (l.empty()) l.push_back(info("No goals", "", "You get three when you start a shift."));
        else l.push_back(info("All of them", goalsDone() == int(g_goals.size()) ? "Done" : "An extra call", "Reach every goal and it counts as one more call toward your next rank."));
    }
    if (page == Page::Warrants) {
        const Vector3 here = posOf(me());
        for (size_t i = 0; i < g_wanted.size(); ++i) {
            const Wanted& k = g_wanted[i];
            l.push_back(action(k.as.name, std::string("Wanted for ") + k.what + ". " + described(*k.look) + ". Last seen near " + k.where->name + "." + (k.armed ? " May be armed." : ""),
                               [i] { M.open = false; post([i] { serveWarrant(int(i)); }); }, distText(dist2(here.x, here.y, k.where->x, k.where->y)), !g_call));
        }
        if (l.empty()) l.push_back(info("Nobody right now", "", "Look again in a moment."));
    }
    if (page == Page::Case) {
        const Case& k = g_case;
        if (!k.open) { l.push_back(info("No open case", "", "Take one under Assignments.")); return l; }
        if (!k.seen) l.push_back(action("Set route to the scene", kCrimes[k.crime].story[k.seed & 1], [] { M.open = false; post(routeToScene); }));
        for (size_t i = 0; i < k.people.size(); ++i) {
            const Suspect& s = k.people[i];
            l.push_back({Kind::Link, s.as.name, s.out ? "Ruled out" : "Suspect", described(*s.look) + ".", false, true, [i](int) { sound(L"ok", 0.7f); g_caseLook = int(i); go(Page::Suspect); }});
        }
        if (k.heard) l.push_back(info("The witness", k.people[size_t(k.culprit)].look->male ? "A man" : "A woman", witnessText()));
        for (const Clue& c : k.clues) {
            const int v = k.people[size_t(k.culprit)].is[c.trait];
            if (c.found) l.push_back(info(kClueNames[c.trait], clueShort(c.trait, v), clueText(c.trait, v)));
        }
        const int left = int(k.clues.size()) - cluesFound() + int(!k.heard);
        if (k.seen && left) l.push_back(action(fmt("%d more at the scene", left), "Go back and look around. Select to set a route.", [] { M.open = false; post(routeToScene); }));
        l.push_back(action("Hand the case over", "Another detective takes it. No pay.", [] { M.stack = {{Page::Main, 0}}; post(dropCase); }));
    }
    if (page == Page::Suspect) {
        const Case& k = g_case;
        if (!k.open || g_caseLook < 0 || g_caseLook >= int(k.people.size())) { l.push_back(info("No open case", "")); return l; }
        const Suspect& s = k.people[size_t(g_caseLook)];
        l.push_back(info("Looks", s.look->male ? "Man" : "Woman", described(*s.look) + "."));
        for (int t = 0; t < kTraits; ++t) l.push_back(info(kTraitNames[t], kTraitValues[t][s.is[t]]));
        l.push_back(info("Alibi", s.sure ? "Confirmed" : "Weak", s.alibi + std::string(".")));
        l.push_back(action(s.out ? "Back on the list" : "Rule them out", "Only a note for yourself.", [i = size_t(g_caseLook)] { if (i < g_case.people.size()) g_case.people[i].out = !g_case.people[i].out, saveCase(); }));
        const bool ready = k.seen && cluesFound() >= 2;
        l.push_back(action("Bring them in", !ready ? "Look around the scene first. You need at least two pieces of evidence." : g_call ? "After this call." : "Go and arrest them. Be sure: the wrong one walks free and complains.",
                           [i = g_caseLook] { M.open = false; post([i] { bringIn(i); }); }, "", ready && !g_call && !s.out));
    }
    if (page == Page::Computer) {
        for (const Lookup& k : g_lookups) l.push_back(info(k.what, k.result, k.detail + "."));
        if (l.empty()) l.push_back(info("Nothing yet", "", "Run a name or a car during a stop and it shows up here."));
    }
    if (page == Page::Person) {
        if (!talking()) { l.push_back(info("Nobody here", "")); return l; }
        const Call& c = *g_call;
        const Person& w = personOf(c.ped);
        const bool in = vehicleOf(c.ped).valid(), car = exists(c.wheels);
        const auto ask1 = [&](const char* label, const char* desc, std::function<void()> f, std::string val = "", bool on = true) { l.push_back(action(label, desc, [f] { post(f); }, std::move(val), on)); };
        if (w.story) {  // two sides of a story
            ask1("What happened?", w.heard ? w.story : "Hear both of them out before you decide.", hearStory, w.heard ? "Heard" : "");
            ask1("Look for injuries", w.looked ? w.marks : "Hands and face often tell who hit whom.", lookOver, w.looked ? "Done" : "");
        }
        if (c.stuck) {
            ask1("Call a tow truck", "An officer takes the car to a garage.", [] { M.open = false; towStuck(); });
            ask1("Look under the hood", "Maybe it's something small.", [] { M.open = false; tryEngine(); }, c.tried ? "Needs a garage" : "", !c.tried);
        }
        ask1("Ask for ID", w.idSeen ? idLine(w).c_str() : "Name, date of birth and license.", askId, w.idSeen ? w.name : "");
        ask1("Run their name", w.idSeen ? "Dispatch checks for warrants." : "You need their ID first.", runName, w.nameRun ? (w.warrant ? "Wanted" : "Clear") : "", w.idSeen);
        if (car) {
            const CarRecord& r = carOf(c.wheels);
            ask1("Run the car", "Owner, registration and insurance.", runCar, r.run ? (r.stolen ? "Stolen" : !r.registered ? "Expired" : !r.insured ? "No insurance" : "Clear") : "");
        }
        for (int q = 0; q < int(std::size(kQuestions)); ++q) ask1(kQuestions[q].ask, "The answer goes in your notebook.", [q] { ask(q); });
        ask1("Breath test", "The limit is 0.08.", breathTest, w.breath ? fmt("%.2f", double(w.alcohol)) : "");
        ask1("Drug swab", "Shows if they took something.", drugTest, w.swab ? (w.high ? "Positive" : "Negative") : "");
        if (in) ask1("Out of the car", "Has them step out and stand by the road.", orderOut);
        ask1("Pat them down", in ? "They have to be out of the car." : "For weapons and drugs.", patDown, w.frisked ? "Done" : "", !in);
        if (car) {
            const CarRecord& r = carOf(c.wheels);
            ask1("Let the dog check the car", dogHere() ? "It shows if there are drugs, and that's a reason to search." : "Call a K-9 unit first.", askSniff, c.sniffAt > 0 ? "Checking" : "", dogHere() && c.sniffAt < 0);
            ask1("Search the car", in ? "They have to be out of the car." : c.refused && !searchable(c) ? "They said no. Find a reason first." : "Needs their OK, or a reason.", searchCar, r.searched ? "Done" : "", !in);
        }
        std::string what;
        const int fine = fineOf(c, &what);
        l.push_back(action("Write a ticket", fine ? what + "." : "There's nothing to write one for yet.", [] { post(giveTicket); }, fine ? money(std::llround(float(fine) * kPayMults[S.pay])) : "", fine > 0));
        l.push_back(action(w.story ? "Send both home" : "Give a warning", w.story ? "Nobody is charged. They go their own ways." : "They can go.", [] { M.open = false; post(giveWarning); }));
        const unsigned cause = c.cause & kArrestable;
        l.push_back(action("Arrest", cause ? "For: " + listCauses(cause, c.kind->crime) + (w.story ? ". Be sure it's the right one." : ".") : "You have no reason yet. Without one they walk free and complain.", [] { M.open = false; post(arrestThem); }));
        l.push_back(action("Let them go", "No ticket, no warning.", [] { M.open = false; post(letGo); }));
        if (vehicleOf(me()).valid() || c.away > 9)  // from the patrol car: only what the radio can do
            for (Item& i : l) if (i.label != "Run the car" && i.label != "Let the dog check the car" && i.label != "Let them go") i.enabled = false, i.desc = "Walk up to them first.";
    }
    return l;
}
std::string pageTitle(Page p) {
    switch (p) {
    case Page::Station: return kStations[g_atStation >= 0 ? g_atStation : stationNear(posOf(me()))].name;
    case Page::Locker: return "Locker";
    case Page::Uniform: return "Uniform";
    case Page::Career: return "Career";
    case Page::Settings: return "Settings";
    case Page::Calls: return "Choose a call";
    case Page::Backup: return "Call for backup";
    case Page::Computer: return "Police computer";
    case Page::Standoff: return "Talk them down";
    case Page::Work: return "Assignments";
    case Page::Goals: return "Shift goals";
    case Page::Warrants: return "Warrant board";
    case Page::Case: return g_case.open ? "Case " + g_case.number : "Case file";
    case Page::Suspect: return g_case.open && g_caseLook < int(g_case.people.size()) ? g_case.people[size_t(g_caseLook)].as.name : "Suspect";
    case Page::Person: return talking() ? (g_call->who.empty() ? (exists(g_call->wheels) ? "Driver" : "Person") : g_call->who) : "Person";
    default: return "Signal 21";
    }
}

// What a key does in the menu: the same for the keyboard and the pad.
enum class Nav { None, Up, Down, Left, Right, Select, Back };
Nav navOf(int key) {
    switch (key) {
    case VK_UP: case VK_GAMEPAD_DPAD_UP: return Nav::Up;
    case VK_DOWN: case VK_GAMEPAD_DPAD_DOWN: return Nav::Down;
    case VK_LEFT: case VK_GAMEPAD_DPAD_LEFT: return Nav::Left;
    case VK_RIGHT: case VK_GAMEPAD_DPAD_RIGHT: return Nav::Right;
    case VK_RETURN: case VK_GAMEPAD_A: return Nav::Select;
    case VK_BACK: case VK_GAMEPAD_B: return Nav::Back;
    default: return Nav::None;
    }
}
void navigate(Nav nav) {
    auto& [page, at] = M.stack.back();
    const std::vector<Item> items = buildPage(page);
    const int n = int(items.size());
    if (!n) return;
    at = std::clamp(at, 0, n - 1);
    const Item& it = items[size_t(at)];
    switch (nav) {
    case Nav::Up: at = (at + n - 1) % n; sound(L"tick", 0.5f); break;
    case Nav::Down: at = (at + 1) % n; sound(L"tick", 0.5f); break;
    case Nav::Back:
        sound(L"back", 0.7f);
        if (M.stack.size() > 1) M.stack.pop_back(), M.top = 0, M.sel = float(M.stack.back().second);
        else M.open = false;
        break;
    case Nav::Left:
    case Nav::Right:
        if (it.use && it.enabled && (it.kind == Kind::Toggle || it.kind == Kind::Choice)) it.use(nav == Nav::Left ? -1 : 1);
        break;
    case Nav::Select:
        if (it.use && it.enabled) it.use(0);
        else if (!it.enabled) sound(L"no", 0.7f);
        break;
    default: break;
    }
}
void garageNav(Nav nav) {
    if (G.take || G.leave) return;
    switch (nav) {
    case Nav::Up: garageStep(-1, 0); break;
    case Nav::Down: garageStep(1, 0); break;
    case Nav::Left: if (looksIn(kCars[G.at]) > 1) garageStep(0, -1); break;
    case Nav::Right: if (looksIn(kCars[G.at]) > 1) garageStep(0, 1); break;
    case Nav::Select:
        if (unlocked(kCars[G.at].rank)) G.take = true, sound(L"ok");
        else sound(L"no"), G.note = lockText(kCars[G.at].rank) + ".";
        break;
    case Nav::Back: G.leave = true; sound(L"back"); break;
    default: break;
    }
}

constexpr float kPad = 0.022f, kRowH = 0.042f, kSize = 0.0205f, kSmall = 0.0165f;

void drawSwitch(float right, float mid, bool on, bool sel, float a) {
    const float h = 0.021f, w = W(0.038f), k = h - 0.006f, x = right - w;
    box(x, mid - h / 2, w, h, h / 2, fade(on ? kBlue : sel ? 0x9AA3B0FF : 0x3A424EFF, a));
    box(on ? x + w - W(k) - W(0.003f) : x + W(0.003f), mid - k / 2, W(k), k, k / 2, fade(kWhite, a));
}

void drawMenu(float dt) {
    if (M.open && ((M.stack.back().first == Page::Person && !talking()) || (M.stack.back().first == Page::Standoff && !facingOff()))) M.open = false;
    M.shown = clampf(M.shown + (M.open && !G.open ? dt : -dt) * 7, 0, 1);
    if (M.shown <= 0) return;
    auto& [page, at] = M.stack.back();
    const std::vector<Item> items = buildPage(page);
    const int n = int(items.size());
    at = std::clamp(at, 0, std::max(0, n - 1));
    constexpr int kRows = 10;
    if (at < M.top) M.top = at;
    if (at >= M.top + kRows) M.top = at - kRows + 1;
    M.top = std::clamp(M.top, 0, std::max(0, n - kRows));
    const int rows = std::min(n, kRows);
    M.sel += (float(at) - M.sel) * clampf(dt * 24, 0, 1);

    const float a = 1 - (1 - M.shown) * (1 - M.shown);
    const Within sized(menuView(W(0.025f) * (1 - a)));
    constexpr float x = 0, y = 0, headH = 0.096f, footH = 0.098f;
    const float w = W(kMenuW), pad = W(kPad), h = headH + float(rows) * kRowH + footH;
    panel(x, y, w, h, a);

    const std::string status = g_call && g_call->phase != Phase::Offer ? "On a call" : g_duty ? "On duty" : "Off duty";
    const float cw = chip(status, x + w - pad, y + 0.046f, g_call && g_call->phase != Phase::Offer ? kAmber : g_duty ? kGreen : kDim, a);
    text(fitText(pageTitle(page), 0.031f, w - pad * 3 - cw), x + pad, midText(y + 0.037f, 0.031f), 0.031f, fade(kWhite, a));
    const std::string sub = page == Page::Station ? (g_duty ? kRanks[rankIndex()].name : "Sign on here") : page == Page::Main ? kRanks[rankIndex()].name : page == Page::Locker || page == Page::Uniform || M.stack.size() > 1 ? "Signal 21" : "";
    text(sub, x + pad, midText(y + 0.068f, kSmall), kSmall, fade(kDim, a));

    const float listY = y + headH;
    const float selRow = clampf(M.sel - float(M.top), 0, float(std::max(0, rows - 1)));
    box(x + pad * 0.45f, listY + selRow * kRowH + 0.001f, w - pad * 0.9f, kRowH - 0.002f, 0.009f, fade(0xF2F5F9FF, a));
    for (int r = 0; r < rows; ++r) {
        const int i = M.top + r;
        const Item& it = items[size_t(i)];
        const float mid = listY + (float(r) + 0.5f) * kRowH, right = x + w - pad;
        const bool sel = std::fabs(float(i) - M.sel) < 0.5f;
        const uint32_t main = sel ? 0x10141BFF : !it.enabled ? kFaint : kText, second = sel ? 0x4B5563FF : !it.enabled ? kFaint : kDim;
        float used = 0;
        if (it.kind == Kind::Toggle) {
            drawSwitch(right, mid, it.on, sel, a);
            used = W(0.038f);
        } else {
            float edge = right;
            const auto arrow = [&](float ax, float dir) {
                const float sz = 0.0048f;
                line(ax - W(sz) * 0.5f * dir, mid - sz, ax + W(sz) * 0.5f * dir, mid, 0.0018f, fade(second, a));
                line(ax + W(sz) * 0.5f * dir, mid, ax - W(sz) * 0.5f * dir, mid + sz, 0.0018f, fade(second, a));
            };
            if (it.kind == Kind::Link || it.kind == Kind::Choice) arrow(right - W(0.004f), 1), edge -= W(0.018f);
            const std::string val = fitText(it.value, 0.0185f, w * 0.50f);
            text(val, edge, midText(mid, 0.0185f), 0.0185f, fade(second, a), 2);
            used = right - edge + textWidth(val, 0.0185f);
            if (it.kind == Kind::Choice) arrow(right - used - W(0.012f), -1), used += W(0.018f);
        }
        text(fitText(it.label, kSize, w - pad * 2.6f - used), x + pad, midText(mid, kSize), kSize, fade(main, a));
    }
    if (n > kRows) {  // where the list is
        const float bh = float(rows) * kRowH, th = bh * float(rows) / float(n);
        box(x + w - W(0.0055f), listY + (bh - th) * float(M.top) / float(n - rows), W(0.003f), th, 0.0015f, fade(0xFFFFFF55, a));
    }

    const float fy = listY + float(rows) * kRowH + 0.010f;
    if (n) {
        const std::vector<std::string> lines = wrapText(items[size_t(at)].desc, kSmall, w - pad * 2, 2);
        for (size_t i = 0; i < lines.size(); ++i) text(lines[i], x + pad, fy + float(i) * 0.0205f, kSmall, fade(kDim, a));
    }
    const std::vector<Hint> hints = usingPad() ? std::vector<Hint>{{"D-pad", "Move"}, {"A", "Select"}, {"B", "Back"}}
                                               : std::vector<Hint>{{"Arrows", "Move"}, {"Enter", "Select"}, {"Backspace", "Back"}};
    drawHints(hints, x + pad, y + h - 0.026f, 0.0145f, a);
}

// The garage: the car stands beside this panel, live.
void drawGarage() {
    if (!G.open) return;
    const Car& c = kCars[G.at];
    const bool open = unlocked(c.rank);
    const Within sized(menuView());
    const float w = W(kMenuW), pad = W(kPad);
    constexpr float x = 0, y = 0;
    constexpr int kRows = 10;
    static float top = 0;
    const float want = clampf(float(G.at) - float(kRows / 2), 0, float(kCarCount - kRows));
    top = std::round(want);
    const float headH = 0.176f, footH = 0.082f, h = headH + float(kRows) * 0.036f + footH;
    panel(x, y, w, h);
    text("Garage", x + pad, midText(y + 0.028f, kSmall), kSmall, kDim);
    text(kStations[G.station].name, x + w - pad, midText(y + 0.028f, kSmall), kSmall, kDim, 2);
    text(fitText(c.name, 0.031f, w - pad * 2), x + pad, midText(y + 0.064f, 0.031f), 0.031f, kWhite);
    text(c.kind, x + pad, midText(y + 0.096f, 0.0185f), 0.0185f, kDim);
    const int looks = looksIn(c);
    // livery: one dot each
    const float ly = y + 0.136f;
    if (!open) {
        text(lockText(c.rank), x + pad, midText(ly, 0.0185f), 0.0185f, kAmber);
    } else if (looks > 1) {
        text(fmt("Livery %d of %d", G.livery + 1, looks), x + pad, midText(ly, 0.0185f), 0.0185f, kText);
        float dx = x + w - pad;
        for (int i = looks; i-- > 0;) {
            const float dw = i == G.livery ? W(0.024f) : W(0.009f);
            dx -= dw;
            box(dx, ly - 0.0045f, dw, 0.009f, 0.0045f, i == G.livery ? kBlue : 0xFFFFFF45);
            dx -= W(0.007f);
        }
    } else {
        text("One livery", x + pad, midText(ly, 0.0185f), 0.0185f, kDim);
    }
    const float listY = y + headH;
    line(x + pad, listY - 0.012f, x + w - pad, listY - 0.012f, 0.0011f, kEdge);
    for (int r = 0; r < kRows; ++r) {
        const int i = int(top) + r;
        const Car& o = kCars[i];
        const float mid = listY + (float(r) + 0.5f) * 0.036f;
        const bool sel = i == G.at, can = unlocked(o.rank);
        if (sel) box(x + pad * 0.45f, mid - 0.0175f, w - pad * 0.9f, 0.035f, 0.009f, 0xF2F5F9FF);
        text(o.name, x + pad, midText(mid, 0.0192f), 0.0192f, sel ? 0x10141BFF : can ? kText : kFaint);
        text(can ? o.kind : kRanks[o.rank].name, x + w - pad, midText(mid, kSmall), kSmall, sel ? 0x4B5563FF : can ? kDim : kFaint, 2);
    }
    const float fy = y + h - footH;
    const bool pending = open && (G.busy || G.carAt != G.at || G.carLivery != G.livery);
    const std::string note = !G.note.empty() ? G.note : G.failed ? "This car didn't load. Try again, or pick another." : pending ? "Bringing it round..." : open ? "Ready to go." : "Close more calls to unlock this one.";
    text(fitText(note, kSmall, w - pad * 2), x + pad, midText(fy + 0.021f, kSmall), kSmall, G.failed || !G.note.empty() ? kAmber : kDim);
    drawHints(usingPad() ? std::vector<Hint>{{"A", "Drive it"}, {"D-pad", "Car, livery"}, {"B", "Leave"}} : std::vector<Hint>{{"Enter", "Drive it"}, {"Arrows", "Car, livery"}, {"Backspace", "Leave"}},
              x + pad, y + h - 0.026f, 0.0145f);
}

// ---------------------------------------------------------------------------------------------- what E does right now

enum class Act { None, Accept, Order, Tackle, Cuff, Load, Book, Desk, Service, Talk, Stop, Medics, PullOver, Help, Out, Calm, Clue, Witness };
struct Prompt { Act act = Act::None; std::string text; bool onFoot = true; int key = 'E'; } g_prompt;
std::string actKey() { return !usingPad() ? std::string(1, char(g_prompt.key)) : g_prompt.act == Act::Accept ? "D-pad right twice" : "D-pad right"; }

Prompt promptNow() {
    const Ped p = me();
    if (!p.valid() || M.open || G.open || g_fadeNow > 0.3f || dead(p) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return {};
    const Vector3 here = posOf(p);
    const Vehicle v = vehicleOf(p);
    const bool foot = !v.valid();
    if (g_call && g_duty) {
        const Call& c = *g_call;
        if (c.phase == Phase::Offer) return {Act::Accept, "Accept call", false};
        if (foot && exists(c.ped)) {
            if (canOrderOut(c)) return {Act::Out, "Order them out", true};
            if (c.phase == Phase::Standoff && c.away < 28 && c.breachAt < 0) return {Act::Calm, "Talk to them", true};
            if (c.phase == Phase::Talking && c.away < (vehicleOf(c.ped).valid() ? 3.4f : 3.8f)) return {Act::Talk, exists(c.wheels) ? "Talk to the driver" : c.kind->scene == Scene::Dispute ? "Hear them out" : "Talk to them", true};
            if (c.phase == Phase::Care && c.away < 5 && !unitComing(Job::Medics)) return {Act::Medics, "Call an ambulance", true};
            if (c.phase == Phase::Search && !c.hidden && c.away < 30 && c.kind->scene != Scene::Car && c.kind->scene != Scene::Heist) return {Act::Order, isTalk(*c.kind) ? "Call them over" : "Order them to stop", false};
            if (c.phase == Phase::Running && c.away < 2.6f && !PED::IS_PED_RAGDOLL(c.ped)) return {Act::Tackle, "Tackle", true};
            if (c.phase == Phase::GivingUp && !c.cuffing && c.away < 2.6f && c.hands > 0) return {Act::Cuff, "Arrest", true};
            if (c.phase == Phase::Custody && c.away < 9 && carFor(here).valid()) return {Act::Load, "Put them in the car", true};
        }
        if (c.phase == Phase::Seated && !foot && v == c.car) {
            if (atDestination(here) && ENTITY::GET_ENTITY_SPEED(v) < 1.5f) return {Act::Book, c.dest >= 0 ? "Hand over the prisoner" : "Book the suspect", false};
        }
    }
    if (g_duty && !foot) {  // one key asks for whatever helps most in a chase; not E, which may be the siren's
        const int help = nextHelp();
        if (help >= 0) return {Act::Help, help == int(Job::Backup) ? "Call for backup" : help == int(Job::Air) ? "Call the air unit" : "Call a roadblock", false, 'B'};
    }
    if (g_duty && !foot && g_ahead.offer && exists(g_ahead.car)) return {Act::PullOver, "Pull them over", false};
    if (g_duty && !g_call && foot && g_case.built) {
        if (clueNear() >= 0) return {Act::Clue, "Look at this", true};
        if (witnessNear()) return {Act::Witness, "Talk to the witness", true};
    }
    float d = 1e9f;
    const int st = stationNear(here, &d);
    const Station& s = kStations[st];
    if (foot && dist3(here, vec(s.x, s.y, s.z)) < 2.4f) return {Act::Desk, g_duty ? "Station" : "Sign on", true};
    if (g_duty && (!g_call || hiding()) && foot && exists(g_ahead.person) && dist3(posOf(g_ahead.person), here) < 3.4f) return {Act::Stop, hiding() ? "Check this person" : "Stop them", true};
    if (g_duty && !g_call && g_beenOut && !foot && v == g_myCar && dist3(here, vec(s.cx, s.cy, s.cz)) < 10 && ENTITY::GET_ENTITY_SPEED(v) < 1) return {Act::Service, "Repair and restock", false};
    return {};
}
void act() {
    switch (g_prompt.act) {
    case Act::Accept: post(acceptCall); break;
    case Act::Order: post(orderHands); break;
    case Act::Tackle: post(tackle); break;
    case Act::Cuff: post(cuff); break;
    case Act::Load: post(loadSuspect); break;
    case Act::Book: post(bookSuspect); break;
    case Act::Service: post(serviceCar); break;
    case Act::Talk: sound(L"ok"); openAt(Page::Person); break;
    case Act::Stop: post([p = g_ahead.person] { stopWalker(p); }); break;
    case Act::Medics: post(requestMedics); break;
    case Act::Out: post(orderOutAimed); break;
    case Act::Clue: post(lookAtClue); break;
    case Act::Witness: post(hearWitness); break;
    case Act::Calm: sound(L"ok"); openAt(Page::Standoff); break;
    case Act::PullOver: g_ahead.offer = false; post(pullOver); break;
    case Act::Help: post([] { const int h = nextHelp(); if (h == int(Job::Backup)) requestBackup(); else if (h == int(Job::Air)) requestAir(); else if (h >= 0) requestBlock(); }); break;
    case Act::Desk: g_atStation = stationNear(posOf(me())); sound(L"ok"); openAt(Page::Station); break;
    default: return;
    }
    g_prompt = {};
}

// ---------------------------------------------------------------------------------------------- the HUD

void drawRing(const Vector3& at, float r, uint32_t c) {
    constexpr int kN = 32;
    float x[kN], y[kN];
    bool ok[kN];
    const float pulse = 0.75f + 0.25f * float(std::sin(g_clock * 2.4));
    for (int level = 0; level < 2; ++level) {
        for (int i = 0; i < kN; ++i) {
            const float a = float(i) * 2 * kPi / kN;
            ok[i] = toScreen(vec(at.x + r * std::cos(a), at.y + r * std::sin(a), at.z + 0.04f + 0.28f * float(level)), &x[i], &y[i]);
        }
        for (int i = 0; i < kN; ++i) {
            const int j = (i + 1) % kN;
            if (ok[i] && ok[j]) drawLine(x[i], y[i], x[j], y[j], level ? 0.0014f : 0.0036f, fade(c, level ? 0.4f * pulse : pulse));
        }
    }
}

std::string objective(const Call& c, float* progress) {
    *progress = -1;
    const Scene sc = c.kind->scene;
    switch (c.phase) {
    case Phase::Offer: *progress = 1 - float((g_clock - c.since) / 22); return "Waiting for your answer";
    case Phase::Driving: return c.kind->go;
    case Phase::Search:
        if (sc == Scene::Alarm && c.hidden) return "Get out and check around the store";
        if (c.hidden) return dogHere() ? "Follow the dog" : "Search the area on foot and check who fits";
        if (sc == Scene::Heist) return "They're getting into the car. Stop them";
        return sc == Scene::Car ? "Get behind the car and pull it over" : isTalk(*c.kind) ? "Walk up and talk to them" : c.witnessed ? "Order them to stop" : "Find the suspect and stop them";
    case Phase::PullOver: return "Stay behind them";
    case Phase::Talking: return c.away > 3.6f ? (exists(c.wheels) && !c.stuck ? (c.kind->armed && inTheirCar(c) ? "Stay back. Order them out at gunpoint" : "Walk up to the driver's window") : "Walk up to them") : sc == Scene::Dispute ? ((c.cause & kArrestable) ? "Decide: arrest one, or send both home" : "Hear both sides. Walk over to switch") : (c.cause & kArrestable) ? "You have grounds for an arrest" : "Find out what's going on";
    case Phase::Standoff:
        *progress = c.tension;
        if (c.breachAt > 0) return "SWAT is going in. Stay back";
        return !vehicleOf(me()).valid() && c.away < 28 ? (c.trust > 0.62f && c.tension < 0.6f ? "They trust you. Ask for the hostage" : "Keep them calm") : "Get out and talk to them, not too close";
    case Phase::Care: return unitComing(Job::Medics) ? "Stay with them until medics come" : "Call an ambulance for them";
    case Phase::Fleeing: return airOver(posOf(c.ped)) ? "Air unit sees them. Catch up" : "Stay on them. Box them in or ram them";
    case Phase::Running: return "Chase them down on foot";
    case Phase::Fighting: return c.kind->armed || sc == Scene::Shootout ? "Armed suspect. Stop the threat" : "They're fighting back. Stop them";
    case Phase::GivingUp: return "Walk up and make the arrest";
    case Phase::Custody: return looseOnes(c) ? "Get the others" : c.dest >= 0 ? "Put them in your car" : "Take them to your car, or request transport";
    case Phase::Loading: return heldOnes(c) ? "They're getting in" : "Suspect is getting in";
    case Phase::Seated: return c.dest >= 0 ? (c.warned && std::any_of(c.extras.begin(), c.extras.end(), [](const Extra& e) { return loose(e) && e.away < 140; }) ? "Ambush. Fight, or get past them" : std::string("Take them to ") + kStations[c.dest].name) : "Drive to a station and stop outside";
    case Phase::Handover: return "Wait here for the transport unit";
    }
    return "";
}
float drawUnits(float x, float y, float w) {  // who is on the way: one line each
    int shown = 0;
    for (const Unit& u : g_units) if (u.leg != Leg::Leaving && !u.second) ++shown;
    if (!shown) return y;
    const float h = 0.014f + 0.028f * float(shown), pad = W(0.020f);
    panel(x, y, w, h);
    float row = y + 0.007f + 0.014f;
    for (const Unit& u : g_units) {
        if (u.leg == Leg::Leaving || u.second) continue;
        const bool on = u.job == Job::Air ? u.away < 130 : u.leg == Leg::Work;
        box(x + pad, row - 0.004f, W(0.008f), 0.008f, 0.004f, on ? kGreen : kBlue);
        text(kJobNames[int(u.job)], x + pad + W(0.018f), midText(row, 0.0175f), 0.0175f, kText);
        text(u.job == Job::Roadblock ? "Set up ahead" : on ? (u.job == Job::Air ? "Overhead" : "On scene") : u.away < 1e8f ? distText(u.away) : "", x + w - pad, midText(row, 0.0175f), 0.0175f, kDim, 2);
        row += 0.028f;
    }
    return y + h + 0.010f;
}
float drawCaseCard(float x, float y, float w) {  // on the way to a crime scene, and at it
    if (!g_case.open || sceneDone() || !(g_case.built || (!g_case.seen && g_case.begun > 0 && g_clock - g_case.begun < 600))) return y;
    const float pad = W(0.020f), h = 0.124f;
    panel(x, y, w, h);
    const Vector3 here = posOf(me());
    const float cw = chip(g_case.seen ? "Crime scene" : "Detective", x + w - pad, y + 0.029f, kBlue);
    text(fitText(kCrimes[g_case.crime].name, 0.0235f, w - pad * 3 - cw), x + pad, midText(y + 0.029f, 0.0235f), 0.0235f, kWhite);
    text(fitText("Case " + g_case.number + ", " + g_case.where->name, 0.0175f, w - pad * 2), x + pad, midText(y + 0.061f, 0.0175f), 0.0175f, kDim);
    const int n = cluesFound(), all = int(g_case.clues.size());
    const std::string right = g_case.seen ? fmt("%d of %d", n, all) : distText(dist2(g_case.where->x, g_case.where->y, here.x, here.y));
    const std::string what = !g_case.seen ? "Drive to the scene" : n < all ? "Look at the evidence" : "Talk to the witness";
    text(right, x + w - pad, midText(y + 0.094f, 0.0185f), 0.0185f, kWhite, 2);
    text(fitText(what, 0.0185f, w - pad * 3 - textWidth(right, 0.0185f)), x + pad, midText(y + 0.094f, 0.0185f), 0.0185f, kText);
    return y + h + 0.010f;
}
bool isGroup(const Call& c) {
    for (const Extra& e : c.extras) if (e.role == Role::Hostile) return true;
    return false;
}
float drawCallCard() {  // returns where the next panel can go
    if (!S.hud) return 0.10f;
    const float w = W(0.44f), pad = W(0.020f), x = S.right && (M.open || G.open) ? W(0.04f) : 1 - W(0.04f) - w, y = 0.10f;
    if (!g_call) return g_duty ? drawUnits(x, drawCaseCard(x, y, w), w) : y;
    const Call& c = *g_call;
    float progress;
    const std::string what = objective(c, &progress);
    const Scene sc = c.kind->scene;
    const bool offer = c.phase == Phase::Offer, stop = c.phase == Phase::PullOver || c.phase == Phase::Talking;
    // the last things in the notebook, during a stop
    std::vector<std::string> notes;
    if (c.phase == Phase::Talking || c.phase == Phase::Standoff) {
        for (const std::string& n : c.notes) if (n != c.why) notes.push_back(n);
        if (notes.size() > 4) notes.erase(notes.begin(), notes.end() - 4);
        if (sc == Scene::Dispute) {  // what they say is what decides it: shown in full
            std::vector<std::string> full;
            for (const std::string& n : notes) for (const std::string& l : wrapText(n, 0.0165f, w - pad * 2, 2)) full.push_back(l);
            notes = full;
        }
    }
    if (c.hidden && c.look && !offer) notes = wrapText(described(*c.look), 0.0165f, w - pad * 2, 2);
    const float base = progress >= 0 ? 0.142f : 0.124f, h = base + (notes.empty() ? 0 : 0.012f + 0.0245f * float(notes.size()));
    panel(x, y, w, h);
    const bool hot = c.phase == Phase::Fighting || c.phase == Phase::Running || c.phase == Phase::Fleeing;
    const uint32_t colour = hot || c.phase == Phase::Standoff ? kRed : offer || stop ? kBlue : c.phase >= Phase::GivingUp || c.phase == Phase::Care ? kGreen : kAmber;
    const char* state = offer ? "New call" : c.phase == Phase::Driving ? "Code 3" : c.phase == Phase::Fighting ? (c.kind->armed ? "Shots fired" : "Assault") : c.phase == Phase::Running ? "Foot pursuit"
                      : c.phase == Phase::Fleeing ? "Pursuit" : c.phase == Phase::PullOver ? "Pulling over" : c.phase == Phase::Standoff ? "Hostage" : c.phase >= Phase::Custody ? "In custody" : "On scene";
    const float cw = chip(state, x + w - pad, y + 0.029f, colour);
    text(fitText(c.kind->title, 0.0235f, w - pad * 3 - cw), x + pad, midText(y + 0.029f, 0.0235f), 0.0235f, kWhite);
    std::string where = !c.store ? (c.why.empty() ? std::string("On patrol") : c.why) : c.store->area[0] ? std::string(c.store->name) + ", " + c.store->area : c.store->name;
    if (stop && !c.who.empty()) where = c.who + (c.why.empty() ? "" : ", " + c.why);
    if (c.phase >= Phase::Custody && c.cause & kArrestable) where = listCauses(c.cause & kArrestable, c.kind->crime);
    const int free_ = looseOnes(c), cuffed = heldOnes(c) + (c.phase >= Phase::Custody);
    if (c.phase >= Phase::Search && !c.extras.empty() && free_ + cuffed + int(c.phase < Phase::Custody) > 1 && isGroup(c)) {  // how many are left
        const int out = free_ + int(c.phase < Phase::Custody);
        where = c.phase == Phase::Fleeing || (exists(c.wheels) && exists(c.ped) && c.phase <= Phase::Talking && inTheirCar(c) && c.kind->scene == Scene::Car) ? fmt("%d of them in the car", out) : (out ? fmt("%d at large", out) : std::string()) + (out && cuffed ? ", " : "") + (cuffed ? fmt("%d in handcuffs", cuffed) : "");
    }
    text(fitText(where, 0.0175f, w - pad * 2), x + pad, midText(y + 0.061f, 0.0175f), 0.0175f, kDim);
    std::string right;
    if (offer) right = money(std::llround(float(estimatePay(c)) * kPayMults[S.pay] * (1 + 0.08f * float(rankIndex())))) + "   " + distText(c.straight);
    else if (c.phase == Phase::Driving || c.phase == Phase::Running || c.phase == Phase::Fleeing || (c.phase == Phase::Search && !c.hidden && c.away > 25)) right = distText(c.away);
    const float rw = textWidth(right, 0.0185f);
    text(right, x + w - pad, midText(y + 0.094f, 0.0185f), 0.0185f, kWhite, 2);
    text(fitText(what, 0.0185f, w - pad * 2 - (rw > 0 ? rw + W(0.015f) : 0)), x + pad, midText(y + 0.094f, 0.0185f), 0.0185f, kText);
    if (progress >= 0) bar(x + pad, y + 0.120f, w - pad * 2, 0.005f, progress, offer ? kBlue : c.tension > 0.7f ? kRed : c.tension > 0.45f ? kAmber : kGreen);
    if (!notes.empty()) {
        line(x + pad, y + base - 0.006f, x + w - pad, y + base - 0.006f, 0.0011f, kEdge);
        for (size_t i = 0; i < notes.size(); ++i) text(fitText(notes[i], 0.0165f, w - pad * 2), x + pad, midText(y + base + 0.012f + 0.0245f * float(i), 0.0165f), 0.0165f, i + 1 == notes.size() || c.hidden || sc == Scene::Dispute ? kText : kDim);
    }
    return drawUnits(x, y + h + 0.010f, w);
}
// The radar: how fast the car in front goes, and what the plate reader made of it.
float drawRadar(float y) {
    static Vehicle of;
    static double at = -10, nextLook = 0;
    static float now = 0, top = 0;
    static std::string plate;
    static bool bad = false;
    if (!S.hud || !S.radar || !g_duty || (g_call && g_call->phase != Phase::Offer && g_call->phase != Phase::Search) || !(vehicleOf(me()) == g_myCar)) { at = -10; return y; }
    if (g_clock > nextLook || nextLook > g_clock + 1) {
        nextLook = g_clock + 0.2;
        if (exists(g_ahead.car) && g_clock - g_ahead.readAt < 0.6) {
            of = g_ahead.car, at = g_clock, now = speedOf(of), top = g_ahead.top;
            const auto r = g_carBook.find(of.b);
            const bool read = r != g_carBook.end() && r->second.read && S.reader;
            const Ped d = driverOf(of);
            const bool wanted = read && exists(d) && personOf(d).warrant;
            bad = read && (r->second.stolen || wanted);
            plate = !read ? "Reading the plate" : r->second.stolen ? "Reported stolen" : wanted ? "Owner is wanted" : !r->second.registered ? "Registration expired" : "Plate clear";
        }
    }
    if (g_clock - at > 2.5) return y;
    const float w = W(0.44f), pad = W(0.020f), x = S.right && (M.open || G.open) ? W(0.04f) : 1 - W(0.04f) - w, h = 0.078f;
    panel(x, y, w, h);
    const bool fast = mph(top) > 58;
    text("Radar", x + pad, midText(y + 0.025f, 0.0175f), 0.0175f, kDim);
    text(plate, x + pad, midText(y + 0.053f, 0.0185f), 0.0185f, bad ? kRed : kText);
    text(fmt("%d mph", int(mph(now) + 0.5f)), x + w - pad, midText(y + 0.028f, 0.0265f), 0.0265f, fast ? kAmber : kWhite, 2);
    text(fmt("Top %d", int(mph(top) + 0.5f)), x + w - pad, midText(y + 0.057f, 0.0165f), 0.0165f, kDim, 2);
    return y + h + 0.010f;
}
constexpr float kDispatchTop = 0.045f;
void drawSubtitle(float y) {
    const Channel& c = g_radio;
    if (!c.now || !S.subtitles) return;
    const float a = clampf(float((g_clock - c.at) * 7), 0, 1);
    const char* who = c.now->who ? c.now->who : "Dispatch";
    const float size = 0.0205f, gap = W(0.012f), nw = textWidth(who, size) + gap;
    // At the top, clear of the game's own subtitles; at the bottom while a menu takes up that space.
    const bool top = !M.open && !G.open;
    const std::vector<std::string> lines = wrapText(c.now->text, size, top ? std::min(W(0.72f), 0.46f) - nw : W(0.86f), top ? 3 : 2);
    float tw = 0;
    for (const std::string& l : lines) tw = std::max(tw, textWidth(l, size));
    const float w = nw + tw + W(0.036f), h = 0.015f + 0.0265f * float(lines.size());
    // beside the menu when that is so large it comes down this far
    const float up = W(0.05f) + W(kMenuW) * menuScale(), mid0 = (!M.open && !G.open) || S.size < 130 ? 0.5f : S.right ? (1 - up) / 2 : (1 + up) / 2;
    const float x = std::clamp(mid0 - w / 2, W(0.01f), std::max(W(0.01f), 1 - W(0.01f) - w));
    y = top ? kDispatchTop : y - h;
    box(x, y, w, h, 0.010f, fade(0x0E1117CC, a));
    for (size_t i = 0; i < lines.size(); ++i) {
        const float mid = y + 0.0075f + 0.0265f * (float(i) + 0.5f);
        if (i == 0) text(who, x + W(0.018f), midText(mid, size), size, fade(kBlue, a));
        text(lines[i], x + W(0.018f) + nw, midText(mid, size), size, fade(kWhite, a));
    }
}
void drawHud(float dt) {
    g_fadeNow += clampf(g_fade - g_fadeNow, -dt * 3.6f, dt * 3.6f);
    if (g_fadeNow > 0.003f) drawRect(0, 0, 1, 1, uint32_t(255 * clampf(g_fadeNow, 0, 1)));
    if (g_fadeNow > 0.98f) return;
    float ty = 0.10f;
    if (!G.open) {
        const Ped p = me();
        if (p.valid() && !vehicleOf(p).valid()) {
            float d;
            const Station& s = kStations[stationNear(posOf(p), &d)];
            const Vector3 desk = vec(s.x, s.y, s.z);
            float tx, sy;
            if (dist3(posOf(p), desk) < 45) {
                float z = s.z - 0.95f;
                static double nextZ = -1;
                static float deskZ = 0;
                static const Station* of = nullptr;
                if (of != &s || g_clock > nextZ) {  // the ground, looked up now and then
                    of = &s, nextZ = g_clock + 2, deskZ = z;
                    float g;
                    if (groundZ(s.x, s.y, s.z - 0.9f, &g) && std::fabs(g - s.z) < 1.6f) deskZ = g;
                }
                drawRing(vec(s.x, s.y, deskZ), 0.9f, kBlue);
                if (!M.open && g_prompt.act != Act::Desk && toScreen(vec(s.x, s.y, deskZ + 1.5f), &tx, &sy) && inView(tx, sy)) text(g_duty ? "Station" : "Sign on", tx, sy, 0.0185f, kWhite, 1);
            }
        }
        if (g_case.built && g_duty && !g_call && p.valid() && !vehicleOf(p).valid()) {  // what's still to be looked at
            const Vector3 here = posOf(p);
            for (const Clue& c : g_case.clues) if (!c.found && dist3(c.at, here) < 28) drawRing(c.at, 0.45f, kAmber);
            if (!g_case.heard && exists(g_case.witness)) {
                const Vector3 at = posOf(g_case.witness);
                float sx, sy;
                if (dist3(at, here) < 28 && g_prompt.act != Act::Witness && toScreen(vec(at.x, at.y, at.z + 1.2f), &sx, &sy) && inView(sx, sy)) text("Witness", sx, sy, 0.0185f, kWhite, 1);
            }
        }
        const auto arrow = [](Ped who, uint32_t colour) {  // a small one over a suspect
            const Vector3 at = posOf(who);
            float sx, sy;
            if (!toScreen(vec(at.x, at.y, at.z + 1.15f), &sx, &sy) || !inView(sx, sy)) return;
            const float k = 0.009f;
            const float tri[6] = {sx - W(k), sy - k * 1.2f, sx + W(k), sy - k * 1.2f, sx, sy};
            drawPoly(tri, 3, colour);
        };
        if (g_call && !g_call->hidden && exists(g_call->ped) && g_call->phase >= Phase::Search && g_call->phase <= Phase::GivingUp && !vehicleOf(g_call->ped).valid() && g_call->away < 60)
            arrow(g_call->ped, g_call->phase == Phase::GivingUp || g_call->phase == Phase::Care ? kGreen : g_call->phase == Phase::Talking ? kBlue : kRed);
        if (g_call && g_call->phase >= Phase::Search) for (const Extra& e : g_call->extras)
            if (loose(e) && e.away < 60 && !vehicleOf(e.ped).valid()) arrow(e.ped, e.mood == Mood::Yield ? kGreen : kRed);
        ty = drawRadar(drawCallCard());
    }
    // short messages, under the call card
    while (!g_toasts.empty() && g_toasts.front().until < g_clock) g_toasts.pop_front();
    for (const Toast& t : g_toasts) {
        const float a = clampf(float(std::min((g_clock - t.at) * 6, (t.until - g_clock) * 3)), 0, 1);
        const float w = W(0.44f), pad = W(0.020f), x = S.right && (M.open || G.open) ? W(0.04f) : 1 - W(0.04f) - w + W(0.02f) * (1 - a);
        const std::vector<std::string> lines = wrapText(t.body, 0.0178f, w - pad * 2 - W(0.012f), 3);
        const float h = 0.052f + 0.0225f * float(lines.size());
        panel(x, ty, w, h, a);
        box(x + pad * 0.7f, ty + 0.016f, W(0.0045f), h - 0.032f, 0.002f, fade(toneColour(t.tone), a));
        const float lx = x + pad * 0.7f + W(0.016f);
        text(fitText(t.title, 0.0205f, w - pad * 2), lx, midText(ty + 0.024f, 0.0205f), 0.0205f, fade(kWhite, a));
        for (size_t i = 0; i < lines.size(); ++i) text(lines[i], lx, midText(ty + 0.050f + float(i) * 0.0225f, 0.0178f), 0.0178f, fade(kDim, a));
        ty += h + 0.010f;
    }
    if (g_banner.until > g_clock) {
        const float a = clampf(float(std::min((g_clock - g_banner.at) * 4, (g_banner.until - g_clock) * 2)), 0, 1);
        const float w = std::max({textWidth(g_banner.title, 0.034f), textWidth(g_banner.body, 0.024f), textWidth(g_banner.note, 0.0175f)}) + W(0.07f);
        const float h = g_banner.note.empty() ? 0.106f : 0.134f, x = 0.5f - w / 2, y = 0.14f - 0.012f * (1 - a);
        panel(x, y, w, h, a);
        text(g_banner.title, 0.5f, midText(y + 0.036f, 0.034f), 0.034f, fade(kWhite, a), 1);
        text(g_banner.body, 0.5f, midText(y + 0.075f, 0.024f), 0.024f, fade(toneColour(g_banner.tone), a), 1);
        text(g_banner.note, 0.5f, midText(y + 0.108f, 0.0175f), 0.0175f, fade(kDim, a), 1);
    }
    drawSubtitle(0.905f);
    if (g_prompt.act != Act::None) {
        const std::string key = actKey();
        const float size = 0.0205f, kw = std::max(W(size * 1.55f), textWidth(key, size) + W(size * 0.9f)), w = kw + W(0.012f) + textWidth(g_prompt.text, size) + W(0.034f), x = 0.5f - w / 2, y = 0.735f;
        box(x, y, w, 0.050f, 0.012f, kPanel);
        keycap(key, x + W(0.012f), y + 0.025f, size);
        text(g_prompt.text, x + W(0.012f) + kw + W(0.012f), midText(y + 0.025f, size), size, kWhite);
    }
}
