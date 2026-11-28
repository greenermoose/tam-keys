/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <atom/atom.h>
#include <atom/evdev.h>

#include "tam_keys.h"
#include "tam_keys_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum view { SHORTCUTS, MACROS, AVAILABILITY };

struct browser {
	atom_widget *search;
	atom_widget *list;
	atom_widget *count;
	atom_widget *scroller;
	atom_widget *detail;
};

struct app {
	atom_widget *win;
	atom_widget *views[3];
	atom_widget *tabs[2];
	atom_widget *status;
	enum view view;
	struct browser shortcuts, macros;
	atom_widget *mods, *groups, *sort, *reset;
	atom_widget *availability_scroll, *availability_content;
	atom_widget *preview;
	tk_row_t *rows, *filtered;
	size_t nrows, nfiltered;
	tk_macro_t *all_macros, *filtered_macros;
	size_t nmacros, nfiltered_macros;
	bool bindings_available, updating;
};

static const char *const mods[] = { "All", "Meta", "Meta + Alt", "Meta + Ctrl", "Meta + Shift" };
static const char *const mod_values[] = { "all", "meta", "alt", "ctrl", "shift" };
static const char *const groups[] = {
	"All groups", "Workspaces", "Windows", "Media and display", "Applications", "Other"
};
static const char *const sorts[] = { "Action name", "Key" };
static const char *const sort_values[] = { "name", "key" };

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static atom_widget *label(atom_widget *parent, const char *text, const char *style, bool wrap)
{
	if (!parent)
		return NULL;
	atom_widget *w = atom_label_add(parent, text);
	atom_style(w, style);
	atom_label_wrap_set(w, wrap);
	if (wrap)
		atom_align(w, ATOM_FILL, ATOM_START);
	return w;
}

static atom_widget *button(atom_widget *parent, const char *text, atom_cb cb, struct app *app)
{
	if (!parent)
		return NULL;
	atom_widget *w = atom_button_add(parent, text);
	atom_on(w, ATOM_CLICKED, cb, app);
	return w;
}

static atom_widget *card(atom_widget *parent, const char *heading)
{
	atom_widget *w = atom_box_add(parent, ATOM_VERTICAL);
	atom_style(w, "card");
	label(w, heading, "accent", false);
	return w;
}

static void chord(atom_widget *parent, const char parts[][64], size_t n)
{
	atom_widget *row = atom_box_add(parent, ATOM_HORIZONTAL);
	atom_box_padding_set(row, 0);
	for (size_t i = 0; i < n; i++)
		label(row, parts[i], "keycap", false);
}

static const tk_row_t *selected_shortcut(const struct app *app)
{
	size_t i = atom_list_selected_get(app->shortcuts.list);
	return i < app->nfiltered ? &app->filtered[i] : NULL;
}

static const tk_macro_t *selected_macro(const struct app *app)
{
	size_t i = atom_list_selected_get(app->macros.list);
	return i < app->nfiltered_macros ? &app->filtered_macros[i] : NULL;
}

static void copy_selected(atom_widget *w, void *data)
{
	struct app *app = data;
	const tk_row_t *r = selected_shortcut(app);
	const tk_macro_t *m = selected_macro(app);
	const char *text = app->view == MACROS ? (m ? m->text : NULL) :
		(r && r->arg[0] ? r->arg : NULL);
	if (text)
		atom_label_text_set(app->status, atom_clipboard_set(w, text) == 0 ?
			"Copied to clipboard" : "Clipboard unavailable");
}

static atom_widget *new_detail(struct browser *b)
{
	atom_del(b->detail);
	b->detail = atom_box_add(b->scroller, ATOM_VERTICAL);
	atom_scroller_region_show(b->scroller, 0, 0, 1, 1);
	return b->detail;
}

