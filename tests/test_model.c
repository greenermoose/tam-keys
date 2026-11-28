/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Unit tests for src/model.c, covering all cases in Tamlinux's
 * test_keybindings.py (Hyprland & tam-pane parsing, modifier masks, keycode
 * and mouse renames, natural sort, filtering, availability table, and
 * physical keycode capture matching).
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *HYPRLAND_BINDS =
	"bindd\n"
	"\tmodmask: 65\n"
	"\tsubmap: \n"
	"\tkey: SUPER + SHIFT + code:20\n"
	"\tkeycode: 0\n"
	"\tcatchall: false\n"
	"\tdescription: Zoom out\n"
	"\tdispatcher: __lua\n"
	"\targ: 7\n"
	"\n"
	"bind\n"
	"\tmodmask: 64\n"
	"\tsubmap: \n"
	"\tkey: \n"
	"\tkeycode: 36\n"
	"\tcatchall: false\n"
	"\tdescription: \n"
	"\tdispatcher: exec\n"
	"\targ: uwsm app -- foot\n";

static const char *COMMAND_TABLE =
	"65\tZoom out\tcode:20\tlua\thl.dsp.zoom({ by = -1 })\n"
	"64\tTerminal\tRETURN\texec\tfoot\n"
	"\t\tx\n";

static const char *PANE_BINDS =
	"bind\tmods=Meta\tkey=Return\tlocked=0\taction=spawn /usr/bin/tamlinux/tam-launch-terminal --tam-last\tdesc=Terminal\n"
	"bind\tmods=Meta+Shift\tkey=code:10\tlocked=0\taction=tag move 1\tdesc=Move window to tag 1\n"
	"bind\tmods=Meta\tkey=k\tlocked=0\taction=spawn tam-keys\tdesc=Keybindings\n";

static void test_modifiers_and_labels(void) {
	static const uint32_t masks[] = {
		0, 1, 4, 5, 8, 9, 12, 13, 64, 65, 68, 69, 72, 73, 76, 77
	};
	static const char *expected[] = {
		"", "SHIFT", "CTRL", "SHIFT CTRL", "ALT", "SHIFT ALT", "CTRL ALT",
		"SHIFT CTRL ALT", "Meta", "Meta Shift", "Meta Ctrl", "Meta Shift Ctrl",
		"Meta Alt", "Meta Shift Alt", "Meta Ctrl Alt", "Meta Shift Ctrl Alt"
	};
	char buf[64];
	for (size_t i = 0; i < sizeof(masks) / sizeof(masks[0]); i++) {
		assert(strcmp(tk_mods_text(masks[i], buf, sizeof(buf)), expected[i]) == 0);
	}
	assert(strcmp(tk_mods_text(66, buf, sizeof(buf)), "66") == 0);

	assert(tk_modmask_from_names("Meta+Shift") == 65u);
	assert(tk_modmask_from_names("Meta+Ctrl+Alt") == 76u);
	assert(tk_modmask_from_names("none") == 0u);

	assert(strcmp(tk_key_label("comma", buf, sizeof(buf)), "COMMA") == 0);
	assert(strcmp(tk_key_label("code:10", buf, sizeof(buf)), "1") == 0);
	assert(strcmp(tk_key_label("code:20", buf, sizeof(buf)), "MINUS") == 0);
	assert(strcmp(tk_key_label("code:84", buf, sizeof(buf)), "KP_BEGIN") == 0);
	assert(strcmp(tk_key_label("code:200", buf, sizeof(buf)), "code:200") == 0);
	assert(strcmp(tk_key_label("mouse:272", buf, sizeof(buf)), "LEFT MOUSE BUTTON") == 0);
	assert(strcmp(tk_key_label("mouse:273", buf, sizeof(buf)), "RIGHT MOUSE BUTTON") == 0);

	tk_combo_text(65, "code:20", buf, sizeof(buf));
	assert(strcmp(buf, "Meta Shift + MINUS") == 0);

	char chord[TK_MAX_CHORD_PARTS][64];
	size_t n = tk_chord_keys(65, "W", chord);
	assert(n == 3);
	assert(strcmp(chord[0], "Meta") == 0);
	assert(strcmp(chord[1], "Shift") == 0);
	assert(strcmp(chord[2], "W") == 0);
}

