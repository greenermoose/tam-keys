/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TAM_KEYS_H
#define TAM_KEYS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <tam_actions.h>

#ifndef TK_VERSION
#define TK_VERSION "0.1.0"
#endif

#define TK_MAX_TEXT (4u * 1024u * 1024u)
#define TK_MAX_BINDS 4096u
#define TK_MAX_FIELD 1024u
#define TK_MAX_KEY 128u
#define TK_MAX_CHORD_PARTS 6u
#define TK_MAX_MACRO_TEXT 10000u

/* Hyprland / KeybindingsModel modifier bits */
#define TK_MOD_SHIFT 1u
#define TK_MOD_CTRL  4u
#define TK_MOD_ALT   8u
#define TK_MOD_META  64u

typedef struct {
	uint32_t modmask;
	char key[TK_MAX_KEY];
	char description[TK_MAX_FIELD];
	char dispatcher[TK_MAX_KEY];
	char arg[TK_MAX_FIELD];
	bool locked;
} tk_bind_t;

typedef struct {
	uint32_t mask;
	const char *key;
	const char *dispatcher;
	const char *arg;
	const char *action;
	const char *why;
	const char *mnemonic;
} tk_catalog_entry_t;

typedef struct {
	uint32_t mask;
	char key[TK_MAX_KEY];
	char dispatcher[TK_MAX_KEY];
	char arg[TK_MAX_FIELD];
	char action[TK_MAX_FIELD];
	char why[TK_MAX_FIELD];
	char mnemonic[TK_MAX_FIELD];
} tk_custom_catalog_entry_t;

typedef struct {
	char display[TK_MAX_FIELD];
	char dispatcher[TK_MAX_KEY];
	char arg[TK_MAX_FIELD];
	char does[TK_MAX_FIELD];
	char combo[TK_MAX_KEY];
	char chord[TK_MAX_CHORD_PARTS][64];
	size_t chord_len;
	uint32_t modmask;
	char key[TK_MAX_KEY];
	char group[32];
	char explanation[TK_MAX_FIELD];
	char rationale[TK_MAX_FIELD];
	char mnemonic[TK_MAX_FIELD];
	bool unlabeled;
	bool is_action;
	bool is_command;
	char action_id[TAM_ACTIONS_MAX_ID + 1];
	char context[64];
	char all_triggers[512];
	char conflict[TK_MAX_FIELD];
	char unavailable_reason[TK_MAX_FIELD];
} tk_row_t;

typedef struct {
	char key[TK_MAX_KEY];
	char label[TK_MAX_KEY];
	char cells[4][TK_MAX_FIELD]; /* masks: 64, 72, 68, 65 */
} tk_avail_row_t;

typedef struct {
	tk_avail_row_t *rows;
	size_t nrows;
	tk_row_t *other;
	size_t nother;
} tk_availability_t;

typedef struct {
	char key[TK_MAX_KEY];
	char description[TK_MAX_FIELD];
	char *text;
	char combo[TK_MAX_KEY];
} tk_macro_t;

typedef struct {
	enum tam_action_trigger_kind kind;
	char spec[256];
	char label[160];
	bool replace;
} tk_action_trigger_t;

typedef struct {
	char id[TAM_ACTIONS_MAX_ID + 1];
	char title[TAM_ACTIONS_MAX_TITLE + 1];
	char context[64];
	enum tam_action_kind kind;
	bool disabled;
	bool from_user_file;
	char file[256];
	uint32_t line;
	tk_action_trigger_t *triggers;
	size_t ntriggers;
	char primary_trigger[256];
	char all_triggers[512];
	char *text;
	char command_display[TK_MAX_FIELD];
	char **argv; /* command payload, owned */
	size_t argc;
	char forward_key[TK_MAX_KEY];
	char conflict[TK_MAX_FIELD];
	char unavailable_reason[TK_MAX_FIELD];
} tk_action_t;