static void shortcut_details(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->updating)
		return;
	atom_label_text_set(app->status, "");
	atom_widget *detail = new_detail(&app->shortcuts);
	const tk_row_t *r = selected_shortcut(app);
	if (!r) {
		label(detail, "No matching shortcuts", "muted", true);
		return;
	}

	atom_widget *tags = atom_box_add(detail, ATOM_HORIZONTAL);
	atom_box_padding_set(tags, 0);
	label(tags, r->group, "pill", false);
	label(tags, r->dispatcher[0] ? r->dispatcher : "internal", "badge", false);
	label(detail, r->does, "heading", true);
	chord(detail, r->chord, r->chord_len);
	label(card(detail, "Action"), r->explanation[0] ? r->explanation :
		"No additional explanation is available for this action.", NULL, true);
	atom_widget *reason = card(detail, "Why this shortcut");
	label(reason, r->rationale[0] ? r->rationale : "No rationale recorded.", NULL, true);
	label(reason, "Remember it", "accent", false);
	label(reason, r->mnemonic[0] ? r->mnemonic : "No mnemonic recorded.", NULL, true);
	label(card(detail, "Command & Arguments"), r->arg[0] ? r->arg : "(none)", NULL, true);
	atom_widget *path = card(detail, "Executable Path");
	char *resolved = tk_backend_resolve_command_path(r->dispatcher, r->arg);
	bool external = strcmp(r->dispatcher, "exec") == 0 || strcmp(r->dispatcher, "spawn") == 0;
	label(path, resolved ? resolved : external ? "Executable not found on PATH" :
		"Built-in compositor dispatcher", !resolved && external ? "danger" : NULL, true);
	free(resolved);
}

static void macro_details(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->updating)
		return;
	atom_label_text_set(app->status, "");
	atom_widget *detail = new_detail(&app->macros);
	app->preview = NULL;
	const tk_macro_t *m = selected_macro(app);
	if (!m) {
		label(detail, app->nmacros ? "No matching macros" : "No text macros",
			"muted", true);
		return;
	}
	char parts[3][64] = { "Meta", "Alt", "" };
	snprintf(parts[2], sizeof(parts[2]), "%.63s", m->key);
	chord(detail, (const char (*)[64])parts, COUNT(parts));
	label(detail, m->description[0] ? m->description : "User text macro", "heading", true);
	const char *text = m->text ? m->text : "";
	size_t lines = 1;
	for (const char *p = text; *p; p++)
		if (*p == '\n')
			lines++;
	char summary[80];
	snprintf(summary, sizeof(summary), "%zu bytes · %zu %s",
		strlen(text), lines, lines == 1 ? "line" : "lines");
	label(detail, summary, "badge", false);
	label(detail, "Snippet preview", "muted", false);
	app->preview = atom_text_view_add(detail);
	atom_min_size(app->preview, 0, 180);
	atom_entry_editable_set(app->preview, false);
	if (atom_entry_text_set(app->preview, text) != 0)
		label(detail, "Unable to display this snippet", "danger", true);
	button(detail, "Copy to Clipboard", copy_selected, app);
}

struct row_widgets { atom_widget *title, *combo; };

static void free_row(atom_widget *row, void *data)
{
	(void)row;
	free(data);
}

static void build_row(atom_widget *row, void *data)
{
	(void)data;
	struct row_widgets *fields = malloc(sizeof(*fields));
	if (!fields)
		return;
	fields->title = label(row, "", NULL, false);
	fields->combo = label(row, "", "accent", false);
	atom_expand(fields->title, 1, 0);
	atom_align(fields->title, ATOM_FILL, ATOM_CENTER);
	atom_align(fields->combo, ATOM_END, ATOM_CENTER);
	if (atom_on(row, ATOM_DESTROY, free_row, fields) == 0)
		atom_data_set(row, fields);
	else
		free(fields);
}

static void fill_shortcut(atom_widget *row, size_t i, void *data)
{
	struct app *app = data;
	struct row_widgets *fields = atom_data_get(row);
	if (!fields)
		return;
	const tk_row_t *item = &app->filtered[i];
	bool by_key = atom_dropdown_selected_get(app->sort) == 1;
	atom_label_text_set(fields->title, by_key ? item->combo : item->does);
	atom_label_text_set(fields->combo, by_key ? item->does : item->combo);
	atom_expand(fields->title, !by_key, 0);
	atom_expand(fields->combo, by_key, 0);
	atom_align(fields->combo, by_key ? ATOM_FILL : ATOM_END, ATOM_CENTER);
}

static void fill_macro(atom_widget *row, size_t i, void *data)
{
	struct app *app = data;
	struct row_widgets *fields = atom_data_get(row);
	if (!fields)
		return;
	const tk_macro_t *m = &app->filtered_macros[i];
	const char *title = m->description[0] ? m->description : m->text;
	if (!title || !*title)
		title = "User text macro";
	char first_line[TK_MAX_FIELD];
	size_t n = strcspn(title, "\r\n");
	if (n >= sizeof(first_line)) {
		n = sizeof(first_line) - 1;
		while (((unsigned char)title[n] & 0xc0u) == 0x80u)
			n--;
	}
	memcpy(first_line, title, n);
	first_line[n] = '\0';
	atom_label_text_set(fields->title, first_line);
	atom_label_text_set(fields->combo, m->combo);
}

