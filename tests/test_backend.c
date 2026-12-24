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

int main(void) {
	test_resolve_command_path();
	test_fixture_load();
	test_copy_clipboard_returns_promptly();
	test_actions_backend();
	printf("test_backend: all checks passed\n");
	return 0;
}
