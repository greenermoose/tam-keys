/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TAM_KEYS_UI_H
#define TAM_KEYS_UI_H

#include <Elementary.h>
#include <stdbool.h>

typedef struct tk_inhibitor tk_inhibitor_t;
typedef void (*tk_inhibit_state_cb)(void *data, bool active);

tk_inhibitor_t *tk_inhibit_create(Evas_Object *elm_win,
                                  tk_inhibit_state_cb cb, void *data);
bool tk_inhibit_set(tk_inhibitor_t *inh, bool enabled);
bool tk_inhibit_is_active(const tk_inhibitor_t *inh);
void tk_inhibit_destroy(tk_inhibitor_t *inh);

typedef struct tk_hidpi tk_hidpi_t;
typedef void (*tk_hidpi_scale_cb)(void *data, double scale);
tk_hidpi_t *tk_hidpi_create(Evas_Object *elm_win, int logical_w, int logical_h,
                            tk_hidpi_scale_cb cb, void *cb_data);
void tk_hidpi_destroy(tk_hidpi_t *h);

int tk_ui_run(int argc, char **argv, const char *initial_section,
              int auto_close_ms);

#endif /* TAM_KEYS_UI_H */
