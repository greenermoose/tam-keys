/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Native Wayland HiDPI / fractional-scale support for EFL Elementary windows.
 *
 * EFL's ecore_wl2 backend renders at buffer_scale=1, which causes Wayland
 * compositors on fractional/HiDPI outputs (e.g. 1.25x, 1.5x, 2x) to upscale
 * the buffer and blur text. This module binds wp_fractional_scale_manager_v1
 * and wp_viewporter on the window's wl_surface, scales Elementary's UI and
 * canvas to exact physical pixels, maps the buffer back to logical coordinates
 * via wp_viewport, and scales incoming Ecore mouse and configure events so
 * pointer hit-testing and window resizing remain pixel-accurate.
 */
#define _POSIX_C_SOURCE 200809L
#define EFL_BETA_API_SUPPORT 1
#include "tam_keys_ui.h"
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
	struct wl_registry *wl_reg;
	struct wl_surface *wl_surf;
	struct wp_viewporter *viewporter;
	struct wp_viewport *viewport;
	struct wp_fractional_scale_manager_v1 *fsm;
	struct wp_fractional_scale_v1 *fscale;
	Ecore_Event_Filter *event_filter;
	tk_hidpi_scale_cb scale_cb;
	void *scale_cb_data;
	double scale;
	int logical_w;
	int logical_h;
	bool has_log_geom;
	int log_gx, log_gy, log_gw, log_gh;
	int phys_gx, phys_gy, phys_gw, phys_gh;
};

static void sync_viewport_and_geometry(tk_hidpi_t *h) {
	if (!h || !h->evas || !h->ewin || !h->viewport)
		return;

	double s = h->scale;
	if (s <= 1.001) {
		wp_viewport_set_destination(h->viewport, -1, -1);
		h->has_log_geom = false;
		return;
	}

	int ow = 0, oh = 0;
	evas_output_size_get(h->evas, &ow, &oh);
	if (ow <= 0 || oh <= 0)
		return;

	int dest_w = (int)lround((double)ow / s);
	int dest_h = (int)lround((double)oh / s);
	if (dest_w < 1)
		dest_w = 1;
	if (dest_h < 1)
		dest_h = 1;
	wp_viewport_set_destination(h->viewport, dest_w, dest_h);

	int gx = 0, gy = 0, gw = 0, gh = 0;
	ecore_wl2_window_geometry_get(h->ewin, &gx, &gy, &gw, &gh);

	/*
	 * Whenever ecore_wl2 writes a fresh physical CSD geometry (different from
	 * the logical geometry we last applied), capture it and scale it by 1/s
	 * so the compositor's border hugs the visible frame instead of the shadow.
	 */
	if (gw > 0 && gh > 0 &&
	    (!h->has_log_geom ||
	     gx != h->log_gx || gy != h->log_gy ||
	     gw != h->log_gw || gh != h->log_gh)) {
		h->phys_gx = gx;
		h->phys_gy = gy;
		h->phys_gw = gw;
		h->phys_gh = gh;
	}

	if (h->phys_gw > 0 && h->phys_gh > 0) {
		h->log_gx = (int)lround((double)h->phys_gx / s);
		h->log_gy = (int)lround((double)h->phys_gy / s);
		h->log_gw = (int)lround((double)h->phys_gw / s);
		h->log_gh = (int)lround((double)h->phys_gh / s);
		if (h->log_gx < 0)
			h->log_gx = 0;
		if (h->log_gy < 0)
			h->log_gy = 0;
		if (h->log_gx + h->log_gw > dest_w)
			h->log_gw = dest_w - h->log_gx;
		if (h->log_gy + h->log_gh > dest_h)
			h->log_gh = dest_h - h->log_gy;
		if (h->log_gw > 0 && h->log_gh > 0) {
			ecore_wl2_window_geometry_set(h->ewin,
			                              h->log_gx, h->log_gy,
			                              h->log_gw, h->log_gh);
			ecore_wl2_window_opaque_region_set(h->ewin,
			                                   h->log_gx, h->log_gy,
			                                   h->log_gw, h->log_gh);
			h->has_log_geom = true;
		}
	}
}

static void apply_scale(tk_hidpi_t *h, double new_scale) {
	if (new_scale < 1.0)
		new_scale = 1.0;
	if (fabs(new_scale - h->scale) < 0.001)
		return;

	h->scale = new_scale;
	h->has_log_geom = false;
	h->phys_gw = 0;
	h->phys_gh = 0;
	elm_config_scale_set(new_scale);

	int phys_w = (int)lround((double)h->logical_w * new_scale);
	int phys_h = (int)lround((double)h->logical_h * new_scale);
	evas_object_resize(h->elm_win, phys_w, phys_h);
	sync_viewport_and_geometry(h);
	if (h->scale_cb)
		h->scale_cb(h->scale_cb_data, new_scale);
	if (h->wl_disp)
		wl_display_flush(h->wl_disp);
}

