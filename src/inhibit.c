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
	struct wl_surface *wl_surf;
	struct wl_seat *wl_seat;
	bool own_seat; /* bound here (not borrowed from ecore_wl2) */
	struct zwp_keyboard_shortcuts_inhibit_manager_v1 *mgr;
	struct zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor;
	bool probed;
	bool active; /* only what the compositor has confirmed */
	tk_inhibit_state_cb cb;
	void *cb_data;
};

static void set_active(tk_inhibitor_t *inh, bool active) {
	if (inh->active == active)
		return;
	inh->active = active;
	if (inh->cb)
		inh->cb(inh->cb_data, active);
}

static void on_inhibitor_active(
	void *data,
	struct zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor) {
	(void)inhibitor;
	set_active(data, true);
}

static void on_inhibitor_inactive(
	void *data,
	struct zwp_keyboard_shortcuts_inhibitor_v1 *inhibitor) {
	(void)inhibitor;
	set_active(data, false);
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

/*
 * Bind globals on a private queue so the roundtrip does not dispatch
 * ecore_wl2's pending events from inside this call; then move the bound
 * objects to the default queue, which ecore_wl2 dispatches.
 */
static void bind_globals(tk_inhibitor_t *inh) {
	bool want_seat = (inh->wl_seat == NULL);
	struct wl_event_queue *q = wl_display_create_queue(inh->wl_disp);
	if (!q)
		return;
	struct wl_display *wrapped = wl_proxy_create_wrapper(inh->wl_disp);
	if (!wrapped) {
		wl_event_queue_destroy(q);
		return;
	}
	wl_proxy_set_queue((struct wl_proxy *)wrapped, q);
	struct wl_registry *reg = wl_display_get_registry(wrapped);
	wl_proxy_wrapper_destroy(wrapped);
	if (reg) {
		/* registry_global binds a seat only when ecore_wl2 gave none. */
		wl_registry_add_listener(reg, &reg_listener, inh);
		wl_display_roundtrip_queue(inh->wl_disp, q);
		wl_registry_destroy(reg);
	}
	if (inh->mgr)
		wl_proxy_set_queue((struct wl_proxy *)inh->mgr, NULL);
	if (want_seat && inh->wl_seat) {
		wl_proxy_set_queue((struct wl_proxy *)inh->wl_seat, NULL);
		inh->own_seat = true;
	}
	wl_event_queue_destroy(q);
}

static void probe(tk_inhibitor_t *inh) {
	if (inh->probed)
		return;
	Ecore_Wl2_Window *ewin = elm_win_wl_window_get(inh->elm_win);
	if (!ewin)
		return;
	Ecore_Wl2_Display *edisp = ecore_wl2_window_display_get(ewin);
	if (!edisp)
		return;
	inh->probed = true;
	inh->wl_surf = ecore_wl2_window_surface_get(ewin);
	inh->wl_disp = ecore_wl2_display_get(edisp);
	if (!inh->wl_surf || !inh->wl_disp)
		return;

	Eina_Iterator *it = ecore_wl2_display_inputs_get(edisp);
	if (it) {
		Ecore_Wl2_Input *inp = NULL;
		if (eina_iterator_next(it, (void **)&inp) && inp)
			inh->wl_seat = ecore_wl2_input_seat_get(inp);
		eina_iterator_free(it);
	}
	bind_globals(inh);
}

tk_inhibitor_t *tk_inhibit_create(Evas_Object *elm_win,
                                  tk_inhibit_state_cb cb, void *data) {
	tk_inhibitor_t *inh = calloc(1, sizeof(*inh));
	if (!inh)
		return NULL;
	inh->elm_win = elm_win;
	inh->cb = cb;
	inh->cb_data = data;
	probe(inh);
	return inh;
}

bool tk_inhibit_available(tk_inhibitor_t *inh) {
	if (!inh)
		return false;
	probe(inh);
	return inh->mgr && inh->wl_surf && inh->wl_seat;
}

bool tk_inhibit_set(tk_inhibitor_t *inh, bool enabled) {
	if (!inh)
		return false;
	if (!enabled) {
		if (inh->inhibitor) {
			zwp_keyboard_shortcuts_inhibitor_v1_destroy(inh->inhibitor);
			inh->inhibitor = NULL;
			wl_display_flush(inh->wl_disp);
		}
		set_active(inh, false);
		return true;
	}
	if (inh->inhibitor)
		return true;
	/*
	 * Without the protocol, bound shortcuts still run: report that rather
	 * than pretending capture is active.
	 */
	if (!tk_inhibit_available(inh))
		return false;
	inh->inhibitor = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(
		inh->mgr, inh->wl_surf, inh->wl_seat);
	if (!inh->inhibitor)
		return false;
	zwp_keyboard_shortcuts_inhibitor_v1_add_listener(
		inh->inhibitor, &inhibitor_listener, inh);
	/* "active" arrives from the compositor once it takes effect. */
	wl_display_flush(inh->wl_disp);
	return true;
}

bool tk_inhibit_is_active(const tk_inhibitor_t *inh) {
	return inh && inh->active;
}

void tk_inhibit_destroy(tk_inhibitor_t *inh) {
	if (!inh)
		return;
	tk_inhibit_set(inh, false);
	if (inh->mgr)
		zwp_keyboard_shortcuts_inhibit_manager_v1_destroy(inh->mgr);
	if (inh->own_seat && inh->wl_seat)
		wl_seat_destroy(inh->wl_seat);
	free(inh);
}
