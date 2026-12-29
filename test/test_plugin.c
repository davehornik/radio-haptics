// Loads the built plugin into a made-up game (same addresses, a recording of the real Radio channel)
// and plays LMB's part: what it would send to the pad is what is checked.
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "../vise.h"
static int bad;
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
static uint8_t *G, *man, *chans, *radio_obj; static float buf[3][256], heard[256]; static int pad_calls; static char logs[16384];
static uintptr_t pad, radio;
static uintptr_t lmb_step(uintptr_t c) { if (c == pad) { pad_calls++; memcpy(heard, buf[1], sizeof heard); } return 77; }
static void VISE_CALL log_(void *x, vise_log_level_t l, vise_str_view_t m) { (void)x; (void)l; strncat(logs, m.data, m.len); strcat(logs, "\n"); }
typedef uintptr_t (*call_t)(uintptr_t);
static float *song; static int blocks;
typedef struct { float peak, rms; int calls_ok; } R;
static uint32_t *tick;
// one mixer tick; own: the level of the game's own haptics, awake: PadHaptics is handed to the step by the game
static int ticks(call_t call, int from, int n, int awake, float own, R *r)
{
    double s = 0; r->peak = 0; r->calls_ok = 1;
    for (int i = 0; i < n; i++) {
        ++*tick; int c0 = pad_calls; memset(heard, 0, sizeof heard);
        memcpy(buf[0], song + ((from + i) % blocks) * 256, 1024);
        for (int k = 0; k < 256; k++) buf[1][k] = buf[2][k] = awake ? own : 0.123f;
        if (call(radio) != 77) r->calls_ok = 0;
        if (awake) call(pad); else for (int k = 0; k < 256; k++) if (buf[1][k] != 0.123f || buf[2][k] != 0.123f) r->calls_ok = 0;   // put back
        if (pad_calls - c0 > (awake && i == 0 ? 2 : 1)) r->calls_ok = 0;   // waking up: the block still waiting goes first
        if (awake && i > 0 && pad_calls - c0 != 1) r->calls_ok = 0;
        for (int k = 0; k < 256; k++) { float h = heard[k] - (awake ? own : 0); s += h * h; if (fabsf(h) > r->peak) r->peak = fabsf(h); }
    }
    r->rms = (float)sqrt(s / n / 256); return pad_calls;
}
int main(int argc, char **argv)
{
    (void)argc; FILE *f = fopen(argv[2], "rb"); fseek(f, 0, SEEK_END); blocks = ftell(f) / 1024; rewind(f); song = malloc(blocks * 1024); fread(song, 1024, blocks, f); fclose(f);
    vise_host_api_v1 host = { 0 }; host.size = sizeof host; host.abi_major = 1; host.abi_minor = 5; host.log = log_;
    vise_plugin_info_v1 info; HMODULE m = LoadLibraryA(argv[1]); 
    vise_plugin_entry_fn init = (void *)GetProcAddress(m, "vise_plugin_init"); vise_plugin_shutdown_fn down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    OK(init && down);
    OK(init(&host, &info) == VISE_OK && strstr(logs, "not game build")); down(&host); FreeLibrary(m); logs[0] = 0;
    G = VirtualAlloc(NULL, 0x0B06D000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    uint32_t pe = 0x80, st = 0x6AF783D4, sz = 0x0B06D000; memcpy(G, "MZ", 2); memcpy(G + 0x3C, &pe, 4); memcpy(G + pe, "PE\0\0", 4); memcpy(G + pe + 8, &st, 4); memcpy(G + pe + 80, &sz, 4);
    m = LoadLibraryA(argv[1]); init = (void *)GetProcAddress(m, "vise_plugin_init"); down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    OK(init(&host, &info) == VISE_OK && strstr(logs, "not as expected")); down(&host); FreeLibrary(m); logs[0] = 0;
    static const uint8_t ctx[] = { 0x48,0x89,0xF1,0xE8,0x59,2,0,0,0x80,0xBE,6,8,0,0,1, 0x48,0x83,0xC4,0x20,0x5E,0xC3 }, in[] = { 0x56,0x48,0x83,0xEC,0x20,0x48,0x89,0xCE,0xFF,0x25,0,0,0,0 };
    memcpy(G + 0x4e596ff, ctx, sizeof ctx); uint8_t *e = G + 0x1000; memcpy(e, in, sizeof in); void *t = G + 0x4e596ff; memcpy(e + sizeof in, &t, 8);
    static const uint8_t j[] = { 0xFF,0x25,0,0,0,0 }; memcpy(G + 0x4e59960, j, 6); t = lmb_step; memcpy(G + 0x4e59966, &t, 8);
    call_t call = (call_t)e; man = calloc(1, 0x2000); chans = calloc(4, 0x820); radio_obj = calloc(1, 0x2000);
    *(void **)(G + 0xa924088) = man; *(uint32_t *)(man + 0x14) = 4; *(void **)(man + 0x18) = chans; tick = (uint32_t *)(man + 0x1548);
    *(uint16_t *)(G + 0xaa36936) = 1; *(uint16_t *)(G + 0xaa36944) = 2; radio = (uintptr_t)chans + 0x820; pad = radio + 0x820;
    *(uint32_t *)(radio + 0x810) = 0x6e24e5b7; *(uint32_t *)(radio + 0x7d0) = 1; *(void **)(radio + 0x670) = buf[0];
    *(uint32_t *)(pad + 0x810) = 0xede2735a; *(uint32_t *)(pad + 0x7d0) = 2; *(void **)(pad + 0x670) = buf[1]; *(void **)(pad + 0x678) = buf[2];
    *(void **)(G + 0xab5cdf8) = radio_obj; *(void **)radio_obj = G + 0x61da110;
    R r; ticks(call, 0, 100, 0, 0, &r); OK(r.calls_ok && r.peak == 0);
    uint8_t before[21]; memcpy(before, G + 0x4e596ff, 21);
    char ini[MAX_PATH]; GetModuleFileNameA(NULL, ini, MAX_PATH); strcpy(strrchr(ini, '\\') + 1, "RadioHaptics.ini"); 
    m = LoadLibraryA(argv[1]); init = (void *)GetProcAddress(m, "vise_plugin_init"); down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    OK(init(&host, &info) == VISE_OK && strstr(logs, "ready")); OK(memcmp(before, G + 0x4e596ff, 21) != 0);
    OK(GetFileAttributesA(ini) != INVALID_FILE_ATTRIBUTES);
    Sleep(250); ticks(call, 0, 600, 0, 0, &r); printf("     on foot: peak %.4f\n", r.peak); OK(r.calls_ok && r.peak == 0);
    *(void **)(radio_obj + 0xF90) = man; radio_obj[0x1000] = 1; Sleep(250);
    ticks(call, 0, 400, 0, 0, &r); ticks(call, 400, 2000, 0, 0, &r); ticks(call, 400, 2000, 0, 0, &r); printf("     in the car, channel asleep: peak %.3f rms %.3f\n", r.peak, r.rms); float full = r.rms; OK(r.calls_ok && r.peak > 0.12f && r.peak < 0.6f);
    ticks(call, 400, 2000, 1, 0, &r); printf("     channel awake, game quiet:  peak %.3f rms %.3f\n", r.peak, r.rms); OK(r.calls_ok && fabsf(r.rms - full) < 0.02f * full);
    ticks(call, 400, 2000, 1, 0.3f, &r); printf("     game shakes at 0.3:         peak %.3f rms %.3f\n", r.peak, r.rms); OK(r.calls_ok && r.rms < 0.4f * full);
    WritePrivateProfileStringA("RadioHaptics", "strength", "50", ini); Sleep(1300); ticks(call, 0, 300, 0, 0, &r);
    ticks(call, 400, 2000, 0, 0, &r); printf("     strength 50 while running:  peak %.3f rms %.3f\n", r.peak, r.rms); OK(r.rms < 0.62f * full && r.rms > 0.4f * full);
    LARGE_INTEGER a, b, q; QueryPerformanceFrequency(&q); QueryPerformanceCounter(&a); ticks(call, 0, 2000, 0, 0, &r); QueryPerformanceCounter(&b); printf("     cost per tick: %.0f us of 5333\n", (b.QuadPart - a.QuadPart) * 1e6 / q.QuadPart / 2000);
    radio_obj[0x1000] = 0; Sleep(250); ticks(call, 0, 200, 0, 0, &r); ticks(call, 0, 600, 0, 0, &r); printf("     radio off: peak %.4f\n", r.peak); OK(r.peak < 0.001f);
    for (int i = 0; i < 1024 / 4; i++) buf[0][i] = NAN; radio_obj[0x1000] = 1; Sleep(200); float *keep = song; song = calloc(blocks, 1024); for (int i = 0; i < 256 * 20; i++) song[i] = i % 3 ? NAN : INFINITY; ticks(call, 0, 60, 0, 0, &r); song = keep; ticks(call, 0, 800, 0, 0, &r); printf("     after a broken input: peak %.3f\n", r.peak); OK(r.peak > 0.02f && r.peak < 0.6f);
    down(&host); OK(memcmp(before, G + 0x4e596ff, 21) == 0); FreeLibrary(m); ticks(call, 0, 100, 0, 0, &r); OK(r.calls_ok && r.peak == 0);
    m = LoadLibraryA(argv[1]); init = (void *)GetProcAddress(m, "vise_plugin_init"); down = (void *)GetProcAddress(m, "vise_plugin_shutdown"); OK(init(&host, &info) == VISE_OK); Sleep(250); ticks(call, 0, 1500, 0, 0, &r); OK(r.calls_ok && r.peak > 0.05f); down(&host); FreeLibrary(m);
    printf("---log\n%s---\n%d failed\n", logs, bad); return bad != 0;
}
