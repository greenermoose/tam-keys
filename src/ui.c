/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * EFL (Elementary) graphical user interface for tam-keys, replicating the
 * Quickshell Keybinding Explorer with Tamarack styling:
 * - Shortcuts Explorer tab (Ctrl+1)
 * - Availability Table view
 * - Try a Shortcut / Capture Mode (Wayland shortcuts inhibitor)
 * - Text Macros Manager tab (Ctrl+2) with Add/Edit/Record/Copy/Delete
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include "tam_keys_ui.h"
#include "ui_efl.h"
#include <Edje.h>
#include <Efreet.h>
#include <Elementary.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <tam.h>

/* Tamarack Dark Palette */
#define COL_BG        15,  20,  16, 255 /* #0f1410 */
#define COL_SURFACE   24,  32,  26, 255 /* #18201a */
#define COL_CARD      32,  42,  35, 255
#define COL_ACCENT_BG 64,  56,  28, 255
#define COL_DANGER_BG 64,  34,  28, 255

#define HEX_FG     "#e4e6d8"
#define HEX_MUTED  "#9aa391"
#define HEX_ACCENT "#e2b44a"
#define HEX_DANGER "#e07a5f"
#define HEX_INFO   "#7fb3c2"

typedef struct {
	Evas_Object *win;
	tk_inhibitor_t *inhibitor;
	tk_hidpi_t *hidpi;

	/* Data state */
	tk_row_t *rows;
	size_t nrows;
	bool bindings_available;

	tk_row_t *filtered;
	size_t nfiltered;
	ssize_t selected_idx;

	char modifier[32];    /* all, meta, alt, ctrl, shift */
	char group[64];       /* All groups, Workspaces, Windows, ... */
	char sort_order[16];  /* name, key */
	char search_query[TK_MAX_FIELD];

	char current_section[32]; /* shortcuts, macros */
	bool showing_table;
	bool capturing;
	bool macro_capturing;

	/* Capture state */
	bool has_last_captured;
	tk_row_t last_captured;
	char last_tried_combo[TK_MAX_KEY];
	char last_tried_chord[TK_MAX_CHORD_PARTS][64];
	size_t last_tried_chord_len;
	char capture_result[TK_MAX_FIELD];
	char pending_macro_key[TK_MAX_KEY];
	char captured_keyname[TK_MAX_KEY];

	/* Macro state */
	tk_macro_t *macros;
	size_t nmacros;
	char *macro_expected_json;
	tk_macro_t *filtered_macros;
	size_t nfiltered_macros;
	ssize_t selected_macro_idx;
	char macro_search_query[TK_MAX_FIELD];
	char macro_editor_mode[16]; /* none, add, edit */
	bool show_delete_confirm;
	char macro_edit_key[TK_MAX_KEY];
	char macro_edit_desc[TK_MAX_FIELD];
	char macro_validation_error[TK_MAX_FIELD];
	char macro_save_error[TK_MAX_FIELD];

	/* Header widgets */
	Evas_Object *title_lbl;
	Evas_Object *tab_shortcuts_btn;
	Evas_Object *tab_macros_btn;
	Evas_Object *close_btn;

	/* Section containers */
	Evas_Object *content_slot;
	Evas_Object *shortcuts_view;
	Evas_Object *table_view;
	Evas_Object *capture_view;
	Evas_Object *macros_view;

	/* Shortcuts widgets */
	Evas_Object *search_entry;
	Evas_Object *try_btn;
	Evas_Object *filter_row;
	Evas_Object *mod_hoversel;
	Evas_Object *group_hoversel;
	Evas_Object *sort_hoversel;
	Evas_Object *avail_btn;
	Evas_Object *reset_btn;
	bool reset_btn_packed;
	Evas_Object *count_lbl;
	Evas_Object *shortcut_list;
	Evas_Object *details_box;
	Evas_Object *details_scroller;

	/* Availability table widgets */
	Evas_Object *table_box;
	Evas_Object *table_scroller;
	Evas_Object *table_status_lbl;

	/* Capture view widgets */
	Evas_Object *cap_title_lbl;
	Evas_Object *cap_status_lbl;
	Evas_Object *cap_back_btn;
	Evas_Object *cap_sub_lbl;
	Evas_Object *cap_try_box;
	Evas_Object *cap_does_box;

	/* Macros view widgets */
	Evas_Object *macro_err_lbl;
	bool macro_err_packed;
	Evas_Object *macro_search_entry;
	Evas_Object *macro_add_btn;
	Evas_Object *macro_count_lbl;
	Evas_Object *macro_list;
	Evas_Object *macro_right_scroller;
	Evas_Object *macro_right_box;
	Evas_Object *macro_key_entry;
	Evas_Object *macro_desc_entry;
	Evas_Object *macro_text_entry;
	Evas_Object *macro_avail_lbl;
	Evas_Object *macro_val_lbl;
} tk_app_t;

static void on_entry_aborted(void *data, Evas_Object *obj, void *ev);
static void rebuild_shortcuts_list(tk_app_t *app);
static void rebuild_shortcut_details(tk_app_t *app);
static void rebuild_availability_table(tk_app_t *app);
static void rebuild_capture_view(tk_app_t *app);
static void rebuild_macros_list(tk_app_t *app);
static void rebuild_macro_right_pane(tk_app_t *app);
static void update_section_visibility(tk_app_t *app);
static void update_macro_error_label(tk_app_t *app);

/* Markup-escape arbitrary plain text for Elm_Label */
static char *markup_escape(const char *text) {
	if (!text)
		return strdup("");
	char *esc = elm_entry_utf8_to_markup(text);
	return esc ? esc : strdup("");
}

/*
 * One-line preview of text: newlines become spaces and the copy stops at a
 * UTF-8 character boundary, so a multi-byte character is never cut in half.
 */
