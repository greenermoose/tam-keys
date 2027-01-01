/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <atom/atom.h>
#include <atom/evdev.h>

#include "tam_keys.h"
#include "tam_keys_ui.h"

#include <tam.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum view { SHORTCUTS, MACROS, AVAILABILITY, CAPTURE, APPS };

struct browser {
	atom_widget *search;
	atom_widget *list;
	atom_widget *count;
	atom_widget *scroller;
	atom_widget *detail;
};

struct app {
	atom_widget *win;
	atom_widget *views[5];
	atom_widget *tabs[3];
	atom_widget *status;
	enum view view;
	struct browser shortcuts, macros, apps;
	tk_app_t app_keys[TK_APP_COUNT];
	tk_app_row_t *app_rows;
	size_t napp_rows;
	bool apps_loaded;
	atom_widget *mods, *groups, *sort, *reset;
	atom_widget *availability_scroll, *availability_content;
	atom_widget *preview;
	tk_composer_t composer;
	tk_composer_stream_t composer_stream;
	int composer_fd;
	atom_widget *composer_card, *composer_summary, *composer_steps, *composer_next;
	tk_row_t *rows, *filtered;
	size_t nrows, nfiltered;
	tk_macro_t *all_macros, *filtered_macros;
	size_t nmacros, nfiltered_macros;
	char *expected_macros;
	tk_actions_state_t actions;
	tk_action_t *filtered_actions;
	size_t nfiltered_actions;
	atom_widget *new_macro_btn;
	bool bindings_available, updating, editing, pending_replace;
	atom_widget *draft_key, *draft_sequence, *draft_token;
	atom_widget *draft_description, *draft_text, *draft_error, *key_status, *replace_btn;
	atom_widget *more_box;
	bool more_open;
	char original_key[TK_MAX_KEY], original_id[TAM_ACTIONS_MAX_ID + 1];
	char draft_context[64], delete_key[TK_MAX_KEY];
	enum tam_action_kind draft_kind;
	tk_action_trigger_t *draft_extra_triggers;
	size_t ndraft_extra_triggers;

	bool changing_chord, full_chord;
	size_t chord_index;
	struct chord_pick { struct app *app; size_t index; } picks[8];
	tk_undo_t undo; /* the last save of the actions file */