static void test_natural_compare(void) {
	assert(tk_natural_compare("a2", "a10") < 0);
	assert(tk_natural_compare("B", "a") > 0);
	assert(tk_natural_compare("x", "x") == 0);
	assert(tk_natural_compare("a", "ab") < 0);
	assert(tk_natural_compare("Switch desktop 2", "Switch desktop 10") < 0);
}

static void test_parse_and_records(void) {
	tk_bind_t *binds = NULL;
	size_t n = tk_parse_binds(HYPRLAND_BINDS, &binds);
	assert(n == 2);
	assert(binds[0].modmask == 65u);
	assert(strcmp(binds[0].key, "code:20") == 0);
	assert(strcmp(binds[1].key, "code:36") == 0);
	free(binds);

	tk_row_t *rows = NULL;
	size_t nrows = tk_explorer_records(HYPRLAND_BINDS, COMMAND_TABLE, true,
	                                   NULL, 0, &rows);
	assert(nrows == 4); /* 2 static + 2 binds */

	char *fmt = tk_format_records(rows, nrows, false);
	assert(fmt != NULL);
	assert(strstr(fmt, "SHIFT ALT + L") != NULL);
	assert(strstr(fmt, "Meta + code:36") != NULL);
	assert(strstr(fmt, "Meta Shift + MINUS") != NULL);
	assert(strstr(fmt, "hl.dsp.zoom({ by = -1 })") != NULL);
	free(fmt);

	/* Filter and sort */
	tk_row_t *filt = NULL;
	size_t nfilt = tk_filter_explorer(rows, nrows, "shift", "All groups",
	                                  "zoom dsp", "name", &filt);
	assert(nfilt == 1);
	assert(strcmp(filt[0].does, "Zoom out") == 0);
	free(filt);

	nfilt = tk_filter_explorer(rows, nrows, "meta", "All groups",
	                           "zoom", "name", &filt);
	assert(nfilt == 0);
	free(filt);

	/* Capture matching by keycode and modmask */
	tk_row_t *cap = NULL;
	size_t ncap = tk_captured_bindings(rows, nrows, 65, "-", 20, &cap);
	assert(ncap == 1);
	assert(strcmp(cap[0].does, "Zoom out") == 0);
	free(cap);

	ncap = tk_captured_bindings(rows, nrows, 64, "-", 20, &cap);
	assert(ncap == 0);
	free(cap);

	free(rows);
}

static void test_pane_binds_and_availability(void) {
	tk_row_t *rows = NULL;
	size_t nrows = tk_explorer_records(PANE_BINDS, "", false, NULL, 0, &rows);
	assert(nrows == 3);

	tk_availability_t avail;
	tk_availability_build(rows, nrows, &avail);
	assert(avail.nrows >= 57);

	bool found_k = false;
	bool found_1 = false;
	for (size_t i = 0; i < avail.nrows; i++) {
		if (strcmp(avail.rows[i].key, "K") == 0) {
			assert(strcmp(avail.rows[i].cells[0], "Keybindings") == 0);
			found_k = true;
		} else if (strcmp(avail.rows[i].key, "1") == 0) {
			assert(strcmp(avail.rows[i].cells[3], "Move window to tag 1") == 0);
			found_1 = true;
		}
	}
	assert(found_k && found_1);
	tk_availability_free(&avail);
	free(rows);
}

int main(void) {
	test_modifiers_and_labels();
	test_natural_compare();
	test_parse_and_records();
	test_pane_binds_and_availability();
	printf("test_model: all checks passed\n");
	return 0;
}
