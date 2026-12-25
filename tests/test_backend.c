/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Unit tests for src/backend.c: command path resolution via tam_which(),
 * fixture-backed row loading, and clipboard copying through a wl-copy that
 * forks a long-lived server child (as the real one does).
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <tam.h>
#include <time.h>
#include <unistd.h>

static void test_resolve_command_path(void) {
	char *p = tk_backend_resolve_command_path("exec", "sh -c 'echo hi'");
	assert(p != NULL);
	assert(p[0] == '/');
	free(p);

	p = tk_backend_resolve_command_path("exec", "nonexistent-command-xyz-123");
	assert(p == NULL);

	p = tk_backend_resolve_command_path("tag", "view 1");
	assert(p == NULL);
}

static void test_fixture_load(void) {
	char tmp[] = "/tmp/tam-keys-test-binds-XXXXXX";
	int fd = mkstemp(tmp);
	assert(fd >= 0);
	const char *sample =
		"bind\tmods=Meta\tkey=k\tlocked=0\taction=spawn tam-menu-keybindings\tdesc=Keybindings\n";
	assert(tam_write_all(fd, sample, strlen(sample)) == 0);
	close(fd);

	setenv("TAM_KEYS_BINDS_FILE", tmp, 1);
	tk_row_t *rows = NULL;
	size_t nrows = 0;
	bool avail = tk_backend_load_rows(false, &rows, &nrows);
	unsetenv("TAM_KEYS_BINDS_FILE");
	unlink(tmp);

	assert(avail);
	assert(nrows == 1);
	assert(strcmp(rows[0].does, "Keybindings") == 0);
	assert(strcmp(rows[0].combo, "Meta + K") == 0 ||
	       strcmp(rows[0].combo, "Meta + k") == 0);
	/* Catalog explanation attached automatically */
	assert(rows[0].explanation[0] != '\0');
	free(rows);
}