static void utf8_preview(const char *text, char *out, size_t out_len) {
	size_t oi = 0;
	for (const unsigned char *p = (const unsigned char *)(text ? text : "");
	     *p;) {
		size_t n = *p < 0x80 ? 1 : (*p & 0xE0) == 0xC0 ? 2
		         : (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 ? 4 : 1;
		if (oi + n >= out_len)
			break;
		for (size_t k = 0; k < n; k++) {
			if (!p[k]) {
				n = k;
				break;
			}
			out[oi + k] = (char)((p[k] == '\n' || p[k] == '\r') ? ' ' : p[k]);
		}
		if (n == 0)
			break;
		oi += n;
		p += n;
	}
	out[oi] = '\0';
}

static Evas_Object *make_pad_rect(Evas_Object *parent, int w, int h) {
	Evas_Object *r = evas_object_rectangle_add(evas_object_evas_get(parent));
	evas_object_color_set(r, 0, 0, 0, 0);
	evas_object_size_hint_min_set(r, w, h);
	evas_object_size_hint_weight_set(r, 0.0, 0.0);
	evas_object_size_hint_align_set(r, 0.5, 0.5);
	evas_object_show(r);
	return r;
}

static Evas_Object *make_label(Evas_Object *parent, const char *markup,
                               bool wrap, double align_x) {
	Evas_Object *lbl = elm_label_add(parent);
	const char *text = markup ? markup : "";
	if (wrap) {
		elm_label_line_wrap_set(lbl, ELM_WRAP_MIXED);
		evas_object_size_hint_weight_set(lbl, EVAS_HINT_EXPAND, 0.0);
		evas_object_size_hint_align_set(lbl, EVAS_HINT_FILL, 0.5);
		const char *al = (align_x < 0.25) ? "left"
		               : (align_x > 0.75) ? "right"
		                                  : "center";
		size_t n = strlen(text) + 48;
		char *buf = malloc(n);
		if (buf) {
			snprintf(buf, n, "<align=%s>%s</align>", al, text);
			elm_object_text_set(lbl, buf);
			free(buf);
		} else {
			elm_object_text_set(lbl, text);
		}
	} else {
		evas_object_size_hint_weight_set(lbl, 0.0, 0.0);
		evas_object_size_hint_align_set(lbl, align_x, 0.5);
		elm_object_text_set(lbl, text);
	}
	evas_object_show(lbl);
	return lbl;
}

static Evas_Object *make_card(Evas_Object *parent, int r, int g, int b, int a,
                              int pad_x, int pad_y, Evas_Object **out_inner_box) {
	Evas_Object *tbl = elm_table_add(parent);
	evas_object_size_hint_weight_set(tbl, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(tbl, EVAS_HINT_FILL, 0.0);
	evas_object_show(tbl);

	Evas_Object *bg = evas_object_rectangle_add(evas_object_evas_get(parent));
	evas_object_color_set(bg, r, g, b, a);
	evas_object_size_hint_weight_set(bg, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(bg, EVAS_HINT_FILL, EVAS_HINT_FILL);
	elm_table_pack(tbl, bg, 0, 0, 3, 3);
	evas_object_show(bg);

	elm_table_pack(tbl, make_pad_rect(tbl, pad_x, pad_y), 0, 0, 1, 1);
	elm_table_pack(tbl, make_pad_rect(tbl, pad_x, pad_y), 2, 2, 1, 1);

	Evas_Object *pad = elm_box_add(tbl);
	elm_box_horizontal_set(pad, EINA_FALSE);
	elm_box_padding_set(pad, 0, 6);
	evas_object_size_hint_weight_set(pad, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(pad, EVAS_HINT_FILL, EVAS_HINT_FILL);
	elm_table_pack(tbl, pad, 1, 1, 1, 1);
	evas_object_show(pad);

	if (out_inner_box)
		*out_inner_box = pad;
	return tbl;
}

static Evas_Object *make_pill_badge(Evas_Object *parent, const char *text,
                                    bool is_accent) {
	Evas_Object *inner = NULL;
	Evas_Object *card = make_card(
		parent,
		is_accent ? 68 : 36,
		is_accent ? 58 : 46,
		is_accent ? 26 : 38,
		255, 8, 4, &inner);
	evas_object_size_hint_weight_set(card, 0.0, 0.0);
	evas_object_size_hint_align_set(card, 0.0, 0.5);

	char *esc = markup_escape(text);
	char buf[256];
	snprintf(buf, sizeof(buf),
	         "<color=%s><b>%s</b></color>",
	         is_accent ? HEX_ACCENT : HEX_FG, esc);
	free(esc);
	Evas_Object *lbl = make_label(inner, buf, false, 0.5);
	elm_box_pack_end(inner, lbl);
	return card;
}

static Evas_Object *make_chord_row(Evas_Object *parent,
                                   const char chord[TK_MAX_CHORD_PARTS][64],
                                   size_t chord_len, bool is_accent) {
	Evas_Object *row = elm_box_add(parent);
	elm_box_horizontal_set(row, EINA_TRUE);
	elm_box_padding_set(row, 6, 0);
	evas_object_size_hint_weight_set(row, 0.0, 0.0);
	evas_object_size_hint_align_set(row, 0.0, 0.5);
	evas_object_show(row);

	for (size_t i = 0; i < chord_len; i++) {
		if (i > 0) {
			Evas_Object *plus = make_label(
				row, "<color=" HEX_MUTED "><b>+</b></color>", false, 0.5);
			elm_box_pack_end(row, plus);
		}
		Evas_Object *pill = make_pill_badge(row, chord[i], is_accent);
		elm_box_pack_end(row, pill);
	}
	return row;
}

static void refresh_filtered_shortcuts(tk_app_t *app) {
	char prev_display[TK_MAX_FIELD] = "";
	char prev_arg[TK_MAX_FIELD] = "";
	if (app->selected_idx >= 0 &&
	    (size_t)app->selected_idx < app->nfiltered) {
		snprintf(prev_display, sizeof(prev_display), "%s",
		         app->filtered[app->selected_idx].display);
		snprintf(prev_arg, sizeof(prev_arg), "%s",
		         app->filtered[app->selected_idx].arg);
	}

	free(app->filtered);
	app->filtered = NULL;
	app->nfiltered = tk_filter_explorer(
		app->rows, app->nrows,
		app->modifier, app->group,
		app->search_query, app->sort_order,
		&app->filtered);

	app->selected_idx = -1;
	if (prev_display[0] != '\0') {
		for (size_t i = 0; i < app->nfiltered; i++) {
			if (strcmp(app->filtered[i].display, prev_display) == 0 &&
			    strcmp(app->filtered[i].arg, prev_arg) == 0) {
				app->selected_idx = (ssize_t)i;
				break;
			}
		}
	}
	if (app->selected_idx < 0 && app->nfiltered > 0)
		app->selected_idx = 0;
}

static void refresh_filtered_macros(tk_app_t *app) {
	char prev_key[TK_MAX_KEY] = "";
	if (app->selected_macro_idx >= 0 &&
	    (size_t)app->selected_macro_idx < app->nfiltered_macros) {
		snprintf(prev_key, sizeof(prev_key), "%s",
		         app->filtered_macros[app->selected_macro_idx].key);
	}

	tk_macros_free(app->filtered_macros, app->nfiltered_macros);
	app->filtered_macros = NULL;
	app->nfiltered_macros = tk_filter_macros(
		app->macros, app->nmacros,
		app->macro_search_query,
		&app->filtered_macros);

	app->selected_macro_idx = -1;
	if (prev_key[0] != '\0') {
		for (size_t i = 0; i < app->nfiltered_macros; i++) {
			if (strcmp(app->filtered_macros[i].key, prev_key) == 0) {
				app->selected_macro_idx = (ssize_t)i;
				break;
			}
		}
	}
	if (app->selected_macro_idx < 0 && app->nfiltered_macros > 0)
		app->selected_macro_idx = 0;
}

static void on_shortcut_item_selected(void *data, Evas_Object *obj,
                                      void *event_info) {
	tk_app_t *app = evas_object_data_get(obj, "tk_app");
	if (!app)
		return;
	(void)event_info;
	ssize_t idx = (ssize_t)(intptr_t)data;
	if (idx >= 0 && (size_t)idx < app->nfiltered) {
		app->selected_idx = idx;
		rebuild_shortcut_details(app);
	}
}

static void rebuild_shortcuts_list(tk_app_t *app) {
	if (!app->shortcut_list)
		return;
	elm_list_clear(app->shortcut_list);

	Elm_Object_Item *sel_it = NULL;
	bool sort_by_key = (strcmp(app->sort_order, "key") == 0);
	for (size_t i = 0; i < app->nfiltered; i++) {
		const tk_row_t *r = &app->filtered[i];
		Elm_Object_Item *it = NULL;
		if (sort_by_key) {
			char label[TK_MAX_FIELD * 2];
			snprintf(label, sizeof(label), "[%s]   %s", r->combo, r->does);
			char *lesc = markup_escape(label);
			it = elm_list_item_append(
				app->shortcut_list, lesc, NULL, NULL,
				on_shortcut_item_selected, (void *)(intptr_t)i);
			free(lesc);
		} else {
			char *cesc = markup_escape(r->combo);
			char cmk[256];
			snprintf(cmk, sizeof(cmk),
			         "<color=" HEX_ACCENT "><b>%s</b></color>", cesc);
			free(cesc);
			Evas_Object *end_lbl = make_label(app->shortcut_list, cmk, false, 1.0);
			char *desc = markup_escape(r->does);
			it = elm_list_item_append(
				app->shortcut_list, desc, NULL, end_lbl,
				on_shortcut_item_selected, (void *)(intptr_t)i);
			free(desc);
		}
		if ((ssize_t)i == app->selected_idx)
			sel_it = it;
	}
	elm_list_go(app->shortcut_list);
	if (sel_it)
		elm_list_item_selected_set(sel_it, EINA_TRUE);

	/* Update count label & reset button visibility */
	char cbuf[128];
	snprintf(cbuf, sizeof(cbuf), "<color=" HEX_MUTED "><b>%zu %s</b></color>",
	         app->nfiltered, app->nfiltered == 1 ? "shortcut" : "shortcuts");
	elm_object_text_set(app->count_lbl, cbuf);

	bool has_filter = (strcmp(app->modifier, "all") != 0 ||
	                   strcmp(app->group, "All groups") != 0 ||
	                   app->search_query[0] != '\0');
	if (has_filter && !app->reset_btn_packed) {
		elm_box_pack_before(app->filter_row, app->reset_btn, app->count_lbl);
		evas_object_show(app->reset_btn);
		app->reset_btn_packed = true;
	} else if (!has_filter && app->reset_btn_packed) {
		elm_box_unpack(app->filter_row, app->reset_btn);
		evas_object_hide(app->reset_btn);
		app->reset_btn_packed = false;
	}

	rebuild_shortcut_details(app);
}

static void populate_detail_cards(Evas_Object *box, const tk_row_t *r) {
	/* 1. Group & Dispatcher badges */
	Evas_Object *tag_row = elm_box_add(box);
	elm_box_horizontal_set(tag_row, EINA_TRUE);
	elm_box_padding_set(tag_row, 8, 0);
	evas_object_size_hint_weight_set(tag_row, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(tag_row, 0.0, 0.5);
	evas_object_show(tag_row);

	elm_box_pack_end(tag_row, make_pill_badge(tag_row, r->group, false));
	elm_box_pack_end(tag_row, make_pill_badge(
		tag_row, r->dispatcher[0] ? r->dispatcher : "internal", true));
	elm_box_pack_end(box, tag_row);

	/* 2. Action Title */
	char *does_esc = markup_escape(r->does);
	char title_mk[TK_MAX_FIELD + 128];
	snprintf(title_mk, sizeof(title_mk),
	         "<font_size=18><color=" HEX_FG "><b>%s</b></color></font_size>",
	         does_esc);
	free(does_esc);
	elm_box_pack_end(box, make_label(box, title_mk, true, 0.0));

	/* 3. Keycap Combination Badges */
	Evas_Object *chord_row = make_chord_row(box, r->chord, r->chord_len, true);
	elm_box_pack_end(box, chord_row);

	/* 4. Action Explanation Card */
	Evas_Object *act_inner = NULL;
	Evas_Object *act_card = make_card(box, COL_CARD, 12, 10, &act_inner);
	elm_box_pack_end(act_inner, make_label(
		act_inner, "<color=" HEX_ACCENT "><b>Action</b></color>", false, 0.0));
	char *expl_esc = markup_escape(
		r->explanation[0]
			? r->explanation
			: "No additional explanation is available for this action.");
	char expl_mk[TK_MAX_FIELD + 64];
	snprintf(expl_mk, sizeof(expl_mk), "<color=" HEX_FG ">%s</color>", expl_esc);
	free(expl_esc);
	elm_box_pack_end(act_inner, make_label(act_inner, expl_mk, true, 0.0));
	elm_box_pack_end(box, act_card);

	/* 5. Why this shortcut (suggested) */
	Evas_Object *why_inner = NULL;
	Evas_Object *why_card = make_card(box, COL_CARD, 12, 10, &why_inner);
	elm_box_pack_end(why_inner, make_label(
		why_inner,
		"<color=" HEX_ACCENT "><b>Why this shortcut (suggested)</b></color>",
		false, 0.0));
	char *why_esc = markup_escape(
		r->rationale[0]
			? r->rationale
			: "No explanation recorded for this binding.");
	char why_mk[TK_MAX_FIELD + 64];
	snprintf(why_mk, sizeof(why_mk), "<color=" HEX_FG ">%s</color>", why_esc);
	free(why_esc);
	elm_box_pack_end(why_inner, make_label(why_inner, why_mk, true, 0.0));

	/* 6. Remember it */
	elm_box_pack_end(why_inner, make_label(
		why_inner, "<color=" HEX_ACCENT "><b>Remember it</b></color>",
		false, 0.0));
	char *mnem_esc = markup_escape(
		r->mnemonic[0]
			? r->mnemonic
			: "No mnemonic recorded for this binding.");
	char mnem_mk[TK_MAX_FIELD + 64];
	snprintf(mnem_mk, sizeof(mnem_mk), "<color=" HEX_FG ">%s</color>", mnem_esc);
	free(mnem_esc);
	elm_box_pack_end(why_inner, make_label(why_inner, mnem_mk, true, 0.0));
	elm_box_pack_end(box, why_card);

	/* 7. Command & Arguments Card */
	Evas_Object *cmd_inner = NULL;
	Evas_Object *cmd_card = make_card(box, COL_BG, 12, 10, &cmd_inner);
	elm_box_pack_end(cmd_inner, make_label(
		cmd_inner,
		"<color=" HEX_ACCENT "><b>Command &amp; Arguments</b></color>",
		false, 0.0));
	char *arg_esc = markup_escape(r->arg[0] ? r->arg : "(none)");
	char cmd_mk[TK_MAX_FIELD + 64];
	snprintf(cmd_mk, sizeof(cmd_mk),
	         "<color=" HEX_ACCENT "><tt>%s</tt></color>", arg_esc);
	free(arg_esc);
	elm_box_pack_end(cmd_inner, make_label(cmd_inner, cmd_mk, true, 0.0));
	elm_box_pack_end(box, cmd_card);

	/* 8. Executable Path Card */
	Evas_Object *path_inner = NULL;
	Evas_Object *path_card = make_card(box, COL_BG, 12, 10, &path_inner);
	elm_box_pack_end(path_inner, make_label(
		path_inner,
		"<color=" HEX_ACCENT "><b>Executable Path</b></color>",
		false, 0.0));

	char *resolved = tk_backend_resolve_command_path(r->dispatcher, r->arg);
	char path_mk[TK_MAX_FIELD + 128];
	if (resolved) {
		char *resc = markup_escape(resolved);
		snprintf(path_mk, sizeof(path_mk),
		         "<color=" HEX_ACCENT ">●</color> <color=" HEX_FG "><tt>%s</tt></color>",
		         resc);
		free(resc);
		free(resolved);
	} else if (strcmp(r->dispatcher, "exec") == 0 ||
	           strcmp(r->dispatcher, "spawn") == 0) {
		snprintf(path_mk, sizeof(path_mk),
		         "<color=" HEX_DANGER ">● Executable not found on PATH</color>");
	} else {
		snprintf(path_mk, sizeof(path_mk),
		         "<color=" HEX_ACCENT ">●</color> <color=" HEX_MUTED ">Built-in compositor dispatcher</color>");
	}
	elm_box_pack_end(path_inner, make_label(path_inner, path_mk, true, 0.0));
	elm_box_pack_end(box, path_card);
}

static void rebuild_shortcut_details(tk_app_t *app) {
	if (!app->details_box)
		return;
	elm_box_clear(app->details_box);

	if (app->selected_idx < 0 || (size_t)app->selected_idx >= app->nfiltered) {
		elm_box_pack_end(app->details_box, make_label(
			app->details_box,
			"<font_size=15><color=" HEX_FG "><b>Select a shortcut</b></color></font_size>",
			true, 0.5));
		elm_box_pack_end(app->details_box, make_label(
			app->details_box,
			"<color=" HEX_MUTED ">Use arrow keys or click a row to inspect its details.</color>",
			true, 0.5));
		return;
	}

	const tk_row_t *r = &app->filtered[app->selected_idx];
	populate_detail_cards(app->details_box, r);
	if (app->details_scroller)
		elm_scroller_region_show(app->details_scroller, 0, 0, 1, 1);
}

static void rebuild_availability_table(tk_app_t *app) {
	if (!app->table_box)
		return;
	elm_box_clear(app->table_box);

	elm_object_text_set(
		app->table_status_lbl,
		app->bindings_available
			? "<color=" HEX_FG ">Live bindings · <b>*</b> means no reported binding · <b>Meta</b> is held in every column</color>"
			: "<color=" HEX_DANGER ">No bindings available from the compositor</color>");

	if (!app->bindings_available)
		return;

	tk_availability_t avail;
	tk_availability_build(app->rows, app->nrows, &avail);

	Evas_Object *grid = elm_table_add(app->table_box);
	elm_table_padding_set(grid, 6, 4);
	evas_object_size_hint_weight_set(grid, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(grid, EVAS_HINT_FILL, 0.0);
	evas_object_show(grid);

	static const char *headers[5] = {
		"Key", "Meta", "+ Alt", "+ Ctrl", "+ Shift"
	};
	for (int c = 0; c < 5; c++) {
		Evas_Object *hinner = NULL;
		Evas_Object *hcard = make_card(grid, COL_ACCENT_BG, 6, 4, &hinner);
		char hbuf[128];
		snprintf(hbuf, sizeof(hbuf),
		         "<color=" HEX_ACCENT "><b>%s</b></color>", headers[c]);
		elm_box_pack_end(hinner, make_label(hinner, hbuf, false, 0.0));
		elm_table_pack(grid, hcard, c, 0, 1, 1);
	}

	for (size_t i = 0; i < avail.nrows; i++) {
		const tk_avail_row_t *ar = &avail.rows[i];
		int row_y = (int)i + 1;

		Evas_Object *kinner = NULL;
		Evas_Object *kcard = make_card(grid, COL_CARD, 6, 4, &kinner);
		char *kesc = markup_escape(ar->label);
		char kbuf[256];
		snprintf(kbuf, sizeof(kbuf), "<color=" HEX_FG "><b>%s</b></color>", kesc);
		free(kesc);
		elm_box_pack_end(kinner, make_label(kinner, kbuf, false, 0.0));
		elm_table_pack(grid, kcard, 0, row_y, 1, 1);

		for (int c = 0; c < 4; c++) {
			bool has = (ar->cells[c][0] != '\0');
			Evas_Object *cinner = NULL;
			Evas_Object *ccard = make_card(
				grid,
				has ? 32 : 20,
				has ? 42 : 26,
				has ? 35 : 22,
				255, 6, 4, &cinner);
			char *cesc = markup_escape(has ? ar->cells[c] : "*");
			char cbuf[TK_MAX_FIELD + 64];
			snprintf(cbuf, sizeof(cbuf), "<color=%s>%s</color>",
			         has ? HEX_FG : HEX_MUTED, cesc);
			free(cesc);
			elm_box_pack_end(cinner, make_label(cinner, cbuf, true, 0.0));
			elm_table_pack(grid, ccard, c + 1, row_y, 1, 1);
		}
	}
	elm_box_pack_end(app->table_box, grid);

	if (avail.nother > 0) {
		elm_box_pack_end(app->table_box, make_label(
			app->table_box,
			"<font_size=14><color=" HEX_ACCENT "><b>Other modifier combinations and unmodified keys</b></color></font_size>",
			true, 0.0));

		Evas_Object *ogrid = elm_table_add(app->table_box);
		elm_table_padding_set(ogrid, 8, 4);
		evas_object_size_hint_weight_set(ogrid, EVAS_HINT_EXPAND, 0.0);
		evas_object_size_hint_align_set(ogrid, EVAS_HINT_FILL, 0.0);
		evas_object_show(ogrid);

		for (size_t i = 0; i < avail.nother; i++) {
			const tk_row_t *orow = &avail.other[i];
			char *cesc = markup_escape(orow->combo);
			char *desc = markup_escape(orow->does);
			char cmk[256], dmk[TK_MAX_FIELD + 64];
			snprintf(cmk, sizeof(cmk), "<color=" HEX_FG "><b>%s</b></color>", cesc);
			snprintf(dmk, sizeof(dmk), "<color=" HEX_MUTED ">%s</color>", desc);
			free(cesc);
			free(desc);
			elm_table_pack(ogrid, make_label(ogrid, cmk, false, 0.0), 0, (int)i, 1, 1);
			elm_table_pack(ogrid, make_label(ogrid, dmk, true, 0.0), 1, (int)i, 1, 1);
		}
		elm_box_pack_end(app->table_box, ogrid);
	}

	tk_availability_free(&avail);
}

static void finish_capture(tk_app_t *app);

static void on_capture_inspect_clicked(void *data, Evas_Object *obj,
                                       void *event_info) {
	(void)obj;
	(void)event_info;
	finish_capture((tk_app_t *)data);
}

static void rebuild_capture_view(tk_app_t *app) {
	if (!app->capture_view)
		return;

	bool active = tk_inhibit_is_active(app->inhibitor);
	elm_object_text_set(
		app->cap_title_lbl,
		app->macro_capturing
			? "<font_size=18><color=" HEX_FG "><b>Press a key for the macro</b></color></font_size>"
			: "<font_size=18><color=" HEX_FG "><b>Try a shortcut</b></color></font_size>");

	elm_object_text_set(
		app->cap_status_lbl,
		active
			? "<color=" HEX_ACCENT "><b>● Capture Active — Safe to test</b></color>"
		: tk_inhibit_available(app->inhibitor)
			? "<color=" HEX_DANGER "><b>● Waiting for compositor capture — shortcuts still run</b></color>"
			: "<color=" HEX_DANGER "><b>● This compositor cannot capture shortcuts — they will run</b></color>");

	elm_object_text_set(
		app->cap_back_btn,
		app->macro_capturing ? "Cancel recording" : "Back to list  (Esc)");

	elm_object_text_set(
		app->cap_sub_lbl,
		app->macro_capturing
			? "<color=" HEX_MUTED ">Press and release the final key. Meta + Alt is added automatically. Escape can be assigned; use Cancel recording to stop.</color>"
			: "<color=" HEX_MUTED ">Shortcuts are intercepted and will not run the command. Press any key combination to test it, and press another anytime.</color>");

	/* Left pane: What you are trying */
	elm_box_clear(app->cap_try_box);
	elm_box_pack_end(app->cap_try_box, make_label(
		app->cap_try_box,
		"<font_size=14><color=" HEX_FG "><b>What you are trying</b></color>   <color=" HEX_ACCENT ">● Listening</color></font_size>",
		true, 0.0));

	Evas_Object *kbox_inner = NULL;
	Evas_Object *kbox_card = make_card(
		app->cap_try_box,
		app->has_last_captured ? 64 : (app->last_tried_combo[0] ? 64 : 15),
		app->has_last_captured ? 56 : (app->last_tried_combo[0] ? 34 : 20),
		app->has_last_captured ? 28 : (app->last_tried_combo[0] ? 28 : 16),
		255, 14, 14, &kbox_inner);

	if (app->last_tried_chord_len > 0) {
		Evas_Object *crow = make_chord_row(
			kbox_inner, app->last_tried_chord, app->last_tried_chord_len,
			app->has_last_captured);
		elm_box_pack_end(kbox_inner, crow);

		char status_mk[TK_MAX_FIELD + 128];
		if (app->has_last_captured) {
			char *desc = markup_escape(app->last_captured.does);
			snprintf(status_mk, sizeof(status_mk),
			         "<color=" HEX_ACCENT "><b>● %s</b></color>", desc);
			free(desc);
		} else {
			snprintf(status_mk, sizeof(status_mk),
			         "<color=" HEX_DANGER "><b>● Unassigned key combination</b></color>");
		}
		elm_box_pack_end(kbox_inner, make_label(kbox_inner, status_mk, true, 0.0));
	} else if (app->capture_result[0] != '\0') {
		char *resc = markup_escape(app->capture_result);
		char rmk[TK_MAX_FIELD + 64];
		snprintf(rmk, sizeof(rmk), "<color=" HEX_ACCENT "><b>%s</b></color>", resc);
		free(resc);
		elm_box_pack_end(kbox_inner, make_label(kbox_inner, rmk, true, 0.0));
	} else {
		elm_box_pack_end(kbox_inner, make_label(
			kbox_inner,
			"<color=" HEX_MUTED ">Press any key combination on keyboard...</color>",
			true, 0.5));
	}
	elm_box_pack_end(app->cap_try_box, kbox_card);

	Evas_Object *tip_inner = NULL;
	Evas_Object *tip_card = make_card(app->cap_try_box, COL_CARD, 10, 8, &tip_inner);
	elm_box_pack_end(tip_inner, make_label(
		tip_inner,
		"<color=" HEX_ACCENT "><b>Try another one anytime</b></color>",
		false, 0.0));
	elm_box_pack_end(tip_inner, make_label(
		tip_inner,
		"<color=" HEX_MUTED ">No need to reset or press enter. Simply press any other shortcut on your keyboard right now to test it.</color>",
		true, 0.0));
	elm_box_pack_end(app->cap_try_box, tip_card);

	elm_box_pack_end(app->cap_try_box, make_label(
		app->cap_try_box,
		"<color=" HEX_MUTED "><b>Popular shortcuts you can test:</b>\n"
		"• <color=" HEX_ACCENT ">Meta + Return</color> (Terminal)   "
		"• <color=" HEX_ACCENT ">Meta + Backspace</color> (Close)\n"
		"• <color=" HEX_ACCENT ">Meta + F</color> (Files)   "
		"• <color=" HEX_ACCENT ">Meta + K</color> (Explorer)\n"
		"• <color=" HEX_ACCENT ">Meta + Space</color> (Launcher)   "
		"• <color=" HEX_ACCENT ">Alt + Tab</color> (Cycle)</color>",
		true, 0.0));

	/* Right pane: What that does */
	elm_box_clear(app->cap_does_box);
	if (app->last_tried_chord_len == 0) {
		elm_box_pack_end(app->cap_does_box, make_label(
			app->cap_does_box,
			"<font_size=16><color=" HEX_FG "><b>What that does</b></color></font_size>",
			true, 0.5));
		elm_box_pack_end(app->cap_does_box, make_label(
			app->cap_does_box,
			"<color=" HEX_MUTED ">Press any key combination on the left. The matching command, category, explanation, and executable path will display here.</color>",
			true, 0.5));
	} else if (!app->has_last_captured) {
		elm_box_pack_end(app->cap_does_box, make_label(
			app->cap_does_box,
			"<font_size=16><color=" HEX_DANGER "><b>✕ No action assigned</b></color></font_size>",
			true, 0.5));
		char *cesc = markup_escape(app->last_tried_combo);
		char umk[TK_MAX_FIELD];
		snprintf(umk, sizeof(umk),
		         "<color=" HEX_MUTED ">The combination '%s' is not bound to any command in your keybindings. It is available to assign.</color>",
		         cesc);
		free(cesc);
		elm_box_pack_end(app->cap_does_box, make_label(app->cap_does_box, umk, true, 0.5));
	} else {
		populate_detail_cards(app->cap_does_box, &app->last_captured);
		Evas_Object *insp_btn = elm_button_add(app->cap_does_box);
		elm_object_text_set(insp_btn, "Inspect in main list  (Enter)");
		evas_object_size_hint_weight_set(insp_btn, EVAS_HINT_EXPAND, 0.0);
		evas_object_size_hint_align_set(insp_btn, EVAS_HINT_FILL, 0.5);
		evas_object_smart_callback_add(insp_btn, "clicked",
		                               on_capture_inspect_clicked, app);
		evas_object_show(insp_btn);
		elm_box_pack_end(app->cap_does_box, insp_btn);
	}
}

static void begin_capture(tk_app_t *app, bool for_macro) {
	app->macro_capturing = for_macro;
	app->capturing = true;
	app->has_last_captured = false;
	app->last_tried_combo[0] = '\0';
	app->last_tried_chord_len = 0;
	app->capture_result[0] = '\0';
	app->pending_macro_key[0] = '\0';
	app->captured_keyname[0] = '\0';
	tk_inhibit_set(app->inhibitor, true);
	update_section_visibility(app);
	rebuild_capture_view(app);
}

static void finish_capture(tk_app_t *app) {
	bool had_match = (!app->macro_capturing && app->has_last_captured);
	tk_row_t target = app->last_captured;

	app->macro_capturing = false;
	app->capturing = false;
	tk_inhibit_set(app->inhibitor, false);

	if (had_match) {
		snprintf(app->modifier, sizeof(app->modifier), "all");
		snprintf(app->group, sizeof(app->group), "All groups");
		app->search_query[0] = '\0';
		elm_object_text_set(app->mod_hoversel, "All");
		elm_object_text_set(app->group_hoversel, "All groups");
		elm_entry_entry_set(app->search_entry, "");
		refresh_filtered_shortcuts(app);
		for (size_t i = 0; i < app->nfiltered; i++) {
			if (strcmp(app->filtered[i].display, target.display) == 0 &&
			    strcmp(app->filtered[i].arg, target.arg) == 0) {
				app->selected_idx = (ssize_t)i;
				break;
			}
		}
		rebuild_shortcuts_list(app);
	}
	update_section_visibility(app);
}

/*
 * Open or close the macro editor. Always forget a key recorded for the
 * previous editor session: a stale recorded key would otherwise prefill the
 * next edit and move that macro onto another macro's key when saved.
 * Returns true when the mode changed.
 */
static bool set_macro_editor_mode(tk_app_t *app, const char *mode) {
	bool changed = strcmp(app->macro_editor_mode, mode) != 0;
	snprintf(app->macro_editor_mode, sizeof(app->macro_editor_mode), "%s", mode);
	app->macro_edit_key[0] = '\0';
	app->macro_validation_error[0] = '\0';
	return changed;
}

/* ---- Macros UI callbacks ---- */

static void on_macro_item_selected(void *data, Evas_Object *obj,
                                   void *event_info) {
	tk_app_t *app = evas_object_data_get(obj, "tk_app");
	if (!app)
		return;
	(void)event_info;
	ssize_t idx = (ssize_t)(intptr_t)data;
	if (idx >= 0 && (size_t)idx < app->nfiltered_macros) {
		app->selected_macro_idx = idx;
		set_macro_editor_mode(app, "none");
		app->show_delete_confirm = false;
		rebuild_macro_right_pane(app);
	}
}

static void rebuild_macros_list(tk_app_t *app) {
	if (!app->macro_list)
		return;
	elm_list_clear(app->macro_list);

	Elm_Object_Item *sel_it = NULL;
	for (size_t i = 0; i < app->nfiltered_macros; i++) {
		const tk_macro_t *m = &app->filtered_macros[i];
		char preview[128];
		utf8_preview(m->text, preview, sizeof(preview));

		char label[TK_MAX_FIELD * 2];
		snprintf(label, sizeof(label), "[Meta + Alt + %s]  %s — %s",
		         m->key,
		         m->description[0] ? m->description : m->key,
		         preview);
		char *lesc = markup_escape(label);
		Elm_Object_Item *it = elm_list_item_append(
			app->macro_list, lesc, NULL, NULL,
			on_macro_item_selected, (void *)(intptr_t)i);
		free(lesc);
		if ((ssize_t)i == app->selected_macro_idx)
			sel_it = it;
	}
	elm_list_go(app->macro_list);
	if (sel_it)
		elm_list_item_selected_set(sel_it, EINA_TRUE);

	char cbuf[128];
	snprintf(cbuf, sizeof(cbuf), "<color=" HEX_MUTED "><b>%zu %s</b></color>",
	         app->nmacros, app->nmacros == 1 ? "macro" : "macros");
	elm_object_text_set(app->macro_count_lbl, cbuf);

	update_macro_error_label(app);
	rebuild_macro_right_pane(app);
}

static void update_macro_error_label(tk_app_t *app) {
	if (app->macro_save_error[0] != '\0') {
		char *eesc = markup_escape(app->macro_save_error);
		char emk[TK_MAX_FIELD + 64];
		snprintf(emk, sizeof(emk), "<color=" HEX_DANGER "><b>%s</b></color>", eesc);
		free(eesc);
		elm_object_text_set(app->macro_err_lbl, emk);
		if (!app->macro_err_packed) {
			elm_box_pack_start(app->macros_view, app->macro_err_lbl);
			app->macro_err_packed = true;
		}
		evas_object_show(app->macro_err_lbl);
	} else {
		if (app->macro_err_packed) {
			elm_box_unpack(app->macros_view, app->macro_err_lbl);
			app->macro_err_packed = false;
		}
		evas_object_hide(app->macro_err_lbl);
	}
}

static void on_macro_edit_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	if (app->selected_macro_idx < 0 ||
	    (size_t)app->selected_macro_idx >= app->nfiltered_macros)
		return;
	set_macro_editor_mode(app, "edit");
	app->macro_save_error[0] = '\0';
	rebuild_macro_right_pane(app);
}

static void on_macro_copy_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	if (app->selected_macro_idx < 0 ||
	    (size_t)app->selected_macro_idx >= app->nfiltered_macros)
		return;
	const tk_macro_t *m = &app->filtered_macros[app->selected_macro_idx];
	tk_backend_copy_clipboard(m->text ? m->text : "");
}

static void on_macro_delete_ask_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	app->show_delete_confirm = true;
	rebuild_macro_right_pane(app);
}

static void on_macro_delete_cancel_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	app->show_delete_confirm = false;
	rebuild_macro_right_pane(app);
}

static void reload_all_data(tk_app_t *app) {
	free(app->rows);
	app->rows = NULL;
	app->nrows = 0;
	app->bindings_available = tk_backend_load_rows(false, &app->rows, &app->nrows);
	refresh_filtered_shortcuts(app);

	tk_macros_free(app->macros, app->nmacros);
	free(app->macro_expected_json);
	app->macros = NULL;
	app->macro_expected_json = NULL;
	app->nmacros = tk_backend_load_macros(&app->macros, &app->macro_expected_json);
	refresh_filtered_macros(app);

	rebuild_shortcuts_list(app);
	rebuild_macros_list(app);
}

static void on_macro_delete_confirm_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	if (app->selected_macro_idx < 0 ||
	    (size_t)app->selected_macro_idx >= app->nfiltered_macros)
		return;
	const char *del_key = app->filtered_macros[app->selected_macro_idx].key;

	tk_macro_t *updated = calloc(app->nmacros + 1, sizeof(*updated));
	if (!updated)
		return;
	size_t nup = 0;
	for (size_t i = 0; i < app->nmacros; i++) {
		if (strcmp(app->macros[i].key, del_key) != 0)
			updated[nup++] = app->macros[i];
	}

	char err[TK_MAX_FIELD] = "";
	if (tk_backend_save_macros(updated, nup, app->macro_expected_json,
	                           err, sizeof(err))) {
		app->show_delete_confirm = false;
		app->macro_save_error[0] = '\0';
		reload_all_data(app);
	} else {
		snprintf(app->macro_save_error, sizeof(app->macro_save_error), "%s", err);
		rebuild_macros_list(app);
	}
	free(updated);
}

static void on_macro_record_key_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	begin_capture(app, true);
}

