/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Native Wayland fractional-scale support for one borderless EFL window.
 *
 * EFL's ecore_wl2 backend has no fractional-scale support: it renders at
 * buffer scale 1, so on a 1.25x output the compositor upscales the buffer
 * and text blurs. This module binds wp_fractional_scale_manager_v1 and
 * wp_viewporter for the window's wl_surface and then:
 *
 *   - sets Elementary's scale to the preferred scale and sizes the canvas in
 *     physical pixels (logical size x scale);
 *   - maps that buffer back to the logical size with wp_viewport;
 *   - keeps the xdg window geometry, opaque region and input region in
 *     logical surface coordinates (EFL would otherwise send its physical
 *     canvas sizes);
 *   - scales this window's pointer events and configure sizes from logical
 *     to physical so hit-testing and resizing stay exact.
 *
 * The window must be borderless (no EFL client-side frame): the surface is
 * then exactly the window, so geometry and opaque region are the whole
 * surface and no shadow margins need translating.
 */
#define _POSIX_C_SOURCE 200809L
#define EFL_BETA_API_SUPPORT 1
#include "tam_keys_ui.h"
#include <Ecore_Evas.h>
#include <Ecore_Input.h>
#include <Ecore_Wl2.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-client.h>
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"

struct tk_hidpi {
	Evas_Object *elm_win;
	Evas *evas;
	Ecore_Wl2_Window *ewin;
	struct wl_display *wl_disp;
	struct wl_surface *wl_surf;
	struct wp_viewporter *viewporter;
	struct wp_viewport *viewport;
	struct wp_fractional_scale_manager_v1 *fsm;
	struct wp_fractional_scale_v1 *fscale;
	Ecore_Event_Filter *event_filter;
	/* ecore_input_evas routes pointer events by matching their
	 * event_window against this id; scale only events routed to us. */
	Ecore_Window event_window;
	double scale;
	int logical_w;
	int logical_h;
	/* Last viewport destination sent: 0 = never, -1 = cleared. */
	int dest_w;
	int dest_h;
};

static bool scaled(const tk_hidpi_t *h) {
	return h->scale > 1.001;
}

static int to_logical(const tk_hidpi_t *h, int phys) {
	if (!scaled(h))
		return phys;
	int v = (int)lround((double)phys / h->scale);
	return v < 1 ? 1 : v;
}

static int to_physical(const tk_hidpi_t *h, double logical) {
	return (int)lround(logical * h->scale);
}

/*
 * Run before every render, after EFL has applied its own (physical) window
 * state: keep viewport, window geometry, opaque and input regions logical.
 * ecore_wl2 only sends the region and geometry requests when they change;
 * the viewport destination is a raw request, so send it only on change.
 */
static void sync_surface(tk_hidpi_t *h) {
	if (!h || !h->evas || !h->ewin || !h->viewport)
		return;
	int ow = 0, oh = 0;
	evas_output_size_get(h->evas, &ow, &oh);
	if (ow <= 0 || oh <= 0)
		return;

	int lw = to_logical(h, ow);
	int lh = to_logical(h, oh);
	if (scaled(h)) {
		if (lw != h->dest_w || lh != h->dest_h) {
			wp_viewport_set_destination(h->viewport, lw, lh);
			h->dest_w = lw;
			h->dest_h = lh;
		}
	} else if (h->dest_w != -1) {
		wp_viewport_set_destination(h->viewport, -1, -1);
		h->dest_w = h->dest_h = -1;
	}

	ecore_wl2_window_geometry_set(h->ewin, 0, 0, lw, lh);
	ecore_wl2_window_opaque_region_set(h->ewin, 0, 0, lw, lh);
	ecore_wl2_window_input_region_set(h->ewin, 0, 0, lw, lh);
}

/*
 * A runtime elm_config_scale_set() reloads every widget's Edje theme. The
 * scrollable interface caches whether each bar is shown and only signals the
 * theme when that cached state changes, so the reloaded scroller groups keep
 * their default hidden bar: the list scrollbar vanished on 1.25x outputs.
 * Toggling each non-OFF policy through OFF makes the scrollables re-send their
 * bar state. (Setting the same policy again is ignored by EFL.)
 */