static double now_s(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void test_copy_clipboard_returns_promptly(void) {
	char dir[] = "/tmp/tam-keys-test-copy-XXXXXX";
	assert(mkdtemp(dir));
	char script[256], out[256];
	snprintf(script, sizeof(script), "%s/fake-wl-copy", dir);
	snprintf(out, sizeof(out), "%s/copied", dir);

	/* Like wl-copy: read stdin, then leave a child running that still has
	 * the inherited stdout/stderr, and exit. */
	FILE *f = fopen(script, "w");
	assert(f);
	fprintf(f, "#!/bin/sh\ncat > '%s'\n(sleep 5) &\nexit 0\n", out);
	fclose(f);
	assert(chmod(script, 0700) == 0);

	setenv("TAMLINUX_WL_COPY_BIN", script, 1);
	const char *text = "a & $(b) `c` \"d\"\nline2";
	double t0 = now_s();
	bool ok = tk_backend_copy_clipboard(text);
	double took = now_s() - t0;
	unsetenv("TAMLINUX_WL_COPY_BIN");

	assert(ok);
	assert(took < 2.0); /* the old code waited out its 3 s deadline */
	size_t len = 0;
	char *got = tam_fs_read(out, 4096, &len);
	assert(got && strcmp(got, text) == 0);
	free(got);
	unlink(out);
	unlink(script);
	rmdir(dir);
}

static const tk_action_t *find_action(const tk_actions_state_t *st,
                                     const char *id) {
	for (size_t i = 0; i < st->count; i++) {
		if (strcmp(st->items[i].id, id) == 0)
			return &st->items[i];
	}
	abort();
}

/* KB25: change chords, keep everything else, and undo. */
static void test_chord_changes(void) {
	char dir[] = "/tmp/tam-keys-test-chords-XXXXXX";
	assert(mkdtemp(dir));
	char path[256], sys[256], drop[300];
	snprintf(path, sizeof(path), "%s/actions", dir);
	snprintf(sys, sizeof(sys), "%s/sys", dir);
	snprintf(drop, sizeof(drop), "%s/10-desktop.actions", sys);
	assert(mkdir(sys, 0700) == 0);
	const char *lower =
		"version 1\n"
		"action files\n"
		"  context desktop\n"
		"  chord Meta+f\n"
		"  command /usr/bin/true\n"
		"end\n";
	assert(tam_fs_write_atomic(drop, lower, strlen(lower), 0, 0644) >= 0);
	const char *initial =
		"version 1\n"
		"# top comment\n"
		"action tool\n"
		"  title Tool\n"
		"  context desktop\n"
		"  # why this key\n"
		"  chord Meta+t\n"
		"  command /usr/bin/true \"two words\"\n"
		"  disabled\n"
		"end\n"
		"\n"
		"action sig\n"
		"  context editor\n"
		"  sequence m s\n"
		"  chord Meta+Alt+m\n"
		"  text Hi\n"
		"end\n"
		"\n"
		"bind tam-clif.messages k line-up\n";
	assert(tam_fs_write_atomic(path, initial, strlen(initial), 0, 0644) >= 0);
	setenv("TAMLINUX_ACTIONS_FILE", path, 1);
	setenv("TAMLINUX_ACTIONS_SYS_DIR", sys, 1);
	setenv("TAMLINUX_ACTIONS_LOCAL_DIR", "", 1);
	setenv("TAMLINUX_MACRO_SKIP_RELOAD", "1", 1);

	tk_actions_state_t st = {0};
	tk_undo_t undo = {0};
	char err[TK_MAX_FIELD];
	bool needs = false;
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(!st.load_error[0] && st.count == 4);

#define SET(id, n, chord, replace) tk_backend_set_chord(&st, NULL, 0, id, n, \
	chord, replace, &needs, &undo, err, sizeof(err))

	/* Every refusal names its rule and writes nothing. */
	static const struct { const char *id, *chord, *rule; size_t n; } no[] = {
		{ "tool", "Meta+Ctrl+Shift+t", "Three-key limit", 0 },
		{ "tool", "Ctrl+t", "Ctrl and Alt belong to applications", 0 },
		{ "tool", "Meta+Alt+F2", NULL, 0 },
		{ "sig", "Meta+m", "Meta belongs to the desktop", 1 },
		{ "sig", "Alt+Left", "Linux console", 1 },
		{ "sig", "Alt+[", "escape code", 1 },
		{ "sig", "Ctrl+i", "Backspace, Tab", 1 },
		{ "sig", "m", "need their modifiers", 1 },
	};
	for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); i++) {
		if (!no[i].rule)
			continue;
		assert(!SET(no[i].id, no[i].n, no[i].chord, false));
		assert(strstr(err, no[i].rule));
	}
	assert(!SET("tam-clif.messages.line-up", 0, "j", false));
	assert(strstr(err, "`bind`"));
	char *disk = tam_fs_read(path, 65536, NULL);
	assert(disk && strcmp(disk, initial) == 0);
	free(disk);

	/* A command keeps its arguments, disabled flag and comment. */
	if (!SET("tool", 0, "Meta+y", false))
		fprintf(stderr, "%s\n", err);
	assert(!err[0]);
	disk = tam_fs_read(path, 65536, NULL);
	assert(strstr(disk, "  # why this key\n  chord Meta+y\n"));
	assert(strstr(disk, "  command /usr/bin/true \"two words\"\n  disabled\n"));
	assert(strstr(disk, "# top comment\n"));
	assert(strstr(disk, "bind tam-clif.messages k line-up\n"));
	free(disk);

	/* Undo restores the bytes; a second undo refuses. */
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(tk_backend_undo_action(&st, &undo, err, sizeof(err)));
	disk = tam_fs_read(path, 65536, NULL);
	assert(disk && strcmp(disk, initial) == 0);
	free(disk);
	assert(!tk_backend_undo_action(&st, &undo, err, sizeof(err)));
	assert(strstr(err, "changed since"));

	/* A stale state refuses. */
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(SET("tool", 0, "Meta+y", false));
	assert(!SET("tool", 0, "Meta+u", false));
	assert(strstr(err, "changed in another window"));

	/* Taking a command's chord keeps the command; order stays. */
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(!SET("files", 0, "Meta+y", false));
	assert(needs && strstr(err, "files") && strstr(err, "tool"));
	assert(SET("files", 0, "Meta+y", true));
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(!st.load_error[0]);
	const tk_action_t *tool = find_action(&st, "tool");
	assert(tool->ntriggers == 0 && tool->argc == 2 && tool->disabled);

	/* An override of a lower layer can be changed twice. */
	assert(SET("files", 0, "Meta+e", false));
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(!st.load_error[0]);
	disk = tam_fs_read(path, 65536, NULL);
	assert(strstr(disk, "action files replace\n"));
	free(disk);

	/* The other triggers keep their order. */
	assert(SET("sig", 1, "Meta+Alt+n", false));
	disk = tam_fs_read(path, 65536, NULL);
	assert(strstr(disk, "  sequence m s\n  chord Meta+Alt+n\n"));
	free(disk);