static void on_macro_editor_cancel_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	set_macro_editor_mode(app, "none");
	rebuild_macro_right_pane(app);
}

static void update_macro_avail_badge(tk_app_t *app) {
	if (!app->macro_avail_lbl || !app->macro_key_entry)
		return;
	const char *markup = elm_entry_entry_get(app->macro_key_entry);
	char *plain = elm_entry_markup_to_utf8(markup ? markup : "");
	char k[TK_MAX_KEY] = "";
	tk_macro_key_identity(plain ? plain : "", k, sizeof(k));
	free(plain);

	if (k[0] == '\0') {
		elm_object_text_set(app->macro_avail_lbl,
		                    "<color=" HEX_MUTED "><b>Enter key</b></color>");
		return;
	}

	char conflict[TK_MAX_FIELD] = "";
	if (tk_macro_conflict(app->rows, app->nrows, k, conflict, sizeof(conflict))) {
		char *cesc = markup_escape(conflict);
		char buf[TK_MAX_FIELD + 128];
		snprintf(buf, sizeof(buf),
		         "<color=" HEX_DANGER "><b>Replaces: %s</b></color>", cesc);
		free(cesc);
		elm_object_text_set(app->macro_avail_lbl, buf);
		return;
	}

	bool exists = false;
	const char *editing_key = "";
	if (strcmp(app->macro_editor_mode, "edit") == 0 &&
	    app->selected_macro_idx >= 0 &&
	    (size_t)app->selected_macro_idx < app->nfiltered_macros) {
		editing_key = app->filtered_macros[app->selected_macro_idx].key;
	}
	for (size_t i = 0; i < app->nmacros; i++) {
		if (strcmp(app->macros[i].key, k) == 0 &&
		    (strcmp(app->macro_editor_mode, "add") == 0 ||
		     strcmp(app->macros[i].key, editing_key) != 0)) {
			exists = true;
			break;
		}
	}
	if (exists) {
		elm_object_text_set(
			app->macro_avail_lbl,
			"<color=" HEX_INFO "><b>Assigned: will overwrite</b></color>");
	} else {
		elm_object_text_set(
			app->macro_avail_lbl,
			"<color=" HEX_ACCENT "><b>Available</b></color>");
	}
}

