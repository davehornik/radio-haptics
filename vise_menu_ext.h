/* From VISE v1.2.0, plugins/vise-menu/src/plugin_menu_registry.hpp (MIT, github.com/letilav0/VISE). */
#pragma once
#include "vise.h"
#define VISE_MENU_EXT_ABI_MAJOR 1
#define VISE_MENU_EXT_ABI_MINOR 3

typedef uint64_t vise_menu_ext_handle_t;

typedef void (VISE_CALL *vise_menu_action_fn)(void* user);
typedef void (VISE_CALL *vise_menu_toggle_fn)(void* user, int32_t enabled);
/* Number and list rows. A list passes the chosen option's index. */
typedef void (VISE_CALL *vise_menu_int_fn)(void* user, int32_t value);
typedef void (VISE_CALL *vise_menu_float_fn)(void* user, float value);

/*
 * Append-only C11 extension vtable exported by vise-menu.asi via
 * `vise_menu_get_ext_v1()`. Allows third-party C++ .asi plugins to mount
 * custom submenus, actions, toggles, numbers, lists and headings inside vise-menu without touching
 * sdk/include/vise.h or building their own D3D11 overlay.
 */
typedef struct vise_menu_ext_v1 {
    uint32_t size;
    uint16_t abi_major;
    uint16_t abi_minor;

    vise_status_t (VISE_CALL *register_submenu)(
        const char* page_id,
        const char* title,
        const char* description,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *unregister_submenu)(
        vise_menu_ext_handle_t handle);

    vise_status_t (VISE_CALL *register_action)(
        const char* page_id,
        const char* label,
        const char* description,
        vise_menu_action_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *register_toggle)(
        const char* page_id,
        const char* label,
        const char* description,
        int32_t initial_value,
        vise_menu_toggle_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *unregister_item)(
        vise_menu_ext_handle_t handle);

    vise_status_t (VISE_CALL *set_toggle_state)(
        vise_menu_ext_handle_t handle,
        int32_t enabled);

    /* --- Appended in menu extension ABI 1.1 --- */

    /* 1 while the vise-menu overlay is open (it takes the keyboard and pad
     * then), 0 while it is closed or not running. Safe to call from any
     * thread. Check ext->size covers this field before calling it on a
     * vise-menu that may be older. */
    int32_t (VISE_CALL *is_menu_open)(void);

    /* --- Appended in menu extension ABI 1.2 ---
     * Check ext->size covers a field before calling it on an older vise-menu.
     * unregister_item removes these rows too. Setting a value from code does
     * not call fn. */

    vise_status_t (VISE_CALL *register_int)(
        const char* page_id,
        const char* label,
        const char* description,
        int32_t initial_value,
        int32_t min_value,
        int32_t max_value,
        int32_t step,
        vise_menu_int_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *register_float)(
        const char* page_id,
        const char* label,
        const char* description,
        float initial_value,
        float min_value,
        float max_value,
        float step,
        vise_menu_float_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    /* 1 to 64 options, copied during the call. */
    vise_status_t (VISE_CALL *register_list)(
        const char* page_id,
        const char* label,
        const char* description,
        const char* const* options,
        uint32_t option_count,
        int32_t initial_index,
        vise_menu_int_fn fn,
        void* user,
        vise_menu_ext_handle_t* out_handle);

    /* A heading between rows. It cannot be selected. */
    vise_status_t (VISE_CALL *register_header)(
        const char* page_id,
        const char* label,
        vise_menu_ext_handle_t* out_handle);

    vise_status_t (VISE_CALL *set_int)(vise_menu_ext_handle_t handle, int32_t value);
    vise_status_t (VISE_CALL *set_float)(vise_menu_ext_handle_t handle, float value);
    vise_status_t (VISE_CALL *set_list_index)(vise_menu_ext_handle_t handle, int32_t index);

    /* A read-only row: the label on the left, `text` on the right. It does
       nothing when selected. Change the text with set_info_text. */
    vise_status_t (VISE_CALL *register_info)(
        const char* page_id,
        const char* label,
        const char* text,
        vise_menu_ext_handle_t* out_handle);

    /* Only for an info row. Does not call back. */
    vise_status_t (VISE_CALL *set_info_text)(vise_menu_ext_handle_t handle, const char* text);

    /* For any row a plugin registered, headings included. A label cannot be empty. */
    vise_status_t (VISE_CALL *set_label)(vise_menu_ext_handle_t handle, const char* label);
    vise_status_t (VISE_CALL *set_description)(vise_menu_ext_handle_t handle, const char* description);

    /* visible 0 hides the row and any other value shows it. A hidden row keeps
       its value and handle and still counts towards the item limit. */
    vise_status_t (VISE_CALL *set_visible)(vise_menu_ext_handle_t handle, int32_t visible);

    /* --- Appended in menu extension ABI 1.3 ---
     * Check ext->size covers a field before calling it on an older vise-menu. */

    /* Queues a stable row id (e.g. "self/god_mode") to run on the overlay/menu
     * tick through the exact same path as a key binding. Safe to call from any
     * thread. Returns VISE_OK when accepted, VISE_ERR_INVALID_ARG on an invalid
     * row_id, VISE_ERR_OUT_OF_MEMORY if the queue is full, or
     * VISE_ERR_UNAVAILABLE when the menu runtime is not active. */
    vise_status_t (VISE_CALL *run_row)(const char* row_id);

    /* Reads the current boolean state of a Toggle row by stable row_id without
     * duplicating trainer internals. Writes 0 or 1 to *out_enabled. Returns
     * VISE_OK on success, VISE_ERR_INVALID_ARG on bad arguments,
     * VISE_ERR_NOT_FOUND if no toggle row with that id exists, or
     * VISE_ERR_UNAVAILABLE when the menu runtime is not active. */
    vise_status_t (VISE_CALL *get_row_toggle_state)(
        const char* row_id,
        int32_t* out_enabled);
} vise_menu_ext_v1;