#undef SET

	tk_undo_free(&undo);
	tk_actions_state_free(&st);
	unsetenv("TAMLINUX_ACTIONS_FILE");
	unsetenv("TAMLINUX_ACTIONS_SYS_DIR");
	unsetenv("TAMLINUX_ACTIONS_LOCAL_DIR");
	unsetenv("TAMLINUX_MACRO_SKIP_RELOAD");
	unlink(path);
	unlink(drop);
	rmdir(sys);
	rmdir(dir);
}

static void test_actions_backend(void) {
	char dir[] = "/tmp/tam-keys-test-actions-XXXXXX";
	assert(mkdtemp(dir));
	char actions_path[256], ipc_path[256];
	snprintf(actions_path, sizeof(actions_path), "%s/actions", dir);
	snprintf(ipc_path, sizeof(ipc_path), "%s/actions.ipc", dir);

	const char *initial =
		"version 1\n"
		"# Keep this user comment intact\n"
		"action signature\n"
		"  title Signature\n"
		"  context editor\n"
		"  chord Meta+Alt+m\n"
		"  sequence m s\n"
		"  token :sig\n"
		"  text Best wishes, Sam\n"
		"end\n"
		"\n"
		"action run-tool\n"
		"  title Run tool\n"
		"  context desktop\n"
		"  command /usr/bin/true --flag\n"
		"  disabled\n"
		"end\n";
	assert(tam_fs_write_atomic(actions_path, initial, strlen(initial), 0, 0644) >= 0);

	const char *ipc_fixture =
		"actions\tsha256=deadbeef\tcount=2\tconflicts=1\n"
		"conflict\tid=signature\tchord=Meta+Alt+m\tfile=actions\tline=6\tlua_desc=Legacy Lua Macro\n";
	assert(tam_fs_write_atomic(ipc_path, ipc_fixture, strlen(ipc_fixture), 0, 0644) >= 0);

	setenv("TAMLINUX_ACTIONS_FILE", actions_path, 1);
	setenv("TAMLINUX_ACTIONS_SYS_DIR", "", 1);
	setenv("TAMLINUX_ACTIONS_LOCAL_DIR", "", 1);
	setenv("TAM_KEYS_ACTIONS_IPC_FILE", ipc_path, 1);
	setenv("TAMLINUX_MACRO_SKIP_RELOAD", "1", 1);

	tk_actions_state_t st = {0};
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(st.active);
	assert(st.count == 2);
	assert(strcmp(st.items[0].id, "signature") == 0);
	assert(st.items[0].ntriggers == 3);
	assert(strstr(st.items[0].all_triggers, ":sig") != NULL);
	assert(strstr(st.items[0].conflict, "Legacy Lua Macro") != NULL);
	assert(strstr(st.items[0].unavailable_reason, "older actions file") != NULL);
	assert(st.items[1].kind == TAM_ACTION_COMMAND);
	assert(st.items[1].disabled);
	assert(strcmp(st.items[1].command_display, "/usr/bin/true --flag") == 0);

	/* 1. Edit signature once -> changes for every route, preserves comment */
	tk_action_edit_t edit = {0};
	snprintf(edit.id, sizeof(edit.id), "signature");
	snprintf(edit.title, sizeof(edit.title), "Signature");
	snprintf(edit.context, sizeof(edit.context), "editor");
	snprintf(edit.chord, sizeof(edit.chord), "Meta+Alt+m");
	snprintf(edit.sequence, sizeof(edit.sequence), "m s");
	snprintf(edit.token, sizeof(edit.token), ":sig");
	edit.kind = TAM_ACTION_TEXT;
	edit.text = "Warm regards, Sam";

	char err[TK_MAX_FIELD];
	bool needs_replace = false;
	assert(tk_backend_save_action(&st, NULL, 0, &edit, false, &needs_replace,
	                              err, sizeof(err)));
	assert(!needs_replace);

	char *disk = tam_fs_read(actions_path, 65536, NULL);
	assert(disk && strstr(disk, "# Keep this user comment intact") != NULL);
	assert(strstr(disk, "Warm regards, Sam") != NULL);
	free(disk);

	/* Reload and verify every route still belongs to updated signature */
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(strcmp(st.items[0].text, "Warm regards, Sam") == 0);
	assert(st.items[0].ntriggers == 3);

	/* 2. Adding a taken chord refuses and names both owners */
	tk_action_edit_t clash = {0};
	snprintf(clash.id, sizeof(clash.id), "greeting");
	snprintf(clash.title, sizeof(clash.title), "Greeting");
	snprintf(clash.context, sizeof(clash.context), "editor");
	snprintf(clash.chord, sizeof(clash.chord), "Meta+Alt+m");
	clash.kind = TAM_ACTION_TEXT;
	clash.text = "Hello!";

	assert(!tk_backend_save_action(&st, NULL, 0, &clash, false, &needs_replace,
	                               err, sizeof(err)));
	assert(needs_replace);
	assert(strstr(err, "greeting") != NULL);
	assert(strstr(err, "signature") != NULL);

	/* Explicit replacement succeeds and takes over the chord cleanly */
	assert(tk_backend_save_action(&st, NULL, 0, &clash, true, &needs_replace,
	                              err, sizeof(err)));
	assert(tk_backend_load_actions(NULL, 0, &st));
	assert(st.count == 3);

	/* 3. Stale save loses nothing */
	const char *external =
		"version 1\n"
		"action external-only\n"
		"  title External\n"
		"  context editor\n"
		"  chord Meta+Alt+x\n"
		"  text External change\n"
		"end\n";
	assert(tam_fs_write_atomic(actions_path, external, strlen(external), 0, 0644) >= 0);
	assert(!tk_backend_save_action(&st, NULL, 0, &edit, false, &needs_replace,
	                               err, sizeof(err)));
	assert(strstr(err, "changed in another window") != NULL);
	disk = tam_fs_read(actions_path, 65536, NULL);
	assert(disk && strcmp(disk, external) == 0);
	free(disk);

	tk_actions_state_free(&st);
	unsetenv("TAMLINUX_ACTIONS_FILE");
	unsetenv("TAMLINUX_ACTIONS_SYS_DIR");
	unsetenv("TAMLINUX_ACTIONS_LOCAL_DIR");
	unsetenv("TAM_KEYS_ACTIONS_IPC_FILE");
	unsetenv("TAMLINUX_MACRO_SKIP_RELOAD");
	unlink(actions_path);
	unlink(ipc_path);
	rmdir(dir);
}