static void on_macro_key_entry_changed(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	update_macro_avail_badge((tk_app_t *)data);
}

static void on_macro_save_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	char *kplain = elm_entry_markup_to_utf8(
		elm_entry_entry_get(app->macro_key_entry) ?: "");
	char *dplain = elm_entry_markup_to_utf8(
		elm_entry_entry_get(app->macro_desc_entry) ?: "");
	char *tplain = elm_entry_markup_to_utf8(
		elm_entry_entry_get(app->macro_text_entry) ?: "");

	char canon_key[TK_MAX_KEY] = "";
	tk_macro_key_identity(kplain ? kplain : "", canon_key, sizeof(canon_key));

	char val_err[TK_MAX_FIELD] = "";
	if (!tk_validate_macro(canon_key, tplain ? tplain : "",
	                       val_err, sizeof(val_err))) {
		snprintf(app->macro_validation_error,
		         sizeof(app->macro_validation_error), "%s", val_err);
		char *eesc = markup_escape(val_err);
		char emk[TK_MAX_FIELD + 64];
		snprintf(emk, sizeof(emk),
		         "<color=" HEX_ACCENT "><b>%s</b></color>", eesc);
		free(eesc);
		elm_object_text_set(app->macro_val_lbl, emk);
		evas_object_show(app->macro_val_lbl);
		free(kplain);
		free(dplain);
		free(tplain);
		return;
	}

	const char *orig_key = "";
	if (strcmp(app->macro_editor_mode, "edit") == 0 &&
	    app->selected_macro_idx >= 0 &&
	    (size_t)app->selected_macro_idx < app->nfiltered_macros) {
		orig_key = app->filtered_macros[app->selected_macro_idx].key;
	}

	tk_macro_t *updated = calloc(app->nmacros + 2, sizeof(*updated));
	if (!updated) {
		free(kplain);
		free(dplain);
		free(tplain);
		return;
	}
	size_t nup = 0;
	for (size_t i = 0; i < app->nmacros; i++) {
		if (strcmp(app->macros[i].key, canon_key) != 0 &&
		    (orig_key[0] == '\0' || strcmp(app->macros[i].key, orig_key) != 0)) {
			updated[nup++] = app->macros[i];
		}
	}

	tk_macro_t new_item;
	memset(&new_item, 0, sizeof(new_item));
	snprintf(new_item.key, sizeof(new_item.key), "%s", canon_key);
	if (dplain) {
		const char *ds = dplain;
		while (*ds && isspace((unsigned char)*ds))
			ds++;
		snprintf(new_item.description, sizeof(new_item.description), "%s", ds);
		size_t dl = strlen(new_item.description);
		while (dl > 0 && isspace((unsigned char)new_item.description[dl - 1]))
			new_item.description[--dl] = '\0';
	}
	new_item.text = tplain ? tplain : (char *)"";
	updated[nup++] = new_item;

	char save_err[TK_MAX_FIELD] = "";
	if (tk_backend_save_macros(updated, nup, app->macro_expected_json,
	                           save_err, sizeof(save_err))) {
		set_macro_editor_mode(app, "none");
		app->macro_save_error[0] = '\0';
		reload_all_data(app);
		for (size_t i = 0; i < app->nfiltered_macros; i++) {
			if (strcmp(app->filtered_macros[i].key, canon_key) == 0) {
				app->selected_macro_idx = (ssize_t)i;
				break;
			}
		}
		rebuild_macros_list(app);
	} else {
		/* Keep the editor and what was typed; show why the save failed. */
		snprintf(app->macro_save_error, sizeof(app->macro_save_error),
		         "%s", save_err);
		update_macro_error_label(app);
	}

	free(updated);
	free(kplain);
	free(dplain);
	free(tplain);
}