	bool recording, capture_requested, has_match;
	uint32_t recorded_code;
	char recorded_key[TK_MAX_KEY];
	tk_row_t matched;
	atom_widget *capture_content, *capture_status, *capture_message, *capture_details, *inspect;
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

static atom_widget *button(atom_widget *parent, const char *text, atom_cb cb, void *app)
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

static const tk_action_t *selected_action(const struct app *app)
{
	size_t i = atom_list_selected_get(app->macros.list);
	return (app->actions.active && i < app->nfiltered_actions)
		? &app->filtered_actions[i] : NULL;
}

static const tk_app_row_t *selected_app_row(const struct app *app)
{
	size_t i = atom_list_selected_get(app->apps.list);
	return i < app->napp_rows ? &app->app_rows[i] : NULL;
}

static void copy_selected(atom_widget *w, void *data)
{
	struct app *app = data;
	const tk_row_t *r = selected_shortcut(app);
	const char *text = NULL;
	if (app->view == APPS) {
		const tk_app_row_t *row = selected_app_row(app);
		text = row && !row->heading ?
			app->app_keys[row->app].binds[row->bind].key : NULL;
	} else if (app->view == MACROS) {
		if (app->actions.active) {
			const tk_action_t *a = selected_action(app);
			if (a && (a->kind == TAM_ACTION_TEXT || a->kind == TAM_ACTION_TEMPLATE))
				text = a->text;
		} else {
			const tk_macro_t *m = selected_macro(app);
			text = m ? m->text : NULL;
		}
	} else {
		text = (r && r->arg[0]) ? r->arg : NULL;
	}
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

static void render_shortcut(atom_widget *detail, const tk_row_t *r);
static void macro_details(atom_widget *w, void *data);
static void reload(atom_widget *w, void *data);
static void show_view(struct app *app, enum view view);
static void begin_capture(struct app *app, bool recording);
static void start_recording(atom_widget *w, void *data);

static bool same_binding(const tk_row_t *a, const tk_row_t *b)
{
	return a->modmask == b->modmask && strcmp(a->key, b->key) == 0 &&
		strcmp(a->dispatcher, b->dispatcher) == 0 && strcmp(a->arg, b->arg) == 0;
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

	render_shortcut(detail, r);
}

static void render_shortcut(atom_widget *detail, const tk_row_t *r)
{
	atom_widget *tags = atom_box_add(detail, ATOM_HORIZONTAL);
	atom_box_padding_set(tags, 0);
	label(tags, r->group, "pill", false);
	label(tags, r->dispatcher[0] ? r->dispatcher : "internal", "badge", false);
	if (r->is_action) {
		label(tags, r->is_command ? "Command" : "Text",
			r->is_command ? "danger" : "pill", false);
		if (r->context[0])
			label(tags, r->context, "badge", false);
	}
	label(detail, r->does, "heading", true);
	if (r->is_action && r->action_id[0]) {
		char idline[TAM_ACTIONS_MAX_ID + 16];
		snprintf(idline, sizeof(idline), "ID: %s", r->action_id);
		label(detail, idline, "muted", true);
	}
	chord(detail, r->chord, r->chord_len);
	if (r->is_action && r->all_triggers[0])
		label(card(detail, "All routes"), r->all_triggers, NULL, true);
	if (r->conflict[0] || r->unavailable_reason[0]) {
		atom_widget *status = card(detail, "Availability & Conflicts");
		if (r->conflict[0])
			label(status, r->conflict, "danger", true);
		if (r->unavailable_reason[0])
			label(status, r->unavailable_reason, "muted", true);
	}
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

static void macro_key_changed(atom_widget *w, void *data)
{
	struct app *app = data;
	if (app->actions.active) {
		app->pending_replace = false;
		if (app->replace_btn)
			atom_visible_set(app->replace_btn, false);
		const char *raw = atom_entry_text_get(w);
		atom_label_text_set(app->key_status,
			(raw && *raw) ? "Checked on Save" : "Leave blank to find it by searching");
		return;
	}
	char key[TK_MAX_KEY], conflict[TK_MAX_FIELD];
	tk_macro_key_identity(atom_entry_text_get(w), key, sizeof(key));
	const char *status = *key ? "Available" : "Enter a key";
	char detail[TK_MAX_FIELD + 16];
	if (tk_macro_conflict(app->rows, app->nrows, key, conflict, sizeof(conflict))) {
		snprintf(detail, sizeof(detail), "Replaces: %s", conflict);
		status = detail;
	} else {
		for (size_t i = 0; i < app->nmacros; i++) {
			if (strcmp(app->all_macros[i].key, key) == 0 &&
			    strcmp(app->original_key, key) != 0) {
				status = "Assigned: saving will replace this macro";
				break;
			}
		}
	}
	atom_label_text_set(app->key_status, status);
}

static void close_editor(struct app *app)
{
	app->editing = false;
	app->changing_chord = false;
	app->pending_replace = false;
	app->original_key[0] = '\0';
	app->original_id[0] = '\0';
	app->more_box = NULL;
	app->draft_sequence = NULL;
	app->draft_token = NULL;
	app->replace_btn = NULL;
	free(app->draft_extra_triggers);
	app->draft_extra_triggers = NULL;
	app->ndraft_extra_triggers = 0;
	atom_disabled_set(app->macros.search, false);
	atom_disabled_set(app->macros.list, false);
	macro_details(NULL, app);
}

static void cancel_editor(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	close_editor(app);
	atom_focus(app->macros.list);
}

static bool write_macros(struct app *app, const char *original, const tk_macro_t *item,
	char *error, size_t error_size)
{
	if (!app->expected_macros) {
		snprintf(error, error_size, "Could not read the macro snapshot. Reload and try again.");
		return false;
	}
	tk_macro_t *updated = calloc(app->nmacros + 1, sizeof(*updated));
	if (!updated) {
		snprintf(error, error_size, "Out of memory saving macros.");
		return false;
	}
	size_t count = 0;
	for (size_t i = 0; i < app->nmacros; i++) {
		const tk_macro_t *old = &app->all_macros[i];
		if (strcmp(old->key, original) != 0 && (!item || strcmp(old->key, item->key) != 0))
			updated[count++] = *old;
	}
	if (item)
		updated[count++] = *item;
	bool saved = tk_backend_save_macros(updated, count, app->expected_macros, error, error_size);
	free(updated);
	return saved;
}

static void trim_copy(char *dst, size_t cap, const char *src)
{
	if (!dst || cap == 0)
		return;
	dst[0] = '\0';
	if (!src)
		return;
	while (*src && isspace((unsigned char)*src))
		src++;
	size_t len = strlen(src);
	while (len > 0 && isspace((unsigned char)src[len - 1]))
		len--;
	if (len >= cap)
		len = cap - 1;
	memcpy(dst, src, len);
	dst[len] = '\0';
}

/* The ID is made from the name and numbered until no loaded action has it,
 * so saving a new action never overwrites one. */
static void new_action_id(const tk_actions_state_t *actions, const char *name,
                          char *out, size_t cap)
{
	char base[TAM_ACTIONS_MAX_ID + 1];
	size_t pos = 0;
	for (const char *p = name; *p && pos + 1 < sizeof(base); p++) {
		unsigned char c = (unsigned char)*p;
		if (c < 128 && isalnum(c))
			base[pos++] = (char)tolower(c);
		else if ((c == '-' || c == '_' || c == '.' || isspace(c)) &&
		         pos > 0 && base[pos - 1] != '-')
			base[pos++] = '-';
	}
	while (pos > 0 && base[pos - 1] == '-')
		pos--;
	base[pos] = '\0';
	if (!pos)
		snprintf(base, sizeof(base), "custom-action");

	snprintf(out, cap, "%s", base);
	for (unsigned n = 2;; n++) {
		size_t i = 0;
		while (i < actions->count && strcmp(actions->items[i].id, out) != 0)
			i++;
		if (i == actions->count)
			return;
		char suffix[16];
		int len = snprintf(suffix, sizeof(suffix), "-%u", n);
		snprintf(out, cap, "%.*s%s", (int)cap - 1 - len, base, suffix);
	}
}

static void save_action_impl(struct app *app, bool allow_replace)
{
	tk_action_edit_t edit;
	memset(&edit, 0, sizeof(edit));
	trim_copy(edit.title, sizeof(edit.title), atom_entry_text_get(app->draft_description));
	trim_copy(edit.chord, sizeof(edit.chord), atom_entry_text_get(app->draft_key));
	if (app->draft_sequence)
		trim_copy(edit.sequence, sizeof(edit.sequence),
		          atom_entry_text_get(app->draft_sequence));
	if (app->draft_token)
		trim_copy(edit.token, sizeof(edit.token),
		          atom_entry_text_get(app->draft_token));
	if (!edit.title[0]) {
		atom_label_text_set(app->draft_error, "Give the action a name.");
		return;
	}
	/* Renaming keeps the ID, so whatever refers to the action still does. */
	if (app->original_id[0])
		snprintf(edit.id, sizeof(edit.id), "%s", app->original_id);
	else
		new_action_id(&app->actions, edit.title, edit.id, sizeof(edit.id));
	snprintf(edit.context, sizeof(edit.context), "%s",
	         app->draft_context[0] ? app->draft_context : "editor");
	edit.kind = app->draft_kind;
	edit.text = atom_entry_text_get(app->draft_text);
	edit.extra_triggers = app->draft_extra_triggers;
	edit.nextra_triggers = app->ndraft_extra_triggers;
	edit.undo = &app->undo;

	char error[TK_MAX_FIELD];
	bool needs_replace = false;
	if (!tk_backend_save_action(&app->actions, app->rows, app->nrows,
	                            &edit, allow_replace, &needs_replace,
	                            error, sizeof(error))) {
		atom_label_text_set(app->draft_error, error);
		app->pending_replace = needs_replace;
		if (app->replace_btn)
			atom_visible_set(app->replace_btn, needs_replace);
		return;
	}

	char saved_id[TAM_ACTIONS_MAX_ID + 1];
	snprintf(saved_id, sizeof(saved_id), "%s", edit.id);
	close_editor(app);
	reload(NULL, app);
	for (size_t i = 0; i < app->nfiltered_actions; i++) {
		if (strcmp(app->filtered_actions[i].id, saved_id) == 0) {
			atom_list_selected_set(app->macros.list, i);
			break;
		}
	}
	atom_focus(app->macros.list);
}

static void save_chord(struct app *app, bool allow_replace)
{
	char id[TAM_ACTIONS_MAX_ID + 1], chord_text[256], error[TK_MAX_FIELD];
	snprintf(id, sizeof(id), "%s", app->original_id);
	trim_copy(chord_text, sizeof(chord_text), atom_entry_text_get(app->draft_key));
	bool needs_replace = false;
	if (!tk_backend_set_chord(&app->actions, app->rows, app->nrows, id,
	                          app->chord_index, chord_text, allow_replace,
	                          &needs_replace, &app->undo, error, sizeof(error))) {
		atom_label_text_set(app->draft_error, error);
		app->pending_replace = needs_replace;
		atom_visible_set(app->replace_btn, needs_replace);
		return;
	}
	close_editor(app);
	reload(NULL, app);
	for (size_t i = 0; i < app->nfiltered_actions; i++) {
		if (strcmp(app->filtered_actions[i].id, id) == 0) {
			atom_list_selected_set(app->macros.list, i);
			break;
		}
	}
	atom_focus(app->macros.list);
}

static void replace_action(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->changing_chord)
		save_chord(app, true);
	else
		save_action_impl(app, true);
}

static void record_chord(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	app->full_chord = true;
	begin_capture(app, true);
}

static void save_chord_button(atom_widget *w, void *data)
{
	(void)w;
	save_chord(data, false);
}

/* Change trigger `index`, or add a chord when index is the trigger count. */
static void open_chord_editor(struct app *app, const tk_action_t *action,
                              size_t index)
{
	if (app->editing || app->view != MACROS)
		return;
	app->editing = app->changing_chord = true;
	app->pending_replace = false;
	app->chord_index = index;
	snprintf(app->original_id, sizeof(app->original_id), "%s", action->id);
	snprintf(app->draft_context, sizeof(app->draft_context), "%s", action->context);
	const char *old = index < action->ntriggers ? action->triggers[index].spec : "";

	atom_disabled_set(app->macros.search, true);
	atom_disabled_set(app->macros.list, true);
	app->preview = NULL;
	atom_widget *detail = new_detail(&app->macros);
	label(detail, "Change keys", "heading", false);
	label(detail, action->title, NULL, true);
	label(detail, "Chord (leave blank to remove it)", NULL, false);
	app->draft_key = atom_entry_add(detail);
	button(detail, "Record keys", record_chord, app);
	app->key_status = label(detail, "", "muted", true);
	app->draft_error = label(detail, "", "danger", true);
	atom_widget *actions = atom_box_add(detail, ATOM_HORIZONTAL);
	button(actions, "Save", save_chord_button, app);
	app->replace_btn = button(actions, "Replace existing", replace_action, app);
	atom_visible_set(app->replace_btn, false);
	button(actions, "Cancel", cancel_editor, app);
	atom_on(app->draft_key, ATOM_CHANGED, macro_key_changed, app);
	if (atom_entry_text_set(app->draft_key, old) != 0)
		atom_label_text_set(app->draft_error, "Unable to load the chord.");
	macro_key_changed(app->draft_key, app);
	atom_focus(app->draft_key);
}

static void change_keys(atom_widget *w, void *data)
{
	(void)w;
	const struct chord_pick *pick = data;
	const tk_action_t *a = selected_action(pick->app);
	if (a)
		open_chord_editor(pick->app, a, pick->index);
}

static void undo_save(struct app *app)
{
	char error[TK_MAX_FIELD];
	bool done = tk_backend_undo_action(&app->actions, &app->undo,
	                                   error, sizeof(error));
	tk_undo_free(&app->undo);
	reload(NULL, app);
	atom_label_text_set(app->status, done ? "Undid the last save." : error);
}

static void undo_button(atom_widget *w, void *data)
{
	(void)w;
	undo_save(data);
}

static void save_macro(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->actions.active) {
		save_action_impl(app, false);
		return;
	}
	tk_macro_t item = {0};
	tk_macro_key_identity(atom_entry_text_get(app->draft_key), item.key, sizeof(item.key));
	item.text = (char *)atom_entry_text_get(app->draft_text);
	const char *description = atom_entry_text_get(app->draft_description);
	while (isspace((unsigned char)*description))
		description++;
	size_t len = strlen(description);
	while (len && isspace((unsigned char)description[len - 1]))
		len--;
	char error[TK_MAX_FIELD];
	if (len >= sizeof(item.description)) {
		atom_label_text_set(app->draft_error, "Description is too long.");
		return;
	}
	memcpy(item.description, description, len);
	if (!tk_validate_macro(item.key, item.text, error, sizeof(error)) ||
	    !write_macros(app, app->original_key, &item, error, sizeof(error))) {
		atom_label_text_set(app->draft_error, error);
		return;
	}
	close_editor(app);
	reload(NULL, app);
	for (size_t i = 0; i < app->nfiltered_macros; i++) {
		if (strcmp(app->filtered_macros[i].key, item.key) == 0) {
			atom_list_selected_set(app->macros.list, i);
			break;
		}
	}
	atom_focus(app->macros.list);
}

static void show_more(struct app *app, bool open)
{
	app->more_open = open;
	atom_visible_set(app->more_box, open);
}

static void toggle_more(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	show_more(app, !app->more_open);
}

static void open_action_editor(struct app *app, const tk_action_t *action)
{
	if (app->editing || app->view != MACROS)
		return;
	app->editing = true;
	app->pending_replace = false;
	snprintf(app->original_id, sizeof(app->original_id), "%s", action ? action->id : "");
	snprintf(app->draft_context, sizeof(app->draft_context), "%s",
	         (action && action->context[0]) ? action->context : "editor");
	app->draft_kind = action ? action->kind : TAM_ACTION_TEXT;
	free(app->draft_extra_triggers);
	app->draft_extra_triggers = NULL;
	app->ndraft_extra_triggers = 0;

	const char *first_chord = "";
	const char *first_seq = "";
	const char *first_tok = "";
	if (action && action->ntriggers > 0) {
		app->draft_extra_triggers = calloc(action->ntriggers, sizeof(*app->draft_extra_triggers));
		for (size_t i = 0; i < action->ntriggers; i++) {
			const tk_action_trigger_t *t = &action->triggers[i];
			if (t->kind == TAM_ACTION_TRIGGER_CHORD && !first_chord[0]) {
				first_chord = t->spec;
			} else if (t->kind == TAM_ACTION_TRIGGER_SEQUENCE && !first_seq[0]) {
				first_seq = t->spec;
			} else if (t->kind == TAM_ACTION_TRIGGER_TOKEN && !first_tok[0]) {
				first_tok = t->spec;
			} else if (app->draft_extra_triggers) {
				app->draft_extra_triggers[app->ndraft_extra_triggers++] = *t;
			}
		}
	}

	atom_disabled_set(app->macros.search, true);
	atom_disabled_set(app->macros.list, true);
	app->preview = NULL;
	atom_widget *detail = new_detail(&app->macros);
	label(detail, action ? "Edit action" : "New action", "heading", false);
	label(detail, "Action name", NULL, false);
	app->draft_description = atom_entry_add(detail);
	label(detail, app->draft_kind == TAM_ACTION_TEMPLATE ? "Template text" : "Literal text",
	      NULL, false);
	app->draft_text = atom_text_view_add(detail);
	atom_min_size(app->draft_text, 0, 160);
	label(detail, "Keyboard shortcut (optional)", NULL, false);
	atom_widget *shortcut = atom_box_add(detail, ATOM_HORIZONTAL);
	atom_box_padding_set(shortcut, 0);
	app->draft_key = atom_entry_add(shortcut);
	atom_expand(app->draft_key, 1, 0);
	button(shortcut, "Record", record_chord, app);
	app->key_status = label(detail, "", "muted", true);
	button(detail, "More ways to run it", toggle_more, app);
	app->more_box = atom_box_add(detail, ATOM_VERTICAL);
	atom_box_padding_set(app->more_box, 0);
	label(app->more_box, "Sequence (e.g. m s)", NULL, false);
	app->draft_sequence = atom_entry_add(app->more_box);
	label(app->more_box, "Token (e.g. :sig)", NULL, false);
	app->draft_token = atom_entry_add(app->more_box);
	show_more(app, first_seq[0] || first_tok[0]);
	app->draft_error = label(detail, "", "danger", true);
	atom_widget *actions = atom_box_add(detail, ATOM_HORIZONTAL);
	atom_widget *save = button(actions, "Save", save_macro, app);
	app->replace_btn = button(actions, "Replace existing", replace_action, app);
	atom_visible_set(app->replace_btn, false);
	button(actions, "Cancel", cancel_editor, app);
	atom_on(app->draft_key, ATOM_CHANGED, macro_key_changed, app);

	if (action) {
		if (atom_entry_text_set(app->draft_description, action->title) != 0 ||
		    atom_entry_text_set(app->draft_key, first_chord) != 0 ||
		    atom_entry_text_set(app->draft_sequence, first_seq) != 0 ||
		    atom_entry_text_set(app->draft_token, first_tok) != 0 ||
		    atom_entry_text_set(app->draft_text, action->text ? action->text : "") != 0) {
			atom_label_text_set(app->draft_error, "Unable to load the complete action.");
			atom_disabled_set(save, true);
		}
	}
	macro_key_changed(app->draft_key, app);
	atom_focus(app->draft_description);
}

static void open_editor(struct app *app, const tk_macro_t *macro)
{
	if (app->editing || app->view != MACROS)
		return;
	app->editing = true;
	snprintf(app->original_key, sizeof(app->original_key), "%s", macro ? macro->key : "");
	atom_disabled_set(app->macros.search, true);
	atom_disabled_set(app->macros.list, true);
	app->preview = NULL;
	atom_widget *detail = new_detail(&app->macros);
	label(detail, macro ? "Edit text macro" : "New text macro", "heading", false);
	label(detail, "Final key (Meta + Alt)", NULL, false);
	app->draft_key = atom_entry_add(detail);
	button(detail, "Record key", start_recording, app);
	app->key_status = label(detail, "", "muted", true);
	label(detail, "Description", NULL, false);
	app->draft_description = atom_entry_add(detail);
	label(detail, "Text expansion", NULL, false);
	app->draft_text = atom_text_view_add(detail);
	atom_min_size(app->draft_text, 0, 180);
	app->draft_error = label(detail, "", "danger", true);
	atom_widget *actions = atom_box_add(detail, ATOM_HORIZONTAL);
	atom_widget *save = button(actions, "Save", save_macro, app);
	button(actions, "Cancel", cancel_editor, app);
	atom_on(app->draft_key, ATOM_CHANGED, macro_key_changed, app);

	if (macro && (atom_entry_text_set(app->draft_key, macro->key) != 0 ||
	    atom_entry_text_set(app->draft_description, macro->description) != 0 ||
	    atom_entry_text_set(app->draft_text, macro->text) != 0)) {
		atom_label_text_set(app->draft_error, "Unable to load the complete macro.");
		atom_disabled_set(save, true);
	}
	macro_key_changed(app->draft_key, app);
	atom_focus(app->draft_key);
}

static void new_macro(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->actions.active)
		open_action_editor(app, NULL);
	else
		open_editor(app, NULL);
}