static void refresh_scrollbars(Eo *obj, int depth) {
	if (!obj || depth > 64)
		return;
	if (efl_isa(obj, ELM_INTERFACE_SCROLLABLE_MIXIN)) {
		Elm_Scroller_Policy hp = ELM_SCROLLER_POLICY_OFF;
		Elm_Scroller_Policy vp = ELM_SCROLLER_POLICY_OFF;
		elm_interface_scrollable_policy_get(obj, &hp, &vp);
		if (hp != ELM_SCROLLER_POLICY_OFF || vp != ELM_SCROLLER_POLICY_OFF) {
			elm_interface_scrollable_policy_set(
				obj, ELM_SCROLLER_POLICY_OFF, ELM_SCROLLER_POLICY_OFF);
			elm_interface_scrollable_policy_set(obj, hp, vp);
		}
	}
	Eina_Iterator *it = efl_children_iterator_new(obj);
	if (!it)
		return;
	Eo *child;
	EINA_ITERATOR_FOREACH(it, child)
		refresh_scrollbars(child, depth + 1);
	eina_iterator_free(it);
}

static void apply_scale(tk_hidpi_t *h, double new_scale) {
	if (new_scale < 1.0)
		new_scale = 1.0;
	if (fabs(new_scale - h->scale) < 0.001)
		return;

	h->scale = new_scale;
	elm_config_scale_set(new_scale);
	refresh_scrollbars(h->elm_win, 0);
	evas_object_resize(h->elm_win, to_physical(h, h->logical_w),
	                   to_physical(h, h->logical_h));
	sync_surface(h);
	wl_display_flush(h->wl_disp);
}

static void on_preferred_scale(void *data,
                               struct wp_fractional_scale_v1 *fscale,
                               uint32_t scale120) {
	(void)fscale;
	if (scale120 > 0)
		apply_scale(data, (double)scale120 / 120.0);
}

