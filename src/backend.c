/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Live compositor and file system backend using libtam:
 * - Connects directly to $TAM_PANE_SOCKET (or $XDG_RUNTIME_DIR/tam-pane/$WAYLAND_DISPLAY.sock)
 *   to query `binds` without spawning a shell.
 * - Falls back to `hyprctl binds` + `tam-menu-keybindings --scan` under Hyprland.
 * - Loads $XDG_CONFIG_HOME/tamlinux/keybindings-metadata.json and macros.json.
 * - Saves macros atomically through `tam-macro replace`.
 * - Resolves command executable paths via libtam's `tam_which()`.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include "json.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tam.h>
#include <unistd.h>

static char *resolve_pane_socket_path(void) {
	const char *explicit_sock = getenv("TAM_PANE_SOCKET");
	if (explicit_sock && explicit_sock[0] != '\0')
		return strdup(explicit_sock);

	const char *hypr = getenv("HYPRLAND_INSTANCE_SIGNATURE");
	if (hypr && hypr[0] != '\0')
		return NULL;

	const char *runtime = getenv("XDG_RUNTIME_DIR");
	const char *wayland = getenv("WAYLAND_DISPLAY");
	if (!runtime || !*runtime || !wayland || !*wayland || strchr(wayland, '/'))
		return NULL;

	char buf[1024];
	snprintf(buf, sizeof(buf), "%s/tam-pane/%s.sock", runtime, wayland);
	if (access(buf, F_OK) == 0)
		return strdup(buf);
	return NULL;
}

static char *query_pane_binds(const char *socket_path) {
	int fd = tam_sock_connect(socket_path, 2000);
	if (fd < 0)
		return NULL;

	const char req[] = "binds\n";
	if (tam_write_all(fd, req, sizeof(req) - 1) < 0) {
		close(fd);
		return NULL;
	}

	char line[4096];
	ssize_t n = tam_sock_read_line(fd, line, sizeof(line), 2000);
	if (n < 0 || strcmp(line, "OK") != 0) {
		close(fd);
		return NULL;
	}

	tam_str_t out = tam_str_new("");
	while (out && tam_str_len(out) < TK_MAX_TEXT) {
		n = tam_sock_read_line(fd, line, sizeof(line), 2000);
		if (n < 0)
			break;
		if (strcmp(line, "END") == 0)
			break;
		tam_str_t next = tam_str_cat_printf(out, "%s\n", line);
		if (!next) {
			tam_str_free(out);
			out = NULL;
			break;
		}
		out = next;
	}
	close(fd);
	if (!out)
		return NULL;
	char *res = strdup(out);
	tam_str_free(out);
	return res;
}

static char *config_file_path(const char *env_override, const char *leaf) {
	if (env_override) {
		const char *ov = getenv(env_override);
		if (ov && *ov)
			return strdup(ov);
	}
	char *base = tam_xdg_base(TAM_XDG_CONFIG);
	if (!base)
		return NULL;
	char *dir = tam_path_join(base, "tamlinux");
	free(base);
	if (!dir)
		return NULL;
	char *full = tam_path_join(dir, leaf);
	free(dir);
	return full;
}

bool tk_backend_load_rows(bool include_static, tk_row_t **out_rows,
                          size_t *out_nrows) {
	*out_rows = NULL;
	*out_nrows = 0;

	/* 1. Load optional user metadata catalog */
	tk_custom_catalog_entry_t *custom = NULL;
	size_t ncustom = 0;
	char *meta_path = config_file_path("TAMLINUX_KEYBINDINGS_METADATA",
	                                   "keybindings-metadata.json");
	if (meta_path) {
		size_t mlen = 0;
		char *mtext = tam_fs_read(meta_path, TK_MAX_TEXT, &mlen);
		if (mtext) {
			ncustom = tk_parse_custom_catalog(mtext, &custom);
			if (ncustom == 0 && tk_json_error()[0])
				fprintf(stderr, "tam-keys: %s: %s; its descriptions are not used\n",
				        meta_path, tk_json_error());
			free(mtext);
		}
		free(meta_path);
	}

	/* 2. Check test fixture override or query tam-pane / Hyprland */
	char *binds_text = NULL;
	char *cmds_text = NULL;

	const char *binds_file_env = getenv("TAM_KEYS_BINDS_FILE");
	if (binds_file_env && *binds_file_env) {
		binds_text = tam_fs_read(binds_file_env, TK_MAX_TEXT, NULL);
		const char *cmds_file_env = getenv("TAM_KEYS_COMMANDS_FILE");
		if (cmds_file_env && *cmds_file_env)
			cmds_text = tam_fs_read(cmds_file_env, TK_MAX_TEXT, NULL);
	} else {
		char *sock = resolve_pane_socket_path();
		if (sock) {
			binds_text = query_pane_binds(sock);
			free(sock);
		}
		if (!binds_text) {
			const char *const hypr_argv[] = { "hyprctl", "binds", NULL };
			tam_exec_result_t hres = tam_exec(hypr_argv, 4000);
			if (hres.exit_code == 0 && hres.stdout_buf && hres.stdout_buf[0])
				binds_text = strdup(hres.stdout_buf);
			tam_exec_result_free(&hres);

			if (binds_text) {
				const char *scan_bin = getenv("TAMLINUX_KEYBINDINGS_SCAN");
				if (!scan_bin || !*scan_bin)
					scan_bin = "tam-menu-keybindings";
				const char *const scan_argv[] = { scan_bin, "--scan", NULL };
				tam_exec_result_t sres = tam_exec(scan_argv, 4000);
				if (sres.exit_code == 0 && sres.stdout_buf)
					cmds_text = strdup(sres.stdout_buf);
				tam_exec_result_free(&sres);
			}
		}
	}

	tk_bind_t *parsed_binds = NULL;
	size_t nparsed = tk_parse_binds(binds_text, &parsed_binds);
	if (nparsed == 0 && binds_text && binds_text[0] == '[' && tk_json_error()[0])
		fprintf(stderr, "tam-keys: keybindings JSON: %s\n", tk_json_error());
	free(parsed_binds);
	bool available = (nparsed > 0);

	*out_nrows = tk_explorer_records(binds_text ? binds_text : "",
	                                 cmds_text ? cmds_text : "",
	                                 include_static,
	                                 custom, ncustom,
	                                 out_rows);

	free(binds_text);
	free(cmds_text);
	free(custom);
	return available;
}

