// RadioHaptics: the car radio in the hands. A VISE plugin for GTA VI 1.0.2.1.
//
// The game mixes every radio station (and what mods play through one) into a mix channel named
// "Radio" and, 187.5 times a second, hands each channel to an output step. The DualSense's haptics
// are such a channel too, "PadHaptics", which larp-more-better (LMB) picks up in front of that step
// and sends to the pad, over USB and Bluetooth. This plugin takes the bass of the first and adds it
// to the second.
//
// The step has one caller, at +0x4e59702. Only the target of that call is changed, so LMB's own hook
// at the step's beginning is left alone and runs after ours. PadHaptics goes to sleep after a second
// of silence and is then not handed to the step at all; the block is then put into it, handed over
// from here, and taken out again.
//
// Everything is looked at before it is changed. In another build of the game nothing is done.
#include <windows.h>
#include <psapi.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "vise.h"
#include "vise_menu_ext.h"
#include "dsp.h"

#define VERSION "1.0.0"
#define GAME_STAMP 0x6AF783D4u
#define GAME_SIZE 0x0B06D000u
#define RVA_CONTEXT 0x4e596ffull      // mov rcx,rsi; call step; cmp byte [rsi+806h],1
#define RVA_STEP 0x4e59960ull
#define RVA_MANAGER 0xa924088ull      // pointer: +0x14 u32 count, +0x18 the channels, +0x1548 u32 tick
#define RVA_RADIO_ID 0xaa36936ull     // u16 each: which channel
#define RVA_PAD_ID 0xaa36944ull
#define RVA_RADIO 0xab5cdf8ull        // pointer to the radio object
#define RVA_RADIO_VT 0x61da110ull
#define CH_SIZE 0x820
#define CH_BUFFERS 0x670
#define CH_COUNT 0x7d0
#define CH_NAME 0x810
#define NAME_RADIO 0x6e24e5b7u
#define NAME_PAD 0xede2735au
static const uint8_t CALL_SITE[15] = { 0x48, 0x89, 0xF1, 0xE8, 0x59, 0x02, 0x00, 0x00, 0x80, 0xBE, 0x06, 0x08, 0x00, 0x00, 0x01 };

typedef uintptr_t (*fn_step)(uintptr_t channel);

static const vise_host_api_v1 *g_host;
static HMODULE g_self;
static uintptr_t g_game;
static fn_step g_step;
static uint8_t *g_stub;                       // jmp [rip+2]; the address it goes to is at +8
static volatile LONG g_inside, g_on, g_stop, g_whole;
static HANDLE g_thread;
static wchar_t g_ini[MAX_PATH];

// Settings: written by the worker, taken by the mixer thread when the number has changed.
static Settings g_set[2];
static volatile LONG g_set_at;

// Mixer thread only.
static Dsp g_dsp;
static float g_block[FRAME];
static int g_have;
static uint32_t g_have_tick;
static DWORD g_mixer;

// For the log.
static volatile LONG g_n_radio, g_n_mixed, g_n_woken, g_n_thread, g_peak;   // g_peak: in 1/10000

static void say(const char *fmt, ...)
{
    char t[400];
    va_list a;
    va_start(a, fmt);
    int n = snprintf(t, sizeof t, "RadioHaptics: ");
    vsnprintf(t + n, sizeof t - n, fmt, a);
    va_end(a);
    if (g_host)
        g_host->log(g_host->ctx, VISE_LOG_INFO, (vise_str_view_t){ t, strlen(t) });
}

static int peek(uintptr_t at, void *to, size_t n)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)at, to, n, &got) && got == n;
}

// ---- on the game's mixer thread ------------------------------------------------------------------
#define U32(a) (*(volatile uint32_t *)(a))
#define U16(a) (*(volatile uint16_t *)(a))
#define PTR(a) (*(volatile uintptr_t *)(a))

static uintptr_t channel(uintptr_t man, uintptr_t id_at, uint32_t name)
{
    uint32_t id = U16(g_game + id_at);
    uintptr_t all = PTR(man + 0x18);
    if (!all || id >= U32(man + 0x14))
        return 0;
    uintptr_t c = all + (uintptr_t)id * CH_SIZE;
    return U32(c + CH_NAME) == name ? c : 0;
}

