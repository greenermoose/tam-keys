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

int main(void) {
	test_resolve_command_path();
	test_fixture_load();
	test_copy_clipboard_returns_promptly();
	printf("test_backend: all checks passed\n");
	return 0;
}