static void edit_macro(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->actions.active) {
		const tk_action_t *a = selected_action(app);
		if (a && (a->kind == TAM_ACTION_TEXT || a->kind == TAM_ACTION_TEMPLATE))
			open_action_editor(app, a);
		return;
	}
	const tk_macro_t *macro = selected_macro(app);
	if (macro)
		open_editor(app, macro);
}

static void delete_confirmed(atom_widget *owner, bool accepted, void *data)
{
	(void)owner;
	struct app *app = data;
	if (!accepted)
		return;
	char error[TK_MAX_FIELD];
	if (app->actions.active) {
		if (tk_backend_remove_action(&app->actions, app->delete_key, error, sizeof(error))) {
			tk_undo_free(&app->undo);
			reload(NULL, app);
		} else
			atom_label_text_set(app->status, error);
		return;
	}
	if (write_macros(app, app->delete_key, NULL, error, sizeof(error)))
		reload(NULL, app);
	else
		atom_label_text_set(app->status, error);
}

static void delete_macro(atom_widget *w, void *data)
{
	struct app *app = data;
	if (app->actions.active) {
		const tk_action_t *a = selected_action(app);
		if (!a || !a->from_user_file)
			return;
		snprintf(app->delete_key, sizeof(app->delete_key), "%s", a->id);
		char prompt[TAM_ACTIONS_MAX_ID + 64];
		snprintf(prompt, sizeof(prompt), "Delete the action '%s'?", a->id);
		if (atom_confirm(w, "Delete action", prompt, "Delete", delete_confirmed, app) != 0)
			atom_label_text_set(app->status, "Unable to open delete confirmation.");
		return;
	}
	const tk_macro_t *macro = selected_macro(app);
	if (!macro)
		return;
	snprintf(app->delete_key, sizeof(app->delete_key), "%s", macro->key);
	char prompt[TK_MAX_KEY + 48];
	snprintf(prompt, sizeof(prompt), "Delete the text macro on Meta + Alt + %s?", macro->key);
	if (atom_confirm(w, "Delete text macro", prompt, "Delete", delete_confirmed, app) != 0)
		atom_label_text_set(app->status, "Unable to open delete confirmation.");
}