static int buffers(uintptr_t c, float **l, float **r)
{
    uint32_t n = U32(c + CH_COUNT);
    *l = (float *)PTR(c + CH_BUFFERS);
    *r = n >= 2 ? (float *)PTR(c + CH_BUFFERS + 8) : *l;
    return n >= 1 && n <= 16 && *l && *r;
}

static void mix(float *l, float *r)
{
    dsp_mix(&g_dsp, &g_set[g_set_at & 1], g_block, l, r);
    g_have = 0;
}

static void radio_block(uintptr_t man, uintptr_t radio)
{
    float *l, *r, keep_l[FRAME], keep_r[FRAME];
    uint32_t tick = U32(man + 0x1548);
    if (g_have && tick - g_have_tick <= 2) {
        // the last block was not taken: PadHaptics sleeps. Hand it over from here.
        uintptr_t pad = channel(man, RVA_PAD_ID, NAME_PAD);
        if (pad && buffers(pad, &l, &r)) {
            memcpy(keep_l, l, sizeof keep_l);
            memcpy(keep_r, r, sizeof keep_r);
            memset(l, 0, sizeof keep_l);
            memset(r, 0, sizeof keep_r);
            mix(l, r);
            g_step(pad);
            memcpy(l, keep_l, sizeof keep_l);
            memcpy(r, keep_r, sizeof keep_r);
            g_n_woken++;
        }
    }
    g_have = 0;
    if (!buffers(radio, &l, &r))
        return;
    dsp_block(&g_dsp, &g_set[g_set_at & 1], l, g_block, g_on);
    g_n_radio++;
    float p = 0;
    for (int i = 0; i < FRAME; i++)
        if (fabsf(g_block[i]) > p)
            p = fabsf(g_block[i]);
    if ((LONG)(p * 10000) > g_peak)
        g_peak = (LONG)(p * 10000);
    g_have = p > 0.0005f;
    g_have_tick = tick;
}

static uintptr_t step(uintptr_t c)
{
    InterlockedIncrement(&g_inside);
    uintptr_t man = PTR(g_game + RVA_MANAGER);
    if (man && c) {
        uint32_t name = U32(c + CH_NAME);
        if (name == NAME_RADIO || name == NAME_PAD) {
            DWORD me = GetCurrentThreadId();
            if (!g_mixer)
                g_mixer = me;
            if (me != g_mixer) {
                g_n_thread++;              // not one thread after all: keep out of it
            } else if (name == NAME_RADIO) {
                if (c == channel(man, RVA_RADIO_ID, NAME_RADIO))
                    radio_block(man, c);
            } else if (g_have && c == channel(man, RVA_PAD_ID, NAME_PAD)) {
                float *l, *r;
                if (U32(man + 0x1548) - g_have_tick <= 2 && buffers(c, &l, &r)) {
                    mix(l, r);
                    g_n_mixed++;
                }
            }
        }
    }
    uintptr_t a = g_step(c);
    InterlockedDecrement(&g_inside);
    return a;
}

// ---- the call's target -----------------------------------------------------------------------------
static uintptr_t find_game(void)
{
    MEMORY_BASIC_INFORMATION mi;
    uintptr_t at = 0x10000;
    while (at < 0x7FFFFFFF0000ull && VirtualQuery((LPCVOID)at, &mi, sizeof mi) == sizeof mi) {
        uintptr_t base = (uintptr_t)mi.BaseAddress;
        at = base + mi.RegionSize;
        uint8_t h[0x400];
        uint32_t pe, stamp, size;
        if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !peek(base, h, sizeof h) ||
            h[0] != 'M' || h[1] != 'Z')
            continue;
        memcpy(&pe, h + 0x3C, 4);
        if (pe > sizeof h - 84 || memcmp(h + pe, "PE\0\0", 4) != 0)
            continue;
        memcpy(&stamp, h + pe + 8, 4);
        memcpy(&size, h + pe + 24 + 56, 4);
        if (stamp == GAME_STAMP && size == GAME_SIZE)
            return base;
    }
    return 0;
}

