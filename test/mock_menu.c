// Stands in for vise-menu.asi: keeps the rows, and lets the test press them.
#include <windows.h>
#include <string.h>
#include "../vise_menu_ext.h"
typedef struct { char label[64]; int kind, v, lo, hi, step; void *fn, *user; char text[64]; } Row;
__declspec(dllexport) Row rows[32]; __declspec(dllexport) int pages, live;
static vise_status_t VISE_CALL sub(const char *p, const char *t, const char *d, vise_menu_ext_handle_t *h) { pages++; *h = 900; return VISE_OK; }
static vise_status_t VISE_CALL unsub(vise_menu_ext_handle_t h) { pages--; return VISE_OK; }
static vise_status_t add(const char *l, int k, int v, int lo, int hi, int st, void *fn, void *u, vise_menu_ext_handle_t *h) { for (int i = 1; i < 32; i++) if (!rows[i].kind) { strncpy(rows[i].label, l, 63); rows[i].kind = k; rows[i].v = v; rows[i].lo = lo; rows[i].hi = hi; rows[i].step = st; rows[i].fn = fn; rows[i].user = u; *h = i; live++; return VISE_OK; } return VISE_ERR_OUT_OF_MEMORY; }
static vise_status_t VISE_CALL act(const char *p, const char *l, const char *d, vise_menu_action_fn f, void *u, vise_menu_ext_handle_t *h) { return add(l, 1, 0, 0, 0, 0, f, u, h); }
static vise_status_t VISE_CALL tog(const char *p, const char *l, const char *d, int32_t v, vise_menu_toggle_fn f, void *u, vise_menu_ext_handle_t *h) { return add(l, 2, v, 0, 1, 1, f, u, h); }
static vise_status_t VISE_CALL num(const char *p, const char *l, const char *d, int32_t v, int32_t a, int32_t b, int32_t s, vise_menu_int_fn f, void *u, vise_menu_ext_handle_t *h) { return add(l, 3, v, a, b, s, f, u, h); }
static vise_status_t VISE_CALL info(const char *p, const char *l, const char *t, vise_menu_ext_handle_t *h) { return add(l, 4, 0, 0, 0, 0, 0, 0, h); }
static vise_status_t VISE_CALL del(vise_menu_ext_handle_t h) { rows[h].kind = 0; live--; return VISE_OK; }
static vise_status_t VISE_CALL set(vise_menu_ext_handle_t h, int32_t v) { rows[h].v = v; return VISE_OK; }
static vise_status_t VISE_CALL text(vise_menu_ext_handle_t h, const char *t) { strncpy(rows[h].text, t, 63); return VISE_OK; }
static vise_menu_ext_v1 E;
__declspec(dllexport) const vise_menu_ext_v1 *VISE_CALL vise_menu_get_ext_v1(void)
{
    E.size = sizeof E; E.abi_major = 1; E.abi_minor = 3; E.register_submenu = sub; E.unregister_submenu = unsub; E.register_action = act; E.register_toggle = tog;
    E.unregister_item = del; E.set_toggle_state = set; E.register_int = num; E.set_int = set; E.register_info = info; E.set_info_text = text; return &E;
}
