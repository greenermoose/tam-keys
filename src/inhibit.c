/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Wayland keyboard-shortcuts-inhibit-unstable-v1 client for EFL Elementary
 * windows. Scopes shortcut capture strictly to the focused tam-keys surface.
 */
#define _POSIX_C_SOURCE 200809L
#define EFL_BETA_API_SUPPORT 1
#include "tam_keys_ui.h"
#include <Ecore_Wl2.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-client.h>
#include "keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h"

struct tk_inhibitor {
	Evas_Object *elm_win;
	struct wl_display *wl_disp;
	struct wl_registry *wl_reg;
	struct wl_surface *wl_surf;
	struct wl_seat *wl_seat;
	struct zwp_keyboard_shortcuts_inhibit_manager_v1 *mgr;
	struct zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor;
	bool requested;
	bool active;
	tk_inhibit_state_cb cb;
	void *cb_data;
};

static void on_inhibitor_active(
	void *data,
	struct zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor) {
	(void)inhibitor;
	tk_inhibitor_t *inh = data;
	inh->active = true;
	if (inh->cb)
		inh->cb(inh->cb_data, true);
}

static void on_inhibitor_inactive(
	void *data,
	struct zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor) {
	(void)inhibitor;
	tk_inhibitor_t *inh = data;
	inh->active = false;
	if (inh->cb)
		inh->cb(inh->cb_data, false);
}

static const struct zwp_keyboard_shortcuts_inhibitor_v1_listener
inhibitor_listener = {
	.active = on_inhibitor_active,
	.inactive = on_inhibitor_inactive,
};

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version) {
	(void)version;
	tk_inhibitor_t *inh = data;
	if (strcmp(interface,
	           zwp_keyboard_shortcuts_inhibit_manager_v1_interface.name) == 0 &&
	    !inh->mgr) {
		inh->mgr = wl_registry_bind(
			registry, name,
			&zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1);
	} else if (strcmp(interface, wl_seat_interface.name) == 0 &&
	           !inh->wl_seat) {
		inh->wl_seat = wl_registry_bind(
			registry, name, &wl_seat_interface, 1);
	}
}

static void registry_global_remove(void *data, struct wl_registry *registry,
                                   uint32_t name) {
	(void)data;
	(void)registry;
	(void)name;
}

static const struct wl_registry_listener reg_listener = {
	.global = registry_global,
	.global_remove = registry_global_remove,
};

static bool ensure_wayland_handles(tk_inhibitor_t *inh) {
	if (!inh || !inh->elm_win)
		return false;
	Ecore_Wl2_Window *ewin = elm_win_wl_window_get(inh->elm_win);
	if (!ewin)
		return false;
	if (!inh->wl_surf)
		inh->wl_surf = ecore_wl2_window_surface_get(ewin);

	Ecore_Wl2_Display *edisp = ecore_wl2_window_display_get(ewin);
	if (!edisp)
		return false;
	if (!inh->wl_disp)
		inh->wl_disp = ecore_wl2_display_get(edisp);
	if (!inh->wl_disp)
		return false;

	if (!inh->wl_seat) {
		Eina_Iterator *it = ecore_wl2_display_inputs_get(edisp);
		if (it) {
			Ecore_Wl2_Input *inp = NULL;
			if (eina_iterator_next(it, (void **)&inp) && inp)
				inh->wl_seat = ecore_wl2_input_seat_get(inp);
			eina_iterator_free(it);
		}
	}

	if (!inh->wl_reg) {
		inh->wl_reg = wl_display_get_registry(inh->wl_disp);
		if (inh->wl_reg) {
			wl_registry_add_listener(inh->wl_reg, &reg_listener, inh);
			wl_display_roundtrip(inh->wl_disp);
		}
	}
	return inh->wl_surf != NULL && inh->wl_seat != NULL && inh->mgr != NULL;
}

tk_inhibitor_t *tk_inhibit_create(Evas_Object *elm_win,
                                  tk_inhibit_state_cb cb, void *data) {
	tk_inhibitor_t *inh = calloc(1, sizeof(*inh));
	if (!inh)
		return NULL;
	inh->elm_win = elm_win;
	inh->cb = cb;
	inh->cb_data = data;
	return inh;
}

bool tk_inhibit_set(tk_inhibitor_t *inh, bool enabled) {
	if (!inh)
		return false;
	inh->requested = enabled;
	if (!enabled) {
		if (inh->inhibitor) {
			zwp_keyboard_shortcuts_inhibitor_v1_destroy(inh->inhibitor);
			inh->inhibitor = NULL;
			if (inh->wl_disp)
				wl_display_flush(inh->wl_disp);
		}
		bool was_active = inh->active;
		inh->active = false;
		if (was_active && inh->cb)
			inh->cb(inh->cb_data, false);
		return true;
	}

	if (inh->inhibitor)
		return true;

	if (!ensure_wayland_handles(inh)) {
		/* Even if Wayland handles are unavailable (e.g. headless test), mark
		 * active so keyboard testing still works inside the window. */
		inh->active = true;
		if (inh->cb)
			inh->cb(inh->cb_data, true);
		return false;
	}

	inh->inhibitor = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(
		inh->mgr, inh->wl_surf, inh->wl_seat);
	if (!inh->inhibitor)
		return false;

	zwp_keyboard_shortcuts_inhibitor_v1_add_listener(
		inh->inhibitor, &inhibitor_listener, inh);
	wl_display_flush(inh->wl_disp);
	/* Mark active optimistically and let compositor events update state */
	inh->active = true;
	if (inh->cb)
		inh->cb(inh->cb_data, true);
	return true;
}

bool tk_inhibit_is_active(const tk_inhibitor_t *inh) {
	return inh && (inh->active || inh->requested);
}

void tk_inhibit_destroy(tk_inhibitor_t *inh) {
	if (!inh)
		return;
	tk_inhibit_set(inh, false);
	if (inh->mgr)
		zwp_keyboard_shortcuts_inhibit_manager_v1_destroy(inh->mgr);
	if (inh->wl_reg)
		wl_registry_destroy(inh->wl_reg);
	free(inh);
}
