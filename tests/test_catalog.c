/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Unit tests for src/catalog.c: built-in 221-entry metadata catalog, custom
 * JSON catalog parsing, precedence, and honest fallback when chord or command
 * differs.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_builtin_and_custom_catalog(void) {
	assert(tk_builtin_catalog_count > 100);

	/* Builtin entry for Meta + K -> tam-menu-keybindings */
	const tk_catalog_entry_t *b = tk_find_builtin_metadata(
		64, "K", "exec", "tam-menu-keybindings");
	assert(b != NULL);
	assert(b->action && b->action[0] != '\0');
	assert(b->why && b->why[0] != '\0');
	assert(b->mnemonic && b->mnemonic[0] != '\0');

	/* Different command must not match */
	assert(tk_find_builtin_metadata(64, "K", "exec", "custom-cmd") == NULL);
	/* Different key must not match */
	assert(tk_find_builtin_metadata(64, "L", "exec", "tam-menu-keybindings") == NULL);

	/* Custom catalog parsing & precedence */
	const char *custom_json =
		"[\n"
		"  {\n"
		"    \"mask\": 64,\n"
		"    \"key\": \"K\",\n"
		"    \"dispatcher\": \"exec\",\n"
		"    \"arg\": \"tam-menu-keybindings\",\n"
		"    \"action\": \"Custom action\",\n"
		"    \"why\": \"Custom why\",\n"
		"    \"mnemonic\": \"Custom mnemonic\"\n"
		"  }\n"
		"]\n";
	tk_custom_catalog_entry_t *custom = NULL;
	size_t ncustom = tk_parse_custom_catalog(custom_json, &custom);
	assert(ncustom == 1);

	const char *pane_line =
		"bind\tmods=Meta\tkey=K\tlocked=0\taction=spawn tam-menu-keybindings\tdesc=Keybindings\n";
	tk_row_t *rows = NULL;
	size_t nrows = tk_explorer_records(pane_line, "", false, custom, ncustom, &rows);
	assert(nrows == 1);
	assert(strcmp(rows[0].explanation, "Custom action") == 0);
	assert(strcmp(rows[0].rationale, "Custom why") == 0);
	assert(strcmp(rows[0].mnemonic, "Custom mnemonic") == 0);
	free(rows);
	free(custom);

	/* Broken JSON is safely ignored */
	assert(tk_parse_custom_catalog("{broken", &custom) == 0);
	assert(tk_parse_custom_catalog("{}", &custom) == 0);
}

int main(void) {
	test_builtin_and_custom_catalog();
	printf("test_catalog: all checks passed\n");
	return 0;
}
