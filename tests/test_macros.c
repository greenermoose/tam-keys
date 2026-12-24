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

static void test_actions_model(void) {
	tk_action_t items[2];
	memset(items, 0, sizeof(items));

	snprintf(items[0].id, sizeof(items[0].id), "signature");
	snprintf(items[0].title, sizeof(items[0].title), "Signature");
	snprintf(items[0].context, sizeof(items[0].context), "editor");
	items[0].kind = TAM_ACTION_TEXT;
	snprintf(items[0].primary_trigger, sizeof(items[0].primary_trigger), "Meta+Alt+m");
	snprintf(items[0].all_triggers, sizeof(items[0].all_triggers), "Meta+Alt+m, z q, :sig");
	items[0].text = strdup("Best wishes, Sam");
	tk_action_build_unavailable(&items[0], "aaa", "bbb");
	assert(strstr(items[0].unavailable_reason, "older actions file") != NULL);
	assert(strstr(items[0].unavailable_reason, "non-sensitive") != NULL);

	snprintf(items[1].id, sizeof(items[1].id), "run-backup");
	snprintf(items[1].title, sizeof(items[1].title), "Run Backup");
	snprintf(items[1].context, sizeof(items[1].context), "desktop");
	items[1].kind = TAM_ACTION_COMMAND;
	items[1].disabled = true;
	snprintf(items[1].primary_trigger, sizeof(items[1].primary_trigger), "Search only");
	snprintf(items[1].command_display, sizeof(items[1].command_display), "backup --now");
	tk_action_build_unavailable(&items[1], "aaa", "aaa");
	assert(strstr(items[1].unavailable_reason, "Disabled") != NULL);

	/* Search by title, ID, trigger, and kind */
	tk_action_t *filt = NULL;
	size_t nf = tk_filter_actions(items, 2, "signature", &filt);
	assert(nf == 1 && strcmp(filt[0].id, "signature") == 0);
	tk_actions_list_free(filt, nf);

	nf = tk_filter_actions(items, 2, ":sig", &filt);
	assert(nf == 1 && strcmp(filt[0].id, "signature") == 0);
	tk_actions_list_free(filt, nf);

	nf = tk_filter_actions(items, 2, "z q", &filt);
	assert(nf == 1 && strcmp(filt[0].id, "signature") == 0);
	tk_actions_list_free(filt, nf);

	nf = tk_filter_actions(items, 2, "Meta+Alt+m", &filt);
	assert(nf == 1 && strcmp(filt[0].id, "signature") == 0);
	tk_actions_list_free(filt, nf);

	nf = tk_filter_actions(items, 2, "command", &filt);
	assert(nf == 1 && strcmp(filt[0].id, "run-backup") == 0);
	tk_actions_list_free(filt, nf);

	free(items[0].text);
}

int main(void) {
	test_macro_model();
	test_actions_model();
	printf("test_macros: all checks passed\n");
	return 0;
}