typedef struct {
	bool active;
	char user_path[512];
	char file_sha256[65];
	char pane_sha256[65];
	char *expected_user_raw;
	size_t expected_user_len;
	tk_action_t *items;
	size_t count;
	char load_error[TK_MAX_FIELD];
} tk_actions_state_t;

/* The actions file around one save, so it can be put back byte for byte. */
typedef struct {
	char *before, *after;
	size_t before_len, after_len;
} tk_undo_t;

typedef struct {
	char id[TAM_ACTIONS_MAX_ID + 1];
	char title[TAM_ACTIONS_MAX_TITLE + 1];
	char context[64];
	char chord[128];
	char sequence[128];
	char token[TAM_ACTIONS_MAX_TOKEN + 1];
	enum tam_action_kind kind;
	const char *text;
	const tk_action_trigger_t *extra_triggers;
	size_t nextra_triggers;
	/* When set, extra_triggers is the whole trigger list in file order and
	 * `chord` goes at chord_index (equal to nextra_triggers to add one). */
	bool ordered;
	size_t chord_index;
	tk_undo_t *undo; /* filled on success when not NULL */
} tk_action_edit_t;

/* ---- Pure model functions (src/model.c) ---- */

uint32_t tk_modmask_from_names(const char *mods_text);
const char *tk_mods_text(uint32_t modmask, char *buf, size_t buflen);
const char *tk_key_label(const char *key, char *buf, size_t buflen);
void tk_combo_text(uint32_t modmask, const char *key, char *buf, size_t buflen);
size_t tk_chord_keys(uint32_t modmask, const char *key,
                     char out[TK_MAX_CHORD_PARTS][64]);
void tk_action_text(const char *dispatcher, const char *arg,
                    char *buf, size_t buflen);
const char *tk_action_group(const char *text);
const char *tk_find_explanation(const char *dispatcher, const char *arg);
int tk_natural_compare(const char *a, const char *b);

/* Parse bindings from tam-pane `binds` reply lines, `hyprctl binds` text, or
 * a JSON array. Caller frees `*out_binds`. Returns count. */
size_t tk_parse_pane_binds(const char *text, tk_bind_t **out_binds);
size_t tk_parse_hypr_binds(const char *text, tk_bind_t **out_binds);
size_t tk_parse_json_binds(const char *text, tk_bind_t **out_binds);
size_t tk_parse_binds(const char *text, tk_bind_t **out_binds);

/* Build sorted explorer rows from bindings text and optional Lua command scan
 * table. `custom_catalog` is searched before the built-in catalog.
 * Caller frees `*out_rows`. */
size_t tk_explorer_records(const char *bindings_text,
                           const char *commands_text,
                           bool include_static,
                           const tk_custom_catalog_entry_t *custom_catalog,
                           size_t ncustom,
                           tk_row_t **out_rows);

/* Filter and sort explorer rows. Caller frees `*out_filtered`. */
size_t tk_filter_explorer(const tk_row_t *rows, size_t nrows,
                          const char *modifier, const char *group,
                          const char *query, const char *sort_order,
                          tk_row_t **out_filtered);

/* Availability matrix (Meta, +Alt, +Ctrl, +Shift) and other rows. */
const char *tk_availability_key_label(const char *key);
void tk_availability_build(const tk_row_t *rows, size_t nrows,
                           tk_availability_t *out);
void tk_availability_free(tk_availability_t *avail);

/* Match captured chord by modmask and either key symbol or `code:<scancode>`.
 * Caller frees `*out_matches`. */
size_t tk_captured_bindings(const tk_row_t *rows, size_t nrows,
                            uint32_t modmask, const char *key,
                            uint32_t native_scancode,
                            tk_row_t **out_matches);

/* Format records as "display\tdispatcher\targ\n" (or "--print" display-only).
 * Caller frees returned string. */
char *tk_format_records(const tk_row_t *rows, size_t nrows, bool display_only);

/* ---- Curated & custom catalog (src/catalog.c) ---- */

extern const tk_catalog_entry_t tk_builtin_catalog[];
extern const size_t tk_builtin_catalog_count;

