/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * tam-keys: the Tamlinux Keybinding Explorer and Text Macro Manager.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include "tam_keys_ui.h"
#include <errno.h>
#include <tam_tui.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <tam.h>
/* Built and tested against libtam 0.35.0+ (libtam-actions.a, KB08). */
#if TAM_VERSION_MAJOR == 0 && TAM_VERSION_MINOR < 35
#error "tam-keys needs libtam 0.35.0 or later"
#endif

static void print_usage(FILE *fp) {
	fprintf(fp,
		"usage: tam-keys [options]\n"
		"       tam-keys reload [PROGRAM]      running programs read their keys again\n"
		"\n"
		"Options:\n"
		"  --section NAME                      shortcuts, actions, macros or applications\n"
		"  --print, -p                         print formatted 'combo -> action' list\n"
		"  --records                           print 'display\\tdispatcher\\targ' rows\n"
		"  --close-after-ms MS                 auto-close window after MS (for tests)\n"
		"  --version, -v                       print version\n"
		"  --help, -h                          print this help message\n");
}

int main(int argc, char **argv) {
	if (tam_install_guard("tam-keys") != 0)
		return 1;

	if (argc >= 2 && strcmp(argv[1], "reload") == 0) {
		if (argc > 3) {
			print_usage(stderr);
			return 2;
		}
		if (tam_tui_keys_signal(argc == 3 ? argv[2] : NULL) != 0) {
			fprintf(stderr, "tam-keys: cannot signal a reload: %s\n",
			        strerror(errno));
			return 1;
		}
		return 0;
	}

	bool mode_print = false;
	bool mode_records = false;
	const char *section = "shortcuts";
	int auto_close_ms = 0;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-v") == 0) {
			printf("tam-keys %s\n", TK_VERSION);
			return 0;
		}
		if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
			print_usage(stdout);
			return 0;
		}
		if (strcmp(argv[i], "--print") == 0 || strcmp(argv[i], "-p") == 0) {
			mode_print = true;
			continue;
		}
		if (strcmp(argv[i], "--records") == 0) {
			mode_records = true;
			continue;
		}
		if (strcmp(argv[i], "--section") == 0 && i + 1 < argc) {
			section = argv[++i];
			continue;
		}
		if (strcmp(argv[i], "--close-after-ms") == 0 && i + 1 < argc) {
			int64_t ms = 0;
			const char *v = argv[++i];
			if (tam_parse_i64(v, strlen(v), 10, 0, &ms) != 0 || ms < 0 || ms > INT32_MAX) {
				fprintf(stderr, "tam-keys: --close-after-ms needs a whole number of milliseconds, not '%s'\n", v);
				return 2;
			}
			auto_close_ms = (int)ms;
			continue;
		}
		fprintf(stderr, "tam-keys: unknown option '%s'\n", argv[i]);
		print_usage(stderr);
		return 2;
	}

	if (mode_print || mode_records) {
		tk_row_t *rows = NULL;
		size_t nrows = 0;
		tk_backend_load_rows(true, &rows, &nrows);
		if (!rows || nrows == 0) {
			fprintf(stderr,
			        "tam-keys: the compositor reported no keybindings\n");
			free(rows);
			return 1;
		}
		char *formatted = tk_format_records(rows, nrows, mode_print);
		free(rows);
		if (!formatted)
			return 1;
		fputs(formatted, stdout);
		free(formatted);
		return 0;
	}

	return tk_ui_run(argc, argv, section, auto_close_ms);
}