static void action_details(struct app *app)
{
	atom_widget *detail = new_detail(&app->macros);
	app->preview = NULL;
	if (app->actions.load_error[0])
		label(card(detail, "Actions file notice"), app->actions.load_error, "danger", true);
	const tk_action_t *a = selected_action(app);
	if (!a) {
		label(detail, app->actions.count ? "No matching actions" : "No actions loaded",
			"muted", true);
		return;
	}

	atom_widget *tags = atom_box_add(detail, ATOM_HORIZONTAL);
	atom_box_padding_set(tags, 0);
	const char *ktext = a->kind == TAM_ACTION_COMMAND ? "Command (runs program)" :
		a->kind == TAM_ACTION_TEXT ? "Text (literal)" :
		a->kind == TAM_ACTION_TEMPLATE ? "Template" : "Forward";
	label(tags, ktext, a->kind == TAM_ACTION_COMMAND ? "danger" : "pill", false);
	if (a->context[0])
		label(tags, a->context, "badge", false);
	if (a->disabled)
		label(tags, "Disabled", "danger", false);

	label(detail, a->title[0] ? a->title : a->id, "heading", true);
	char meta[384];
	snprintf(meta, sizeof(meta), "ID: %s · %s:%u",
	         a->id, a->file[0] ? a->file : "(unknown)", a->line);
	label(detail, meta, "muted", true);

	atom_widget *routes = card(detail, "Ways to reach this action");
	size_t npicks = 0;
	for (size_t i = 0; i < a->ntriggers; i++) {
		label(routes, a->triggers[i].label, NULL, true);
		if (a->triggers[i].kind == TAM_ACTION_TRIGGER_CHORD &&
		    npicks < COUNT(app->picks)) {
			app->picks[npicks] = (struct chord_pick){ app, i };
			button(routes, "Change keys", change_keys, &app->picks[npicks++]);
		}
	}
	if (!npicks) {
		app->picks[0] = (struct chord_pick){ app, a->ntriggers };
		button(routes, "Add keys", change_keys, &app->picks[0]);
	}
	label(routes, "Search by title or ID", "muted", true);

	atom_widget *avail = card(detail, "Availability & Conflicts");
	if (a->conflict[0])
		label(avail, a->conflict, "danger", true);
	if (a->unavailable_reason[0])
		label(avail, a->unavailable_reason, a->disabled ? "danger" : "muted", true);
	else if (!a->conflict[0])
		label(avail, "Available", NULL, true);

	if (a->kind == TAM_ACTION_TEXT || a->kind == TAM_ACTION_TEMPLATE) {
		const char *text = a->text ? a->text : "";
		size_t lines = 1;
		for (const char *p = text; *p; p++)
			if (*p == '\n')
				lines++;
		char summary[80];
		snprintf(summary, sizeof(summary), "%zu bytes · %zu %s",
			strlen(text), lines, lines == 1 ? "line" : "lines");
		label(detail, summary, "badge", false);
		label(detail, a->kind == TAM_ACTION_TEMPLATE ? "Template preview" : "Literal text preview",
		      "muted", false);
		app->preview = atom_text_view_add(detail);
		atom_min_size(app->preview, 0, 160);
		atom_entry_editable_set(app->preview, false);
		if (atom_entry_text_set(app->preview, text) != 0)
			label(detail, "Unable to display this snippet", "danger", true);
	} else if (a->kind == TAM_ACTION_COMMAND) {
		atom_widget *cmd = card(detail, "Command (not literal text)");
		label(cmd, a->command_display[0] ? a->command_display : "(empty command)", NULL, true);
		label(cmd, "Commands run a program and are never executed from tam-keys.", "muted", true);
	} else if (a->kind == TAM_ACTION_FORWARD) {
		label(card(detail, "Forwarded key"), a->forward_key, NULL, true);
	}

	atom_widget *actions = atom_box_add(detail, ATOM_HORIZONTAL);
	if (a->kind == TAM_ACTION_TEXT || a->kind == TAM_ACTION_TEMPLATE) {
		button(actions, "Copy to Clipboard", copy_selected, app);
		button(actions, "Edit", edit_macro, app);
	}
	if (a->from_user_file)
		button(actions, "Delete", delete_macro, app);
	if (app->undo.before)
		button(actions, "Undo last save", undo_button, app);
}