// The call's four bytes of distance lie inside one aligned 8: changed at once, never half.
static int retarget(int32_t from, int32_t to)
{
    uintptr_t at = g_game + RVA_CONTEXT + 4, word = at & ~7ull;
    DWORD old, old2;
    if ((at & 7) > 4 || !VirtualProtect((void *)word, 8, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    LONG64 was = *(volatile LONG64 *)word, now = was;
    memcpy((uint8_t *)&now + (at & 7), &to, 4);
    int32_t is;
    memcpy(&is, (uint8_t *)&was + (at & 7), 4);
    int ok = is == from && InterlockedCompareExchange64((volatile LONG64 *)word, now, was) == was;
    VirtualProtect((void *)word, 8, old, &old2);
    FlushInstructionCache(GetCurrentProcess(), (void *)word, 8);
    return ok;
}

static int32_t distance(uintptr_t target) { return (int32_t)(int64_t)(target - (g_game + RVA_CONTEXT + 8)); }

static uint8_t *near_page(void)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t g = si.dwAllocationGranularity, site = g_game + RVA_CONTEXT;
    for (uintptr_t d = g; d < 0x70000000; d += g) {
        for (int up = 1; up >= 0; up--) {
            MEMORY_BASIC_INFORMATION mi;
            uintptr_t a = ((up ? site + d : site - d) / g) * g;
            if (VirtualQuery((void *)a, &mi, sizeof mi) && mi.State == MEM_FREE) {
                uint8_t *p = VirtualAlloc((void *)a, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
                if (p)
                    return p;
            }
        }
    }
    return NULL;
}

static int hook_in(void)
{
    uint8_t is[sizeof CALL_SITE];
    g_game = find_game();
    if (!g_game) {
        say("this is not game build 1.0.2.1: nothing is done");
        return 0;
    }
    if (!peek(g_game + RVA_CONTEXT, is, sizeof is) || memcmp(is, CALL_SITE, sizeof is) != 0) {
        say("the game's mixer is not as expected (another mod there?): nothing is done");
        return 0;
    }
    g_step = (fn_step)(g_game + RVA_STEP);
    g_stub = near_page();
    if (!g_stub) {
        say("no memory near the game: nothing is done");
        return 0;
    }
    static const uint8_t JMP[8] = { 0xFF, 0x25, 0x02, 0, 0, 0, 0x90, 0x90 };
    uintptr_t to = (uintptr_t)&step;
    DWORD old;
    memcpy(g_stub, JMP, 8);
    memcpy(g_stub + 8, &to, 8);
    // stays writable: the address in it is put back to the game's own when the plugin goes
    if (!VirtualProtect(g_stub, 4096, PAGE_EXECUTE_READWRITE, &old) ||
        !retarget((int32_t)(RVA_STEP - RVA_CONTEXT - 8), distance((uintptr_t)g_stub))) {
        say("the game's mixer could not be changed: nothing is done");
        return 0;
    }
    return 1;
}

static void hook_out(void)
{
    if (!g_stub)
        return;
    InterlockedExchange64((volatile LONG64 *)(g_stub + 8), (LONG64)(uintptr_t)g_step);
    retarget(distance((uintptr_t)g_stub), (int32_t)(RVA_STEP - RVA_CONTEXT - 8));
    // the stub's page is never freed; wait until the mixer thread is out of this module
    Sleep(60);
    for (int i = 0; i < 100 && g_inside; i++)
        Sleep(10);
    Sleep(20);
    g_stub = NULL;
}

// ---- settings, and when it plays -------------------------------------------------------------------
static const char DEFAULT_INI[] =
    "; RadioHaptics - hudba z autoradia do DualSense / the car radio in the DualSense\r\n"
    "; Zmeny se nactou za behu, staci soubor ulozit. / Changes are read while the game runs.\r\n"
    "[RadioHaptics]\r\n"
    "; 1 = zapnuto / on, 0 = vypnuto / off\r\n"
    "enabled = 1\r\n"
    "; sila v procentech / strength in percent: 0 - 200\r\n"
    "strength = 100\r\n"
    "; 0 = cely bas rovnomerne / all of the bass, 100 = normal, 200 = jen udery / only the hits\r\n"
    "punch = 100\r\n"
    "; pasmo v Hz / the band in Hz\r\n"
    "low_hz = 30\r\n"
    "high_hz = 110\r\n"
    "; ustoupit, kdyz hra vibruje sama / step back while the game itself shakes the pad: 0 - 100\r\n"
    "duck = 80\r\n";

enum { ENABLED, STRENGTH, PUNCH, LOW, HIGH, DUCK, N_SET };
static const struct { const wchar_t *key; int def, lo, hi, step; const char *label, *help; } SET[N_SET] = {
    { L"enabled", 1, 0, 1, 1, "Radio Haptics", "Feel the bass of the car radio in the DualSense. Saved to RadioHaptics.ini." },
    { L"strength", 100, 0, 200, 10, "Strength (%)", "How strong the music is in your hands." },
    { L"punch", 100, 0, 200, 10, "Punch (%)", "0: all of the bass evenly. 200: only the hits." },
    { L"low_hz", 30, 10, 200, 5, "From (Hz)", "Sound below this is left out." },
    { L"high_hz", 110, 40, 400, 10, "To (Hz)", "Sound above this is left out. Higher: more than the bass is felt." },
    { L"duck", 80, 0, 100, 10, "Step Back For The Game (%)", "How much the music steps back while the game itself shakes the pad." },
};
static volatile LONG g_val[N_SET];
static volatile LONG g_dirty, g_reset;      // changed in the menu, not applied yet; put all back
static FILETIME g_seen;

static void apply(void)
{
    Settings s;
    s.strength = g_val[STRENGTH] / 100.0f;
    s.punch = g_val[PUNCH] / 100.0f;
    s.low = (float)g_val[LOW];
    s.high = (float)(g_val[HIGH] < g_val[LOW] + 20 ? g_val[LOW] + 20 : g_val[HIGH]);
    s.duck = g_val[DUCK] / 100.0f;
    LONG at = g_set_at + 1;
    g_set[at & 1] = s;
    InterlockedExchange(&g_set_at, at);
}

static void tell_settings(void)
{
    say("%s, strength %ld%%, punch %ld%%, %ld-%ld Hz, step back %ld%%", g_val[ENABLED] ? "on" : "off", g_val[STRENGTH],
        g_val[PUNCH], g_val[LOW], g_val[HIGH], g_val[DUCK]);
}

static int stamp(FILETIME *t)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(g_ini, GetFileExInfoStandard, &fa))
        return 0;
    *t = fa.ftLastWriteTime;
    return 1;
}