static void rebuild_macro_right_pane(tk_app_t *app) {
	if (!app->macro_right_box)
		return;
	elm_box_clear(app->macro_right_box);
	app->macro_key_entry = NULL;
	app->macro_desc_entry = NULL;
	app->macro_text_entry = NULL;
	app->macro_avail_lbl = NULL;
	app->macro_val_lbl = NULL;

	if (strcmp(app->macro_editor_mode, "none") != 0) {
		bool is_add = (strcmp(app->macro_editor_mode, "add") == 0);
		const tk_macro_t *cur =
			(!is_add && app->selected_macro_idx >= 0 &&
			 (size_t)app->selected_macro_idx < app->nfiltered_macros)
				? &app->filtered_macros[app->selected_macro_idx]
				: NULL;

		elm_box_pack_end(app->macro_right_box, make_label(
			app->macro_right_box,
			is_add
				? "<font_size=16><color=" HEX_FG "><b>Add Text Macro</b></color></font_size>"
				: "<font_size=16><color=" HEX_FG "><b>Edit Text Macro</b></color></font_size>",
			false, 0.0));

		elm_box_pack_end(app->macro_right_box, make_label(
			app->macro_right_box,
			"<color=" HEX_FG "><b>Key combination</b></color>",
			false, 0.0));

		Evas_Object *krow = elm_box_add(app->macro_right_box);
		elm_box_horizontal_set(krow, EINA_TRUE);
		elm_box_padding_set(krow, 8, 0);
		evas_object_size_hint_weight_set(krow, EVAS_HINT_EXPAND, 0.0);
		evas_object_size_hint_align_set(krow, EVAS_HINT_FILL, 0.5);
		evas_object_show(krow);

		elm_box_pack_end(krow, make_label(
			krow, "<color=" HEX_FG "><b>Meta + Alt +</b></color>", false, 0.0));

		Evas_Object *ke = elm_entry_add(krow);
		elm_entry_single_line_set(ke, EINA_TRUE);
		elm_entry_scrollable_set(ke, EINA_TRUE);
		evas_object_size_hint_weight_set(ke, EVAS_HINT_EXPAND, 0.0);
		evas_object_size_hint_align_set(ke, EVAS_HINT_FILL, 0.5);
		const char *init_key = app->macro_edit_key[0]
			? app->macro_edit_key
			: (cur ? cur->key : "");
		char *kesc = markup_escape(init_key);
		elm_entry_entry_set(ke, kesc);
		free(kesc);
		evas_object_smart_callback_add(ke, "changed",
		                               on_macro_key_entry_changed, app);
		evas_object_smart_callback_add(ke, "aborted",
		                               on_entry_aborted, app);
		evas_object_show(ke);
		app->macro_key_entry = ke;
		elm_box_pack_end(krow, ke);

		Evas_Object *rec_btn = elm_button_add(krow);
		elm_object_text_set(rec_btn, "Record key");
		evas_object_smart_callback_add(rec_btn, "clicked",
		                               on_macro_record_key_clicked, app);
		evas_object_show(rec_btn);
		elm_box_pack_end(krow, rec_btn);

		app->macro_avail_lbl = make_label(krow, "", false, 0.0);
		elm_box_pack_end(krow, app->macro_avail_lbl);
		elm_box_pack_end(app->macro_right_box, krow);
		update_macro_avail_badge(app);

		/* Description field */
		elm_box_pack_end(app->macro_right_box, make_label(
			app->macro_right_box,
			"<color=" HEX_FG "><b>Description (optional)</b></color>",
			false, 0.0));
		Evas_Object *de = elm_entry_add(app->macro_right_box);
		elm_entry_single_line_set(de, EINA_TRUE);
		elm_entry_scrollable_set(de, EINA_TRUE);
		elm_object_part_text_set(
			de, "guide", "e.g. Work Signature, Meeting Link, Shell One-liner");
		evas_object_size_hint_weight_set(de, EVAS_HINT_EXPAND, 0.0);
		evas_object_size_hint_align_set(de, EVAS_HINT_FILL, 0.5);
		char *desc_esc = markup_escape(cur ? cur->description : "");
		elm_entry_entry_set(de, desc_esc);
		free(desc_esc);
		evas_object_smart_callback_add(de, "aborted",
		                               on_entry_aborted, app);
		evas_object_show(de);
		app->macro_desc_entry = de;
		elm_box_pack_end(app->macro_right_box, de);

		/* Text expansion area */
		elm_box_pack_end(app->macro_right_box, make_label(
			app->macro_right_box,
			"<color=" HEX_FG "><b>Text to type / expand</b></color>",
			false, 0.0));
		Evas_Object *te = elm_entry_add(app->macro_right_box);
		elm_entry_single_line_set(te, EINA_FALSE);
		elm_entry_scrollable_set(te, EINA_TRUE);
		elm_object_part_text_set(
			te, "guide", "Enter the full text phrase, snippet, or boilerplate...");
		evas_object_size_hint_weight_set(te, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
		evas_object_size_hint_align_set(te, EVAS_HINT_FILL, EVAS_HINT_FILL);
		char *tesc = markup_escape(cur && cur->text ? cur->text : "");
		elm_entry_entry_set(te, tesc);
		free(tesc);
		evas_object_smart_callback_add(te, "aborted",
		                               on_entry_aborted, app);
		evas_object_show(te);
		app->macro_text_entry = te;
		elm_box_pack_end(app->macro_right_box, te);

		app->macro_val_lbl = make_label(app->macro_right_box, "", true, 0.0);
		evas_object_hide(app->macro_val_lbl);
		elm_box_pack_end(app->macro_right_box, app->macro_val_lbl);

		Evas_Object *brow = elm_box_add(app->macro_right_box);
		elm_box_horizontal_set(brow, EINA_TRUE);
		elm_box_padding_set(brow, 10, 0);
		evas_object_size_hint_weight_set(brow, 0.0, 0.0);
		evas_object_size_hint_align_set(brow, 0.0, 0.5);
		evas_object_show(brow);

		Evas_Object *save_btn = elm_button_add(brow);
		elm_object_text_set(save_btn, "Save Macro");
		evas_object_smart_callback_add(save_btn, "clicked",
		                               on_macro_save_clicked, app);
		evas_object_show(save_btn);
		elm_box_pack_end(brow, save_btn);

		Evas_Object *cancel_btn = elm_button_add(brow);
		elm_object_text_set(cancel_btn, "Cancel");
		evas_object_smart_callback_add(cancel_btn, "clicked",
		                               on_macro_editor_cancel_clicked, app);
		evas_object_show(cancel_btn);
		elm_box_pack_end(brow, cancel_btn);

		elm_box_pack_end(app->macro_right_box, brow);
		return;
	}

	if (app->selected_macro_idx < 0 ||
	    (size_t)app->selected_macro_idx >= app->nfiltered_macros) {
		elm_box_pack_end(app->macro_right_box, make_label(
			app->macro_right_box,
			"<font_size=15><color=" HEX_FG "><b>Select a text macro</b></color></font_size>",
			true, 0.5));
		elm_box_pack_end(app->macro_right_box, make_label(
			app->macro_right_box,
			"<color=" HEX_MUTED ">Choose a macro on the left to inspect, edit, or test, or click + Add Macro.</color>",
			true, 0.5));
		return;
	}

	const tk_macro_t *m = &app->filtered_macros[app->selected_macro_idx];
	char mchord[TK_MAX_CHORD_PARTS][64] = { "Meta", "Alt", "" };
	snprintf(mchord[2], sizeof(mchord[2]), "%.63s", m->key);
	elm_box_pack_end(app->macro_right_box,
	                 make_chord_row(app->macro_right_box, mchord, 3, true));

	char *desc_esc = markup_escape(
		m->description[0] ? m->description : "User text macro");
	char dmk[TK_MAX_FIELD + 128];
	snprintf(dmk, sizeof(dmk),
	         "<font_size=16><color=" HEX_FG "><b>%s</b></color></font_size>",
	         desc_esc);
	free(desc_esc);
	elm_box_pack_end(app->macro_right_box,
	                 make_label(app->macro_right_box, dmk, true, 0.0));

	size_t tlen = m->text ? strlen(m->text) : 0;
	size_t nlines = 1;
	for (size_t i = 0; i < tlen; i++) {
		if (m->text[i] == '\n')
			nlines++;
	}
	char stats[128];
	snprintf(stats, sizeof(stats), "%zu characters · %zu %s",
	         tlen, nlines, nlines == 1 ? "line" : "lines");
	elm_box_pack_end(app->macro_right_box,
	                 make_pill_badge(app->macro_right_box, stats, false));

	elm_box_pack_end(app->macro_right_box, make_label(
		app->macro_right_box,
		"<color=" HEX_MUTED "><b>Snippet preview</b></color>", false, 0.0));

	Evas_Object *prev_entry = elm_entry_add(app->macro_right_box);
	elm_entry_editable_set(prev_entry, EINA_FALSE);
	elm_entry_scrollable_set(prev_entry, EINA_TRUE);
	evas_object_size_hint_weight_set(prev_entry, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(prev_entry, EVAS_HINT_FILL, EVAS_HINT_FILL);
	char *tesc = markup_escape(m->text ? m->text : "");
	elm_entry_entry_set(prev_entry, tesc);
	free(tesc);
	evas_object_show(prev_entry);
	elm_box_pack_end(app->macro_right_box, prev_entry);

	if (!app->show_delete_confirm) {
		Evas_Object *arow = elm_box_add(app->macro_right_box);
		elm_box_horizontal_set(arow, EINA_TRUE);
		elm_box_padding_set(arow, 8, 0);
		evas_object_size_hint_weight_set(arow, 0.0, 0.0);
		evas_object_size_hint_align_set(arow, 0.0, 0.5);
		evas_object_show(arow);

		Evas_Object *ebtn = elm_button_add(arow);
		elm_object_text_set(ebtn, "Edit Macro");
		evas_object_smart_callback_add(ebtn, "clicked",
		                               on_macro_edit_clicked, app);
		evas_object_show(ebtn);
		elm_box_pack_end(arow, ebtn);

		Evas_Object *cbtn = elm_button_add(arow);
		elm_object_text_set(cbtn, "Copy to Clipboard");
		evas_object_smart_callback_add(cbtn, "clicked",
		                               on_macro_copy_clicked, app);
		evas_object_show(cbtn);
		elm_box_pack_end(arow, cbtn);

		Evas_Object *dbtn = elm_button_add(arow);
		elm_object_text_set(dbtn, "Delete Macro");
		evas_object_smart_callback_add(dbtn, "clicked",
		                               on_macro_delete_ask_clicked, app);
		evas_object_show(dbtn);
		elm_box_pack_end(arow, dbtn);

		elm_box_pack_end(app->macro_right_box, arow);
	} else {
		Evas_Object *dinner = NULL;
		Evas_Object *dcard = make_card(app->macro_right_box, COL_DANGER_BG,
		                               10, 8, &dinner);
		char *kesc = markup_escape(m->key);
		char ask_mk[1024];
		snprintf(ask_mk, sizeof(ask_mk),
		         "<color=" HEX_FG "><b>Delete macro on Meta + Alt + %s?</b></color>\n"
		         "<color=" HEX_MUTED ">This will remove the text shortcut and its keybinding.</color>",
		         kesc);
		free(kesc);
		elm_box_pack_end(dinner, make_label(dinner, ask_mk, true, 0.0));

		Evas_Object *drow = elm_box_add(dinner);
		elm_box_horizontal_set(drow, EINA_TRUE);
		elm_box_padding_set(drow, 8, 0);
		evas_object_size_hint_weight_set(drow, 0.0, 0.0);
		evas_object_size_hint_align_set(drow, 0.0, 0.5);
		evas_object_show(drow);

		Evas_Object *ok_btn = elm_button_add(drow);
		elm_object_text_set(ok_btn, "Confirm Delete");
		evas_object_smart_callback_add(ok_btn, "clicked",
		                               on_macro_delete_confirm_clicked, app);
		evas_object_show(ok_btn);
		elm_box_pack_end(drow, ok_btn);

		Evas_Object *no_btn = elm_button_add(drow);
		elm_object_text_set(no_btn, "Cancel");
		evas_object_smart_callback_add(no_btn, "clicked",
		                               on_macro_delete_cancel_clicked, app);
		evas_object_show(no_btn);
		elm_box_pack_end(drow, no_btn);

		elm_box_pack_end(dinner, drow);
		elm_box_pack_end(app->macro_right_box, dcard);
	}
	if (app->macro_right_scroller)
		elm_scroller_region_show(app->macro_right_scroller, 0, 0, 1, 1);
}

static void update_section_visibility(tk_app_t *app) {
	if (app->content_slot)
		elm_box_unpack_all(app->content_slot);
	evas_object_hide(app->shortcuts_view);
	evas_object_hide(app->table_view);
	evas_object_hide(app->capture_view);
	evas_object_hide(app->macros_view);

	if (app->capturing) {
		elm_box_pack_end(app->content_slot, app->capture_view);
		evas_object_show(app->capture_view);
		elm_object_focus_set(app->win, EINA_TRUE);
		return;
	}

	if (strcmp(app->current_section, "macros") == 0) {
		elm_object_text_set(
			app->title_lbl,
			"<font_size=18><color=" HEX_FG "><b>Text macros</b></color></font_size>");
		elm_win_title_set(app->win, "Text macros — tam-keys");
		elm_box_pack_end(app->content_slot, app->macros_view);
		evas_object_show(app->macros_view);
		return;
	}

	elm_object_text_set(
		app->title_lbl,
		"<font_size=18><color=" HEX_FG "><b>Keyboard shortcuts</b></color></font_size>");
	elm_win_title_set(app->win, "Keyboard shortcuts — tam-keys");
	if (app->showing_table) {
		elm_object_text_set(app->avail_btn, "Back to list");
		rebuild_availability_table(app);
		elm_box_pack_end(app->content_slot, app->table_view);
		evas_object_show(app->table_view);
		if (app->table_scroller)
			elm_scroller_region_show(app->table_scroller, 0, 0, 1, 1);
	} else {
		elm_object_text_set(app->avail_btn, "Availability table");
		elm_box_pack_end(app->content_slot, app->shortcuts_view);
		evas_object_show(app->shortcuts_view);
	}
}

/* ---- Top-level controls & keyboard navigation ---- */

static void handle_escape_step(tk_app_t *app) {
	if (strcmp(app->macro_editor_mode, "none") != 0) {
		set_macro_editor_mode(app, "none");
		rebuild_macro_right_pane(app);
		return;
	}
	if (app->show_delete_confirm) {
		app->show_delete_confirm = false;
		rebuild_macro_right_pane(app);
		return;
	}
	if (strcmp(app->current_section, "macros") == 0 &&
	    app->macro_search_query[0] != '\0') {
		app->macro_search_query[0] = '\0';
		elm_entry_entry_set(app->macro_search_entry, "");
		refresh_filtered_macros(app);
		rebuild_macros_list(app);
		return;
	}
	if (app->capturing) {
		finish_capture(app);
		return;
	}
	if (app->showing_table) {
		app->showing_table = false;
		update_section_visibility(app);
		return;
	}
	if (app->search_query[0] != '\0') {
		app->search_query[0] = '\0';
		elm_entry_entry_set(app->search_entry, "");
		refresh_filtered_shortcuts(app);
		rebuild_shortcuts_list(app);
		return;
	}
	elm_exit();
}

static bool is_modifier_keysym(const char *k) {
	if (!k)
		return false;
	return strncmp(k, "Shift_", 6) == 0 ||
	       strncmp(k, "Control_", 8) == 0 ||
	       strncmp(k, "Alt_", 4) == 0 ||
	       strncmp(k, "Meta_", 5) == 0 ||
	       strncmp(k, "Super_", 6) == 0 ||
	       strncmp(k, "Hyper_", 6) == 0 ||
	       strcmp(k, "ISO_Level3_Shift") == 0;
}

static void normalize_evas_key(const char *evas_key, char *out, size_t out_len) {
	if (!evas_key) {
		out[0] = '\0';
		return;
	}
	if (strcasecmp(evas_key, "Return") == 0 ||
	    strcasecmp(evas_key, "KP_Enter") == 0)
		snprintf(out, out_len, "RETURN");
	else if (strcasecmp(evas_key, "space") == 0)
		snprintf(out, out_len, "SPACE");
	else if (strcasecmp(evas_key, "Tab") == 0 ||
	         strcasecmp(evas_key, "ISO_Left_Tab") == 0)
		snprintf(out, out_len, "TAB");
	else if (strcasecmp(evas_key, "BackSpace") == 0)
		snprintf(out, out_len, "BACKSPACE");
	else if (strcasecmp(evas_key, "Delete") == 0)
		snprintf(out, out_len, "DELETE");
	else if (strcasecmp(evas_key, "Escape") == 0)
		snprintf(out, out_len, "ESCAPE");
	else if (strcasecmp(evas_key, "Left") == 0)
		snprintf(out, out_len, "LEFT");
	else if (strcasecmp(evas_key, "Right") == 0)
		snprintf(out, out_len, "RIGHT");
	else if (strcasecmp(evas_key, "Up") == 0)
		snprintf(out, out_len, "UP");
	else if (strcasecmp(evas_key, "Down") == 0)
		snprintf(out, out_len, "DOWN");
	else if (strlen(evas_key) == 1) {
		out[0] = (char)toupper((unsigned char)evas_key[0]);
		out[1] = '\0';
	} else {
		snprintf(out, out_len, "%s", evas_key);
	}
}

static bool is_text_entry_focused(const tk_app_t *app) {
	Evas_Object *f = elm_object_focused_object_get(app->win);
	if (!f)
		return false;
	return f == app->search_entry ||
	       f == app->macro_search_entry ||
	       f == app->macro_key_entry ||
	       f == app->macro_desc_entry ||
	       f == app->macro_text_entry;
}

static Eina_Bool handle_key_down(tk_app_t *app, Evas_Event_Key_Down *ev) {
	if (!ev || !ev->key)
		return EINA_FALSE;

	bool ctrl = evas_key_modifier_is_set(ev->modifiers, "Control");
	bool alt = evas_key_modifier_is_set(ev->modifiers, "Alt");
	bool shift = evas_key_modifier_is_set(ev->modifiers, "Shift");
	bool meta = evas_key_modifier_is_set(ev->modifiers, "Super") ||
	            evas_key_modifier_is_set(ev->modifiers, "Meta") ||
	            evas_key_modifier_is_set(ev->modifiers, "Hyper");

	if (app->capturing) {
		if (!app->macro_capturing && strcmp(ev->key, "Escape") == 0) {
			handle_escape_step(app);
			return EINA_TRUE;
		}
		if (!app->macro_capturing && app->has_last_captured &&
		    (strcmp(ev->key, "Return") == 0 ||
		     strcmp(ev->key, "KP_Enter") == 0)) {
			finish_capture(app);
			return EINA_TRUE;
		}
		if (is_modifier_keysym(ev->key))
			return EINA_TRUE;

		uint32_t mask = (meta ? 64u : 0u) | (ctrl ? 4u : 0u) |
		                (alt ? 8u : 0u) | (shift ? 1u : 0u);
		char key[TK_MAX_KEY] = "";
		normalize_evas_key(ev->key, key, sizeof(key));

		if (app->macro_capturing) {
			char mkey[TK_MAX_KEY] = "";
			if (shift && ev->keycode > 8) {
				snprintf(mkey, sizeof(mkey), "CODE:%u", ev->keycode);
			} else {
				tk_macro_key_identity(key, mkey, sizeof(mkey));
			}
			if (mkey[0] == '\0')
				return EINA_TRUE;
			snprintf(app->pending_macro_key, sizeof(app->pending_macro_key),
			         "%s", mkey);
			snprintf(app->captured_keyname, sizeof(app->captured_keyname),
			         "%s", ev->key);
			snprintf(app->capture_result, sizeof(app->capture_result),
			         "Recorded %s. Release the key.", mkey);
			rebuild_capture_view(app);
			return EINA_TRUE;
		}

		app->last_tried_chord_len =
			tk_chord_keys(mask, key, app->last_tried_chord);
		tk_combo_text(mask, key, app->last_tried_combo,
		              sizeof(app->last_tried_combo));

		tk_row_t *matches = NULL;
		size_t nmatches = tk_captured_bindings(
			app->rows, app->nrows, mask, key, ev->keycode, &matches);
		if (nmatches > 0) {
			app->has_last_captured = true;
			app->last_captured = matches[0];
			snprintf(app->capture_result, sizeof(app->capture_result),
			         "%.120s  ->  %.800s", matches[0].combo, matches[0].does);
		} else {
			app->has_last_captured = false;
			snprintf(app->capture_result, sizeof(app->capture_result),
			         "%s  ->  No matching shortcut found",
			         app->last_tried_combo);
		}
		free(matches);
		rebuild_capture_view(app);
		return EINA_TRUE;
	}

	if (ev->event_flags & EVAS_EVENT_FLAG_ON_HOLD)
		return EINA_FALSE;

	/* Non-capturing shortcuts */
	if (strcmp(ev->key, "Escape") == 0) {
		handle_escape_step(app);
		return EINA_TRUE;
	}
	if ((meta && strcmp(ev->key, "BackSpace") == 0) ||
	    (ctrl && (strcmp(ev->key, "q") == 0 || strcmp(ev->key, "Q") == 0))) {
		elm_exit();
		return EINA_TRUE;
	}
	if (ctrl && strcmp(ev->key, "1") == 0) {
		snprintf(app->current_section, sizeof(app->current_section),
		         "shortcuts");
		update_section_visibility(app);
		elm_object_focus_set(app->search_entry, EINA_TRUE);
		return EINA_TRUE;
	}
	if (ctrl && strcmp(ev->key, "2") == 0) {
		snprintf(app->current_section, sizeof(app->current_section), "macros");
		if (set_macro_editor_mode(app, "none"))
			rebuild_macro_right_pane(app);
		update_section_visibility(app);
		elm_object_focus_set(app->macro_search_entry, EINA_TRUE);
		return EINA_TRUE;
	}
	if (ctrl && (strcmp(ev->key, "f") == 0 || strcmp(ev->key, "F") == 0)) {
		if (strcmp(app->current_section, "macros") == 0)
			elm_object_focus_set(app->macro_search_entry, EINA_TRUE);
		else
			elm_object_focus_set(app->search_entry, EINA_TRUE);
		return EINA_TRUE;
	}
	if (!ctrl && !alt && !meta && strcmp(ev->key, "slash") == 0 &&
	    !is_text_entry_focused(app)) {
		if (strcmp(app->current_section, "macros") == 0)
			elm_object_focus_set(app->macro_search_entry, EINA_TRUE);
		else
			elm_object_focus_set(app->search_entry, EINA_TRUE);
		return EINA_TRUE;
	}
	if (ctrl && (strcmp(ev->key, "c") == 0 || strcmp(ev->key, "C") == 0) &&
	    !is_text_entry_focused(app)) {
		if (strcmp(app->current_section, "macros") == 0) {
			if (app->selected_macro_idx >= 0 &&
			    (size_t)app->selected_macro_idx < app->nfiltered_macros) {
				const tk_macro_t *m =
					&app->filtered_macros[app->selected_macro_idx];
				tk_backend_copy_clipboard(m->text ? m->text : "");
				return EINA_TRUE;
			}
		} else if (app->selected_idx >= 0 &&
		           (size_t)app->selected_idx < app->nfiltered) {
			const tk_row_t *r = &app->filtered[app->selected_idx];
			if (r->arg[0] != '\0') {
				tk_backend_copy_clipboard(r->arg);
				return EINA_TRUE;
			}
		}
	}
	if (ctrl && (strcmp(ev->key, "u") == 0 || strcmp(ev->key, "U") == 0)) {
		reload_all_data(app);
		return EINA_TRUE;
	}
	if (ctrl && (strcmp(ev->key, "n") == 0 || strcmp(ev->key, "N") == 0) &&
	    strcmp(app->current_section, "macros") == 0) {
		set_macro_editor_mode(app, "add");
		rebuild_macro_right_pane(app);
		return EINA_TRUE;
	}
	return EINA_FALSE;
}

static Eina_Bool handle_key_up(tk_app_t *app, Evas_Event_Key_Up *ev) {
	if (!ev || !ev->key)
		return EINA_FALSE;
	if (!app->macro_capturing || app->pending_macro_key[0] == '\0')
		return EINA_FALSE;
	if (strcmp(ev->key, app->captured_keyname) != 0)
		return EINA_FALSE;

	snprintf(app->macro_edit_key, sizeof(app->macro_edit_key), "%s",
	         app->pending_macro_key);
	app->macro_capturing = false;
	app->capturing = false;
	tk_inhibit_set(app->inhibitor, false);
	update_section_visibility(app);
	/*
	 * The editor widgets stay alive behind the capture view; fill in only the
	 * key so the description and text already typed are kept.
	 */
	if (app->macro_key_entry) {
		char *kesc = markup_escape(app->macro_edit_key);
		elm_entry_entry_set(app->macro_key_entry, kesc);
		free(kesc);
		update_macro_avail_badge(app);
	} else {
		rebuild_macro_right_pane(app);
	}
	return EINA_TRUE;
}

static Eina_Bool on_win_elm_event(void *data, Evas_Object *obj,
                                  Evas_Object *src, Evas_Callback_Type type,
                                  void *event_info) {
	(void)obj;
	(void)src;
	tk_app_t *app = data;
	if (type == EVAS_CALLBACK_KEY_DOWN)
		return handle_key_down(app, event_info);
	if (type == EVAS_CALLBACK_KEY_UP)
		return handle_key_up(app, event_info);
	return EINA_FALSE;
}

static void on_search_activated(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	if (app->shortcut_list)
		elm_object_focus_set(app->shortcut_list, EINA_TRUE);
}

static void on_macro_search_activated(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	if (app->macro_list)
		elm_object_focus_set(app->macro_list, EINA_TRUE);
}

static void on_entry_aborted(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	handle_escape_step((tk_app_t *)data);
}

/* ---- Control callbacks ---- */

static void on_win_del(void *data, Evas_Object *obj, void *event_info) {
	(void)data;
	(void)obj;
	(void)event_info;
	elm_exit();
}

static void on_tab_shortcuts_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	snprintf(app->current_section, sizeof(app->current_section), "shortcuts");
	update_section_visibility(app);
}

static void on_tab_macros_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	snprintf(app->current_section, sizeof(app->current_section), "macros");
	if (set_macro_editor_mode(app, "none"))
		rebuild_macro_right_pane(app);
	update_section_visibility(app);
}

