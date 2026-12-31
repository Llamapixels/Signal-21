// LooksTest.asi: a tool, not part of the mod. Lines up the suspects' outfits at Port Gellhorn PD so they can be described:
// key N shows the next eight and writes their numbers to ViceHook.log. Built by hand, never installed for play.
#define DllMain PatrolDllMain
#include "patrol.cpp"
#undef DllMain
namespace {
bool g_nextBatch = false;
void onLooksKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) { if (key == 'N' && !isUp && !wasDown) g_nextBatch = true; }
void looksMain() {
    const bool ok = findOutfitCalls(static_cast<const uint8_t*>(getGameBase()), &g_outfitCalls);
    log(fmt("looks: calls %s", ok ? "found" : "missing"));
    std::vector<Ped> shown;
    size_t m = 0;
    int at = 0;
    for (;; WAIT(0)) {
        if (!g_nextBatch) continue;
        g_nextBatch = false;
        for (const Ped p : shown) deleteEntity(p);
        shown.clear();
        if (m >= std::size(kSuspects)) { log("looks: done"); continue; }
        uint32_t list[64];
        const int n = outfitsOf(kSuspects[m], list, 64);
        std::string s = fmt("looks: model %d of %016llX has %d, showing %d:", int(m), (unsigned long long)kSuspects[m], n, at);
        for (int i = 0; i < 8 && at < n; ++i, ++at) {
            Ped p;
            if (!spawnPed(kSuspects[m], vec(-6228.3f - 3.4f + 0.97f * float(i), 3090.6f, 5.2f), 0, &p)) continue;
            ENTITY::SET_ENTITY_HEADING(p, 3.1416f);
            calm(p);
            TASK::TASK_STAND_STILL(p, 600000);
            OutfitRequest q;
            bool on = requestOutfit(kSuspects[m], list[at], &q);
            for (int k = 0; on && k < 200 && !outfitLoaded(q); ++k) WAIT(20);
            on = on && outfitLoaded(q) && wearOutfit(p, q);
            s += fmt(" %08X%s", list[at], on ? "" : "(no)");
            shown.push_back(p);
        }
        if (at >= n) at = 0, ++m;
        log(s);
    }
}
}  // namespace
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, looksMain), keyboardHandlerRegister(onLooksKey);
    else if (reason == DLL_PROCESS_DETACH) keyboardHandlerUnregister(onLooksKey), scriptUnregister(module);
    return TRUE;
}