static void set_results(struct browser *b, size_t n, size_t selected,
	const char *singular, const char *plural)
{
	atom_list_count_set(b->list, n);
	atom_list_selected_set(b->list, n ? selected : ATOM_LIST_NONE);
	char text[80];
	snprintf(text, sizeof(text), "%zu %s", n, n == 1 ? singular : plural);
	atom_label_text_set(b->count, text);
}

static void filter_shortcuts(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->updating)
		return;
	size_t mod = atom_dropdown_selected_get(app->mods);
	size_t group = atom_dropdown_selected_get(app->groups);
	size_t sort = atom_dropdown_selected_get(app->sort);
	const char *query = atom_entry_text_get(app->shortcuts.search);
	const tk_row_t *old = selected_shortcut(app);
	tk_row_t *results = NULL;
	size_t n = tk_filter_explorer(app->rows, app->nrows,
		mod < COUNT(mods) ? mod_values[mod] : "all",
		group < COUNT(groups) ? groups[group] : groups[0], query,
		sort < COUNT(sorts) ? sort_values[sort] : "name", &results);
	size_t selected = 0;
	for (size_t i = 0; old && i < n; i++) {
		if (old->modmask == results[i].modmask &&
		    strcmp(old->key, results[i].key) == 0 &&
		    strcmp(old->dispatcher, results[i].dispatcher) == 0 &&
		    strcmp(old->arg, results[i].arg) == 0) {
			selected = i;
			break;
		}
	}
	free(app->filtered);
	app->filtered = results;
	app->nfiltered = n;
	app->updating = true;
	set_results(&app->shortcuts, n, selected, "shortcut", "shortcuts");
	atom_visible_set(app->reset, mod != 0 || group != 0 || *query);
	app->updating = false;
	shortcut_details(NULL, app);
}

static void filter_macros(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	const tk_macro_t *old = selected_macro(app);
	tk_macro_t *results = NULL;
	size_t n = tk_filter_macros(app->all_macros, app->nmacros,
		atom_entry_text_get(app->macros.search), &results);
	size_t selected = 0;
	for (size_t i = 0; old && i < n; i++) {
		if (strcmp(old->key, results[i].key) == 0) {
			selected = i;
			break;
		}
	}
	tk_macros_free(app->filtered_macros, app->nfiltered_macros);
	app->filtered_macros = results;
	app->nfiltered_macros = n;
	app->updating = true;
	set_results(&app->macros, n, selected, "macro", "macros");
	app->updating = false;
	macro_details(NULL, app);
}

static void reset_filters(atom_widget *w, void *data)
{
	struct app *app = data;
	app->updating = true;
	atom_dropdown_selected_set(app->mods, 0);
	atom_dropdown_selected_set(app->groups, 0);
	atom_entry_text_set(app->shortcuts.search, "");
	app->updating = false;
	filter_shortcuts(w, data);
	atom_focus(app->shortcuts.search);
}

static void cell(atom_widget *table, size_t col, size_t row,
	const char *text, const char *style, bool wrap)
{
	label(atom_table_cell_add(table, col, row, 1, 1), text, style, wrap);
}

static void availability(struct app *app)
{
	atom_del(app->availability_content);
	atom_widget *content = atom_box_add(app->availability_scroll, ATOM_VERTICAL);
	app->availability_content = content;
	atom_scroller_region_show(app->availability_scroll, 0, 0, 1, 1);
	if (!app->bindings_available) {
		label(content, "No bindings available from the compositor", "danger", true);
		return;
	}
	tk_availability_t model;
	tk_availability_build(app->rows, app->nrows, &model);
	if (!model.nrows) {
		label(content, "Unable to build the availability table", "danger", true);
		tk_availability_free(&model);
		return;
	}
	label(content, "* means no reported binding. Meta is held in every modifier column.",
		"muted", true);
	static const char *const headers[] = { "Key", "Meta", "+ Alt", "+ Ctrl", "+ Shift" };
	atom_widget *table = atom_table_add(content, COUNT(headers), model.nrows + 1);
	for (size_t c = 0; c < COUNT(headers); c++) {
		cell(table, c, 0, headers[c], "accent", false);
		if (c)
			atom_table_column_expand_set(table, c, 1);
	}
	for (size_t i = 0; i < model.nrows; i++) {
		cell(table, 0, i + 1, model.rows[i].label, "keycap", false);
		for (size_t c = 0; c < COUNT(model.rows[i].cells); c++) {
			const char *action = model.rows[i].cells[c];
			cell(table, c + 1, i + 1, *action ? action : "*", *action ? NULL : "muted", true);
		}
	}
	if (model.nother) {
		label(content, "Other modifier combinations and unmodified keys", "heading", true);
		table = atom_table_add(content, 2, model.nother);
		atom_table_column_expand_set(table, 1, 1);
		for (size_t i = 0; i < model.nother; i++) {
			cell(table, 0, i, model.other[i].combo, "accent", false);
			cell(table, 1, i, model.other[i].does, NULL, true);
		}
	}
	tk_availability_free(&model);
}