static void on_search_changed(void *data, Evas_Object *obj, void *ev) {
	(void)ev;
	tk_app_t *app = data;
	const char *mk = elm_entry_entry_get(obj);
	char *plain = elm_entry_markup_to_utf8(mk ? mk : "");
	snprintf(app->search_query, sizeof(app->search_query), "%s",
	         plain ? plain : "");
	free(plain);
	refresh_filtered_shortcuts(app);
	rebuild_shortcuts_list(app);
}

static void on_try_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	begin_capture((tk_app_t *)data, false);
}

static void on_cap_back_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	finish_capture((tk_app_t *)data);
}

static void on_avail_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	app->showing_table = !app->showing_table;
	update_section_visibility(app);
}

static void on_table_back_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	app->showing_table = false;
	update_section_visibility(app);
}

static void on_reset_filters_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	snprintf(app->modifier, sizeof(app->modifier), "all");
	snprintf(app->group, sizeof(app->group), "All groups");
	app->search_query[0] = '\0';
	elm_object_text_set(app->mod_hoversel, "All");
	elm_object_text_set(app->group_hoversel, "All groups");
	elm_entry_entry_set(app->search_entry, "");
	refresh_filtered_shortcuts(app);
	rebuild_shortcuts_list(app);
}

typedef struct {
	tk_app_t *app;
	const char *label;
	const char *value;
} filter_choice_t;

static void on_mod_selected(void *data, Evas_Object *obj, void *ev) {
	(void)ev;
	const filter_choice_t *ch = data;
	snprintf(ch->app->modifier, sizeof(ch->app->modifier), "%s", ch->value);
	elm_object_text_set(obj, ch->label);
	refresh_filtered_shortcuts(ch->app);
	rebuild_shortcuts_list(ch->app);
}

static void on_group_selected(void *data, Evas_Object *obj, void *ev) {
	(void)ev;
	const filter_choice_t *ch = data;
	snprintf(ch->app->group, sizeof(ch->app->group), "%s", ch->value);
	elm_object_text_set(obj, ch->label);
	refresh_filtered_shortcuts(ch->app);
	rebuild_shortcuts_list(ch->app);
}

static void on_sort_selected(void *data, Evas_Object *obj, void *ev) {
	(void)ev;
	const filter_choice_t *ch = data;
	snprintf(ch->app->sort_order, sizeof(ch->app->sort_order), "%s", ch->value);
	elm_object_text_set(obj, ch->label);
	refresh_filtered_shortcuts(ch->app);
	rebuild_shortcuts_list(ch->app);
}

static void on_macro_search_changed(void *data, Evas_Object *obj, void *ev) {
	(void)ev;
	tk_app_t *app = data;
	const char *mk = elm_entry_entry_get(obj);
	char *plain = elm_entry_markup_to_utf8(mk ? mk : "");
	snprintf(app->macro_search_query, sizeof(app->macro_search_query),
	         "%s", plain ? plain : "");
	free(plain);
	refresh_filtered_macros(app);
	rebuild_macros_list(app);
}

static void on_macro_add_clicked(void *data, Evas_Object *obj, void *ev) {
	(void)obj;
	(void)ev;
	tk_app_t *app = data;
	set_macro_editor_mode(app, "add");
	rebuild_macro_right_pane(app);
}

static void on_inhibit_state_changed(void *data, bool active) {
	(void)active;
	tk_app_t *app = data;
	if (app->capturing)
		rebuild_capture_view(app);
}

static Eina_Bool on_auto_close_timer(void *data) {
	(void)data;
	elm_exit();
	return ECORE_CALLBACK_CANCEL;
}