// 1: the file was read (it is new, or was changed by hand)
static int read_settings(int first)
{
    FILETIME t = { 0, 0 };
    if (!stamp(&t)) {
        if (!first)
            return 0;
        HANDLE f = CreateFileW(g_ini, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
        DWORD n;
        if (f != INVALID_HANDLE_VALUE) {
            WriteFile(f, DEFAULT_INI, sizeof DEFAULT_INI - 1, &n, NULL);
            CloseHandle(f);
        }
        stamp(&t);
    } else if (!first && CompareFileTime(&t, &g_seen) == 0) {
        return 0;
    }
    g_seen = t;
    for (int i = 0; i < N_SET; i++) {
        int v = (int)GetPrivateProfileIntW(L"RadioHaptics", SET[i].key, SET[i].def, g_ini);
        g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    }
    apply();
    tell_settings();
    return 1;
}

static void save_settings(void)
{
    int ok = 1;
    for (int i = 0; i < N_SET; i++) {
        wchar_t v[16];
        _snwprintf(v, 16, L" %ld", g_val[i]);
        ok &= WritePrivateProfileStringW(L"RadioHaptics", SET[i].key, v, g_ini) != 0;
    }
    stamp(&g_seen);
    if (!ok)
        say("the settings could not be saved (error %lu)", GetLastError());
    tell_settings();
}

// ---- the page in VISE's menu -----------------------------------------------------------------------
#define PAGE "radio_haptics"
static HMODULE g_menu;                        // the vise-menu the page is in
static const vise_menu_ext_v1 *g_ext;
static vise_menu_ext_handle_t g_page, g_row[N_SET], g_more[3];

static void VISE_CALL on_value(void *which, int32_t v)   // on the menu's thread: only note it
{
    int i = (int)(intptr_t)which;
    g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    InterlockedExchange(&g_dirty, 1);
}
static void VISE_CALL on_reset(void *u) { (void)u; InterlockedExchange(&g_reset, 1); }

// vise-menu.asi, or after a reload VISE's newest copy of it, vise-menu.<number>.<process>.asi. The
// module is held while it is used here; the caller lets it go.
static HMODULE hold_menu(void)
{
    static HMODULE all[2048];
    DWORD bytes = 0;
    HMODULE best = NULL;
    long best_n = -1;
    if (!EnumProcessModules(GetCurrentProcess(), all, sizeof all, &bytes))
        return NULL;
    for (DWORD i = 0; i < bytes / sizeof *all && i < 2048; i++) {
        wchar_t name[MAX_PATH];
        if (!GetModuleBaseNameW(GetCurrentProcess(), all[i], name, MAX_PATH) || _wcsnicmp(name, L"vise-menu.", 10) != 0)
            continue;
        long n = wcstol(name + 10, NULL, 10);    // "asi": 0
        if (n > best_n)
            best_n = n, best = all[i];
    }
    HMODULE held = NULL;
    return best && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)best, &held) ? held : NULL;
}

