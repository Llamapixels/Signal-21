// GateTest.asi: a tool, not part of the mod. Lists doors and gates around the player and tries what opens them.
// Reads its orders from GATE_FILE whenever that changes. Built by hand, never installed for play.
#define DllMain PatrolDllMain
#include "patrol.cpp"
#undef DllMain
#include <sys/stat.h>
namespace {
struct Found { Entity e; Any door; Vector3 at; uint64_t model; float size[3]; };
std::vector<Found> g_found;
std::string bits(Any d) {
    std::string s;
    for (int i = 0; i < 40; ++i) if (vh::invoke<BOOL>(0x582304C39FD40485ull, d, Any(i))) s += (s.empty() ? "" : ",") + std::to_string(i);
    return s;
}
void show(int i) {
    const Found& f = g_found[size_t(i)];
    std::string s = fmt("gate %d: %s model %llx at %.1f %.1f %.1f, %.0f m, size %.1f %.1f %.1f", i, idOf(f.e).c_str(), static_cast<unsigned long long>(f.model), double(f.at.x), double(f.at.y), double(f.at.z),
                        double(dist3(f.at, posOf(me()))), double(f.size[0]), double(f.size[1]), double(f.size[2]));
    if (f.door) s += fmt(" registered %d alive %d", int(vh::invoke<BOOL>(0xFE4F0AC3A113154Bull, f.door)), int(exists(f.e))) + fmt(" door %llx locked %d barred %d ratio %.2f target %.2f group %d flags ", static_cast<unsigned long long>(f.door), int(vh::invoke<BOOL>(0x3ADEA79DDF95AD81ull, f.door)), int(vh::invoke<BOOL>(0x6412EED4713A26E5ull, f.door)),
                         double(vh::invoke<float>(0x568293CB26F4DBBCull, f.door)), double(vh::invoke<float>(0xA35FFAE3A19190C1ull, f.door)), vh::invoke<int>(0xC4502554656C40E2ull, f.door)) + bits(f.door);
    log(s);
}
void gateMain() {
    time_t seen = 0;
    for (;; WAIT(100)) {
        struct _stat64 st;
        if (_stat64(GATE_FILE, &st) || st.st_mtime == seen) continue;
        seen = st.st_mtime;
        FILE* f = fopen(GATE_FILE, "r");
        if (!f) continue;
        char line[200];
        while (fgets(line, sizeof line, f)) {
            char w[32] = {};
            float a = 0, b = 0, c = 0;
            const int n = sscanf(line, "%31s %f %f %f", w, &a, &b, &c);
            if (n < 1) continue;
            const std::string k = w;
            const int i = int(a);
            const bool ok = i >= 0 && i < int(g_found.size()) && g_found[size_t(i)].door;
            const Any d = ok ? g_found[size_t(i)].door : Any{};
            if (k == "doors") {  // doors R [smallest width]
                g_found.clear();
                const Vector3 at = posOf(me());
                int things = 0, props = 0;
                for (float x = -a; x <= a; x += 14) for (float y = -a; y <= a; y += 14) {
                    if (x * x + y * y > a * a) continue;
                    for (const Entity e : around(vec(at.x + x, at.y + y, at.z), 11, What(3), 256)) {
                        ++things;
                        const bool prop = !!vh::invoke<BOOL>(0xB462B7D1CCF5FD3Eull, e);
                        props += prop;
                        const Any door = 0;
                        if (!prop && !door) continue;
                        bool known = false;
                        for (const Found& q : g_found) known = known || q.e == e || (door && q.door == door);
                        if (known) continue;
                        alignas(16) float lo[4] = {}, hi[4] = {};
                        vh::invoke<void>(0x2FAB58182347222Aull, modelOf(e), Any(lo), Any(hi));
                        g_found.push_back({e, door, posOf(e), modelOf(e), {hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]}});
                    }
                    static int spots = 0;
                    if (++spots % 4 == 0) WAIT(0);
                }
                log(fmt("gate: %d things, %d door props, %d found", things, props, int(g_found.size())));
                for (int j = 0; j < int(g_found.size()); ++j) { show(j); if (j % 8 == 7) WAIT(0); }
            } else if (k == "things") {  // things R KIND: what the search gives, with every way to say where it is
                int j = 0, placed = 0, n_ = 0;
                for (const Entity e : around(posOf(me()), a, What(int(b)), 256)) {
                    const Vector3 p = posOf(e);
                    ++n_, placed += p.x != 0;
                    if (j++ < 6 || (p.x != 0 && placed < 8)) log(fmt("gate: thing %s model %llx at %.1f %.1f %.1f prop %d type %d", idOf(e).c_str(), static_cast<unsigned long long>(ENTITY::GET_ENTITY_MODEL(e)), double(p.x), double(p.y), double(p.z), int(vh::invoke<BOOL>(0xB462B7D1CCF5FD3Eull, e)), int(ENTITY::GET_ENTITY_TYPE(e))));
                }
                log(fmt("gate: %d things, %d with a place", n_, placed));
            } else if (k == "list") {  // the doors the game knows by number right now
                const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
                const uint32_t n_ = *reinterpret_cast<const uint32_t*>(base + 0x07c228dc);
                const uint8_t* const* const at = reinterpret_cast<const uint8_t* const*>(base + 0x07c228e0);
                g_found.clear();
                log(fmt("gate: %u doors in the list", n_));
                for (uint32_t j = 0; j < n_ && j < 400; ++j) {
                    const uint8_t* comp = *reinterpret_cast<const uint8_t* const*>(*at + j * 0x30);
                    if (!comp) continue;
                    const Any door = *reinterpret_cast<const uint64_t*>(comp);
                    const Entity o = vh::invoke<Entity>(0xCE5A199ACE0F5739ull, door);
                    const bool there = exists(o);
                    Found f{o, door, there ? posOf(o) : Vector3{}, there ? modelOf(o) : 0, {0, 0, 0}};
                    if (there) {
                        alignas(16) float lo[4] = {}, hi[4] = {};
                        vh::invoke<void>(0x2FAB58182347222Aull, f.model, Any(lo), Any(hi));
                        for (int q = 0; q < 3; ++q) f.size[q] = hi[q] - lo[q];
                    }
                    g_found.push_back(f);
                    log(fmt("gate: from object %llx", 0ull));
                    show(int(g_found.size()) - 1);
                    if (j % 8 == 7) WAIT(0);
                }
            } else if (k == "watch") {  // watch R SECONDS: which doors around here turn or move, and when
                struct Seen { Vector3 at; uint64_t model; Vector3 rot, pos; };
                std::vector<Seen> seen_;
                const double t0 = double(GetTickCount64());
                int changes = 0;
                for (int j = 0; double(GetTickCount64()) - t0 < double(b) * 1000; ++j) {
                    const Vector3 here = posOf(me());
                    for (const Entity e : around(here, a, What(3), 256)) {
                        if (!vh::invoke<BOOL>(0xB462B7D1CCF5FD3Eull, e)) continue;
                        const Vector3 pos = posOf(e), rot = ENTITY::GET_ENTITY_ROTATION(e, 2);
                        const uint64_t model = modelOf(e);
                        Seen* q = nullptr;
                        for (Seen& w_ : seen_) if (w_.model == model && dist3(w_.at, pos) < 6 && (!q || dist3(w_.pos, pos) < dist3(q->pos, pos))) q = &w_;
                        if (!q) {
                            seen_.push_back({pos, model, rot, pos});
                            log(fmt("gate: %.1f s sees %llx at %.1f %.1f %.1f turned %.0f %.0f %.0f, %.0f m", (double(GetTickCount64()) - t0) / 1000, static_cast<unsigned long long>(model), double(pos.x), double(pos.y), double(pos.z), double(rot.x), double(rot.y), double(rot.z), double(dist3(pos, here))));
                        } else if (fabsf(rot.x - q->rot.x) + fabsf(rot.y - q->rot.y) + fabsf(rot.z - q->rot.z) > 5 || dist3(q->pos, pos) > 0.3f) {
                            if (++changes < 60) log(fmt("gate: %.1f s MOVES %llx at %.1f %.1f %.1f turned %.0f %.0f %.0f, %.0f m", (double(GetTickCount64()) - t0) / 1000, static_cast<unsigned long long>(model), double(pos.x), double(pos.y), double(pos.z), double(rot.x), double(rot.y), double(rot.z), double(dist3(pos, here))));
                            q->rot = rot, q->pos = pos;
                        }
                    }
                    WAIT(200);
                }
            } else if (k == "count") {  // count R KIND: how steady the search is from one frame to the next
                static int set = ITEMSET::CREATE_ITEMSET(TRUE);
                for (int j = 0; j < 8; ++j) {
                    ITEMSET::_CLEAR_ITEMSET(set);
                    ENTITY::_GET_ENTITIES_NEAR_POINT(posOf(me()), a, set, int(b));
                    const int n_ = ITEMSET::GET_ITEMSET_SIZE(set);
                    int real = 0, doors = 0;
                    float far_ = 0;
                    std::string which;
                    for (int q = 0; q < n_; ++q) {
                        const Entity e = MISC::_GET_ENTITY_FROM_ITEM(ITEMSET::GET_INDEXED_ITEM_IN_ITEMSET(q, set));
                        real += exists(e), far_ = std::max(far_, dist3(posOf(e), posOf(me())));
                        if (vh::invoke<BOOL>(0xB462B7D1CCF5FD3Eull, e)) ++doors, which += fmt(" %llx", static_cast<unsigned long long>(modelOf(e)) >> 48);
                    }
                    log(fmt("gate: search %d gives %d, %d real, up to %.0f m, %d doors", j, n_, real, double(far_), doors) + which);
                    WAIT(150);
                }
            } else if (k == "at") {  // at X Y Z: every object within 3 m of a spot
                for (const float r : {3.f, 8.f}) {
                    int n_ = 0;
                    for (const Entity e : around(vec(a, b, c), r, What(3), 64)) {
                        const Vector3 pos = posOf(e), rot = ENTITY::GET_ENTITY_ROTATION(e, 2);
                        ++n_;
                        const bool door_ = vh::invoke<BOOL>(0xB462B7D1CCF5FD3Eull, e);
                        if (door_ || r < 5) log(fmt("gate: within %.0f: %llx at %.1f %.1f %.1f turned %.0f %.0f %.0f door %d handle %llx", double(r), static_cast<unsigned long long>(modelOf(e)), double(pos.x), double(pos.y), double(pos.z), double(rot.x), double(rot.y), double(rot.z), int(door_), 0ull));
                    }
                    log(fmt("gate: %d things within %.0f m", n_, double(r)));
                }
            } else if (k == "people") {  // people R: which side everyone here is on
                std::vector<Entity> all = around(posOf(me()), a, What::People, 64);
                all.push_back(me());
                for (const Entity e : all) {
                    const Vector3 pos = posOf(e);
                    log(fmt("gate: person %llx at %.0f %.0f %.0f, %.0f m, faction %08x law %08x group %08x same %d", static_cast<unsigned long long>(modelOf(e)), double(pos.x), double(pos.y), double(pos.z), double(dist3(pos, posOf(me()))),
                            vh::invoke<uint32_t>(0x5DC1ECAACB63CB15ull, e), vh::invoke<uint32_t>(0x9AB9EA8A6F0865ECull, e), uint32_t(PED::GET_PED_RELATIONSHIP_GROUP_HASH(e)), int(PED::GET_RELATIONSHIP_BETWEEN_PEDS(e, me()))));
                }
            } else if (k == "side") {  // side GROUP FACTION: puts the player on that side (hex, as text)
                unsigned g_ = 0, f_ = 0;
                sscanf(line, "%*s %x %x", &g_, &f_);
                if (g_) PED::SET_PED_RELATIONSHIP_GROUP_HASH(me(), g_);
                if (f_) log(fmt("gate: faction taken %d", int(vh::invoke<BOOL>(0xCA229D42023CE3E4ull, me(), f_ == 1 ? 0 : f_))));
                log(fmt("gate: now group %08x faction %08x", uint32_t(PED::GET_PED_RELATIONSHIP_GROUP_HASH(me())), vh::invoke<uint32_t>(0x5DC1ECAACB63CB15ull, me())));
            } else if (k == "cam") {  // cam X Y Z TX TY TZ, or cam 0 to look through the player's again
                static int cam = 0;
                float v[6] = {};
                const int got = sscanf(line, "%*s %f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
                if (got < 6) { CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0); if (cam) CAM::DESTROY_CAM(cam, FALSE); cam = 0; }
                else {
                    const Vector3 zero{};
                    if (!cam) cam = CAM::CREATE_CAMERA_WITH_PARAMS(0x19286A9u, vec(v[0], v[1], v[2]), zero, 50.0f, TRUE, 2);
                    const float dx = v[3] - v[0], dy = v[4] - v[1], dz = v[5] - v[2];
                    CAM::SET_CAM_COORD(cam, vec(v[0], v[1], v[2]), FALSE);
                    CAM::SET_CAM_ROT(cam, vec(std::atan2(dz, std::hypot(dx, dy)), 0, std::atan2(-dx, dy)), 2, FALSE);
                    CAM::SET_CAM_ACTIVE(cam, TRUE);
                    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
                }
            } else if (k == "cop") {  // cop DISTANCE SECONDS MODE: an officer in front of the player; 1: gun in hand, 2: aimed at them, 3: shoots past them
                const Vector3 p = offsetOf(me(), 0, a, 0);
                Ped o{};
                if (!spawnPed(kCrews[0].model[0], p, 0, &o)) { log("gate: no officer"); continue; }
                WAIT(300);
                ENTITY::SET_ENTITY_HEADING(o, ENTITY::GET_ENTITY_HEADING(me()) + 180);
                TASK::TASK_STAND_STILL(o, 1000);
                log(fmt("gate: officer group %08x faction %08x", uint32_t(PED::GET_PED_RELATIONSHIP_GROUP_HASH(o)), vh::invoke<uint32_t>(0x5DC1ECAACB63CB15ull, o)));
                if (int(c) >= 10) PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(o, TRUE);  // told not to react
                WAIT(1200);
                const int mode = int(c) % 10;
                if (mode) giveWeapon(me(), kPistol), WEAPON::SET_CURRENT_PED_WEAPON(me(), kPistol, TRUE, 0, FALSE, FALSE, 4);
                else WEAPON::SET_CURRENT_PED_WEAPON(me(), kUnarmed, TRUE, 0, FALSE, FALSE, 4);
                const Hash ammoType = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me(), kPistol);
                if (mode) WEAPON::SET_PED_AMMO_BY_TYPE(me(), ammoType, 100, 0);
                std::string was;
                const double t0 = double(GetTickCount64());
                while (double(GetTickCount64()) - t0 < double(b) * 1000 && exists(o)) {
                    const std::string now = fmt("combat %d talks %d armed %d moves %.0f wanted %d", int(PED::IS_PED_IN_COMBAT(o, me())), int(AUDIO::IS_AMBIENT_SPEECH_PLAYING(o)), int(WEAPON::IS_PED_ARMED(o, 4)), double(speedOf(o)), int(PLAYER::GET_PLAYER_WANTED_LEVEL(me())));
                    if (now != was) log(fmt("gate: %.1f s ", (double(GetTickCount64()) - t0) / 1000) + now + fmt(" at %.1f m", double(dist3(posOf(o), posOf(me()))))), was = now;
                    WAIT(150);
                }
                log(fmt("gate: shots %d", 100 - int(WEAPON::GET_PED_AMMO_BY_TYPE(me(), ammoType))));
                TASK::CLEAR_PED_TASKS(me(), TRUE, FALSE);
                if (exists(o)) deleteEntity(o);
            } else if (k == "cars") {  // cars R: how the cars here are locked
                for (const Entity e : around(posOf(me()), a, What::Cars, 64)) {
                    const Vector3 pos = posOf(e);
                    log(fmt("gate: car %llx at %.0f %.0f %.0f, %.0f m, police %d lock %d forme %d siren %d driver %d mine %d", static_cast<unsigned long long>(modelOf(e)), double(pos.x), double(pos.y), double(pos.z), double(dist3(pos, posOf(me()))),
                            int(vh::invoke<BOOL>(0x1A222320871FDED3ull, e)), int(VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(e)), int(vh::invoke<BOOL>(0xBE533EC3A71E2B6Eull, e, me())), int(VEHICLE::IS_VEHICLE_SIREN_ON(e)), int(exists(driverOf(e))), int(ENTITY::IS_ENTITY_A_MISSION_ENTITY(e))));
                }
            } else if (k == "show") { if (ok) show(i); }
            else if (k == "state" && ok) vh::invoke<void>(0x1DE879FD25AF2169ull, d, int(b)), log(fmt("gate: state %d", int(b)));
            else if (k == "ratio" && ok) vh::invoke<void>(0xD86113579EC79365ull, d, b, c != 0, 0), log(fmt("gate: ratio %.2f", double(b)));
            else if (k == "swing" && ok) vh::invoke<void>(0x47ED6DBD9052004Aull, d, b, c != 0), log("gate: swing");
            else if (k == "flag" && ok) vh::invoke<void>(0xE7B4FE10ADC1E3B8ull, d, Any(int(b)), c != 0), log(fmt("gate: flag %d %d", int(b), int(c)));
            else if (k == "ask" && ok) vh::invoke<void>(0x395269F19E3F424Eull, d, TRUE, int(b), int(c), 0), log(fmt("gate: asked %d %d", int(b), int(c)));
            else if (k == "auto" && ok) vh::invoke<void>(0xDD9AF6E8DA22B212ull, d, b), log(fmt("gate: automatic within %.0f m", double(b)));
            else if (k == "access" && ok) vh::invoke<void>(0x0D3F1ADC72DBF7CBull, d, int(b)), log(fmt("gate: access type %d", int(b)));
            else if (k == "crash") {  // crash X Y Z H MODE SPEED: two cars 18 m apart, set rolling towards each other
                static Vehicle cars[2];
                float h = 0, v_ = 13;
                int mode = 0;
                sscanf(line, "%*s %f %f %f %f %d %f", &a, &b, &c, &h, &mode, &v_);
                const float fx = -std::sin(h), fy = std::cos(h);
                for (int q = 0; q < 2; ++q) {
                    if (cars[q].valid() && exists(cars[q])) deleteEntity(cars[q]);
                    cars[q] = Vehicle{};
                    if (mode < 0) continue;
                    const float al = q ? 9.0f : -9.0f;
                    if (!spawnVehicle(kCars[q + 1].model, vec(a + fx * al, b + fy * al, c + 0.4f), q ? h + kPi : h, &cars[q])) { log("gate: no car"); continue; }
                    takeOver(cars[q]);
                    if (!(mode & 1)) ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(cars[q], TRUE);
                    if (!(mode & 2)) VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(cars[q], FALSE, 0, FALSE);
                    if (mode & 4) VEHICLE::SET_VEHICLE_ENGINE_ON(cars[q], TRUE, TRUE, FALSE);
                }
                if (mode >= 0 && exists(cars[0]) && exists(cars[1])) {
                    WAIT(600);
                    for (const Vehicle v : cars) {
                        if (mode & 8) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, 0, FALSE, FALSE);
                        if (mode & 16) ENTITY::FREEZE_ENTITY_POSITION(v, TRUE), ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
                        if (mode & 32) VEHICLE::SET_VEHICLE_HANDBRAKE(v, FALSE);
                    }
                    WAIT(200);
                    std::string s_;
                    for (int j = 0; j < 14; ++j) {
                        const float apart = dist3(posOf(cars[0]), posOf(cars[1]));
                        s_ += fmt(" %.1f", double(apart));
                        if (apart > 7) for (const Vehicle v : cars) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, v_, FALSE);
                        WAIT(200);
                    }
                    log(fmt("gate: crash mode %d:", mode) + s_ + fmt(" body %.3f %.3f, %.0f m from me", double(VEHICLE::GET_VEHICLE_BODY_HEALTH(cars[0])), double(VEHICLE::GET_VEHICLE_BODY_HEALTH(cars[1])), double(dist3(posOf(cars[0]), posOf(me())))));
                    float e0 = 1, e1 = 1;
                    if (sscanf(line, "%*s %*f %*f %*f %*f %*d %*f %f %f", &e0, &e1) == 2) {
                        VEHICLE::SET_VEHICLE_ENGINE_HEALTH(cars[0], e0), VEHICLE::SET_VEHICLE_ENGINE_HEALTH(cars[1], e1);
                        s_ = "";
                        for (int j = 0; j < 7; ++j) { WAIT(1800); s_ += fmt(" %.2f/%.2f", double(VEHICLE::GET_VEHICLE_ENGINE_HEALTH(cars[0])), double(VEHICLE::GET_VEHICLE_ENGINE_HEALTH(cars[1]))); }
                        const Vector3 q0 = posOf(cars[0]);
                        log(fmt("gate: engine %.2f %.2f at %.1f %.1f %.1f:", double(e0), double(e1), double(q0.x), double(q0.y), double(q0.z)) + s_);
                    }
                }
            }
            else if (k == "clothes") {  // the pieces the player wears, as Signal21.ini has them
                const uint32_t o = outfitSave(me());
                int body = 0;
                if (!g_pieceCalls.record) findPieceCalls(static_cast<const uint8_t*>(getGameBase()), &g_pieceCalls);
                const std::vector<Piece> on = o ? clothesOf(o, &body) : std::vector<Piece>{};
                std::string t;
                for (const wchar_t ch : piecesText(on)) t += char(ch);
                log(fmt("gate: clothes, %d body pieces: ", body) + t);
                if (o) outfitRelease(o);
            }
            else if (k == "wait") WAIT(int(a));
        }
        fclose(f);
        log("gate: done");
    }
}
}  // namespace
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, gateMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
