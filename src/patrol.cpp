// Signal 21: a police job for GTA VI story mode, played from the game's own stations. A ViceHook plugin (.asi).
//
// Two script fibers share the game's script thread, so nothing here needs a lock:
//   menuMain  draws the menu and the HUD every frame, runs the voices and never waits for anything;
//   jobMain   runs the calls and everything that has to wait for the game (spawning, outfits, animations).
// The menu hands slow work to jobMain with post().
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "natives.h"

namespace {

HMODULE g_module = nullptr;
double g_clock = 0;     // seconds of play since the plugin started; stands still while the game is paused
double g_nextCall = -1; // when dispatch calls next, -1 for not
float g_fade = 0, g_fadeNow = 0;  // the black over the screen: wanted, and drawn
constexpr float kPi = 3.14159265f;
const char* const kVersion = "0.5.1";

#include "common.h"
#include "data.h"
#include "core.h"
#include "outfits.h"
#include "ui.h"
#include "station.h"
#include "near.h"
#include "people.h"
#include "looks.h"
#include "call.h"
#include "chatter.h"
#include "crew.h"
#include "hostage.h"
#include "units.h"
#include "partner.h"
#include "badge.h"
#include "cases.h"
#include "menu.h"
#include "street.h"

// ---------------------------------------------------------------------------------------------- input and the two fibers

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key >= 256) return;
    const bool repeat = g_held[key] || wasDown;
    g_held[key] = !isUp;
    if (!isUp && !repeat && g_keys.size() < 16) g_keys.push_back(int(key));
}

// A call is accepted with two quick taps of the d-pad (on purpose): one alone is too easily pressed by accident while
// driving. True on the second. Two presses closer than a hand can tap are one, seen by both of the ways a pad is read.
bool doubleTap() {
    static double last = -1;
    const double gap = g_clock - last;
    if (last >= 0 && gap >= 0 && gap < 0.05) return false;
    const bool second = last >= 0 && gap >= 0 && gap < 0.6;
    last = second ? -1 : g_clock;
    if (!second) sound(L"tick", 0.7f);
    return second;
}
void menuInput() {
    if (!gameInView()) memset(g_held, 0, sizeof g_held);  // key-ups are missed while another program has the keyboard
    static Nav lastNav = Nav::None;
    static bool lastPad = false;
    static double lastAt = -1;
    std::vector<int> keys;
    keys.swap(g_keys);
    for (int k : keys) {
        const bool pad = k >= VK_GAMEPAD_A;
        if (!G.open && (k == S.menuKey || (S.padCombo && k == VK_GAMEPAD_DPAD_RIGHT && g_held[VK_GAMEPAD_LEFT_SHOULDER]))) {
            g_repeatKey = k;
            sound(M.open ? L"back" : L"ok", 0.7f);
            if (M.open) M.open = false;
            else openAt(Page::Main);
            continue;
        }
        const int grow = k == VK_OEM_PLUS || k == VK_ADD ? 1 : k == VK_OEM_MINUS || k == VK_SUBTRACT ? -1 : 0;
        if (grow && (M.open || G.open)) {
            sizeStep(grow);
            saveSettings();
            sound(L"tick", 0.5f);
            continue;
        }
        const Nav nav = navOf(k);
        if (!M.open && !G.open) {
            if (k == g_prompt.key || k == VK_GAMEPAD_DPAD_RIGHT) {
                g_repeatKey = k;
                if (!pad || g_prompt.act != Act::Accept || doubleTap()) act();
            }
            continue;
        }
        if (nav == Nav::None) continue;
        // the layer can turn one key press into a pad press as well: count it once
        if (nav == lastNav && pad != lastPad && g_clock - lastAt < 0.08) continue;
        lastNav = nav, lastPad = pad, lastAt = g_clock;
        g_repeatKey = k;
        g_repeatAt = g_clock + 0.38;
        if (G.open) garageNav(nav);
        else navigate(nav);
    }
    const Nav held = navOf(g_repeatKey);
    if ((M.open || G.open) && g_repeatKey > 0 && g_repeatKey < 256 && g_held[g_repeatKey] && (held == Nav::Up || held == Nav::Down) && g_clock >= g_repeatAt) {
        g_repeatAt = g_clock + (G.open ? 0.16 : 0.09);
        if (G.open) garageNav(held);
        else navigate(held);
    }
}
void blockKeys() {
    if (G.open) {
        blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    } else if (M.open) {
        for (int k : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_OEM_PLUS, VK_OEM_MINUS, VK_ADD, VK_SUBTRACT}) blockGameKey(k);
        blockGameInput(VH_BLOCK_PAD_NAV);
    } else if (g_prompt.act != Act::None) {
        blockGameKey(g_prompt.key);
        if (g_prompt.onFoot) blockGameInput(VH_BLOCK_PAD_NAV);
    }
}
void onOtherMenu(const char*, const char*, void*) { M.open = false; }  // ViceMenu uses the same arrow keys

