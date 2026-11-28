/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Unit tests for src/macros.c: key identity normalization, validation,
 * conflict checks against Meta+Alt bindings, JSON parsing/formatting, and
 * search filtering.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_macro_model(void) {
	char k[TK_MAX_KEY];
	tk_macro_key_identity("/", k, sizeof(k));
	assert(strcmp(k, "SLASH") == 0);
	tk_macro_key_identity("PageUp", k, sizeof(k));
	assert(strcmp(k, "PRIOR") == 0);
	tk_macro_key_identity("m", k, sizeof(k));
	assert(strcmp(k, "M") == 0);

	char chord[TK_MAX_KEY];
	tk_macro_chord("m", chord, sizeof(chord));
	assert(strcmp(chord, "Meta + Alt + M") == 0);

	char err[256];
	assert(tk_validate_macro("m", "Hello", err, sizeof(err)));
	assert(tk_validate_macro("F12", "System glance", err, sizeof(err)));
	assert(!tk_validate_macro("", "Hello", err, sizeof(err)));
	assert(!tk_validate_macro("M", "   ", err, sizeof(err)));
	assert(!tk_validate_macro("INVALID KEYNAME", "Text", err, sizeof(err)));

	/* Conflict detection on modmask 72 (Meta + Alt) */
	tk_row_t row;
	memset(&row, 0, sizeof(row));
	row.modmask = 72u;
	snprintf(row.key, sizeof(row.key), "slash");
	snprintf(row.does, sizeof(row.does), "Monitor scaling down");

	char conflict[256];
	assert(tk_macro_conflict(&row, 1, "/", conflict, sizeof(conflict)));
	assert(strcmp(conflict, "Monitor scaling down") == 0);

	snprintf(row.does, sizeof(row.does), "Macro: Exit");
	assert(!tk_macro_conflict(&row, 1, "/", conflict, sizeof(conflict)));

	/* Parse, format, and filter macros */
	const char *raw =
		"[\n"
		"  {\"key\": \"m\", \"description\": \"Greeting\", \"text\": \"Hello world!\"},\n"
		"  {\"key\": \"RETURN\", \"description\": \"\", \"text\": \"Newline insert\"},\n"
		"  {\"key\": \"\", \"description\": \"Invalid\", \"text\": \"no key\"},\n"
		"  {\"key\": \"X\", \"description\": \"Empty\", \"text\": \"\"}\n"
		"]\n";
	tk_macro_t *macros = NULL;
	size_t n = tk_parse_macros(raw, &macros);
	assert(n == 2);
	assert(strcmp(macros[0].key, "M") == 0);
	assert(strcmp(macros[0].description, "Greeting") == 0);
	assert(strcmp(macros[0].text, "Hello world!") == 0);
	assert(strcmp(macros[1].key, "RETURN") == 0);

	char *formatted = tk_format_macros_json(macros, n);
	assert(formatted != NULL);
	tk_macro_t *roundtrip = NULL;
	size_t nrt = tk_parse_macros(formatted, &roundtrip);
	assert(nrt == 2);
	assert(strcmp(roundtrip[0].key, "M") == 0);
	assert(strcmp(roundtrip[0].text, "Hello world!") == 0);
	tk_macros_free(roundtrip, nrt);
	free(formatted);

	tk_macro_t *filt = NULL;
	size_t nf = tk_filter_macros(macros, n, "hello", &filt);
	assert(nf == 1);
	assert(strcmp(filt[0].key, "M") == 0);
	tk_macros_free(filt, nf);

	tk_macros_free(macros, n);
}

int main(void) {
	test_macro_model();
	printf("test_macros: all checks passed\n");
	return 0;
}
