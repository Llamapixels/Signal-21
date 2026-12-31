// CuffTest.asi: a tool, not part of the mod. Lines up pairs in the middle of the handcuffing, each placed another way,
// to find how officer and suspect belong together. Reads cuff.txt (first line x y z, then "side ahead turn phase" per pair)
// next to the path in CUFF_FILE whenever it changes. Built by hand, never installed for play.
#define DllMain PatrolDllMain
#include "patrol.cpp"
#undef DllMain
#include <sys/stat.h>
namespace {
void cuffMain() {
    std::vector<Ped> shown;
    static AnimParams a[24];
    time_t seen = 0;
    for (;; WAIT(300)) {
        struct _stat64 st;
        if (_stat64(CUFF_FILE, &st) || st.st_mtime == seen) continue;
        seen = st.st_mtime;
        for (const Ped p : shown) deleteEntity(p);
        shown.clear();
        FILE* f = fopen(CUFF_FILE, "r");
        if (!f) continue;
        float x, y, z;
        if (fscanf(f, "%f %f %f", &x, &y, &z) != 3) { fclose(f); continue; }
        STREAMING::REQUEST_ANIM_DICT(int(kCuffDict));
        for (int i = 0; i < 60 && !STREAMING::HAS_ANIM_DICT_LOADED(int(kCuffDict)); ++i) WAIT(50);
        float side, ahead, turned, phase;
        for (int i = 0; i < 12 && fscanf(f, "%f %f %f %f", &side, &ahead, &turned, &phase) == 4; ++i) {
            const float px = x + 1.9f * float(i % 6), py = y - 3.0f * float(i / 6);
            Ped o, s;
            if (!spawnPed(kCrews[0].model[0], vec(px, py, z), 0, &o)) continue;
            calm(o), face(o, 0);
            if (!spawnPed(kSuspects[0], vec(px + side, py + ahead, z), turned * kPi / 180, &s)) { deleteEntity(o); continue; }
            calm(s), face(s, turned * kPi / 180);
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(o, s, FALSE);
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(s, o, FALSE);
            for (const Ped p : {o, s}) ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
            ENTITY::SET_ENTITY_COORDS(o, vec(px, py, z), FALSE, FALSE, FALSE, FALSE, -1);
            ENTITY::SET_ENTITY_COORDS(s, vec(px + side, py + ahead, z), FALSE, FALSE, FALSE, FALSE, -1);
            WAIT(100);
            face(o, 0), face(s, turned * kPi / 180);
            for (int k = 0; k < 2; ++k) {
                AnimParams& q = a[i * 2 + k];
                q = AnimParams{};
                q.dict = kCuffDict, q.clip = k ? kCuffSuspect : kCuffOfficer, q.duration = -1, q.flags = 2, q.phase = phase, q.rate = 0;
                TASK::PLAY_ENTITY_SCRIPTED_ANIM(k ? s : o, Any(&q));
            }
            shown.push_back(o), shown.push_back(s);
        }
        fclose(f);
        log(fmt("cuff: %d people", int(shown.size())));
    }
}
}  // namespace
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, cuffMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