static void macro_details(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->updating || app->editing)
		return;
	atom_label_text_set(app->status, "");
	if (app->actions.active) {
		action_details(app);
		return;
	}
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
	atom_widget *actions = atom_box_add(detail, ATOM_HORIZONTAL);
	button(actions, "Copy to Clipboard", copy_selected, app);
	button(actions, "Edit", edit_macro, app);
	button(actions, "Delete", delete_macro, app);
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
	if (app->actions.active) {
		const tk_action_t *a = &app->filtered_actions[i];
		char label_buf[TK_MAX_FIELD];
		const char *prefix = a->kind == TAM_ACTION_COMMAND ? "[Cmd] " :
			a->kind == TAM_ACTION_FORWARD ? "[Key] " : "";
		snprintf(label_buf, sizeof(label_buf), "%s%s%s",
		         prefix, a->title[0] ? a->title : a->id,
		         a->disabled ? " (disabled)" : "");
		atom_label_text_set(fields->title, label_buf);
		atom_label_text_set(fields->combo, a->primary_trigger);
		return;
	}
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
		if (same_binding(old, &results[i])) {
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
	if (app->actions.active) {
		const tk_action_t *old = selected_action(app);
		char old_id[TAM_ACTIONS_MAX_ID + 1] = "";
		if (old)
			snprintf(old_id, sizeof(old_id), "%s", old->id);
		tk_action_t *results = NULL;
		size_t n = tk_filter_actions(app->actions.items, app->actions.count,
			atom_entry_text_get(app->macros.search), &results);
		size_t selected = 0;
		for (size_t i = 0; old_id[0] && i < n; i++) {
			if (strcmp(old_id, results[i].id) == 0) {
				selected = i;
				break;
			}
		}
		tk_actions_list_free(app->filtered_actions, app->nfiltered_actions);
		app->filtered_actions = results;
		app->nfiltered_actions = n;
		app->updating = true;
		set_results(&app->macros, n, selected, "action", "actions");
		app->updating = false;
		macro_details(NULL, app);
		return;
	}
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

static void copy_guide(atom_widget *w, void *data)
{
	struct app *app = data;
	const tk_app_row_t *row = selected_app_row(app);
	const char *url = row ? app->app_keys[row->app].guide : NULL;
	if (url)
		atom_label_text_set(app->status, atom_clipboard_set(w, url) == 0 ?
			"Copied to clipboard" : "Clipboard unavailable");
}

static void app_details(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->updating)
		return;
	atom_label_text_set(app->status, "");
	atom_widget *detail = new_detail(&app->apps);
	const tk_app_row_t *row = selected_app_row(app);
	if (!row) {
		label(detail, "No matching application keys", "muted", true);
		return;
	}
	const tk_app_t *program = &app->app_keys[row->app];
	const tk_app_bind_t *b = program->count ? &program->binds[row->bind] : NULL;
	atom_widget *tags = atom_box_add(detail, ATOM_HORIZONTAL);
	atom_box_padding_set(tags, 0);
	label(tags, program->name, "pill", false);
	if (b)
		label(tags, b->context, "badge", false);
	if (b && !row->heading) {
		label(detail, b->title, "heading", true);
		atom_widget *keys = atom_box_add(detail, ATOM_HORIZONTAL);
		atom_box_padding_set(keys, 0);
		label(keys, b->key, "keycap", false);
		label(card(detail, "Action"), b->action, NULL, true);
	} else if (b) {
		label(detail, "Keys in effect, as the program reports them, "
			"including your changes.", NULL, true);
	} else {
		label(detail, "No keys to show", "heading", true);
		label(detail, program->problem, "muted", true);
	}
	atom_widget *guide = card(detail, "Written explanation");
	if (program->guide) {
		label(guide, program->guide, "muted", true);
		button(guide, "Copy link", copy_guide, app);
	} else {
		label(guide, "None written yet.", "muted", true);
	}
}

static void fill_app(atom_widget *row, size_t i, void *data)
{
	struct app *app = data;
	struct row_widgets *fields = atom_data_get(row);
	if (!fields)
		return;
	const tk_app_row_t *item = &app->app_rows[i];
	const tk_app_t *program = &app->app_keys[item->app];
	char heading[96];
	const char *title, *key = "";
	if (item->heading) {
		/* A program without keys says why on its own row. */
		if (program->count) {
			snprintf(heading, sizeof(heading), "%s · %s", program->name,
				program->binds[item->bind].context);
			title = heading;
		} else {
			title = program->name;
			key = program->problem;
		}
	} else {
		title = program->binds[item->bind].title;
		key = program->binds[item->bind].key;
	}
	atom_style(fields->title, item->heading ? "accent" : "");
	atom_label_text_set(fields->title, title);
	atom_label_text_set(fields->combo, key);
}

static void filter_apps(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->updating || !app->apps_loaded)
		return;
	free(app->app_rows);
	app->napp_rows = tk_apps_filter(app->app_keys,
		atom_entry_text_get(app->apps.search), &app->app_rows);
	/* Start on the first binding, past its heading. */
	size_t selected = 0, keys = 0;
	for (size_t i = app->napp_rows; i-- > 0;) {
		if (!app->app_rows[i].heading) {
			selected = i;
			keys++;
		}
	}
	app->updating = true;
	atom_list_count_set(app->apps.list, app->napp_rows);
	atom_list_selected_set(app->apps.list,
		app->napp_rows ? selected : ATOM_LIST_NONE);
	char text[80];
	snprintf(text, sizeof(text), "%zu %s", keys, keys == 1 ? "key" : "keys");
	atom_label_text_set(app->apps.count, text);
	app->updating = false;
	app_details(NULL, app);
}