int tk_ui_run(int argc, char **argv, const char *initial_section,
              int auto_close_ms) {
	/*
	 * Prefer pure Wayland SHM for this flat 2D UI unless overridden by the
	 * user: avoids unnecessary EGL/DRM and ecore_wl2 dmabuf/libdrm_intel
	 * probes (legacy i915 ioctl noise) and X11 probing while keeping full
	 * wp_viewporter HiDPI sharpness.
	 */
	setenv("ELM_ACCEL", "none", 0);
	setenv("EVAS_WAYLAND_SHM_DISABLE_DMABUF", "1", 0);
	if (getenv("WAYLAND_DISPLAY"))
		setenv("ELM_DISPLAY", "wl", 0);

	/* tam-keys does not use XDG desktop/icon caches; skip spawning efreetd. */
	efreet_cache_disable();

	elm_init(argc, argv);
	elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_LAST_WINDOW_CLOSED);
	elm_config_font_hint_type_set(EVAS_FONT_HINTING_BYTECODE);

	/*
	 * Give scrollbars a distinct Tamarack neutral sage-gray thumb (and gold
	 * when dragged) so they never blend into Elementary's blue list selection.
	 */
	edje_color_class_set("/fg/normal/scroller/bar",
	                     154, 163, 145, 255, 0, 0, 0, 0, 0, 0, 0, 0);
	edje_color_class_set("/fg/normal/scroller/bar/vertical",
	                     154, 163, 145, 255, 0, 0, 0, 0, 0, 0, 0, 0);
	edje_color_class_set("/fg/normal/scroller/bar/horizontal",
	                     154, 163, 145, 255, 0, 0, 0, 0, 0, 0, 0, 0);
	edje_color_class_set("/fg/pressed/scroller/bar/vertical",
	                     226, 180, 74, 255, 0, 0, 0, 0, 0, 0, 0, 0);
	edje_color_class_set("/fg/pressed/scroller/bar/horizontal",
	                     226, 180, 74, 255, 0, 0, 0, 0, 0, 0, 0, 0);
	edje_color_class_apply();

	tk_app_t app;
	memset(&app, 0, sizeof(app));
	snprintf(app.modifier, sizeof(app.modifier), "all");
	snprintf(app.group, sizeof(app.group), "All groups");
	snprintf(app.sort_order, sizeof(app.sort_order), "name");
	snprintf(app.current_section, sizeof(app.current_section), "%s",
	         (initial_section && strcmp(initial_section, "macros") == 0)
	             ? "macros"
	             : "shortcuts");
	snprintf(app.macro_editor_mode, sizeof(app.macro_editor_mode), "none");

	/* Load bindings and macros */
	app.bindings_available =
		tk_backend_load_rows(false, &app.rows, &app.nrows);
	refresh_filtered_shortcuts(&app);
	app.nmacros =
		tk_backend_load_macros(&app.macros, &app.macro_expected_json);
	refresh_filtered_macros(&app);

	/* Main Window */
	app.win = elm_win_add(NULL, "org.tamlinux.keys", ELM_WIN_BASIC);
	elm_win_title_set(app.win, "Keyboard shortcuts — tam-keys");
	elm_win_autodel_set(app.win, EINA_TRUE);
	/*
	 * No EFL client-side frame: tam-pane draws the border, the header row
	 * carries the title and Close button, and the surface stays fully opaque.
	 * A CSD frame adds transparent shadow margins that must be translated on
	 * fractionally scaled outputs; any opaque-region error there shows stale
	 * pixels on screen (and black in a frozen screenshot).
	 */
	elm_win_borderless_set(app.win, EINA_TRUE);
	elm_win_alpha_set(app.win, EINA_FALSE);
	evas_object_smart_callback_add(app.win, "delete,request", on_win_del, &app);

	Evas_Object *bg = elm_bg_add(app.win);
	elm_bg_color_set(bg, 15, 20, 16);
	evas_object_size_hint_weight_set(bg, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	elm_win_resize_object_add(app.win, bg);
	evas_object_show(bg);

	/* Outer padded frame for window margins */
	Evas_Object *outer = elm_table_add(app.win);
	evas_object_size_hint_weight_set(outer, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(outer, EVAS_HINT_FILL, EVAS_HINT_FILL);
	elm_win_resize_object_add(app.win, outer);
	evas_object_show(outer);

	elm_table_pack(outer, make_pad_rect(outer, 14, 12), 0, 0, 1, 1);
	elm_table_pack(outer, make_pad_rect(outer, 14, 12), 2, 2, 1, 1);

	/* Root vertical box */
	Evas_Object *root = elm_box_add(outer);
	elm_box_horizontal_set(root, EINA_FALSE);
	elm_box_padding_set(root, 0, 10);
	evas_object_size_hint_weight_set(root, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(root, EVAS_HINT_FILL, EVAS_HINT_FILL);
	elm_table_pack(outer, root, 1, 1, 1, 1);
	evas_object_show(root);

	/* 1. Header Bar */
	Evas_Object *hdr = elm_box_add(root);
	elm_box_horizontal_set(hdr, EINA_TRUE);
	elm_box_padding_set(hdr, 10, 0);
	evas_object_size_hint_weight_set(hdr, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(hdr, EVAS_HINT_FILL, 0.5);
	evas_object_show(hdr);

	app.title_lbl = make_label(
		hdr,
		"<font_size=18><color=" HEX_FG "><b>Keyboard shortcuts</b></color></font_size>",
		false, 0.0);
	elm_box_pack_end(hdr, app.title_lbl);

	app.tab_shortcuts_btn = elm_button_add(hdr);
	elm_object_text_set(app.tab_shortcuts_btn, "Shortcuts  (Ctrl+1)");
	evas_object_smart_callback_add(app.tab_shortcuts_btn, "clicked",
	                               on_tab_shortcuts_clicked, &app);
	evas_object_show(app.tab_shortcuts_btn);
	elm_box_pack_end(hdr, app.tab_shortcuts_btn);

	app.tab_macros_btn = elm_button_add(hdr);
	elm_object_text_set(app.tab_macros_btn, "Text Macros  (Ctrl+2)");
	evas_object_smart_callback_add(app.tab_macros_btn, "clicked",
	                               on_tab_macros_clicked, &app);
	evas_object_show(app.tab_macros_btn);
	elm_box_pack_end(hdr, app.tab_macros_btn);

	char vbadge[64];
	snprintf(vbadge, sizeof(vbadge), "v%s", TK_VERSION);
	Evas_Object *vpill = make_pill_badge(hdr, vbadge, true);
	elm_object_tooltip_text_set(vpill, "Tamlinux EFL Keybinding Explorer (tam-keys)");
	elm_box_pack_end(hdr, vpill);

	/* Spacer */
	Evas_Object *spacer = evas_object_rectangle_add(evas_object_evas_get(app.win));
	evas_object_color_set(spacer, 0, 0, 0, 0);
	evas_object_size_hint_weight_set(spacer, EVAS_HINT_EXPAND, 0.0);
	evas_object_show(spacer);
	elm_box_pack_end(hdr, spacer);

	app.close_btn = elm_button_add(hdr);
	elm_object_text_set(app.close_btn, "Close  (Esc)");
	evas_object_smart_callback_add(app.close_btn, "clicked", on_win_del, &app);
	evas_object_show(app.close_btn);
	elm_box_pack_end(hdr, app.close_btn);

	elm_box_pack_end(root, hdr);

	/* Active view slot (holds only the single visible section view) */
	app.content_slot = elm_box_add(root);
	elm_box_horizontal_set(app.content_slot, EINA_FALSE);
	evas_object_size_hint_weight_set(app.content_slot, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.content_slot, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(app.content_slot);
	elm_box_pack_end(root, app.content_slot);

	/* 2. Shortcuts View */
	app.shortcuts_view = elm_box_add(app.content_slot);
	elm_box_horizontal_set(app.shortcuts_view, EINA_FALSE);
	elm_box_padding_set(app.shortcuts_view, 0, 8);
	evas_object_size_hint_weight_set(app.shortcuts_view, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.shortcuts_view, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);

	/* Search row */
	Evas_Object *srow = elm_box_add(app.shortcuts_view);
	elm_box_horizontal_set(srow, EINA_TRUE);
	elm_box_padding_set(srow, 10, 0);
	evas_object_size_hint_weight_set(srow, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(srow, EVAS_HINT_FILL, 0.5);
	evas_object_show(srow);

	app.search_entry = elm_entry_add(srow);
	elm_entry_single_line_set(app.search_entry, EINA_TRUE);
	elm_entry_scrollable_set(app.search_entry, EINA_TRUE);
	elm_object_part_text_set(
		app.search_entry, "guide",
		"Search shortcuts, actions, or commands (e.g. terminal, workspace, close)...");
	evas_object_size_hint_weight_set(app.search_entry, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(app.search_entry, EVAS_HINT_FILL, 0.5);
	evas_object_smart_callback_add(app.search_entry, "changed",
	                               on_search_changed, &app);
	evas_object_smart_callback_add(app.search_entry, "activated",
	                               on_search_activated, &app);
	evas_object_smart_callback_add(app.search_entry, "aborted",
	                               on_entry_aborted, &app);
	evas_object_show(app.search_entry);
	elm_box_pack_end(srow, app.search_entry);

	app.try_btn = elm_button_add(srow);
	elm_object_text_set(app.try_btn, "Try a shortcut");
	evas_object_smart_callback_add(app.try_btn, "clicked", on_try_clicked, &app);
	evas_object_show(app.try_btn);
	elm_box_pack_end(srow, app.try_btn);

	elm_box_pack_end(app.shortcuts_view, srow);

	/* Filter row */
	Evas_Object *frow = elm_box_add(app.shortcuts_view);
	app.filter_row = frow;
	elm_box_horizontal_set(frow, EINA_TRUE);
	elm_box_padding_set(frow, 8, 0);
	evas_object_size_hint_weight_set(frow, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(frow, EVAS_HINT_FILL, 0.5);
	evas_object_show(frow);

	elm_box_pack_end(frow, make_label(
		frow, "<color=" HEX_FG ">Modifier keys</color>", false, 0.0));

	app.mod_hoversel = elm_hoversel_add(frow);
	elm_hoversel_hover_parent_set(app.mod_hoversel, app.win);
	elm_object_text_set(app.mod_hoversel, "All");
	static filter_choice_t mod_choices[5];
	static const char *mod_labels[5] = {
		"All", "Meta", "Meta + Alt", "Meta + Ctrl", "Meta + Shift"
	};
	static const char *mod_vals[5] = {
		"all", "meta", "alt", "ctrl", "shift"
	};
	for (int i = 0; i < 5; i++) {
		mod_choices[i] = (filter_choice_t){ &app, mod_labels[i], mod_vals[i] };
		elm_hoversel_item_add(app.mod_hoversel, mod_labels[i], NULL,
		                      ELM_ICON_NONE, on_mod_selected, &mod_choices[i]);
	}
	evas_object_show(app.mod_hoversel);
	elm_box_pack_end(frow, app.mod_hoversel);

	elm_box_pack_end(frow, make_label(
		frow, "<color=" HEX_FG ">Groups</color>", false, 0.0));

	app.group_hoversel = elm_hoversel_add(frow);
	elm_hoversel_hover_parent_set(app.group_hoversel, app.win);
	elm_object_text_set(app.group_hoversel, "All groups");
	static filter_choice_t grp_choices[6];
	static const char *grp_labels[6] = {
		"All groups", "Workspaces", "Windows",
		"Media and display", "Applications", "Other"
	};
	for (int i = 0; i < 6; i++) {
		grp_choices[i] = (filter_choice_t){ &app, grp_labels[i], grp_labels[i] };
		elm_hoversel_item_add(app.group_hoversel, grp_labels[i], NULL,
		                      ELM_ICON_NONE, on_group_selected, &grp_choices[i]);
	}
	evas_object_show(app.group_hoversel);
	elm_box_pack_end(frow, app.group_hoversel);

	elm_box_pack_end(frow, make_label(
		frow, "<color=" HEX_FG ">Sort by</color>", false, 0.0));

	app.sort_hoversel = elm_hoversel_add(frow);
	elm_hoversel_hover_parent_set(app.sort_hoversel, app.win);
	elm_object_text_set(app.sort_hoversel, "Action name");
	static filter_choice_t sort_choices[2];
	sort_choices[0] = (filter_choice_t){ &app, "Action name", "name" };
	sort_choices[1] = (filter_choice_t){ &app, "Key", "key" };
	elm_hoversel_item_add(app.sort_hoversel, "Action name", NULL,
	                      ELM_ICON_NONE, on_sort_selected, &sort_choices[0]);
	elm_hoversel_item_add(app.sort_hoversel, "Key", NULL,
	                      ELM_ICON_NONE, on_sort_selected, &sort_choices[1]);
	evas_object_show(app.sort_hoversel);
	elm_box_pack_end(frow, app.sort_hoversel);

	app.avail_btn = elm_button_add(frow);
	elm_object_text_set(app.avail_btn, "Availability table");
	evas_object_smart_callback_add(app.avail_btn, "clicked",
	                               on_avail_clicked, &app);
	evas_object_show(app.avail_btn);
	elm_box_pack_end(frow, app.avail_btn);

	Evas_Object *fspacer = evas_object_rectangle_add(evas_object_evas_get(app.win));
	evas_object_color_set(fspacer, 0, 0, 0, 0);
	evas_object_size_hint_weight_set(fspacer, EVAS_HINT_EXPAND, 0.0);
	evas_object_show(fspacer);
	elm_box_pack_end(frow, fspacer);

	app.reset_btn = elm_button_add(frow);
	elm_object_text_set(app.reset_btn, "Reset filters");
	evas_object_smart_callback_add(app.reset_btn, "clicked",
	                               on_reset_filters_clicked, &app);
	app.reset_btn_packed = false;

	app.count_lbl = make_label(frow, "", false, 1.0);
	elm_box_pack_end(frow, app.count_lbl);

	elm_box_pack_end(app.shortcuts_view, frow);

	/* Split panes: Left shortcut list (52%) + Right details inspector (48%) */
	Evas_Object *split = elm_panes_add(app.shortcuts_view);
	elm_panes_content_left_size_set(split, 0.52);
	evas_object_size_hint_weight_set(split, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(split, EVAS_HINT_FILL, EVAS_HINT_FILL);
	evas_object_show(split);

	app.shortcut_list = elm_list_add(split);
	evas_object_data_set(app.shortcut_list, "tk_app", &app);
	elm_list_mode_set(app.shortcut_list, ELM_LIST_COMPRESS);
	elm_list_select_mode_set(app.shortcut_list, ELM_OBJECT_SELECT_MODE_ALWAYS);
	elm_scroller_policy_set(app.shortcut_list,
	                        ELM_SCROLLER_POLICY_OFF,
	                        ELM_SCROLLER_POLICY_ON);
	evas_object_size_hint_weight_set(app.shortcut_list, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.shortcut_list, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(app.shortcut_list);
	elm_object_part_content_set(split, "left", app.shortcut_list);

	Evas_Object *details_panel = elm_table_add(split);
	evas_object_size_hint_weight_set(details_panel, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(details_panel, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(details_panel);

	Evas_Object *details_bg =
		evas_object_rectangle_add(evas_object_evas_get(app.win));
	evas_object_color_set(details_bg, COL_SURFACE);
	evas_object_size_hint_weight_set(details_bg, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(details_bg, EVAS_HINT_FILL, EVAS_HINT_FILL);
	elm_table_pack(details_panel, details_bg, 0, 0, 1, 1);
	evas_object_show(details_bg);

	app.details_scroller = elm_scroller_add(details_panel);
	elm_scroller_bounce_set(app.details_scroller, EINA_FALSE, EINA_TRUE);
	elm_scroller_policy_set(app.details_scroller,
	                        ELM_SCROLLER_POLICY_OFF,
	                        ELM_SCROLLER_POLICY_AUTO);
	elm_scroller_content_min_limit(app.details_scroller, EINA_TRUE, EINA_FALSE);
	evas_object_size_hint_weight_set(app.details_scroller, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.details_scroller, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(app.details_scroller);

	Evas_Object *details_pad = elm_table_add(app.details_scroller);
	evas_object_size_hint_weight_set(details_pad, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(details_pad, EVAS_HINT_FILL, 0.0);
	evas_object_show(details_pad);
	elm_table_pack(details_pad, make_pad_rect(details_pad, 14, 12), 0, 0, 1, 1);
	elm_table_pack(details_pad, make_pad_rect(details_pad, 14, 12), 2, 2, 1, 1);

	app.details_box = elm_box_add(details_pad);
	elm_box_horizontal_set(app.details_box, EINA_FALSE);
	elm_box_padding_set(app.details_box, 0, 10);
	evas_object_size_hint_weight_set(app.details_box, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(app.details_box, EVAS_HINT_FILL, 0.0);
	evas_object_show(app.details_box);
	elm_table_pack(details_pad, app.details_box, 1, 1, 1, 1);

	elm_object_content_set(app.details_scroller, details_pad);
	elm_table_pack(details_panel, app.details_scroller, 0, 0, 1, 1);
	elm_object_part_content_set(split, "right", details_panel);

	elm_box_pack_end(app.shortcuts_view, split);

	/* 3. Availability Table View */
	app.table_view = elm_box_add(app.content_slot);
	elm_box_horizontal_set(app.table_view, EINA_FALSE);
	elm_box_padding_set(app.table_view, 0, 8);
	evas_object_size_hint_weight_set(app.table_view, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.table_view, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);

	Evas_Object *tbar = elm_box_add(app.table_view);
	elm_box_horizontal_set(tbar, EINA_TRUE);
	elm_box_padding_set(tbar, 10, 0);
	evas_object_size_hint_weight_set(tbar, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(tbar, EVAS_HINT_FILL, 0.5);
	evas_object_show(tbar);

	app.table_status_lbl = make_label(tbar, "", true, 0.0);
	elm_box_pack_end(tbar, app.table_status_lbl);

	Evas_Object *tback_btn = elm_button_add(tbar);
	elm_object_text_set(tback_btn, "Back to list  (Esc)");
	evas_object_smart_callback_add(tback_btn, "clicked",
	                               on_table_back_clicked, &app);
	evas_object_show(tback_btn);
	elm_box_pack_end(tbar, tback_btn);
	elm_box_pack_end(app.table_view, tbar);

	app.table_scroller = elm_scroller_add(app.table_view);
	elm_scroller_policy_set(app.table_scroller,
	                        ELM_SCROLLER_POLICY_OFF,
	                        ELM_SCROLLER_POLICY_AUTO);
	elm_scroller_content_min_limit(app.table_scroller, EINA_TRUE, EINA_FALSE);
	evas_object_size_hint_weight_set(app.table_scroller, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.table_scroller, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(app.table_scroller);

	app.table_box = elm_box_add(app.table_scroller);
	elm_box_horizontal_set(app.table_box, EINA_FALSE);
	elm_box_padding_set(app.table_box, 0, 8);
	evas_object_size_hint_weight_set(app.table_box, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(app.table_box, EVAS_HINT_FILL, 0.0);
	evas_object_show(app.table_box);
	elm_object_content_set(app.table_scroller, app.table_box);
	elm_box_pack_end(app.table_view, app.table_scroller);

	/* 4. Capture Mode View ("Try a shortcut") */
	app.capture_view = elm_box_add(app.content_slot);
	elm_box_horizontal_set(app.capture_view, EINA_FALSE);
	elm_box_padding_set(app.capture_view, 0, 10);
	evas_object_size_hint_weight_set(app.capture_view, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.capture_view, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);

	Evas_Object *cbar = elm_box_add(app.capture_view);
	elm_box_horizontal_set(cbar, EINA_TRUE);
	elm_box_padding_set(cbar, 12, 0);
	evas_object_size_hint_weight_set(cbar, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(cbar, EVAS_HINT_FILL, 0.5);
	evas_object_show(cbar);

	app.cap_title_lbl = make_label(cbar, "", false, 0.0);
	elm_box_pack_end(cbar, app.cap_title_lbl);

	app.cap_status_lbl = make_label(cbar, "", false, 0.0);
	elm_box_pack_end(cbar, app.cap_status_lbl);

	Evas_Object *cspacer = evas_object_rectangle_add(evas_object_evas_get(app.win));
	evas_object_color_set(cspacer, 0, 0, 0, 0);
	evas_object_size_hint_weight_set(cspacer, EVAS_HINT_EXPAND, 0.0);
	evas_object_show(cspacer);
	elm_box_pack_end(cbar, cspacer);

	app.cap_back_btn = elm_button_add(cbar);
	elm_object_text_set(app.cap_back_btn, "Back to list  (Esc)");
	evas_object_smart_callback_add(app.cap_back_btn, "clicked",
	                               on_cap_back_clicked, &app);
	evas_object_show(app.cap_back_btn);
	elm_box_pack_end(cbar, app.cap_back_btn);
	elm_box_pack_end(app.capture_view, cbar);

	app.cap_sub_lbl = make_label(app.capture_view, "", true, 0.0);
	elm_box_pack_end(app.capture_view, app.cap_sub_lbl);

	Evas_Object *csplit = elm_panes_add(app.capture_view);
	elm_panes_content_left_size_set(csplit, 0.45);
	evas_object_size_hint_weight_set(csplit, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(csplit, EVAS_HINT_FILL, EVAS_HINT_FILL);
	evas_object_show(csplit);

	Evas_Object *try_scr = elm_scroller_add(csplit);
	elm_scroller_policy_set(try_scr,
	                        ELM_SCROLLER_POLICY_OFF,
	                        ELM_SCROLLER_POLICY_AUTO);
	elm_scroller_content_min_limit(try_scr, EINA_TRUE, EINA_FALSE);
	evas_object_size_hint_weight_set(try_scr, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(try_scr, EVAS_HINT_FILL, EVAS_HINT_FILL);
	evas_object_show(try_scr);

	app.cap_try_box = elm_box_add(try_scr);
	elm_box_horizontal_set(app.cap_try_box, EINA_FALSE);
	elm_box_padding_set(app.cap_try_box, 0, 10);
	evas_object_size_hint_weight_set(app.cap_try_box, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(app.cap_try_box, EVAS_HINT_FILL, 0.0);
	evas_object_show(app.cap_try_box);
	elm_object_content_set(try_scr, app.cap_try_box);
	elm_object_part_content_set(csplit, "left", try_scr);

	Evas_Object *does_scr = elm_scroller_add(csplit);
	elm_scroller_policy_set(does_scr,
	                        ELM_SCROLLER_POLICY_OFF,
	                        ELM_SCROLLER_POLICY_AUTO);
	elm_scroller_content_min_limit(does_scr, EINA_TRUE, EINA_FALSE);
	evas_object_size_hint_weight_set(does_scr, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(does_scr, EVAS_HINT_FILL, EVAS_HINT_FILL);
	evas_object_show(does_scr);

	app.cap_does_box = elm_box_add(does_scr);
	elm_box_horizontal_set(app.cap_does_box, EINA_FALSE);
	elm_box_padding_set(app.cap_does_box, 0, 10);
	evas_object_size_hint_weight_set(app.cap_does_box, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(app.cap_does_box, EVAS_HINT_FILL, 0.0);
	evas_object_show(app.cap_does_box);
	elm_object_content_set(does_scr, app.cap_does_box);
	elm_object_part_content_set(csplit, "right", does_scr);

	elm_box_pack_end(app.capture_view, csplit);

	/* 5. Text Macros View */
	app.macros_view = elm_box_add(app.content_slot);
	elm_box_horizontal_set(app.macros_view, EINA_FALSE);
	elm_box_padding_set(app.macros_view, 0, 8);
	evas_object_size_hint_weight_set(app.macros_view, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.macros_view, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);

	app.macro_err_lbl = make_label(app.macros_view, "", true, 0.0);
	evas_object_hide(app.macro_err_lbl);
	app.macro_err_packed = false;

	Evas_Object *msrow = elm_box_add(app.macros_view);
	elm_box_horizontal_set(msrow, EINA_TRUE);
	elm_box_padding_set(msrow, 10, 0);
	evas_object_size_hint_weight_set(msrow, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(msrow, EVAS_HINT_FILL, 0.5);
	evas_object_show(msrow);

	app.macro_search_entry = elm_entry_add(msrow);
	elm_entry_single_line_set(app.macro_search_entry, EINA_TRUE);
	elm_entry_scrollable_set(app.macro_search_entry, EINA_TRUE);
	elm_object_part_text_set(
		app.macro_search_entry, "guide",
		"Search macros by key, description, or phrase...");
	evas_object_size_hint_weight_set(app.macro_search_entry, EVAS_HINT_EXPAND,
	                                 0.0);
	evas_object_size_hint_align_set(app.macro_search_entry, EVAS_HINT_FILL,
	                                0.5);
	evas_object_smart_callback_add(app.macro_search_entry, "changed",
	                               on_macro_search_changed, &app);
	evas_object_smart_callback_add(app.macro_search_entry, "activated",
	                               on_macro_search_activated, &app);
	evas_object_smart_callback_add(app.macro_search_entry, "aborted",
	                               on_entry_aborted, &app);
	evas_object_show(app.macro_search_entry);
	elm_box_pack_end(msrow, app.macro_search_entry);

	app.macro_add_btn = elm_button_add(msrow);
	elm_object_text_set(app.macro_add_btn, "+ Add Macro");
	evas_object_smart_callback_add(app.macro_add_btn, "clicked",
	                               on_macro_add_clicked, &app);
	evas_object_show(app.macro_add_btn);
	elm_box_pack_end(msrow, app.macro_add_btn);
	elm_box_pack_end(app.macros_view, msrow);

	Evas_Object *msub = elm_box_add(app.macros_view);
	elm_box_horizontal_set(msub, EINA_TRUE);
	elm_box_padding_set(msub, 8, 0);
	evas_object_size_hint_weight_set(msub, EVAS_HINT_EXPAND, 0.0);
	evas_object_size_hint_align_set(msub, EVAS_HINT_FILL, 0.5);
	evas_object_show(msub);

	elm_box_pack_end(msub, make_label(
		msub,
		"<color=" HEX_MUTED ">Press Meta + Alt + [Key] to type pre-defined phrases into any focused window.</color>",
		true, 0.0));
	app.macro_count_lbl = make_label(msub, "", false, 1.0);
	elm_box_pack_end(msub, app.macro_count_lbl);
	elm_box_pack_end(app.macros_view, msub);

	Evas_Object *msplit = elm_panes_add(app.macros_view);
	elm_panes_content_left_size_set(msplit, 0.52);
	evas_object_size_hint_weight_set(msplit, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(msplit, EVAS_HINT_FILL, EVAS_HINT_FILL);
	evas_object_show(msplit);

	app.macro_list = elm_list_add(msplit);
	evas_object_data_set(app.macro_list, "tk_app", &app);
	elm_list_mode_set(app.macro_list, ELM_LIST_COMPRESS);
	elm_list_select_mode_set(app.macro_list, ELM_OBJECT_SELECT_MODE_ALWAYS);
	elm_scroller_policy_set(app.macro_list,
	                        ELM_SCROLLER_POLICY_OFF,
	                        ELM_SCROLLER_POLICY_ON);
	evas_object_size_hint_weight_set(app.macro_list, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.macro_list, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(app.macro_list);
	elm_object_part_content_set(msplit, "left", app.macro_list);

	Evas_Object *mright_panel = elm_table_add(msplit);
	evas_object_size_hint_weight_set(mright_panel, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(mright_panel, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(mright_panel);

	Evas_Object *mright_bg =
		evas_object_rectangle_add(evas_object_evas_get(app.win));
	evas_object_color_set(mright_bg, COL_SURFACE);
	evas_object_size_hint_weight_set(mright_bg, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(mright_bg, EVAS_HINT_FILL, EVAS_HINT_FILL);
	elm_table_pack(mright_panel, mright_bg, 0, 0, 1, 1);
	evas_object_show(mright_bg);

	Evas_Object *mright_scr = elm_scroller_add(mright_panel);
	app.macro_right_scroller = mright_scr;
	elm_scroller_policy_set(mright_scr,
	                        ELM_SCROLLER_POLICY_OFF,
	                        ELM_SCROLLER_POLICY_AUTO);
	elm_scroller_content_min_limit(mright_scr, EINA_TRUE, EINA_FALSE);
	evas_object_size_hint_weight_set(mright_scr, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(mright_scr, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(mright_scr);

	Evas_Object *mright_pad = elm_table_add(mright_scr);
	evas_object_size_hint_weight_set(mright_pad, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(mright_pad, EVAS_HINT_FILL, EVAS_HINT_FILL);
	evas_object_show(mright_pad);
	elm_table_pack(mright_pad, make_pad_rect(mright_pad, 14, 12), 0, 0, 1, 1);
	elm_table_pack(mright_pad, make_pad_rect(mright_pad, 14, 12), 2, 2, 1, 1);

	app.macro_right_box = elm_box_add(mright_pad);
	elm_box_horizontal_set(app.macro_right_box, EINA_FALSE);
	elm_box_padding_set(app.macro_right_box, 0, 10);
	evas_object_size_hint_weight_set(app.macro_right_box, EVAS_HINT_EXPAND,
	                                 EVAS_HINT_EXPAND);
	evas_object_size_hint_align_set(app.macro_right_box, EVAS_HINT_FILL,
	                                EVAS_HINT_FILL);
	evas_object_show(app.macro_right_box);
	elm_table_pack(mright_pad, app.macro_right_box, 1, 1, 1, 1);

	elm_object_content_set(mright_scr, mright_pad);
	elm_table_pack(mright_panel, mright_scr, 0, 0, 1, 1);
	elm_object_part_content_set(msplit, "right", mright_panel);

	elm_box_pack_end(app.macros_view, msplit);

	/* Populate lists and show window */
	rebuild_shortcuts_list(&app);
	rebuild_macros_list(&app);
	update_section_visibility(&app);

	evas_object_resize(app.win, 1040, 720);
	evas_object_show(app.win);

	/* Focus the initial search field so typing and Esc work immediately */
	if (strcmp(app.current_section, "macros") == 0)
		elm_object_focus_set(app.macro_search_entry, EINA_TRUE);
	else
		elm_object_focus_set(app.search_entry, EINA_TRUE);

	/* Create Wayland HiDPI fractional scaler, shortcut inhibitor, and key handler */
	app.hidpi = tk_hidpi_create(app.win, 1040, 720);
	app.inhibitor =
		tk_inhibit_create(app.win, on_inhibit_state_changed, &app);

	elm_object_event_callback_add(app.win, on_win_elm_event, &app);

	if (auto_close_ms > 0)
		ecore_timer_add((double)auto_close_ms / 1000.0,
		                on_auto_close_timer, &app);

	elm_run();

	tk_inhibit_destroy(app.inhibitor);
	tk_hidpi_destroy(app.hidpi);
	free(app.rows);
	free(app.filtered);
	tk_macros_free(app.macros, app.nmacros);
	tk_macros_free(app.filtered_macros, app.nfiltered_macros);
	free(app.macro_expected_json);
	elm_shutdown();
	return 0;
}
