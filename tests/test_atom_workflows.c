/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Exercise the Ta callbacks offscreen with isolated bindings and macro files. */
#include <assert.h>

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
	struct app app = { .win = atom_win_offscreen(1040, 720, 150) };
	assert(app.win);
	build_window(&app);
	reload(NULL, &app);
	show_view(&app, SHORTCUTS);
	check_browser_height(app.win, &app.shortcuts);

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

	atom_shutdown();
	free(app.rows);
	free(app.filtered);
	free(app.expected_macros);
	tk_macros_free(app.all_macros, app.nmacros);
	tk_macros_free(app.filtered_macros, app.nfiltered_macros);
	puts("test_atom_workflows: all checks passed");
}