static void reload(atom_widget *w, void *data)
{
	struct app *app = data;
	free(app->rows);
	tk_macros_free(app->all_macros, app->nmacros);
	app->bindings_available = tk_backend_load_rows(false, &app->rows, &app->nrows);
	app->nmacros = tk_backend_load_macros(&app->all_macros, NULL);
	filter_shortcuts(w, data);
	filter_macros(w, data);
	if (app->view == AVAILABILITY)
		availability(app);
}

static void show_view(struct app *app, enum view view)
{
	app->view = view;
	for (size_t i = 0; i < COUNT(app->views); i++)
		atom_visible_set(app->views[i], i == (size_t)view);
	atom_style(app->tabs[0], view == MACROS ? "flat" : "accent");
	atom_style(app->tabs[1], view == MACROS ? "accent" : "flat");
	atom_label_text_set(app->status, "");
	if (view == AVAILABILITY)
		availability(app);
	else
		atom_focus(view == MACROS ? app->macros.search : app->shortcuts.search);
}

static void show_shortcuts(atom_widget *w, void *data)
{
	(void)w;
	show_view(data, SHORTCUTS);
}

static void show_macros(atom_widget *w, void *data)
{
	(void)w;
	show_view(data, MACROS);
}

static void show_availability(atom_widget *w, void *data)
{
	(void)w;
	show_view(data, AVAILABILITY);
}

static void focus_search(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->view == AVAILABILITY)
		show_view(app, SHORTCUTS);
	else
		atom_focus(app->view == MACROS ? app->macros.search : app->shortcuts.search);
}

static void focus_list(atom_widget *w, void *data)
{
	(void)w;
	struct browser *browser = data;
	atom_focus(browser->list);
}

static void close_window(atom_widget *w, void *data)
{
	(void)w;
	(void)data;
	atom_quit(0);
}

static void escape(atom_widget *w, void *data)
{
	struct app *app = data;
	atom_widget *search = app->view == MACROS ? app->macros.search : app->shortcuts.search;
	if (app->view == AVAILABILITY)
		show_view(app, SHORTCUTS);
	else if (*atom_entry_text_get(search))
		atom_entry_text_set(search, "");
	else
		close_window(w, data);
}

static bool browse_keys(atom_widget *win, uint32_t code, unsigned modifiers,
	const char *keysym, bool pressed, void *data)
{
	struct app *app = data;
	if (!pressed || atom_focused(app->shortcuts.search) ||
	    atom_focused(app->macros.search) || atom_focused(app->preview))
		return false;
	if (modifiers == ATOM_MOD_CTRL && code == ATOM_KEY_C) {
		copy_selected(win, app);
		return true;
	}
	if (!(modifiers & ~(unsigned)ATOM_MOD_SHIFT) && keysym && strcmp(keysym, "slash") == 0) {
		focus_search(win, app);
		return true;
	}
	return false;
}

static void search_add(atom_widget *parent, struct browser *b, const char *hint,
	atom_cb changed, struct app *app)
{
	b->search = atom_entry_add(parent);
	atom_style(b->search, "search");
	atom_entry_placeholder_set(b->search, hint);
	atom_expand(b->search, 1, 0);
	atom_on(b->search, ATOM_CHANGED, changed, app);
	atom_on(b->search, ATOM_ACTIVATED, focus_list, b);
}

static void split_add(atom_widget *parent, struct browser *b,
	atom_list_fill_cb fill, atom_cb selected, struct app *app)
{
	atom_widget *panes = atom_panes_add(parent, ATOM_HORIZONTAL);
	atom_expand(panes, 1, 1);
	atom_panes_ratio_set(panes, 0.46);
	atom_widget *left = atom_panes_first(panes);
	b->list = atom_list_add(left, 32, build_row, fill, app);
	atom_expand(b->list, 1, 1);
	atom_on(b->list, ATOM_SELECTED, selected, app);
	b->scroller = atom_scroller_add(atom_panes_second(panes));
	atom_expand(b->scroller, 1, 1);
}

