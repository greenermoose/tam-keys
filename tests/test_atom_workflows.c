/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Exercise the Ta callbacks offscreen with isolated bindings and macro files. */
#include <assert.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include "../src/ui_atom.c"

static void write_fixture(const char *path, const char *contents)
{
	FILE *file = fopen(path, "w");
	assert(file);
	assert(fputs(contents, file) >= 0);
	assert(fclose(file) == 0);
}

static void check_browser_height(atom_widget *win, const struct browser *browser)
{
	assert(atom_win_render(win));
	struct atom_rect window = atom_geometry(win);
	struct atom_rect list = atom_geometry(browser->list);
	struct atom_rect inspector = atom_geometry(browser->scroller);
	assert(list.h > 0 && list.y == inspector.y && list.h == inspector.h);
	int bottom_gap = window.h - list.y - list.h;
	assert(bottom_gap >= 0 && bottom_gap < 32);
}

/* Recorded composer events arrive over a stand-in tam-pane socket and are
 * read by the Ta loop. */
static void check_composer(struct app *app, const char *dir)
{
	char path[512], request[64] = {0};
	snprintf(path, sizeof(path), "%s.pane", dir);
	int server = tam_sock_listen(path, 0600, 4);
	assert(server >= 0);
	assert(setenv("TAM_PANE_SOCKET", path, 1) == 0);
	composer_connect(app);
	assert(app->composer_fd >= 0);
	int peer = accept(server, NULL, NULL);
	assert(peer >= 0);
	assert(tam_sock_read_line(peer, request, sizeof(request), 2000) > 0);
	assert(strcmp(request, "subscribe chord") == 0);

	static const char start[] = "OK\nevent\tchord.start\tmode=sequence\t"
		"chord=Return\tfilter=\tmatches=1\tselected=0\tresult=\taction=\t"
		"sequence=m\tnext=s:Signature\n";
	assert(tam_write_all(peer, start, sizeof(start) - 1) == 0);
	assert(tam_loop_iterate(atom_main_loop(), 2000) == 0);
	assert(app->composer.active && app->composer.nnext == 1);
	assert(atom_win_render(app->win));
	assert(atom_geometry(app->composer_card).h > 0);
	assert(strcmp(atom_label_text_get(app->composer_next), "s  Signature") == 0);

	close(peer);
	assert(tam_loop_iterate(atom_main_loop(), 2000) == 0);
	assert(app->composer_fd < 0 && !app->composer.active);
	close(server);
	assert(unlink(path) == 0);
	assert(unsetenv("TAM_PANE_SOCKET") == 0);
}

/* The Applications tab asks only when shown. A stand-in tam-edit on PATH
 * answers; the other programs are absent. */
static void check_apps(struct app *app, const char *dir)
{
	char bin[512], tool[600];
	snprintf(bin, sizeof(bin), "%s.bin", dir);
	assert(mkdir(bin, 0700) == 0);
	snprintf(tool, sizeof(tool), "%s/tam-edit", bin);
	write_fixture(tool, "#!/bin/sh\nprintf 'Editor\\tCtrl+S\\tsave\\tSave\\n'\n");
	assert(chmod(tool, 0700) == 0);
	const char *old = getenv("PATH");
	char *path = strdup(old ? old : "");
	assert(setenv("PATH", bin, 1) == 0);

	assert(!app->apps_loaded);
	show_view(app, APPS);
	assert(app->apps_loaded && app->napp_rows == TK_APP_COUNT + 1);
	check_browser_height(app->win, &app->apps);
	const tk_app_row_t *row = selected_app_row(app);
	assert(row && !row->heading);
	assert(strcmp(app->app_keys[row->app].binds[row->bind].key, "Ctrl+S") == 0);
	const tk_app_row_t *last = &app->app_rows[app->napp_rows - 1];
	assert(last->heading && !app->app_keys[last->app].count);
	assert(strcmp(app->app_keys[last->app].problem, "Not installed") == 0);
	assert(strcmp(atom_label_text_get(app->apps.count), "1 key") == 0);
	atom_list_selected_set(app->apps.list, 0);
	app_details(NULL, app);
	assert(atom_entry_text_set(app->apps.search, "save") == 0);
	filter_apps(NULL, app);
	assert(app->napp_rows == 2);
	escape(NULL, app);
	filter_apps(NULL, app);
	assert(app->napp_rows == TK_APP_COUNT + 1);

	assert(setenv("PATH", path, 1) == 0);
	free(path);
	assert(unlink(tool) == 0 && rmdir(bin) == 0);
	app->apps_loaded = false;
	show_view(app, SHORTCUTS);
}