/* Programs are asked only when the tab is first shown, and on reload. */
static void load_apps(struct app *app)
{
	tk_apps_load(app->app_keys);
	app->apps_loaded = true;
	filter_apps(NULL, app);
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

static void capture_status(atom_widget *w, void *data)
{
	struct app *app = data;
	if (app->view != CAPTURE)
		return;
	bool active = atom_win_shortcuts_inhibit_active(w);
	if (!active) {
		app->recorded_key[0] = '\0';
		app->recorded_code = 0;
	}
	atom_label_text_set(app->capture_status, active ? "Shortcut inhibition active" :
		app->capture_requested ? "Shortcut inhibition pending. Shortcuts may still run." :
		"Shortcut inhibition unavailable. Shortcuts may still run.");
	if (!active && app->recording)
		atom_label_text_set(app->capture_message, "Waiting for shortcut inhibition.");
	else if (active && app->recording)
		atom_label_text_set(app->capture_message, "Press and release the final key.");
}

static void stop_capture(struct app *app)
{
	enum view target = app->recording ? MACROS : SHORTCUTS;
	app->recorded_key[0] = '\0';
	app->recorded_code = 0;
	app->recording = false;
	show_view(app, target);
	app->full_chord = false;
	atom_win_inhibit_shortcuts(app->win, false);
}

static void cancel_capture(atom_widget *w, void *data)
{
	(void)w;
	stop_capture(data);
}

static void inspect_capture(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (!app->has_match)
		return;
	stop_capture(app);
	reset_filters(NULL, app);
	for (size_t i = 0; i < app->nfiltered; i++) {
		if (same_binding(&app->matched, &app->filtered[i])) {
			atom_list_selected_set(app->shortcuts.list, i);
			break;
		}
	}
	atom_focus(app->shortcuts.list);
}

static void begin_capture(struct app *app, bool recording)
{
	app->recording = recording;
	app->has_match = false;
	app->capture_requested = false;
	app->recorded_key[0] = '\0';
	app->recorded_code = 0;
	atom_del(app->capture_content);
	atom_widget *content = atom_box_add(app->views[CAPTURE], ATOM_VERTICAL);
	app->capture_content = content;
	label(content, app->full_chord ? "Record keys" :
		recording ? "Record macro key" : "Try a shortcut", "heading", false);
	app->capture_status = label(content, "", "accent", true);
	app->capture_message = label(content, app->full_chord ?
		"Press the whole chord. Escape can be assigned." : recording ?
		"Meta + Alt is added automatically. Escape can be assigned." :
		"Press a chord to see its assigned action.", NULL, true);
	atom_widget *actions = atom_box_add(content, ATOM_HORIZONTAL);
	atom_widget *back = button(actions, recording ? "Cancel recording" : "Back",
		cancel_capture, app);
	app->inspect = button(actions, "Inspect in list", inspect_capture, app);
	atom_visible_set(app->inspect, !recording);
	atom_disabled_set(app->inspect, true);
	atom_widget *scroll = atom_scroller_add(content);
	atom_expand(scroll, 1, 1);
	app->capture_details = atom_box_add(scroll, ATOM_VERTICAL);
	show_view(app, CAPTURE);
	atom_focus(back);
	app->capture_requested = atom_win_inhibit_shortcuts(app->win, true) == 0;
	capture_status(app->win, app);
}

static void start_recording(atom_widget *w, void *data)
{
	(void)w;
	begin_capture(data, true);
}

static void try_shortcut(atom_widget *w, void *data)
{
	(void)w;
	begin_capture(data, false);
}

static uint32_t capture_mask(unsigned modifiers)
{
	return ((modifiers & ATOM_MOD_META) ? 64u : 0) | ((modifiers & ATOM_MOD_ALT) ? 8u : 0) |
		((modifiers & ATOM_MOD_CTRL) ? 4u : 0) | ((modifiers & ATOM_MOD_SHIFT) ? 1u : 0);
}

static void match_capture(struct app *app, uint32_t mask, const char *symbol, uint32_t native_code)
{
	char combo[TK_MAX_FIELD], physical[TK_MAX_KEY];
	snprintf(physical, sizeof(physical), "code:%u", native_code);
	tk_combo_text(mask, symbol && *symbol ? symbol : physical, combo, sizeof(combo));
	atom_label_text_set(app->capture_message, combo);
	tk_row_t *matches = NULL;
	app->has_match = tk_captured_bindings(app->rows, app->nrows, mask,
		symbol, native_code, &matches) > 0;
	atom_widget *scroll = atom_parent(app->capture_details);
	atom_del(app->capture_details);
	app->capture_details = atom_box_add(scroll, ATOM_VERTICAL);
	atom_scroller_region_show(scroll, 0, 0, 1, 1);
	atom_disabled_set(app->inspect, !app->has_match);
	if (app->has_match) {
		app->matched = matches[0];
		render_shortcut(app->capture_details, &app->matched);
	} else {
		label(app->capture_details, app->bindings_available ?
			"No action assigned" : "No bindings available from the compositor", "muted", true);
	}
	free(matches);
}

static bool capture_key(struct app *app, bool active, uint32_t code, unsigned modifiers,
	const char *symbol, bool pressed)
{
	if (pressed && code == ATOM_KEY_ESC && (!active || !app->recording)) {
		stop_capture(app);
		return true;
	}
	if (!active || atom_key_is_modifier(code))
		return true;
	if (app->full_chord) {
		if (pressed && !app->recorded_code) {
			char physical[32];
			snprintf(physical, sizeof(physical), "code:%u", code + 8);
			snprintf(app->recorded_key, sizeof(app->recorded_key), "%s%s%s%s%s",
				modifiers & ATOM_MOD_META ? "Meta+" : "",
				modifiers & ATOM_MOD_CTRL ? "Ctrl+" : "",
				modifiers & ATOM_MOD_ALT ? "Alt+" : "",
				modifiers & ATOM_MOD_SHIFT ? "Shift+" : "",
				symbol && *symbol ? symbol : physical);
			app->recorded_code = code;
			atom_label_text_set(app->capture_message, "Release the recorded key.");
		} else if (!pressed && app->recorded_code == code && code != 0) {
			if (atom_entry_text_set(app->draft_key, app->recorded_key) != 0)
				atom_label_text_set(app->draft_error, "Could not set the recorded keys.");
			stop_capture(app);
		}
	} else if (app->recording) {
		if (pressed && !app->recorded_code) {
			char key[TK_MAX_KEY], error[TK_MAX_FIELD];
			if (modifiers & ATOM_MOD_SHIFT)
				snprintf(key, sizeof(key), "CODE:%u", code + 8);
			else
				tk_macro_key_identity(symbol, key, sizeof(key));
			if (!tk_validate_macro(key, "x", error, sizeof(error))) {
				atom_label_text_set(app->capture_message, error);
				return true;
			}
			snprintf(app->recorded_key, sizeof(app->recorded_key), "%s", key);
			app->recorded_code = code;
			atom_label_text_set(app->capture_message, "Release the recorded key.");
		} else if (!pressed && app->recorded_code == code && code != 0) {
			char recorded[192];
			if (app->actions.active && strcmp(app->draft_context, "editor") == 0)
				snprintf(recorded, sizeof(recorded), "Meta+Alt+%s", app->recorded_key);
			else
				snprintf(recorded, sizeof(recorded), "%s", app->recorded_key);
			if (atom_entry_text_set(app->draft_key, recorded) != 0)
				atom_label_text_set(app->draft_error, "Could not set the recorded key.");
			stop_capture(app);
		}
	} else if (pressed) {
		if (app->has_match && (code == ATOM_KEY_ENTER || code == ATOM_KEY_KPENTER))
			inspect_capture(NULL, app);
		else
			match_capture(app, capture_mask(modifiers), symbol, code + 8);
	}
	return true;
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
	atom_box_padding_set(content, 8);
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

/* Short lines of our own: a long wrapped list can lose a key to the
 * toolkit's ellipsis. */
static const char *composer_separator(size_t i)
{
	return !i ? "" : i % 3 ? "   ·   " : "\n";
}

static void show_composer(struct app *app)
{
	const tk_composer_t *c = &app->composer;
	atom_visible_set(app->composer_card, c->active);
	if (!c->active)
		return;
	char text[512];
	bool sequence = strcmp(c->mode, "sequence") == 0;
	snprintf(text, sizeof(text), "%s%s%s%s%s · %zu %s",
		sequence ? "Sequence" :
			strcmp(c->mode, "building") == 0 ? "Building a chord" : "Ready",
		c->chord[0] ? " · " : "", c->chord,
		c->filter[0] ? " · filter: " : "", c->filter,
		c->matches, sequence ? "next" : c->matches == 1 ? "match" : "matches");
	atom_label_text_set(app->composer_summary, text);
	snprintf(text, sizeof(text), "Steps: %s",
		c->sequence[0] ? c->sequence : "none yet");
	atom_label_text_set(app->composer_steps, text);
	atom_visible_set(app->composer_steps, sequence);

	tam_str_t next = tam_str_new("");
	for (size_t i = 0; next && i < c->nnext; i++)
		next = tam_str_cat_printf(next, "%s%s  %s",
			composer_separator(i), c->next[i].key, c->next[i].label);
	if (next && c->matches > c->nnext)
		next = tam_str_cat_printf(next, "%s%zu more not shown",
			c->nnext ? "\n" : "", c->matches - c->nnext);
	atom_label_text_set(app->composer_next, next ? next : "");
	atom_visible_set(app->composer_next, sequence);
	tam_str_free(next);
}

static void composer_close(struct app *app)
{
	if (app->composer_fd >= 0) {
		atom_loop_unwatch(atom_main_loop(), app->composer_fd);
		close(app->composer_fd);
		app->composer_fd = -1;
	}
	app->composer_stream = (tk_composer_stream_t){0};
	tk_composer_clear(&app->composer);
	show_composer(app);
}

/* One read per wakeup, so a ready descriptor never blocks. */
static void composer_ready(int fd, unsigned events, void *data)
{
	(void)events;
	struct app *app = data;
	char bytes[2048];
	ssize_t n = read(fd, bytes, sizeof(bytes));
	if (n < 0 && errno == EINTR)
		return;
	if (n <= 0)
		composer_close(app);
	else if (tk_composer_feed(&app->composer_stream, &app->composer, bytes, (size_t)n))
		show_composer(app);
}

static void composer_connect(struct app *app)
{
	composer_close(app);
	app->composer_fd = tk_backend_composer_subscribe();
	if (app->composer_fd >= 0 && atom_loop_watch(atom_main_loop(),
	    app->composer_fd, TAM_FD_READ, composer_ready, app) != 0)
		composer_close(app);
}

static void reload(atom_widget *w, void *data)
{
	struct app *app = data;
	composer_connect(app);
	free(app->rows);
	app->bindings_available = tk_backend_load_rows(false, &app->rows, &app->nrows);
	if (!app->editing) {
		tk_actions_state_free(&app->actions);
		if (tk_backend_load_actions(app->rows, app->nrows, &app->actions)) {
			tk_enrich_rows_with_actions(app->rows, app->nrows, &app->actions);
			atom_button_text_set(app->tabs[1], "Actions");
			atom_entry_placeholder_set(app->macros.search,
				"Search actions by title, ID, or trigger");
			if (app->new_macro_btn)
				atom_button_text_set(app->new_macro_btn, "New action");
		} else {
			tk_actions_list_free(app->filtered_actions, app->nfiltered_actions);
			app->filtered_actions = NULL;
			app->nfiltered_actions = 0;
			atom_button_text_set(app->tabs[1], "Text Macros");
			atom_entry_placeholder_set(app->macros.search, "Search text macros");
			if (app->new_macro_btn)
				atom_button_text_set(app->new_macro_btn, "New macro");
			tk_macros_free(app->all_macros, app->nmacros);
			free(app->expected_macros);
			app->nmacros = tk_backend_load_macros(&app->all_macros, &app->expected_macros);
		}
		filter_shortcuts(w, data);
		filter_macros(w, data);
	} else {
		filter_shortcuts(w, data);
		macro_key_changed(app->draft_key, app);
	}
	if (app->view == AVAILABILITY)
		availability(app);
	if (app->apps_loaded)
		load_apps(app);
}

static void show_view(struct app *app, enum view view)
{
	app->view = view;
	for (size_t i = 0; i < COUNT(app->views); i++)
		atom_visible_set(app->views[i], i == (size_t)view);
	atom_style(app->tabs[0], view == MACROS || view == APPS ? "flat" : "accent");
	atom_style(app->tabs[1], view == MACROS ? "accent" : "flat");
	atom_style(app->tabs[2], view == APPS ? "accent" : "flat");
	atom_label_text_set(app->status, "");
	if (view == AVAILABILITY) {
		availability(app);
		atom_focus(app->availability_scroll);
	} else if (view == MACROS) {
		atom_focus(app->editing ? app->draft_key : app->macros.search);
	} else if (view == SHORTCUTS) {
		atom_focus(app->shortcuts.search);
	} else if (view == APPS) {
		if (!app->apps_loaded)
			load_apps(app);
		atom_focus(app->apps.search);
	}
}

static void show_shortcuts(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->view != CAPTURE)
		show_view(app, SHORTCUTS);
}

static void show_macros(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->view != CAPTURE)
		show_view(app, MACROS);
}

