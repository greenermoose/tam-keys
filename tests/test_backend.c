/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Unit tests for src/backend.c: command path resolution via tam_which() and
 * fixture-backed row loading.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tam.h>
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

int main(void) {
	test_resolve_command_path();
	test_fixture_load();
	printf("test_backend: all checks passed\n");
	return 0;
}