int main(int argc, char **argv)
{
	assert(argc == 2);
	const char *macro_file = getenv("TAMLINUX_MACROS_FILE");
	assert(macro_file && *macro_file);
	write_fixture(macro_file, "[{\"key\":\"J\",\"description\":\"Original\",\"text\":\"original\"}]");
	write_fixture(argv[1],
		"bind\tmods=Meta+Shift\tkey=1\tlocked=0\taction=tag:view\tdesc=Symbol match\n"
		"bind\tmods=Meta+Shift\tkey=code:20\tlocked=0\taction=tag:view\tdesc=Physical match\n");
	assert(setenv("TAM_KEYS_BINDS_FILE", argv[1], 1) == 0);
	assert(atom_init() == 0);
	struct app app = { .win = atom_win_offscreen(1040, 720, 150), .composer_fd = -1 };
	assert(app.win);
	build_window(&app);
	reload(NULL, &app);
	show_view(&app, SHORTCUTS);
	check_browser_height(app.win, &app.shortcuts);
	check_composer(&app, argv[1]);
	check_apps(&app, argv[1]);

	try_shortcut(NULL, &app);
	assert(capture_key(&app, false, ATOM_KEY_1, ATOM_MOD_META | ATOM_MOD_SHIFT, "1", true));
	assert(!app.has_match);
	assert(capture_key(&app, true, ATOM_KEY_1, ATOM_MOD_META | ATOM_MOD_SHIFT, "1", true));
	assert(app.has_match && strcmp(app.matched.does, "Symbol match") == 0);
	assert(capture_key(&app, true, ATOM_KEY_MINUS, ATOM_MOD_META | ATOM_MOD_SHIFT, "minus", true));
	assert(app.has_match && strcmp(app.matched.does, "Physical match") == 0);
	inspect_capture(NULL, &app);
	assert(same_binding(selected_shortcut(&app), &app.matched));

	show_view(&app, MACROS);
	check_browser_height(app.win, &app.macros);
	edit_macro(NULL, &app);
	assert(strcmp(app.original_key, "J") == 0);
	assert(atom_entry_text_set(app.draft_description, "Draft café") == 0);
	assert(atom_entry_text_set(app.draft_text, "First line\n日本語") == 0);
	start_recording(NULL, &app);
	assert(capture_key(&app, true, ATOM_KEY_MINUS, ATOM_MOD_SHIFT, "underscore", true));
	capture_status(app.win, &app); /* Effective inhibition fell. */
	assert(capture_key(&app, true, ATOM_KEY_MINUS, 0, "minus", false));
	assert(app.view == CAPTURE);
	assert(strcmp(atom_entry_text_get(app.draft_key), "J") == 0);
	assert(capture_key(&app, true, ATOM_KEY_MINUS, ATOM_MOD_SHIFT, "underscore", true));
	assert(capture_key(&app, true, ATOM_KEY_LEFTSHIFT, 0, "Shift_L", false));
	assert(capture_key(&app, true, ATOM_KEY_MINUS, 0, "minus", false));
	assert(app.view == MACROS && app.editing);
	assert(strcmp(atom_entry_text_get(app.draft_key), "CODE:20") == 0);
	assert(strcmp(atom_entry_text_get(app.draft_description), "Draft café") == 0);
	assert(strcmp(atom_entry_text_get(app.draft_text), "First line\n日本語") == 0);

	write_fixture(macro_file, "[{\"key\":\"K\",\"description\":\"External\",\"text\":\"external\"}]");
	save_macro(NULL, &app);
	assert(app.editing && strstr(atom_label_text_get(app.draft_error), "changed in another window"));
	assert(strcmp(atom_entry_text_get(app.draft_key), "CODE:20") == 0);
	assert(strcmp(atom_entry_text_get(app.draft_text), "First line\n日本語") == 0);
	cancel_editor(NULL, &app);

	snprintf(app.delete_key, sizeof(app.delete_key), "J");
	delete_confirmed(NULL, true, &app);
	assert(strstr(atom_label_text_get(app.status), "changed in another window"));
	reload(NULL, &app);
	assert(app.nmacros == 1 && strcmp(app.all_macros[0].key, "K") == 0);
	new_macro(NULL, &app);
	assert(atom_entry_text_set(app.draft_key, "J") == 0);
	assert(atom_entry_text_set(app.draft_text, "Saved café\n日本語") == 0);
	save_macro(NULL, &app);
	assert(!app.editing && app.nmacros == 2);
	edit_macro(NULL, &app);
	assert(strcmp(app.original_key, "J") == 0);
	assert(atom_entry_text_set(app.draft_text, " ") == 0);
	save_macro(NULL, &app);
	assert(app.editing && strstr(atom_label_text_get(app.draft_error), "cannot be empty"));
	assert(atom_entry_text_set(app.draft_text, "Renamed café\n日本語") == 0);
	assert(atom_entry_text_set(app.draft_key, "L") == 0);
	start_recording(NULL, &app);
	assert(capture_key(&app, true, ATOM_KEY_ESC, 0, "Escape", true));
	cancel_capture(NULL, &app);
	assert(strcmp(atom_entry_text_get(app.draft_key), "L") == 0);
	save_macro(NULL, &app);
	assert(!app.editing && app.nmacros == 2);
	assert(strcmp(selected_macro(&app)->key, "L") == 0);
	snprintf(app.delete_key, sizeof(app.delete_key), "K");
	delete_confirmed(NULL, false, &app);
	assert(app.nmacros == 2);
	delete_confirmed(NULL, true, &app);
	assert(app.nmacros == 1 && strcmp(app.all_macros[0].key, "L") == 0);

	/* ---- KB11: Actions file mode workflow ---- */
	const char *actions_file = getenv("TAMLINUX_ACTIONS_FILE_TEST");
	assert(actions_file && *actions_file);
	write_fixture(actions_file,
		"version 1\n"
		"# User comment preserved on save\n"
		"action signature\n"
		"  title Signature\n"
		"  context editor\n"
		"  chord Meta+Alt+m\n"
		"  sequence m s\n"
		"  token :sig\n"
		"  text Best wishes, Sam\n"
		"end\n"
		"\n"
		"action deploy-cmd\n"
		"  title Deploy script\n"
		"  context desktop\n"
		"  command /usr/bin/true\n"
		"  disabled\n"
		"end\n");
	assert(setenv("TAMLINUX_ACTIONS_FILE", actions_file, 1) == 0);
	assert(setenv("TAMLINUX_ACTIONS_SYS_DIR", "", 1) == 0);
	assert(setenv("TAMLINUX_ACTIONS_LOCAL_DIR", "", 1) == 0);
	reload(NULL, &app);
	assert(app.actions.active && app.actions.count == 2);

	/* Search by trigger (:sig), ID (signature), and kind (command) */
	assert(atom_entry_text_set(app.macros.search, ":sig") == 0);
	filter_macros(NULL, &app);
	assert(app.nfiltered_actions == 1 && strcmp(app.filtered_actions[0].id, "signature") == 0);

	assert(atom_entry_text_set(app.macros.search, "deploy-cmd") == 0);
	filter_macros(NULL, &app);
	assert(app.nfiltered_actions == 1 && app.filtered_actions[0].kind == TAM_ACTION_COMMAND);

	assert(atom_entry_text_set(app.macros.search, "") == 0);
	filter_macros(NULL, &app);
	assert(app.nfiltered_actions == 2);

	/* Edit signature once -> updates text for all routes (chord, sequence, token) */
	atom_list_selected_set(app.macros.list, 0);
	edit_macro(NULL, &app);
	assert(app.editing && strcmp(app.original_id, "signature") == 0);
	assert(atom_entry_text_set(app.draft_text, "Warm regards, Sam") == 0);
	save_macro(NULL, &app);
	assert(!app.editing);
	assert(strcmp(app.actions.items[0].text, "Warm regards, Sam") == 0);
	assert(app.actions.items[0].ntriggers == 3);

	/* Adding a taken chord names both owners and requires explicit replacement */
	new_macro(NULL, &app);
	assert(atom_entry_text_set(app.draft_description, "Greeting") == 0);
	assert(atom_entry_text_set(app.draft_key, "Meta+Alt+m") == 0);
	assert(atom_entry_text_set(app.draft_text, "Hello there") == 0);
	save_macro(NULL, &app);
	assert(app.editing && app.pending_replace);
	assert(strstr(atom_label_text_get(app.draft_error), "Signature") != NULL);
	replace_action(NULL, &app);
	assert(!app.editing && app.actions.count == 3);

	/* The ID comes from the name and never lands on an existing action. */
	static const struct { const char *name, *id; } made[] = {
		{ "May I close?", "may-i-close" },
		{ "May I close?", "may-i-close-2" },
		{ "May I close?", "may-i-close-3" },
		{ "日本語", "custom-action" },
		{ "???", "custom-action-2" },
	};
	for (size_t i = 0; i < COUNT(made); i++) {
		size_t before = app.actions.count;
		new_macro(NULL, &app);
		assert(!app.more_open);
		assert(atom_entry_text_set(app.draft_description, made[i].name) == 0);
		assert(atom_entry_text_set(app.draft_text, "Body") == 0);
		save_macro(NULL, &app);
		assert(!app.editing && app.actions.count == before + 1);
		assert(strcmp(selected_action(&app)->id, made[i].id) == 0);
		assert(strcmp(selected_action(&app)->title, made[i].name) == 0);
	}

	/* A blank name is refused; renaming keeps the ID. */
	new_macro(NULL, &app);
	assert(atom_entry_text_set(app.draft_text, "Body") == 0);
	save_macro(NULL, &app);
	assert(app.editing && strstr(atom_label_text_get(app.draft_error), "name"));
	toggle_more(NULL, &app);
	assert(app.more_open);
	cancel_editor(NULL, &app);
	size_t total = app.actions.count;
	edit_macro(NULL, &app);
	char kept[TAM_ACTIONS_MAX_ID + 1];
	snprintf(kept, sizeof(kept), "%s", app.original_id);
	assert(atom_entry_text_set(app.draft_description, "Renamed") == 0);
	save_macro(NULL, &app);
	assert(!app.editing && app.actions.count == total);
	assert(strcmp(selected_action(&app)->id, kept) == 0);
	assert(strcmp(selected_action(&app)->title, "Renamed") == 0);

	/* Sequence and token open by themselves when the action has them. */
	assert(atom_entry_text_set(app.macros.search, ":sig") == 0);
	filter_macros(NULL, &app);
	edit_macro(NULL, &app);
	assert(app.editing && app.more_open);
	cancel_editor(NULL, &app);
	assert(atom_entry_text_set(app.macros.search, "") == 0);
	filter_macros(NULL, &app);

	/* Stale edit refuses and preserves both external file and user draft */
	edit_macro(NULL, &app);
	assert(app.editing);
	assert(atom_entry_text_set(app.draft_text, "Unsaved draft text") == 0);
	write_fixture(actions_file,
		"version 1\n"
		"action external\n"
		"  title External\n"
		"  context editor\n"
		"  chord Meta+Alt+x\n"
		"  text External body\n"
		"end\n");
	save_macro(NULL, &app);
	assert(app.editing);
	assert(strstr(atom_label_text_get(app.draft_error), "changed in another window") != NULL);
	assert(strcmp(atom_entry_text_get(app.draft_text), "Unsaved draft text") == 0);
	cancel_editor(NULL, &app);
	reload(NULL, &app);
	assert(app.actions.count == 1 && strcmp(app.actions.items[0].id, "external") == 0);

	/* ---- KB25: change keys, refusals, capture and undo ---- */
	write_fixture(actions_file,
		"version 1\n"
		"action tool\n"
		"  context desktop\n"
		"  # why\n"
		"  chord Meta+t\n"
		"  command /usr/bin/true\n"
		"end\n");
	reload(NULL, &app);
	atom_list_selected_set(app.macros.list, 0);
	macro_details(NULL, &app);
	open_chord_editor(&app, selected_action(&app), 0);
	assert(app.editing && strcmp(atom_entry_text_get(app.draft_key), "Meta+t") == 0);
	record_chord(NULL, &app);
	assert(capture_key(&app, true, ATOM_KEY_MINUS, ATOM_MOD_CTRL, "minus", true));
	assert(capture_key(&app, true, ATOM_KEY_MINUS, 0, "minus", false));
	assert(app.view == MACROS && !app.full_chord);
	assert(strcmp(atom_entry_text_get(app.draft_key), "Ctrl+minus") == 0);
	save_chord(&app, false);
	assert(app.editing && strstr(atom_label_text_get(app.draft_error),
		"Ctrl and Alt belong to applications"));
	assert(atom_entry_text_set(app.draft_key, "Meta+y") == 0);
	save_chord(&app, false);
	assert(!app.editing && app.undo.before);
	assert(strcmp(app.actions.items[0].triggers[0].spec, "Meta+y") == 0);
	assert(browse_keys(app.win, ATOM_KEY_Z, ATOM_MOD_CTRL, "z", true, &app));
	assert(!app.undo.before);
	assert(strcmp(app.actions.items[0].triggers[0].spec, "Meta+t") == 0);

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
	puts("test_atom_workflows: all checks passed");
}