static void on_preferred_scale(void *data,
                               struct wp_fractional_scale_v1 *fscale,
                               uint32_t scale120) {
	(void)fscale;
	tk_hidpi_t *h = data;
	if (scale120 == 0)
		return;
	apply_scale(h, (double)scale120 / 120.0);
}

static const struct wp_fractional_scale_v1_listener fscale_listener = {
	.preferred_scale = on_preferred_scale,
};

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version) {
	(void)version;
	tk_hidpi_t *h = data;
	if (strcmp(interface, wp_viewporter_interface.name) == 0 && !h->viewporter) {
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

static Eina_Bool on_ecore_event_filter(void *data, void *loop_data,
                                       int type, void *event) {
	(void)loop_data;
	tk_hidpi_t *h = data;
	if (!h || h->scale <= 1.001 || !event)
		return EINA_TRUE;

	double s = h->scale;
	if (type == ECORE_EVENT_MOUSE_MOVE) {
		Ecore_Event_Mouse_Move *ev = event;
		ev->x = (int)lround((double)ev->x * s);
		ev->y = (int)lround((double)ev->y * s);
		ev->multi.x *= s;
		ev->multi.y *= s;
	} else if (type == ECORE_EVENT_MOUSE_BUTTON_DOWN ||
	           type == ECORE_EVENT_MOUSE_BUTTON_UP) {
		Ecore_Event_Mouse_Button *ev = event;
		ev->x = (int)lround((double)ev->x * s);
		ev->y = (int)lround((double)ev->y * s);
		ev->multi.x *= s;
		ev->multi.y *= s;
	} else if (type == ECORE_EVENT_MOUSE_WHEEL) {
		Ecore_Event_Mouse_Wheel *ev = event;
		ev->x = (int)lround((double)ev->x * s);
		ev->y = (int)lround((double)ev->y * s);
	} else if (type == ECORE_EVENT_MOUSE_IN ||
	           type == ECORE_EVENT_MOUSE_OUT) {
		Ecore_Event_Mouse_IO *ev = event;
		ev->x = (int)lround((double)ev->x * s);
		ev->y = (int)lround((double)ev->y * s);
	} else if (type == ECORE_WL2_EVENT_WINDOW_CONFIGURE) {
		Ecore_Wl2_Event_Window_Configure *ev = event;
		if (ev->win == h->ewin && ev->w > 0 && ev->h > 0) {
			h->logical_w = (int)ev->w;
			h->logical_h = (int)ev->h;
			ev->w = (unsigned int)lround((double)h->logical_w * s);
			ev->h = (unsigned int)lround((double)h->logical_h * s);
		}
	}
	return EINA_TRUE;
}

static void on_render_pre(void *data, Evas *e, void *event_info) {
	(void)e;
	(void)event_info;
	sync_viewport_and_geometry((tk_hidpi_t *)data);
}

tk_hidpi_t *tk_hidpi_create(Evas_Object *elm_win, int logical_w, int logical_h,
                            tk_hidpi_scale_cb cb, void *cb_data) {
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
	h->wl_disp = wl_disp;
	h->wl_surf = wl_surf;
	h->scale_cb = cb;
	h->scale_cb_data = cb_data;
	h->scale = 1.0;
	h->logical_w = logical_w > 0 ? logical_w : 1040;
	h->logical_h = logical_h > 0 ? logical_h : 720;

	h->wl_reg = wl_display_get_registry(wl_disp);
	if (!h->wl_reg) {
		free(h);
		return NULL;
	}
	wl_registry_add_listener(h->wl_reg, &reg_listener, h);
	wl_display_roundtrip(wl_disp);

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

	h->event_filter =
		ecore_event_filter_add(NULL, on_ecore_event_filter, NULL, h);
	if (h->evas)
		evas_event_callback_add(h->evas, EVAS_CALLBACK_RENDER_PRE,
		                        on_render_pre, h);

	wp_fractional_scale_v1_add_listener(h->fscale, &fscale_listener, h);
	wl_display_roundtrip(wl_disp);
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
	if (h->wl_reg)
		wl_registry_destroy(h->wl_reg);
	free(h);
}