size_t tk_parse_custom_catalog(const char *json_text,
                               tk_custom_catalog_entry_t **out_entries);
const tk_catalog_entry_t *tk_find_builtin_metadata(uint32_t modmask,
                                                   const char *key,
                                                   const char *dispatcher,
                                                   const char *arg);
const tk_custom_catalog_entry_t *tk_find_custom_metadata(
	const tk_custom_catalog_entry_t *custom, size_t ncustom,
	uint32_t modmask, const char *key,
	const char *dispatcher, const char *arg);

/* ---- Text macros (src/macros.c) ---- */

void tk_macro_key_identity(const char *raw_key, char *out, size_t out_len);
void tk_macro_chord(const char *raw_key, char *out, size_t out_len);
bool tk_validate_macro(const char *raw_key, const char *text,
                       char *err_buf, size_t err_len);
/* If a non-macro binding exists on Meta + Alt + key (modmask 72), writes its
 * action name(s) into `conflict_buf` and returns true. */
bool tk_macro_conflict(const tk_row_t *rows, size_t nrows,
                       const char *raw_key,
                       char *conflict_buf, size_t conflict_len);

size_t tk_parse_macros(const char *json_text, tk_macro_t **out_macros);
void tk_macros_free(tk_macro_t *macros, size_t nmacros);
char *tk_format_macros_json(const tk_macro_t *macros, size_t nmacros);
size_t tk_filter_macros(const tk_macro_t *macros, size_t nmacros,
                        const char *query, tk_macro_t **out_filtered);

/* ---- Shared keyboard actions (KB11, src/macros.c & src/model.c) ---- */

const char *tk_action_kind_label(enum tam_action_kind kind);
void tk_action_format_trigger(const struct tam_action_trigger *trig,
                              tk_action_trigger_t *out);
void tk_action_build_unavailable(tk_action_t *action,
                                 const char *file_sha256,
                                 const char *pane_sha256);
void tk_actions_list_free(tk_action_t *actions, size_t count);
void tk_actions_state_free(tk_actions_state_t *state);
void tk_undo_free(tk_undo_t *undo);
size_t tk_filter_actions(const tk_action_t *actions, size_t count,
                         const char *query, tk_action_t **out_filtered);
void tk_enrich_rows_with_actions(tk_row_t *rows, size_t nrows,
                                 const tk_actions_state_t *actions);

/* ---- Composer preview (KB14, src/composer.c) ---- */

#define TK_COMPOSER_MAX_NEXT 64u

typedef struct {
	char key[32];
	char label[128];
} tk_composer_next_t;

typedef struct {
	bool active;
	char mode[24];
	char chord[64];
	char filter[64];
	char sequence[128];
	size_t matches; /* entries in the composer; may exceed nnext */
	tk_composer_next_t next[TK_COMPOSER_MAX_NEXT];
	size_t nnext;
} tk_composer_t;

typedef struct {
	char line[4096];
	size_t len;
	bool overlong;
} tk_composer_stream_t;

/* Both return true when the state changed. */
bool tk_composer_apply(tk_composer_t *composer, const char *line);
bool tk_composer_feed(tk_composer_stream_t *stream, tk_composer_t *composer,
                      const char *bytes, size_t n);
void tk_composer_clear(tk_composer_t *composer);

/* ---- Application keys (KB24, src/apps.c) ---- */

#define TK_APP_COUNT 6u
#define TK_APP_MAX_BINDS 1024u
#define TK_APP_MAX_OUTPUT (64u * 1024u)

/* One line of a program's `--binds`: context, key, action, title. */
typedef struct {
	char context[48];
	char key[64];
	char action[128];
	char title[160];
} tk_app_bind_t;

typedef struct {
	const char *name;
	const char *guide; /* written explanation, or NULL */
	tk_app_bind_t *binds; /* grouped by context, else in the program's order */
	size_t count;
	char problem[256]; /* why there are no binds; empty when there are */
} tk_app_t;