static void menu_show(void)
{
    if (!g_ext)
        return;
    g_ext->set_toggle_state(g_row[ENABLED], g_val[ENABLED]);
    for (int i = 1; i < N_SET; i++)
        g_ext->set_int(g_row[i], g_val[i]);
}

static void menu_in(HMODULE m)
{
    typedef const vise_menu_ext_v1 *(VISE_CALL * get_fn)(void);
    get_fn get = (get_fn)(void *)GetProcAddress(m, "vise_menu_get_ext_v1");
    const vise_menu_ext_v1 *e = get ? get() : NULL;
    g_menu = m;                                  // asked once, also when it is too old
    g_ext = NULL;
    if (!e || e->abi_major != VISE_MENU_EXT_ABI_MAJOR || e->size < offsetof(vise_menu_ext_v1, run_row)) {
        say("this vise-menu has no number rows (VISE 1.2 is needed): settings in RadioHaptics.ini only");
        return;
    }
    if (e->register_submenu(PAGE, "Radio Haptics", "Feel the car radio in the DualSense.", &g_page) != VISE_OK) {
        say("the page in VISE's menu was refused: settings in RadioHaptics.ini only");
        return;
    }
    int ok = 1;
    for (int i = 0; i < N_SET; i++) {
        if (i == ENABLED)
            ok &= e->register_toggle(PAGE, SET[i].label, SET[i].help, g_val[i], on_value, (void *)(intptr_t)i, &g_row[i]) == VISE_OK;
        else
            ok &= e->register_int(PAGE, SET[i].label, SET[i].help, g_val[i], SET[i].lo, SET[i].hi, SET[i].step, on_value,
                                  (void *)(intptr_t)i, &g_row[i]) == VISE_OK;
    }
    ok &= e->register_action(PAGE, "Reset Defaults", "Put all of these back to normal.", on_reset, NULL, &g_more[0]) == VISE_OK;
    ok &= e->register_info(PAGE, "Car radio", "off", &g_more[1]) == VISE_OK;
    g_ext = e;
    say(ok ? "settings are in VISE's menu, Extensions & Custom Menus" : "some rows in VISE's menu were refused");
}

static void menu_out(void)
{
    HMODULE m = hold_menu();
    if (m && m == g_menu && g_ext) {
        for (int i = 0; i < N_SET; i++)
            g_ext->unregister_item(g_row[i]);
        g_ext->unregister_item(g_more[0]);
        g_ext->unregister_item(g_more[1]);
        g_ext->unregister_submenu(g_page);
    }
    g_ext = NULL;
    g_menu = NULL;
    if (m)
        FreeLibrary(m);
}