static void show_apps(atom_widget *w, void *data)
{
	(void)w;
	struct app *app = data;
	if (app->view != CAPTURE)
		show_view(app, APPS);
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
	else if (app->view == MACROS && app->editing)
		atom_focus(app->draft_key);
	else
		atom_focus(app->view == MACROS ? app->macros.search :
			app->view == APPS ? app->apps.search : app->shortcuts.search);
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
	struct app *app = data;
	if (app->view == CAPTURE)
		stop_capture(app);
	atom_quit(0);
}

static void escape(atom_widget *w, void *data)
{
	struct app *app = data;
	atom_widget *search = app->view == MACROS ? app->macros.search :
		app->view == APPS ? app->apps.search : app->shortcuts.search;
	if (app->view == AVAILABILITY)
		show_view(app, SHORTCUTS);
	else if (app->view == MACROS && app->editing)
		cancel_editor(w, data);
	else if (*atom_entry_text_get(search))
		atom_entry_text_set(search, "");
	else
		close_window(w, data);
}

static bool browse_keys(atom_widget *win, uint32_t code, unsigned modifiers,
	const char *keysym, bool pressed, void *data)
{
	struct app *app = data;
	if (app->view == CAPTURE) {
		char base[64];
		const char *symbol = app->recording && !app->full_chord ? keysym :
			atom_win_base_keysym_name(win, code, base, sizeof(base)) == 0 ? base : NULL;
		return capture_key(app, atom_win_shortcuts_inhibit_active(win), code,
			modifiers, symbol, pressed);
	}
	if (!pressed || (app->view == MACROS && app->editing) ||
	    atom_focused(app->shortcuts.search) ||
	    atom_focused(app->macros.search) || atom_focused(app->apps.search) ||
	    atom_focused(app->preview))
		return false;
	if (modifiers == ATOM_MOD_CTRL && code == ATOM_KEY_C) {
		copy_selected(win, app);
		return true;
	}
	if (modifiers == ATOM_MOD_CTRL && code == ATOM_KEY_Z &&
	    app->view == MACROS && app->undo.before) {
		undo_save(app);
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

static void show_guide(void *data)
{
	struct app *app = data;
	static const tam_tui_action_t rows[] = {
		{"shortcuts", "Show keyboard shortcuts", {"Ctrl+1"}, 0},
		{"macros", "Show text macros", {"Ctrl+2"}, 0},
		{"apps", "Show application keys", {"Ctrl+3"}, 0},
		{"find", "Search the page", {"Ctrl+F"}, 0},
		{"new", "New text macro", {"Ctrl+N"}, 0},
		{"reload", "Read the bindings again", {"Ctrl+U"}, 0},
		{"back", "Go back or close", {"Escape"}, 0},
		{"quit", "Quit", {"Ctrl+Q"}, 0},
	};
	atom_guide_open(app->win, &(tam_guide_t){
		.program = "tam-keys", .version = TK_VERSION,
		.context = "Keys and macros",
		.intro = "Find what a key does, or which keys do an action. "
			"Text macros type saved text for you.",
		.extra = rows, .count = sizeof rows / sizeof rows[0] });
}

static void build_window(struct app *app)
{
	atom_style(app->win, "flush");
	atom_widget *all = atom_box_add(app->win, ATOM_VERTICAL);
	atom_box_padding_set(all, 0);
	atom_box_spacing_set(all, 0);
	atom_expand(all, 1, 1);
	atom_win_header_add(all, "tam-keys", TK_VERSION);
	atom_widget *root = atom_box_add(all, ATOM_VERTICAL);
	atom_box_padding_set(root, 10);
	atom_expand(root, 1, 1);
	atom_widget *header = atom_box_add(root, ATOM_HORIZONTAL);
	label(header, "Keybindings", "heading", false);
	app->tabs[0] = button(header, "Shortcuts", show_shortcuts, app);
	app->tabs[1] = button(header, "Text Macros", show_macros, app);
	app->tabs[2] = button(header, "Applications", show_apps, app);
	app->status = label(header, "", "muted", false);
	atom_expand(app->status, 1, 0);

	app->composer_card = card(root, "Composer");
	app->composer_summary = label(app->composer_card, "", "heading", true);
	app->composer_steps = label(app->composer_card, "", "muted", true);
	app->composer_next = label(app->composer_card, "", "muted", true);
	atom_visible_set(app->composer_card, false);

	for (size_t i = 0; i < COUNT(app->views); i++) {
		app->views[i] = atom_box_add(root, ATOM_VERTICAL);
		atom_expand(app->views[i], 1, 1);
	}
	atom_widget *search = atom_box_add(app->views[SHORTCUTS], ATOM_HORIZONTAL);
	search_add(search, &app->shortcuts, "Search shortcuts", filter_shortcuts, app);
	button(search, "Availability table", show_availability, app);
	button(search, "Try a shortcut", try_shortcut, app);
	atom_widget *filters = atom_box_add(app->views[SHORTCUTS], ATOM_HORIZONTAL);
	app->mods = filter_add(filters, "Modifiers", mods, COUNT(mods), app);
	app->groups = filter_add(filters, "Group", groups, COUNT(groups), app);
	app->sort = filter_add(filters, "Sort by", sorts, COUNT(sorts), app);
	app->reset = button(filters, "Reset filters", reset_filters, app);
	app->shortcuts.count = label(filters, "", "muted", false);
	split_add(app->views[SHORTCUTS], &app->shortcuts, fill_shortcut, shortcut_details, app);
	atom_scroller_keyboard_set(app->shortcuts.scroller, true);

	search = atom_box_add(app->views[MACROS], ATOM_HORIZONTAL);
	search_add(search, &app->macros, "Search text macros", filter_macros, app);
	app->new_macro_btn = button(search, "New macro", new_macro, app);
	app->macros.count = label(search, "", "muted", false);
	split_add(app->views[MACROS], &app->macros, fill_macro, macro_details, app);

	search = atom_box_add(app->views[APPS], ATOM_HORIZONTAL);
	search_add(search, &app->apps, "Search application keys", filter_apps, app);
	app->apps.count = label(search, "", "muted", false);
	split_add(app->views[APPS], &app->apps, fill_app, app_details, app);

	atom_widget *toolbar = atom_box_add(app->views[AVAILABILITY], ATOM_HORIZONTAL);
	button(toolbar, "Back", show_shortcuts, app);
	label(toolbar, "Availability table", "heading", false);
	app->availability_scroll = atom_scroller_add(app->views[AVAILABILITY]);
	atom_scroller_policy_set(app->availability_scroll, ATOM_SCROLL_AUTO, ATOM_SCROLL_AUTO);
	atom_expand(app->availability_scroll, 1, 1);
	atom_scroller_keyboard_set(app->availability_scroll, true);

	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_1, show_shortcuts, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_2, show_macros, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_3, show_apps, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_F, focus_search, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_U, reload, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_Q, close_window, app);
	atom_win_key(app->win, 0, ATOM_KEY_ESC, escape, app);
	atom_win_key(app->win, ATOM_MOD_CTRL, ATOM_KEY_N, new_macro, app);
	atom_win_key_filter_set(app->win, browse_keys, app);
	atom_guide_bind(app->win, show_guide, app);
	atom_on(app->win, ATOM_SHORTCUTS_INHIBIT_CHANGED, capture_status, app);
	atom_on(app->win, ATOM_CLOSE, close_window, app);
}

static bool auto_close(void *data)
{
	close_window(NULL, data);
	return false;
}

int tk_ui_run(int argc, char **argv, const char *initial_section, int auto_close_ms)
{
	(void)argc;
	(void)argv;
	struct app app = {.composer_fd = -1};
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
	show_view(&app, initial_section &&
		(strcmp(initial_section, "macros") == 0 ||
		 strcmp(initial_section, "actions") == 0) ? MACROS :
		initial_section && strcmp(initial_section, "applications") == 0 ?
		APPS : SHORTCUTS);
	if (auto_close_ms > 0 &&
	    !atom_loop_timer(atom_main_loop(), (uint64_t)auto_close_ms, auto_close, &app)) {
		fprintf(stderr, "tam-keys: unable to schedule window close\n");
		goto done;
	}
	result = atom_run();

done:
	if (app.composer_fd >= 0) {
		atom_loop_unwatch(atom_main_loop(), app.composer_fd);
		close(app.composer_fd);
	}
	atom_shutdown();
	free(app.rows);
	free(app.filtered);
	free(app.app_rows);
	tk_apps_free(app.app_keys);
	free(app.expected_macros);
	free(app.draft_extra_triggers);
	tk_macros_free(app.all_macros, app.nmacros);
	tk_macros_free(app.filtered_macros, app.nfiltered_macros);
	tk_actions_list_free(app.filtered_actions, app.nfiltered_actions);
	tk_actions_state_free(&app.actions);
	tk_undo_free(&app.undo);
	return result;
}