/* One list row: a program and context heading, or one binding. */
typedef struct {
	size_t app;
	size_t bind; /* for a heading, the group's first; unused if count is 0 */
	bool heading;
} tk_app_row_t;

/* Read `--binds` output into app. All or nothing: one bad line sets
 * app->problem and keeps no binds. */
bool tk_app_parse(tk_app_t *app, const char *text, size_t len);

/* Ask each program on the fixed list for its keys. */
void tk_apps_load(tk_app_t apps[TK_APP_COUNT]);
void tk_apps_free(tk_app_t apps[TK_APP_COUNT]);

/* Rows matching query, grouped by program and context. Caller frees. */
size_t tk_apps_filter(const tk_app_t apps[TK_APP_COUNT], const char *query,
                      tk_app_row_t **out_rows);

/* ---- Live compositor & system backend (src/backend.c) ---- */

/* Connect to tam-pane and subscribe to composer events only. Returns a
 * descriptor to read event lines from, or -1. */
int tk_backend_composer_subscribe(void);


/* Query live bindings from tam-pane ($TAM_PANE_SOCKET),
 * load user metadata from $XDG_CONFIG_HOME/tamlinux/keybindings-metadata.json,
 * and populate `*out_rows`. Returns true if compositor reported bindings. */
bool tk_backend_load_rows(bool include_static, tk_row_t **out_rows,
                          size_t *out_nrows);

/* Load user macros from $XDG_CONFIG_HOME/tamlinux/macros.json. */
size_t tk_backend_load_macros(tk_macro_t **out_macros, char **out_raw_json);

/* Atomically replace macros via `tam-macro replace`, passing `{macros, expected}`
 * on stdin. Returns true on success, or writes error message into `err_buf`. */
bool tk_backend_save_macros(const tk_macro_t *macros, size_t nmacros,
                            const char *expected_json,
                            char *err_buf, size_t err_len);

/* Check whether the user actions file ($TAMLINUX_ACTIONS_FILE or
 * $XDG_CONFIG_HOME/tamlinux/actions) exists on disk. */
bool tk_backend_actions_active(char *path_out, size_t path_cap);

/* Load the merged actions set via libtam-actions when the user actions file
 * exists, enriched with live tam-pane `actions` IPC hash & conflicts.
 * Returns true if actions mode is active. */
bool tk_backend_load_actions(const tk_row_t *rows, size_t nrows,
                             tk_actions_state_t *out);

/* Save one action entry through libtam-actions with stale-file check,
 * both-owners conflict detection, explicit replacement, and validation before
 * atomic write. */
bool tk_backend_save_action(const tk_actions_state_t *state,
                            const tk_row_t *rows, size_t nrows,
                            const tk_action_edit_t *edit,
                            bool allow_replace,
                            bool *out_needs_replace,
                            char *err_buf, size_t err_len);

/* Change one chord of an action and nothing else: trigger `index`, or a new
 * chord when index equals the trigger count. An empty chord removes it. */
bool tk_backend_set_chord(const tk_actions_state_t *state,
                          const tk_row_t *rows, size_t nrows,
                          const char *id, size_t index, const char *chord,
                          bool allow_replace, bool *out_needs_replace,
                          tk_undo_t *undo, char *err_buf, size_t err_len);

/* Put the file back as it was before the save that filled `undo`, only if it
 * has not changed since. */
bool tk_backend_undo_action(const tk_actions_state_t *state,
                            const tk_undo_t *undo,
                            char *err_buf, size_t err_len);

/* Remove one action entry from the user actions file with stale-file check,
 * validation, and atomic write. */
bool tk_backend_remove_action(const tk_actions_state_t *state,
                              const char *id,
                              char *err_buf, size_t err_len);

/* Copy UTF-8 text to Wayland clipboard via `wl-copy`. */
bool tk_backend_copy_clipboard(const char *text);

/* Resolve the executable path of an exec/spawn command argument using
 * libtam's tam_which(). Caller frees returned path (NULL if not found). */
char *tk_backend_resolve_command_path(const char *dispatcher, const char *arg);

#endif /* TAM_KEYS_H */