static atom_widget *filter_add(atom_widget *parent, const char *name,
	const char *const *choices, size_t n, struct app *app)
{
	label(parent, name, "muted", false);
	atom_widget *w = atom_dropdown_add(parent, choices, n);
	atom_on(w, ATOM_SELECTED, filter_shortcuts, app);
	return w;
}

static void build_window(struct app *app)
{
	atom_widget *root = atom_box_add(app->win, ATOM_VERTICAL);
	atom_widget *header = atom_box_add(root, ATOM_HORIZONTAL);
	label(header, "Keybindings · Browsing preview", "heading", false);
	app->tabs[0] = button(header, "Shortcuts", show_shortcuts, app);
	app->tabs[1] = button(header, "Text Macros", show_macros, app);
	app->status = label(header, "", "muted", false);
	atom_expand(app->status, 1, 0);
	button(header, "Close", close_window, app);

	for (size_t i = 0; i < COUNT(app->views); i++) {
		app->views[i] = atom_box_add(root, ATOM_VERTICAL);
		atom_expand(app->views[i], 1, 1);
	}
	atom_widget *search = atom_box_add(app->views[SHORTCUTS], ATOM_HORIZONTAL);
	search_add(search, &app->shortcuts, "Search shortcuts", filter_shortcuts, app);
	button(search, "Availability table", show_availability, app);
	atom_widget *filters = atom_box_add(app->views[SHORTCUTS], ATOM_HORIZONTAL);
	app->mods = filter_add(filters, "Modifiers", mods, COUNT(mods), app);
	app->groups = filter_add(filters, "Group", groups, COUNT(groups), app);
	app->sort = filter_add(filters, "Sort by", sorts, COUNT(sorts), app);
	app->reset = button(filters, "Reset filters", reset_filters, app);
	app->shortcuts.count = label(filters, "", "muted", false);
	split_add(app->views[SHORTCUTS], &app->shortcuts, fill_shortcut, shortcut_details, app);

	search = atom_box_add(app->views[MACROS], ATOM_HORIZONTAL);
	search_add(search, &app->macros, "Search text macros", filter_macros, app);
	app->macros.count = label(search, "", "muted", false);
	split_add(app->views[MACROS], &app->macros, fill_macro, macro_details, app);

	atom_widget *toolbar = atom_box_add(app->views[AVAILABILITY], ATOM_HORIZONTAL);
	button(toolbar, "Back", show_shortcuts, app);
	label(toolbar, "Availability table", "heading", false);
	app->availability_scroll = atom_scroller_add(app->views[AVAILABILITY]);
	atom_scroller_policy_set(app->availability_scroll, ATOM_SCROLL_AUTO, ATOM_SCROLL_AUTO);
	atom_expand(app->availability_scroll, 1, 1);

	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_1, show_shortcuts, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_2, show_macros, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_F, focus_search, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_U, reload, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_Q, close_window, app);
	atom_win_key(app->win, ATOM_MOD_META, ATOM_KEY_BACKSPACE, close_window, app);
	atom_win_key(app->win, 0, ATOM_KEY_ESC, escape, app);
	atom_win_key_filter_set(app->win, browse_keys, app);
}

static bool auto_close(void *data)
{
	(void)data;
	atom_quit(0);
	return false;
}

int tk_ui_run(int argc, char **argv, const char *initial_section, int auto_close_ms)
{
	(void)argc;
	(void)argv;
	struct app app = {0};
	int result = 1;
	if (atom_init() != 0) {
		fprintf(stderr, "tam-keys: %s\n", atom_error());
		return result;
	}
	app.win = atom_win_add("Keyboard shortcuts — tam-keys", "org.tamlinux.keys", 1040, 720);
	if (!app.win) {
		fprintf(stderr, "tam-keys: %s\n", atom_error());
		goto done;
	}
	build_window(&app);
	reload(app.win, &app);
	show_view(&app, initial_section && strcmp(initial_section, "macros") == 0 ?
		MACROS : SHORTCUTS);
	if (auto_close_ms > 0 &&
	    !atom_loop_timer(atom_main_loop(), (uint64_t)auto_close_ms, auto_close, NULL)) {
		fprintf(stderr, "tam-keys: unable to schedule window close\n");
		goto done;
	}
	result = atom_run();

done:
	atom_shutdown();
	free(app.rows);
	free(app.filtered);
	tk_macros_free(app.all_macros, app.nmacros);
	tk_macros_free(app.filtered_macros, app.nfiltered_macros);
	return result;
}