// In a vehicle with its radio on? Read as the game keeps it.
static int radio_plays(void)
{
    uintptr_t r = 0, vt = 0, vehicle = 0;
    uint8_t on = 0;
    return peek(g_game + RVA_RADIO, &r, 8) && r && peek(r, &vt, 8) && vt == g_game + RVA_RADIO_VT &&
           peek(r + 0xF90, &vehicle, 8) && vehicle && peek(r + 0x1000, &on, 1) && on == 1;
}

static DWORD WINAPI worker(LPVOID unused)
{
    (void)unused;
    LONG was = 0, told = -1;
    int unsaved = 0;                             // tenths of a second since the last change in the menu
    for (int n = 0; !g_stop; n++) {
        int fresh = 0;
        if (InterlockedExchange(&g_reset, 0)) {
            for (int i = 0; i < N_SET; i++)
                g_val[i] = SET[i].def;
            g_dirty = 1;
            fresh = 1;
        }
        if (InterlockedExchange(&g_dirty, 0)) {
            apply();                             // felt at once, saved when the player is done
            unsaved = 1;
        } else if (unsaved && ++unsaved > 10) {
            unsaved = 0;
            save_settings();
        }
        if (n % 10 == 0 && !unsaved)
            fresh |= read_settings(0);
        LONG on = g_val[ENABLED] && radio_plays();
        if (on != was)
            say(on ? "the car radio is on" : "the car radio is off");
        g_on = was = on;
        if (n % 10 == 5 || fresh) {
            HMODULE m = hold_menu();
            if (m != g_menu) {
                g_menu = NULL;                   // gone, and our page with it
                g_ext = NULL;
                told = -1;
                if (m)
                    menu_in(m);
            }
            if (g_ext && fresh)
                menu_show();
            if (g_ext && told != on)
                g_ext->set_info_text(g_more[1], on ? "playing in your hands" : g_val[ENABLED] ? "off" : "turned off here");
            told = on;
            if (m)
                FreeLibrary(m);
        }
        if (n % 600 == 599 && g_n_radio) {   // a line a minute while the radio plays
            say("radio blocks %ld, added to the game's haptics %ld, sent on their own %ld, strongest %.2f%s",
                InterlockedExchange(&g_n_radio, 0), InterlockedExchange(&g_n_mixed, 0), InterlockedExchange(&g_n_woken, 0),
                InterlockedExchange(&g_peak, 0) / 10000.0, g_n_thread ? " (more than one mixer thread!)" : "");
        }
        Sleep(100);
    }
    menu_out();                                  // no more changes from there
    if (InterlockedExchange(&g_dirty, 0) || unsaved)
        save_settings();
    return 0;
}

// ---- VISE ------------------------------------------------------------------------------------------
VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info)
{
    // only `log` is used, there since the first version
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR || !host->log)
        return VISE_ERR_ABI_MISMATCH;
    if (InterlockedExchange(&g_whole, 1))
        return VISE_ERR_ALREADY_REGISTERED;
    g_host = host;
    // beside VISE's plugins, also when this module runs from VISE's copy of it
    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(g_self, exe, MAX_PATH);
    if (!n || n >= MAX_PATH - 20)
        return VISE_ERR_INTERNAL;
    wchar_t *hot = wcsstr(exe, L"\\.vise-hot"), *cut = hot ? hot : wcsrchr(exe, L'\\');
    *cut = 0;
    _snwprintf(g_ini, MAX_PATH, L"%ls\\RadioHaptics.ini", exe);
    read_settings(1);
    if (hook_in()) {
        g_thread = CreateThread(NULL, 0, worker, NULL, 0, NULL);
        say(VERSION " ready");
    }
    *info = (vise_plugin_info_v1){ sizeof *info, VISE_ABI_MAJOR, host->abi_minor < VISE_ABI_MINOR ? host->abi_minor : VISE_ABI_MINOR,
                                   { "RadioHaptics", 12 }, { VERSION, sizeof VERSION - 1 }, { "davehornik", 10 } };
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *host)
{
    (void)host;
    g_stop = 1;
    if (g_thread) {
        WaitForSingleObject(g_thread, 3000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    hook_out();
    say("stopped");
    g_host = NULL;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        g_self = self;
        DisableThreadLibraryCalls(self);
    }
    return TRUE;
}