/* tam-pane lists an action's own chord as "action=action:<id>". That is not
 * a conflict; another binding on the chord is. */
static void test_own_binding_is_no_conflict(void) {
	char dir[] = "/tmp/tam-keys-test-own-XXXXXX";
	assert(mkdtemp(dir));
	char actions_path[256], binds_path[256], ipc_path[256];
	snprintf(actions_path, sizeof(actions_path), "%s/actions", dir);
	snprintf(binds_path, sizeof(binds_path), "%s/binds", dir);
	snprintf(ipc_path, sizeof(ipc_path), "%s/actions.ipc", dir);

	const char *actions =
		"version 1\n"
		"action macro.q\n"
		"  title Any questions?\n"
		"  context editor\n"
		"  chord Meta+Alt+q\n"
		"  text Ask away.\n"
		"end\n"
		"action macro.r\n"
		"  title Release\n"
		"  context editor\n"
		"  chord Meta+Alt+r\n"
		"  text Release it.\n"
		"end\n";
	const char *binds =
		"bind\tmods=Meta+Alt\tkey=q\tlocked=0\taction=action:macro.q\tdesc=Any questions?\n"
		"bind\tmods=Meta+Alt\tkey=r\tlocked=0\taction=spawn reload\tdesc=Reload\n";
	const char *ipc = "actions\tsha256=\tcount=2\tconflicts=0\n";
	assert(tam_fs_write_atomic(actions_path, actions, strlen(actions), 0, 0644) >= 0);
	assert(tam_fs_write_atomic(binds_path, binds, strlen(binds), 0, 0644) >= 0);
	assert(tam_fs_write_atomic(ipc_path, ipc, strlen(ipc), 0, 0644) >= 0);

	setenv("TAMLINUX_ACTIONS_FILE", actions_path, 1);
	setenv("TAMLINUX_ACTIONS_SYS_DIR", "", 1);
	setenv("TAMLINUX_ACTIONS_LOCAL_DIR", "", 1);
	setenv("TAM_KEYS_ACTIONS_IPC_FILE", ipc_path, 1);
	setenv("TAM_KEYS_BINDS_FILE", binds_path, 1);
	setenv("TAMLINUX_MACRO_SKIP_RELOAD", "1", 1);

	tk_row_t *rows = NULL;
	size_t nrows = 0;
	assert(tk_backend_load_rows(false, &rows, &nrows));
	assert(nrows == 2);
	tk_actions_state_t st = {0};
	assert(tk_backend_load_actions(rows, nrows, &st));
	assert(st.count == 2);

	assert(st.items[0].conflict[0] == '\0');
	assert(strstr(st.items[0].unavailable_reason, "Conflict") == NULL);

	/* The panel shows the conflict on its own line, so the reasons under it
	 * do not repeat it. */
	assert(strstr(st.items[1].conflict, "Reload") != NULL);
	assert(strstr(st.items[1].unavailable_reason, "Conflict") == NULL);

	/* The shortcut list knows which row is the action's. */
	tk_enrich_rows_with_actions(rows, nrows, &st);
	size_t own = 0;
	for (size_t i = 0; i < nrows; i++) {
		if (!rows[i].is_action)
			continue;
		own++;
		assert(strcmp(rows[i].action_id, "macro.q") == 0);
	}
	assert(own == 1);

	/* Adding a sequence keeps the chord and asks for no replacement. */
	tk_action_edit_t edit = {0};
	snprintf(edit.id, sizeof(edit.id), "macro.q");
	snprintf(edit.title, sizeof(edit.title), "Any questions?");
	snprintf(edit.context, sizeof(edit.context), "editor");
	snprintf(edit.chord, sizeof(edit.chord), "Meta+Alt+q");
	snprintf(edit.sequence, sizeof(edit.sequence), "a q");
	edit.kind = TAM_ACTION_TEXT;
	edit.text = "Ask away.";
	char err[TK_MAX_FIELD] = "";
	bool needs_replace = false;
	assert(tk_backend_save_action(&st, rows, nrows, &edit, false,
	                              &needs_replace, err, sizeof(err)));
	assert(!needs_replace);

	/* A chord another binding owns is still refused. */
	assert(tk_backend_load_actions(rows, nrows, &st));
	snprintf(edit.id, sizeof(edit.id), "macro.new");
	snprintf(edit.title, sizeof(edit.title), "New");
	snprintf(edit.chord, sizeof(edit.chord), "Meta+Alt+r");
	edit.sequence[0] = '\0';
	assert(!tk_backend_save_action(&st, rows, nrows, &edit, false,
	                               &needs_replace, err, sizeof(err)));
	assert(needs_replace);

	free(rows);
	tk_actions_state_free(&st);
	unsetenv("TAMLINUX_ACTIONS_FILE");
	unsetenv("TAMLINUX_ACTIONS_SYS_DIR");
	unsetenv("TAMLINUX_ACTIONS_LOCAL_DIR");
	unsetenv("TAM_KEYS_ACTIONS_IPC_FILE");
	unsetenv("TAM_KEYS_BINDS_FILE");
	unsetenv("TAMLINUX_MACRO_SKIP_RELOAD");
	unlink(actions_path);
	unlink(binds_path);
	unlink(ipc_path);
	rmdir(dir);
}

int main(void) {
	test_resolve_command_path();
	test_fixture_load();
	test_copy_clipboard_returns_promptly();
	test_actions_backend();
	test_own_binding_is_no_conflict();
	test_chord_changes();
	printf("test_backend: all checks passed\n");
	return 0;
}