static const struct wp_fractional_scale_v1_listener fscale_listener = {
	.preferred_scale = on_preferred_scale,
};

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version) {
	(void)version;
	tk_hidpi_t *h = data;
	if (strcmp(interface, wp_viewporter_interface.name) == 0 &&
	    !h->viewporter) {
		h->viewporter = wl_registry_bind(
			registry, name, &wp_viewporter_interface, 1);
	} else if (strcmp(interface,
	                  wp_fractional_scale_manager_v1_interface.name) == 0 &&
	           !h->fsm) {
		h->fsm = wl_registry_bind(
			registry, name, &wp_fractional_scale_manager_v1_interface, 1);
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
 * Bind the two globals on a private queue so the roundtrip does not dispatch
 * EFL's own pending events from inside this call, then hand the bound
 * objects to the default queue that ecore_wl2 dispatches.
 */
static void bind_globals(tk_hidpi_t *h) {
	struct wl_event_queue *q = wl_display_create_queue(h->wl_disp);
	if (!q)
		return;
	struct wl_display *wrapped = wl_proxy_create_wrapper(h->wl_disp);
	if (!wrapped) {
		wl_event_queue_destroy(q);
		return;
	}
	wl_proxy_set_queue((struct wl_proxy *)wrapped, q);
	struct wl_registry *reg = wl_display_get_registry(wrapped);
	wl_proxy_wrapper_destroy(wrapped);
	if (reg) {
		wl_registry_add_listener(reg, &reg_listener, h);
		wl_display_roundtrip_queue(h->wl_disp, q);
		wl_registry_destroy(reg);
	}
	if (h->viewporter)
		wl_proxy_set_queue((struct wl_proxy *)h->viewporter, NULL);
	if (h->fsm)
		wl_proxy_set_queue((struct wl_proxy *)h->fsm, NULL);
	wl_event_queue_destroy(q);
}

static bool is_our_window(const tk_hidpi_t *h, Ecore_Window w) {
	return w == h->event_window;
}

static Eina_Bool on_ecore_event_filter(void *data, void *loop_data,
                                       int type, void *event) {
	(void)loop_data;
	tk_hidpi_t *h = data;
	if (!h || !event)
		return EINA_TRUE;

	if (type == ECORE_WL2_EVENT_WINDOW_CONFIGURE) {
		Ecore_Wl2_Event_Window_Configure *ev = event;
		if (ev->win != h->ewin || ev->w == 0 || ev->h == 0)
			return EINA_TRUE;
		/* Remember the logical size even at scale 1, for later rescales. */
		h->logical_w = (int)ev->w;
		h->logical_h = (int)ev->h;
		if (scaled(h)) {
			ev->w = (unsigned int)to_physical(h, ev->w);
			ev->h = (unsigned int)to_physical(h, ev->h);
		}
		return EINA_TRUE;
	}

	if (!scaled(h))
		return EINA_TRUE;
	double s = h->scale;
	if (type == ECORE_EVENT_MOUSE_MOVE) {
		Ecore_Event_Mouse_Move *ev = event;
		if (!is_our_window(h, ev->event_window))
			return EINA_TRUE;
		ev->x = (int)lround(ev->x * s);
		ev->y = (int)lround(ev->y * s);
		ev->multi.x *= s;
		ev->multi.y *= s;
	} else if (type == ECORE_EVENT_MOUSE_BUTTON_DOWN ||
	           type == ECORE_EVENT_MOUSE_BUTTON_UP) {
		Ecore_Event_Mouse_Button *ev = event;
		if (!is_our_window(h, ev->event_window))
			return EINA_TRUE;
		ev->x = (int)lround(ev->x * s);
		ev->y = (int)lround(ev->y * s);
		ev->multi.x *= s;
		ev->multi.y *= s;
	} else if (type == ECORE_EVENT_MOUSE_WHEEL) {
		Ecore_Event_Mouse_Wheel *ev = event;
		if (!is_our_window(h, ev->event_window))
			return EINA_TRUE;
		ev->x = (int)lround(ev->x * s);
		ev->y = (int)lround(ev->y * s);
	} else if (type == ECORE_EVENT_MOUSE_IN ||
	           type == ECORE_EVENT_MOUSE_OUT) {
		Ecore_Event_Mouse_IO *ev = event;
		if (!is_our_window(h, ev->event_window))
			return EINA_TRUE;
		ev->x = (int)lround(ev->x * s);
		ev->y = (int)lround(ev->y * s);
	}
	return EINA_TRUE;
}

static void on_render_pre(void *data, Evas *e, void *event_info) {
	(void)e;
	(void)event_info;
	sync_surface(data);
}

tk_hidpi_t *tk_hidpi_create(Evas_Object *elm_win, int logical_w,
                            int logical_h) {
	if (!elm_win)
		return NULL;
	Ecore_Wl2_Window *ewin = elm_win_wl_window_get(elm_win);
	if (!ewin)
		return NULL;
	struct wl_surface *wl_surf = ecore_wl2_window_surface_get(ewin);
	Ecore_Wl2_Display *edisp = ecore_wl2_window_display_get(ewin);
	if (!wl_surf || !edisp)
		return NULL;
	struct wl_display *wl_disp = ecore_wl2_display_get(edisp);
	if (!wl_disp)
		return NULL;

	tk_hidpi_t *h = calloc(1, sizeof(*h));
	if (!h)
		return NULL;
	h->elm_win = elm_win;
	h->evas = evas_object_evas_get(elm_win);
	h->ewin = ewin;
	Ecore_Evas *ee = h->evas ? ecore_evas_ecore_evas_get(h->evas) : NULL;
	h->event_window = ee ? ecore_evas_window_get(ee) : 0;
	h->wl_disp = wl_disp;
	h->wl_surf = wl_surf;
	h->scale = 1.0;
	h->logical_w = logical_w > 0 ? logical_w : 1040;
	h->logical_h = logical_h > 0 ? logical_h : 720;

	bind_globals(h);
	if (!h->viewporter || !h->fsm) {
		tk_hidpi_destroy(h);
		return NULL;
	}
	h->viewport = wp_viewporter_get_viewport(h->viewporter, h->wl_surf);
	h->fscale = wp_fractional_scale_manager_v1_get_fractional_scale(
		h->fsm, h->wl_surf);
	if (!h->viewport || !h->fscale) {
		tk_hidpi_destroy(h);
		return NULL;
	}
	wp_fractional_scale_v1_add_listener(h->fscale, &fscale_listener, h);

	h->event_filter =
		ecore_event_filter_add(NULL, on_ecore_event_filter, NULL, h);
	if (h->evas)
		evas_event_callback_add(h->evas, EVAS_CALLBACK_RENDER_PRE,
		                        on_render_pre, h);
	/* The preferred scale arrives through ecore's normal dispatch once the
	 * surface is on an output. */
	wl_display_flush(wl_disp);
	return h;
}

void tk_hidpi_destroy(tk_hidpi_t *h) {
	if (!h)
		return;
	if (h->event_filter)
		ecore_event_filter_del(h->event_filter);
	if (h->evas)
		evas_event_callback_del_full(h->evas, EVAS_CALLBACK_RENDER_PRE,
		                             on_render_pre, h);
	if (h->fscale)
		wp_fractional_scale_v1_destroy(h->fscale);
	if (h->viewport)
		wp_viewport_destroy(h->viewport);
	if (h->fsm)
		wp_fractional_scale_manager_v1_destroy(h->fsm);
	if (h->viewporter)
		wp_viewporter_destroy(h->viewporter);
	free(h);
}