void menuMain() {
    loadAll();
    loadCase();
    saveSettings();  // writes the file with every setting in it, to edit
    for (int sex = 0; sex < 2; ++sex) {
        wchar_t own[16] = {};
        if (!GetEnvironmentVariableW(kOwnOutfitVar[sex], own, 16)) continue;
        Lead& l = U.lead[sex];
        l.own = uint32_t(wcstoul(own, nullptr, 10));
        l.worn = l.own != 0;
        const Ped p = me();
        if (p.valid() && sexOf(p) == sex) l.ped = p;
        SetEnvironmentVariableW(kOwnOutfitVar[sex], nullptr);
    }
    eventSubscribe(g_module, "menu_opened", onOtherMenu, nullptr);
    if (!findOutfitCalls(static_cast<const uint8_t*>(getGameBase()), &g_outfitCalls)) log("uniform: this game build keeps its outfit lists elsewhere; one look of each kind");
    if (!g_pieceCalls.record && !findPieceCalls(static_cast<const uint8_t*>(getGameBase()), &g_pieceCalls)) log("uniform: this game build keeps its clothes differently; no uniforms");
    const uint32_t hook = getHookVersion();
    log(fmt("version %s on ViceHook %u.%u.%u, game build %d; %s opens the menu", kVersion, hook >> 16, (hook >> 8) & 255, hook & 255, int(getGameVersion()), keyLabel(S.menuKey).c_str()));
    ULONGLONG last = GetTickCount64();
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        const double dt = std::min(0.25, double(now - last) / 1000);
        last = now;
        g_clock += dt;
        readAspect();
        g_prompt = promptNow();
        menuInput();
        blockKeys();
        runRadio();
        runChatter();
        if (!CAM::IS_SCREEN_FADED_OUT()) {
            garageCamera();
            airLight();
            drawHud(float(dt));
            if (g_fadeNow < 0.98f) drawGarage();
            drawMenu(float(dt));
        }
        WAIT(0);
    }
}

void jobMain() {
    WAIT(0);
    double last = g_clock, nextSlow = 0, nextLook = 0;
    for (;;) {
        const double dt = g_clock - last;
        last = g_clock;
        const Ped p = me();
        if (p.valid() && !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
            if (g_duty && sexOf(p) != g_shiftSex) {
                if (G.open) closeGarage();
                endShiftOfOther();
            }
            if (!g_work.empty()) {
                const std::function<void()> f = std::move(g_work.front());
                g_work.pop_front();
                f();
            }
            garageTick();
            if (g_call) updateCall(dt);
            updateStreet(dt);
            updateUnits();
            updateStrips();
            updatePartner();
            keepThePeace();
            updateBadge();
            updateCase();
            updateTransfer();
            keepLit(g_myCar);
            updateGoingHome();
            if (g_clock >= nextLook) {
                nextLook = g_clock + 0.25;
                watchAhead();
                readPlates();
                courtNews();
            }
            runSuspect();
            if (g_duty && S.protect && PLAYER::GET_PLAYER_WANTED_LEVEL(p) > 0) PLAYER::CLEAR_PLAYER_WANTED_LEVEL(p);  // before a cop reacts
            if (g_clock >= nextSlow) {
                nextSlow = g_clock + 1;
                showBlips(S.blips);
                recallUniform();
                if (g_duty && S.protect) protect(true);
                if (g_duty) updateGoals();
                if (g_duty && !g_call && !(M.open && !M.stack.empty() && M.stack.back().first == Page::Warrants)) freshWarrants();
                cleanLitter();
            }
            if (g_duty && S.autoCall && !g_call && !G.open && !M.open && g_nextCall >= 0 && g_clock >= g_nextCall) {
                if (caseBusy()) g_nextCall = g_clock + 25;
                else if (g_street && g_street->away < 320) g_nextCall = g_clock + 12;  // something is already going on up the road
                else offerAny();
            }
        }
        WAIT(0);
    }
}

// Right before a reload: put the game back as it was. Nothing here may wait.
void onUnload() {
    hush();
    const Ped p = me();
    if (G.open) {
        dropCamera();
        if (exists(G.car)) deleteEntity(G.car);
    }
    if (p.valid()) ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    if (g_call) {
        if (exists(g_call->ped)) { if (g_call->ours) deleteEntity(g_call->ped); else letGoOf(g_call->ped); }
        if (exists(g_call->wheels)) { if (g_call->ours) deleteEntity(g_call->wheels); else letGoOf(g_call->wheels); }
        for (const Extra& e : g_call->extras) deleteEntity(e.ped);
        for (const Entity e : g_call->things) deleteEntity(e);
        mark(*g_call, 0);
        clearWaypoint();
        delete g_call;
        g_call = nullptr;
    }
    dropStreet(true);
    clearScene();
    if (exists(g_partner.ped)) deleteEntity(g_partner.ped);
    if (g_partner.marker) mapMarkerRemove(g_partner.marker);
    g_partner = Partner{};
    for (Unit& u : g_units) putAway(u);
    g_units.clear();
    for (const Litter& l : g_litter) deleteEntity(l.e);
    g_litter.clear();
    showBlips(false);
    dropBadge();
    if (g_duty) protect(false);
    for (Lead& l : U.lead) l.letGo();
    for (int sex = 0; sex < 2; ++sex) {
        const Lead& l = U.lead[sex];
        if (l.worn && l.own) SetEnvironmentVariableW(kOwnOutfitVar[sex], std::to_wstring(l.own).c_str());
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, menuMain);
        scriptRegisterAdditionalThread(module, jobMain);
        keyboardHandlerRegister(onKey);
        unloadHandlerRegister(module, onUnload);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
