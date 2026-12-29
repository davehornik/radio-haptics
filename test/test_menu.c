#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include "../vise_menu_ext.h"
static int bad; static char logs[16384];
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
typedef struct { char label[64]; int kind, v, lo, hi, step; void *fn, *user; char text[64]; } Row;
static void VISE_CALL log_(void *x, vise_log_level_t l, vise_str_view_t m) { (void)x; (void)l; strncat(logs, m.data, m.len); strcat(logs, "\n"); }
static Row *R; static Row *row(const char *l) { for (int i = 1; i < 32; i++) if (R[i].kind && strstr(R[i].label, l)) return &R[i]; static Row none; return &none; }
static void press(const char *l, int v) { Row *r = row(l); r->v = v; if (r->fn) ((vise_menu_int_fn)r->fn)(r->user, v); }
int main(void)
{
    char ini[MAX_PATH]; GetModuleFileNameA(NULL, ini, MAX_PATH); strcpy(strrchr(ini, '\\') + 1, "RadioHaptics.ini"); DeleteFileA(ini);
    // just enough of a game for the plugin to start
    uint8_t *G = VirtualAlloc(NULL, 0x0B06D000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); uint32_t pe = 0x80, st = 0x6AF783D4, sz = 0x0B06D000;
    memcpy(G, "MZ", 2); memcpy(G + 0x3C, &pe, 4); memcpy(G + pe, "PE\0\0", 4); memcpy(G + pe + 8, &st, 4); memcpy(G + pe + 80, &sz, 4);
    static const uint8_t ctx[] = { 0x48,0x89,0xF1,0xE8,0x59,2,0,0,0x80,0xBE,6,8,0,0,1 }; memcpy(G + 0x4e596ff, ctx, sizeof ctx);
    vise_host_api_v1 host = { 0 }; host.size = sizeof host; host.abi_major = 1; host.abi_minor = 11; host.log = log_; vise_plugin_info_v1 info;
    HMODULE m = LoadLibraryA("RadioHaptics.asi"); vise_plugin_entry_fn init = (void *)GetProcAddress(m, "vise_plugin_init"); vise_plugin_shutdown_fn down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    OK(init(&host, &info) == VISE_OK); Sleep(900); OK(strstr(logs, "ready") && !strstr(logs, "menu"));    // no menu yet: fine
    HMODULE a = LoadLibraryA("vise-menu.asi"); R = (Row *)GetProcAddress(a, "rows"); int *pa = (int *)GetProcAddress(a, "pages"), *la = (int *)GetProcAddress(a, "live");
    Sleep(1300); OK(*pa == 1 && *la == 8); OK(row("Strength")->v == 100 && row("Strength")->hi == 200 && row("Radio Haptics")->v == 1);
    press("Strength", 150); press("Strength", 160); press("Radio Haptics", 0); Sleep(200); OK(GetPrivateProfileIntA("RadioHaptics", "strength", 0, ini) == 100);   // saved a second later
    Sleep(1500); OK(GetPrivateProfileIntA("RadioHaptics", "strength", 0, ini) == 160 && GetPrivateProfileIntA("RadioHaptics", "enabled", 9, ini) == 0);
    FILE *f = fopen(ini, "rb"); static char t[2000]; fread(t, 1, 1999, f); fclose(f); OK(strstr(t, "; Zmeny se nactou") && strstr(t, "strength = 160"));
    WritePrivateProfileStringA("RadioHaptics", "punch", "40", ini); Sleep(1300); OK(row("Punch")->v == 40 && row("Strength")->v == 160);   // by hand: shown in the menu
    ((vise_menu_action_fn)row("Reset")->fn)(NULL); Sleep(300); OK(row("Strength")->v == 100 && row("Punch")->v == 100 && row("Radio Haptics")->v == 1); Sleep(1400); OK(GetPrivateProfileIntA("RadioHaptics", "punch", 0, ini) == 100);
    HMODULE b = LoadLibraryA("vise-menu.3.99.asi"); R = (Row *)GetProcAddress(b, "rows"); int *pb = (int *)GetProcAddress(b, "pages"), *lb = (int *)GetProcAddress(b, "live"); Sleep(1300); OK(*pb == 1 && *lb == 8);   // the menu was reloaded
    press("Step Back", 30); down(&host); OK(*pb == 0 && *lb == 0); OK(GetPrivateProfileIntA("RadioHaptics", "duck", 0, ini) == 30);   // a change just before the end is kept
    OK(memcmp(G + 0x4e596ff, ctx, sizeof ctx) == 0); FreeLibrary(m); OK(!GetModuleHandleA("RadioHaptics.asi"));
    FreeLibrary(b); OK(!GetModuleHandleA("vise-menu.3.99.asi"));   // nothing keeps the menu's module
    printf("---log\n%s---\n%d failed\n", logs, bad); return bad != 0;
}