size_t tk_backend_load_macros(tk_macro_t **out_macros, char **out_raw_json) {
	*out_macros = NULL;
	if (out_raw_json)
		*out_raw_json = NULL;

	char *path = config_file_path("TAMLINUX_MACROS_FILE", "macros.json");
	if (!path) {
		if (out_raw_json)
			*out_raw_json = strdup("[]\n");
		return 0;
	}
	char *text = tam_fs_read(path, TK_MAX_TEXT, NULL);
	if (!text) {
		free(path);
		if (out_raw_json)
			*out_raw_json = strdup("[]\n");
		return 0;
	}
	size_t count = tk_parse_macros(text, out_macros);
	if (count == 0 && tk_json_error()[0])
		fprintf(stderr, "tam-keys: %s: %s; no macros loaded\n", path, tk_json_error());
	free(path);
	if (out_raw_json)
		*out_raw_json = tk_format_macros_json(*out_macros, count);
	free(text);
	return count;
}

bool tk_backend_save_macros(const tk_macro_t *macros, size_t nmacros,
                            const char *expected_json,
                            char *err_buf, size_t err_len) {
	if (err_buf && err_len > 0)
		err_buf[0] = '\0';

	char *macros_json = tk_format_macros_json(macros, nmacros);
	if (!macros_json) {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len, "Out of memory formatting macros.");
		return false;
	}

	const char *exp = (expected_json && *expected_json) ? expected_json : "[]";
	tam_str_t payload = tam_str_new("");
	if (payload) {
		tam_str_t next = tam_str_cat_printf(
			payload, "{\"macros\":%s,\"expected\":%s}\n", macros_json, exp);
		if (!next) {
			tam_str_free(payload);
			payload = NULL;
		} else {
			payload = next;
		}
	}
	free(macros_json);
	if (!payload) {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len, "Out of memory building macro request.");
		return false;
	}

	const char *macro_bin = getenv("TAMLINUX_MACRO_BIN");
	if (!macro_bin || !*macro_bin)
		macro_bin = "tam-macro";
	const char *const argv[] = { macro_bin, "replace", NULL };
	tam_exec_opts_t opts = {
		.timeout_ms = 5000,
		.input = payload,
		.input_len = tam_str_len(payload),
		.max_output = 1024 * 1024,
	};
	tam_exec_result_t res = tam_exec_opts(argv, &opts);
	tam_str_free(payload);

	if (res.exit_code != 0) {
		if (err_buf && err_len > 0) {
			if (res.stderr_buf && res.stderr_buf[0]) {
				snprintf(err_buf, err_len, "%s", res.stderr_buf);
				size_t l = strlen(err_buf);
				while (l > 0 && isspace((unsigned char)err_buf[l - 1]))
					err_buf[--l] = '\0';
			} else {
				snprintf(err_buf, err_len,
				         "Could not save macros. Your previous assignments are unchanged.");
			}
		}
		tam_exec_result_free(&res);
		return false;
	}
	tam_exec_result_free(&res);
	return true;
}

/*
 * wl-copy forks a child that serves the clipboard until something else is
 * copied. Run with tam_exec's pipes, that child kept stdout open, so
 * tam_exec waited out its whole deadline and then killed the process group,
 * clipboard server included: the UI froze and nothing was copied. Send the
 * text on stdin and point wl-copy's output at /dev/null so the call returns
 * as soon as the parent wl-copy exits. The text never reaches the shell.
 */
bool tk_backend_copy_clipboard(const char *text) {
	if (!text)
		return false;
	const char *bin = getenv("TAMLINUX_WL_COPY_BIN");
	if (!bin || !*bin)
		bin = "wl-copy";
	const char *const argv[] = {
		"/bin/sh", "-c", "exec \"$0\" >/dev/null 2>&1", bin, NULL
	};
	tam_exec_opts_t opts = {
		.timeout_ms = 3000,
		.input = text,
		.input_len = strlen(text),
		.max_output = 4096,
	};
	tam_exec_result_t res = tam_exec_opts(argv, &opts);
	bool ok = (res.exit_code == 0);
	tam_exec_result_free(&res);
	return ok;
}

char *tk_backend_resolve_command_path(const char *dispatcher, const char *arg) {
	if (!dispatcher || !arg || !*arg)
		return NULL;
	if (strcmp(dispatcher, "exec") != 0 && strcmp(dispatcher, "spawn") != 0)
		return NULL;

	const char *p = arg;
	while (*p && isspace((unsigned char)*p))
		p++;
	if (!*p)
		return NULL;

	/* Extract the first command token ([A-Za-z0-9_./+-]+) */
	char token[512];
	size_t ti = 0;
	while (p[ti] && !isspace((unsigned char)p[ti]) && ti + 1 < sizeof(token)) {
		unsigned char c = (unsigned char)p[ti];
		if (!(isalnum(c) || c == '_' || c == '.' || c == '/' ||
		      c == '+' || c == '-'))
			return NULL;
		token[ti] = (char)c;
		ti++;
	}
	token[ti] = '\0';
	if (ti == 0)
		return NULL;
	return tam_which(token);
}
