/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Live compositor and file system backend using libtam:
 * - Connects directly to $TAM_PANE_SOCKET (or $XDG_RUNTIME_DIR/tam-pane/$WAYLAND_DISPLAY.sock)
 *   to query `binds` without spawning a shell.
 * - Loads $XDG_CONFIG_HOME/tamlinux/keybindings-metadata.json and macros.json.
 * - Saves macros atomically through `tam-macro replace`.
 * - Resolves command executable paths via libtam's `tam_which()`.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include "json.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <tam.h>
#include <tam_actions.h>
#include <unistd.h>

static char *resolve_pane_socket_path(void) {
	const char *explicit_sock = getenv("TAM_PANE_SOCKET");
	if (explicit_sock && explicit_sock[0] != '\0')
		return strdup(explicit_sock);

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

static char *query_pane_cmd(const char *socket_path, const char *cmd_line) {
	int fd = tam_sock_connect(socket_path, 2000);
	if (fd < 0)
		return NULL;

	if (tam_write_all(fd, cmd_line, strlen(cmd_line)) < 0) {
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

static char *query_pane_binds(const char *socket_path) {
	return query_pane_cmd(socket_path, "binds\n");
}

int tk_backend_composer_subscribe(void) {
	static const char command[] = "subscribe chord\n";
	char *path = resolve_pane_socket_path();
	if (!path)
		return -1;
	int fd = tam_sock_connect(path, 2000);
	free(path);
	if (fd >= 0 && tam_write_all(fd, command, sizeof(command) - 1) < 0) {
		close(fd);
		fd = -1;
	}
	return fd;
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

	/* 2. Check test fixture override or query tam-pane */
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

/* ---- Shared keyboard actions backend (KB11) ---- */

static char *resolve_actions_user_path(void) {
	return config_file_path("TAMLINUX_ACTIONS_FILE", "actions");
}

static char *resolve_actions_sys_dir(void) {
	const char *ov = getenv("TAMLINUX_ACTIONS_SYS_DIR");
	if (ov)
		return *ov ? strdup(ov) : NULL;
	return strdup("/usr/lib/tamlinux/current/share/tamlinux/actions.d");
}

static char *resolve_actions_local_dir(void) {
	const char *ov = getenv("TAMLINUX_ACTIONS_LOCAL_DIR");
	if (ov)
		return *ov ? strdup(ov) : NULL;
	char *base = tam_xdg_base(TAM_XDG_DATA);
	if (!base)
		return NULL;
	char *dir = tam_path_join(base, "tamlinux/actions.d");
	free(base);
	return dir;
}

bool tk_backend_actions_active(char *path_out, size_t path_cap) {
	if (path_out && path_cap > 0)
		path_out[0] = '\0';
	char *path = resolve_actions_user_path();
	if (!path)
		return false;
	bool exists = (access(path, F_OK) == 0);
	if (exists && path_out && path_cap > 0)
		snprintf(path_out, path_cap, "%s", path);
	free(path);
	return exists;
}

struct pane_conflict {
	char id[TAM_ACTIONS_MAX_ID + 1];
	char chord[128];
	char lua_desc[256];
};

static void unescape_ipc_field(const char *src, char *dst, size_t cap) {
	if (!dst || cap == 0)
		return;
	size_t out = 0;
	for (const char *p = src; p && *p && out + 1 < cap; p++) {
		if (*p == '\\' && p[1]) {
			p++;
			if (*p == 't') dst[out++] = '\t';
			else if (*p == 'n') dst[out++] = '\n';
			else dst[out++] = *p;
		} else {
			dst[out++] = *p;
		}
	}
	dst[out] = '\0';
}

static void parse_pane_actions_ipc(const char *text, char pane_sha256[65],
                                   struct pane_conflict **out_conflicts,
                                   size_t *out_nconflicts) {
	pane_sha256[0] = '\0';
	*out_conflicts = NULL;
	*out_nconflicts = 0;
	if (!text || !*text)
		return;

	size_t cap = 16;
	struct pane_conflict *list = calloc(cap, sizeof(*list));
	size_t count = 0;

	const char *p = text;
	while (*p) {
		const char *nl = strchr(p, '\n');
		size_t len = nl ? (size_t)(nl - p) : strlen(p);
		if (len > 0 && len < 4096) {
			char line[4096];
			memcpy(line, p, len);
			line[len] = '\0';

			if (strncmp(line, "actions\t", 8) == 0) {
				char *tok_save = NULL;
				for (char *tok = strtok_r(line + 8, "\t", &tok_save);
				     tok;
				     tok = strtok_r(NULL, "\t", &tok_save)) {
					if (strncmp(tok, "sha256=", 7) == 0)
						unescape_ipc_field(tok + 7, pane_sha256, 65);
				}
			} else if (strncmp(line, "conflict\t", 9) == 0 && list) {
				struct pane_conflict cf;
				memset(&cf, 0, sizeof(cf));
				char *tok_save = NULL;
				for (char *tok = strtok_r(line + 9, "\t", &tok_save);
				     tok;
				     tok = strtok_r(NULL, "\t", &tok_save)) {
					if (strncmp(tok, "id=", 3) == 0)
						unescape_ipc_field(tok + 3, cf.id, sizeof(cf.id));
					else if (strncmp(tok, "chord=", 6) == 0)
						unescape_ipc_field(tok + 6, cf.chord, sizeof(cf.chord));
					else if (strncmp(tok, "lua_desc=", 9) == 0)
						unescape_ipc_field(tok + 9, cf.lua_desc, sizeof(cf.lua_desc));
				}
				if (cf.id[0]) {
					if (count == cap) {
						cap *= 2;
						struct pane_conflict *grown =
							realloc(list, cap * sizeof(*list));
						if (!grown)
							break;
						list = grown;
					}
					list[count++] = cf;
				}
			}
		}
		if (!nl)
			break;
		p = nl + 1;
	}
	if (count == 0) {
		free(list);
		list = NULL;
	}
	*out_conflicts = list;
	*out_nconflicts = count;
}

static void format_command_display(const char *const *argv, size_t argc,
                                   char *buf, size_t cap) {
	if (!buf || cap == 0)
		return;
	buf[0] = '\0';
	size_t pos = 0;
	for (size_t i = 0; i < argc && pos + 1 < cap; i++) {
		const char *a = argv[i] ? argv[i] : "";
		bool quote = (*a == '\0');
		for (const char *p = a; *p; p++) {
			if (*p == ' ' || *p == '\t' || *p == '"') {
				quote = true;
				break;
			}
		}
		if (i > 0 && pos + 1 < cap)
			buf[pos++] = ' ';
		if (quote && pos + 1 < cap)
			buf[pos++] = '"';
		for (const char *p = a; *p && pos + 2 < cap; p++) {
			if (quote && (*p == '"' || *p == '\\'))
				buf[pos++] = '\\';
			buf[pos++] = *p;
		}
		if (quote && pos + 1 < cap)
			buf[pos++] = '"';
	}
	buf[pos] = '\0';
}

static void format_diag_message(const struct tam_action_diag_list *diags,
                                char *err_buf, size_t err_len) {
	if (!err_buf || err_len == 0)
		return;
	err_buf[0] = '\0';
	if (!diags || diags->count == 0)
		return;
	const struct tam_action_diag *chosen = &diags->items[0];
	for (size_t i = 0; i < diags->count; i++) {
		if (diags->items[i].level == TAM_ACTION_DIAG_ERROR) {
			chosen = &diags->items[i];
			break;
		}
	}
	if (chosen->other_file[0]) {
		snprintf(err_buf, err_len, "%s:%u: %s (conflicts with %s:%u) [%s]",
		         chosen->file[0] ? chosen->file : "actions", chosen->line,
		         chosen->message, chosen->other_file, chosen->other_line,
		         tam_actions_diag_code_name(chosen->code));
	} else if (chosen->file[0]) {
		snprintf(err_buf, err_len, "%s:%u: %s [%s]",
		         chosen->file, chosen->line, chosen->message,
		         tam_actions_diag_code_name(chosen->code));
	} else {
		snprintf(err_buf, err_len, "%s [%s]",
		         chosen->message, tam_actions_diag_code_name(chosen->code));
	}
}

static bool contexts_overlap(const char *a, const char *b) {
	if (!a || !b || !*a || !*b)
		return false;
	if (strcmp(a, b) == 0)
		return true;
	if (strcmp(a, "desktop") == 0 || strcmp(b, "desktop") == 0)
		return true;
	const char *da = strchr(a, '.');
	const char *db = strchr(b, '.');
	if (da && db) {
		size_t la = (size_t)(da - a);
		size_t lb = (size_t)(db - b);
		if (la == lb && strncmp(a, b, la) == 0 &&
		    (strcmp(da + 1, "default") == 0 || strcmp(db + 1, "default") == 0))
			return true;
	}
	return false;
}

static uint32_t action_mods_to_tk(uint32_t mods) {
	uint32_t m = 0;
	if (mods & TAM_ACTION_MOD_META)  m |= TK_MOD_META;
	if (mods & TAM_ACTION_MOD_ALT)   m |= TK_MOD_ALT;
	if (mods & TAM_ACTION_MOD_CTRL)  m |= TK_MOD_CTRL;
	if (mods & TAM_ACTION_MOD_SHIFT) m |= TK_MOD_SHIFT;
	return m;
}

static bool chord_matches_row(const struct tam_action_key *chord,
                              const tk_row_t *row) {
	if (!chord || !row)
		return false;
	if (action_mods_to_tk(chord->mods) != row->modmask)
		return false;
	char ck[TK_MAX_KEY] = "";
	if (chord->keycode > 0) {
		snprintf(ck, sizeof(ck), "code:%u", chord->keycode);
	} else if (tam_keysym_to_name(chord->keysym, ck, sizeof(ck)) < 0) {
		return false;
	}
	char cid[TK_MAX_KEY] = "", rid[TK_MAX_KEY] = "";
	if (tam_actions_key_identity(ck, cid, sizeof(cid)) < 0)
		tk_macro_key_identity(ck, cid, sizeof(cid));
	if (tam_actions_key_identity(row->key, rid, sizeof(rid)) < 0)
		tk_macro_key_identity(row->key, rid, sizeof(rid));
	return cid[0] != '\0' && strcasecmp(cid, rid) == 0;
}

bool tk_backend_load_actions(const tk_row_t *rows, size_t nrows,
                             tk_actions_state_t *out) {
	if (!out)
		return false;
	tk_actions_state_free(out);

	if (!tk_backend_actions_active(out->user_path, sizeof(out->user_path)))
		return false;
	out->active = true;

	out->expected_user_raw = tam_fs_read(out->user_path,
	                                     TAM_ACTIONS_MAX_FILE_SIZE + 1,
	                                     &out->expected_user_len);

	char *sys_dir = resolve_actions_sys_dir();
	char *local_dir = resolve_actions_local_dir();
	tam_actions_t *set = NULL;
	struct tam_action_diag_list diags = {0};

	int rc = tam_actions_load_dirs(sys_dir, local_dir, out->user_path, &set, &diags);
	free(sys_dir);
	free(local_dir);

	if (rc != 0 || !set) {
		format_diag_message(&diags, out->load_error, sizeof(out->load_error));
		tam_action_diag_list_free(&diags);
		return true;
	}
	if (diags.warn_count > 0)
		format_diag_message(&diags, out->load_error, sizeof(out->load_error));
	tam_action_diag_list_free(&diags);

	tam_actions_sha256_hex(set, out->file_sha256);

	/* Query tam-pane `actions` IPC (or test fixture) for hash & Lua conflicts */
	char *ipc_text = NULL;
	const char *ipc_file = getenv("TAM_KEYS_ACTIONS_IPC_FILE");
	if (ipc_file && *ipc_file) {
		ipc_text = tam_fs_read(ipc_file, TK_MAX_TEXT, NULL);
	} else {
		char *sock = resolve_pane_socket_path();
		if (sock) {
			ipc_text = query_pane_cmd(sock, "actions\n");
			free(sock);
		}
	}
	struct pane_conflict *pconflicts = NULL;
	size_t npconflicts = 0;
	if (ipc_text) {
		parse_pane_actions_ipc(ipc_text, out->pane_sha256, &pconflicts, &npconflicts);
		free(ipc_text);
	}

	size_t n = tam_actions_count(set);
	if (n > 0) {
		out->items = calloc(n, sizeof(*out->items));
		if (!out->items) {
			free(pconflicts);
			tam_actions_free(set);
			return true;
		}
		out->count = n;
	}

	for (size_t i = 0; i < n; i++) {
		const struct tam_action_entry *e = tam_actions_get(set, i);
		tk_action_t *dst = &out->items[i];
		snprintf(dst->id, sizeof(dst->id), "%s", e->id ? e->id : "");
		snprintf(dst->title, sizeof(dst->title), "%s",
		         (e->title && e->title[0]) ? e->title : dst->id);
		snprintf(dst->context, sizeof(dst->context), "%s",
		         e->context ? e->context : "");
		dst->kind = e->kind;
		dst->disabled = e->disabled;
		snprintf(dst->file, sizeof(dst->file), "%s", e->file ? e->file : "");
		dst->line = e->line;
		dst->from_user_file = (e->file && strcmp(e->file, out->user_path) == 0);

		if (e->trigger_count > 0) {
			dst->triggers = calloc(e->trigger_count, sizeof(*dst->triggers));
			if (dst->triggers) {
				dst->ntriggers = e->trigger_count;
				size_t all_pos = 0;
				for (size_t t = 0; t < e->trigger_count; t++) {
					tk_action_format_trigger(&e->triggers[t], &dst->triggers[t]);
					if (t == 0)
						snprintf(dst->primary_trigger, sizeof(dst->primary_trigger),
						         "%s", dst->triggers[t].spec);
					if (all_pos < sizeof(dst->all_triggers)) {
						int wn = snprintf(dst->all_triggers + all_pos,
						                  sizeof(dst->all_triggers) - all_pos,
						                  "%s%s", t > 0 ? ", " : "",
						                  dst->triggers[t].spec);
						if (wn > 0)
							all_pos += (size_t)wn < sizeof(dst->all_triggers) - all_pos
							           ? (size_t)wn
							           : sizeof(dst->all_triggers) - all_pos - 1;
					}
				}
			}
		}
		if (!dst->primary_trigger[0])
			snprintf(dst->primary_trigger, sizeof(dst->primary_trigger), "Search only");

		switch (e->kind) {
		case TAM_ACTION_TEXT:
		case TAM_ACTION_TEMPLATE:
			dst->text = strdup(e->text ? e->text : "");
			break;
		case TAM_ACTION_COMMAND:
			dst->argv = calloc(e->argc ? e->argc : 1, sizeof(*dst->argv));
			for (size_t a = 0; dst->argv && a < e->argc; a++) {
				dst->argv[a] = strdup(e->argv[a]);
				if (!dst->argv[a])
					break;
				dst->argc++;
			}
			format_command_display(e->argv, e->argc,
			                       dst->command_display,
			                       sizeof(dst->command_display));
			break;
		case TAM_ACTION_FORWARD:
			if (tam_actions_format_key(&e->forward, dst->forward_key,
			                           sizeof(dst->forward_key)) < 0)
				snprintf(dst->forward_key, sizeof(dst->forward_key), "(invalid)");
			break;
		}

		/* Attach live tam-pane Lua conflicts */
		for (size_t c = 0; c < npconflicts; c++) {
			if (strcmp(pconflicts[c].id, dst->id) == 0) {
				snprintf(dst->conflict, sizeof(dst->conflict),
				         "Conflict on %s with Lua binding: %s",
				         pconflicts[c].chord,
				         pconflicts[c].lua_desc[0] ? pconflicts[c].lua_desc
				                                   : "(unnamed)");
				break;
			}
		}

		/* Also check against live rows if tam-pane didn't report IPC conflicts */
		if (!dst->conflict[0] && rows && nrows > 0) {
			for (size_t t = 0; t < e->trigger_count && !dst->conflict[0]; t++) {
				if (e->triggers[t].kind != TAM_ACTION_TRIGGER_CHORD)
					continue;
				for (size_t r = 0; r < nrows; r++) {
					if (strcmp(rows[r].dispatcher, "action") == 0 ||
					    strncmp(rows[r].does, "Macro:", 6) == 0)
						continue;
					if (chord_matches_row(&e->triggers[t].chord, &rows[r])) {
						char kbuf[128] = "";
						tam_actions_format_key(&e->triggers[t].chord,
						                       kbuf, sizeof(kbuf));
						snprintf(dst->conflict, sizeof(dst->conflict),
						         "Conflict on %s with compositor binding: %s",
						         kbuf, rows[r].does);
						break;
					}
				}
			}
		}

		tk_action_build_unavailable(dst, out->file_sha256, out->pane_sha256);
	}

	free(pconflicts);
	tam_actions_free(set);
	return true;
}

static bool normalize_chord_input(const char *raw, const char *context,
                                  char *spec_out, size_t spec_cap,
                                  struct tam_action_key *key_out,
                                  char *err_buf, size_t err_len) {
	if (!raw)
		return false;
	while (*raw && isspace((unsigned char)*raw))
		raw++;
	size_t len = strlen(raw);
	while (len > 0 && isspace((unsigned char)raw[len - 1]))
		len--;
	if (len == 0) {
		spec_out[0] = '\0';
		return true;
	}

	char candidate[192];
	if (!strchr(raw, '+') && context && strcmp(context, "editor") == 0) {
		char id_key[TK_MAX_KEY];
		char trimmed[TK_MAX_KEY];
		if (len >= sizeof(trimmed))
			len = sizeof(trimmed) - 1;
		memcpy(trimmed, raw, len);
		trimmed[len] = '\0';
		if (tam_actions_key_identity(trimmed, id_key, sizeof(id_key)) < 0) {
			snprintf(err_buf, err_len, "Invalid key name: %s", trimmed);
			return false;
		}
		snprintf(candidate, sizeof(candidate), "Meta+Alt+%s", id_key);
	} else {
		if (len >= sizeof(candidate))
			len = sizeof(candidate) - 1;
		memcpy(candidate, raw, len);
		candidate[len] = '\0';
	}

	if (tam_actions_parse_key(candidate, key_out) != 0) {
		snprintf(err_buf, err_len, "Invalid chord: %s", candidate);
		return false;
	}
	if (tam_actions_format_key(key_out, spec_out, spec_cap) < 0) {
		snprintf(err_buf, err_len, "Could not format chord: %s", candidate);
		return false;
	}
	return true;
}

static bool reload_tam_pane_if_needed(void) {
	const char *skip = getenv("TAMLINUX_MACRO_SKIP_RELOAD");
	if (skip && strcmp(skip, "1") == 0)
		return true;
	char *sock = resolve_pane_socket_path();
	if (!sock)
		return true;
	char *reply = query_pane_cmd(sock, "reload\n");
	free(sock);
	if (!reply)
		return false;
	free(reply);
	return true;
}

/* Collect drop-in .actions files from sys_dir and local_dir, plus candidate
 * user buffer, and validate via tam_actions_load_sources(). */
static int validate_candidate_user_buf(const char *user_path,
                                       const char *cand_buf, size_t cand_len,
                                       struct tam_action_diag_list *diags) {
	char *sys_dir = resolve_actions_sys_dir();
	char *local_dir = resolve_actions_local_dir();

	struct tam_action_source *sources = NULL;
	char **owned_paths = NULL;
	size_t nsources = 0, cap = 16;
	sources = calloc(cap, sizeof(*sources));
	owned_paths = calloc(cap, sizeof(*owned_paths));
	if (!sources || !owned_paths) {
		free(sys_dir);
		free(local_dir);
		free(sources);
		free(owned_paths);
		return -1;
	}

	const char *dirs[2] = { sys_dir, local_dir };
	enum tam_action_layer_kind layers[2] = {
		TAM_ACTION_LAYER_SYSTEM, TAM_ACTION_LAYER_LOCAL
	};
	for (int d = 0; d < 2; d++) {
		if (!dirs[d] || !dirs[d][0])
			continue;
		DIR *dp = opendir(dirs[d]);
		if (!dp)
			continue;
		struct dirent *de;
		while ((de = readdir(dp)) != NULL) {
			size_t nlen = strlen(de->d_name);
			if (nlen <= 8 || strcmp(de->d_name + nlen - 8, ".actions") != 0)
				continue;
			char *full = tam_path_join(dirs[d], de->d_name);
			if (!full)
				continue;
			if (nsources + 2 >= cap) {
				cap *= 2;
				struct tam_action_source *ns = realloc(sources, cap * sizeof(*ns));
				char **np = realloc(owned_paths, cap * sizeof(*np));
				if (!ns || !np) {
					free(full);
					break;
				}
				sources = ns;
				owned_paths = np;
			}
			owned_paths[nsources] = full;
			sources[nsources].layer = layers[d];
			sources[nsources].path = full;
			sources[nsources].data = NULL;
			sources[nsources].len = 0;
			nsources++;
		}
		closedir(dp);
	}

	sources[nsources].layer = TAM_ACTION_LAYER_USER;
	sources[nsources].path = user_path;
	sources[nsources].data = cand_buf;
	sources[nsources].len = cand_len;
	nsources++;

	tam_actions_t *validated = NULL;
	int rc = tam_actions_load_sources(sources, nsources, &validated, diags);
	tam_actions_free(validated);

	for (size_t i = 0; i + 1 < nsources; i++)
		free(owned_paths[i]);
	free(owned_paths);
	free(sources);
	free(sys_dir);
	free(local_dir);
	return rc;
}

/* What the user file itself says about `id`: an `action` block, whether that
 * block overrides a lower layer, and any `bind` lines that build it. */
struct user_def {
	bool block, replace, bind;
};

static struct user_def scan_user_def(const char *src, size_t len,
                                     const char *id) {
	struct user_def def = {0};
	char marker[65] = "";
	const char *p = src, *end = src + len;

	while (p < end) {
		const char *nl = memchr(p, '\n', (size_t)(end - p));
		size_t n = (size_t)((nl ? nl : end) - p);
		if (n && p[n - 1] == '\r')
			n--;
		const char *line = p;
		p = nl ? nl + 1 : end;

		if (marker[0]) {
			if (n == strlen(marker) && memcmp(line, marker, n) == 0)
				marker[0] = '\0';
			continue;
		}

		char buf[512], *save = NULL, *word[4] = {0};
		size_t m = n < sizeof(buf) - 1 ? n : sizeof(buf) - 1;
		memcpy(buf, line, m);
		buf[m] = '\0';
		size_t nw = 0;
		for (char *w = strtok_r(buf, " \t", &save); w && nw < 4;
		     w = strtok_r(NULL, " \t", &save))
			word[nw++] = w;
		if (!nw || word[0][0] == '#')
			continue;

		if ((strcmp(word[0], "text") == 0 ||
		     strcmp(word[0], "template") == 0) &&
		    word[1] && strncmp(word[1], "<<", 2) == 0 && word[1][2]) {
			snprintf(marker, sizeof(marker), "%s", word[1] + 2);
		} else if (strcmp(word[0], "action") == 0 && word[1] &&
		           strcmp(word[1], id) == 0) {
			def.block = true;
			def.replace = word[2] && strcmp(word[2], "replace") == 0;
		} else if (strcmp(word[0], "bind") == 0 && word[3]) {
			size_t clen = strlen(word[1]);
			if (strncmp(id, word[1], clen) == 0 && id[clen] == '.' &&
			    strcmp(id + clen + 1, word[3]) == 0)
				def.bind = true;
		}
	}
	return def;
}

static bool refuse_bind(const char *src, size_t len, const char *id,
                        char *err_buf, size_t err_len) {
	if (!scan_user_def(src, len, id).bind)
		return false;
	snprintf(err_buf, err_len,
	         "'%s' is written with `bind` lines. Edit the actions file to change it.",
	         id);
	return true;
}

/* The rules for a newly chosen chord. libtam enforces some of these too, but
 * only warns about the key count and does not name the rule. */
static bool chord_allowed(const char *context, enum tam_action_kind kind,
                          const struct tam_action_key *k,
                          char *err_buf, size_t err_len) {
	const char *rule = NULL;
	bool desktop = strcmp(context, "desktop") == 0;
	bool meta = k->mods & TAM_ACTION_MOD_META;
	bool ctrl = k->mods & TAM_ACTION_MOD_CTRL;
	bool alt = k->mods & TAM_ACTION_MOD_ALT;
	bool macro = strcmp(context, "editor") == 0 && alt &&
		(kind == TAM_ACTION_TEXT || kind == TAM_ACTION_TEMPLATE);
	unsigned nmods = 0;
	for (uint32_t m = k->mods; m; m >>= 1)
		nmods += m & 1u;
	tam_keysym_t s = k->keycode ? TAM_KEYSYM_NO_SYMBOL : k->keysym;
	bool fkey = s >= TAM_KEYSYM_F1 && s <= TAM_KEYSYM_F12;

	if (nmods > 2)
		rule = "Three-key limit: use at most two modifiers and one key.";
	else if (meta && !desktop && !macro)
		rule = "Meta belongs to the desktop. Only Meta+Alt text macros use it elsewhere.";
	else if (desktop && !meta && (ctrl || alt))
		rule = "Ctrl and Alt belong to applications. A desktop chord with them needs Meta.";
	else if (k->mods == TAM_ACTION_MOD_ALT &&
	         (s == TAM_KEYSYM_Left || s == TAM_KEYSYM_Right || fkey))
		rule = "The Linux console switches terminals with Alt+Left, Alt+Right and Alt+F1 to Alt+F12.";
	else if (k->mods == TAM_ACTION_MOD_ALT && (s == '[' || s == ']'))
		rule = "Terminals read Alt+[ and Alt+] as the start of an escape code.";
	else if (!desktop && k->mods == TAM_ACTION_MOD_CTRL &&
	         (s == 'h' || s == 'i' || s == 'j' || s == 'm' || s == '['))
		rule = "Terminals send Ctrl+H, I, J, M and [ as Backspace, Tab, Enter and Escape.";

	if (rule)
		snprintf(err_buf, err_len, "%s", rule);
	return rule == NULL;
}

static bool rewrite_user_action_without_chord(const char *src, size_t src_len,
                                              const tk_action_t *other,
                                              const struct tam_action_key *drop_chord,
                                              char **out_buf, size_t *out_len) {
	struct tam_action_write_trigger *kept = NULL;
	size_t nkept = 0;
	if (other->ntriggers > 0) {
		kept = calloc(other->ntriggers, sizeof(*kept));
		if (!kept)
			return false;
		for (size_t i = 0; i < other->ntriggers; i++) {
			if (other->triggers[i].kind == TAM_ACTION_TRIGGER_CHORD) {
				struct tam_action_key k;
				if (tam_actions_parse_key(other->triggers[i].spec, &k) == 0 &&
				    k.mods == drop_chord->mods &&
				    k.keysym == drop_chord->keysym &&
				    k.keycode == drop_chord->keycode)
					continue;
			}
			kept[nkept].kind = other->triggers[i].kind;
			kept[nkept].spec = other->triggers[i].spec;
			kept[nkept].replace = other->triggers[i].replace;
			nkept++;
		}
	}

	struct tam_action_write_spec spec = {
		.id = other->id,
		.replace = scan_user_def(src, src_len, other->id).replace,
		.title = other->title[0] ? other->title : NULL,
		.context = other->context,
		.triggers = kept,
		.trigger_count = nkept,
		.kind = other->kind,
		.text = other->text,
		.text_len = other->text ? strlen(other->text) : 0,
		.argv = (const char *const *)other->argv,
		.argc = other->argc,
		.forward = other->forward_key[0] ? other->forward_key : NULL,
		.disabled = other->disabled,
	};
	int rc = tam_actions_write_entry_buf(src, src_len, &spec, out_buf, out_len);
	free(kept);
	return rc == 0;
}

bool tk_backend_save_action(const tk_actions_state_t *state,
                            const tk_row_t *rows, size_t nrows,
                            const tk_action_edit_t *edit,
                            bool allow_replace,
                            bool *out_needs_replace,
                            char *err_buf, size_t err_len) {
	if (out_needs_replace)
		*out_needs_replace = false;
	if (err_buf && err_len > 0)
		err_buf[0] = '\0';

	if (!state || !state->active || !state->user_path[0] || !edit) {
		snprintf(err_buf, err_len, "Actions file is not active.");
		return false;
	}
	if (!edit->id[0]) {
		snprintf(err_buf, err_len, "Action ID is required.");
		return false;
	}
	const char *context = edit->context[0] ? edit->context : "editor";
	if ((edit->kind == TAM_ACTION_TEXT || edit->kind == TAM_ACTION_TEMPLATE)) {
		if (!edit->text) {
			snprintf(err_buf, err_len, "Text expansion cannot be empty.");
			return false;
		}
		bool has_non_ws = false;
		for (const char *p = edit->text; *p; p++) {
			if (!isspace((unsigned char)*p)) {
				has_non_ws = true;
				break;
			}
		}
		if (!has_non_ws) {
			snprintf(err_buf, err_len, "Text expansion cannot be empty.");
			return false;
		}
	}

	/* 1. Stale-edit check: compare current disk bytes with loaded snapshot */
	size_t cur_len = 0;
	char *cur_raw = tam_fs_read(state->user_path, TAM_ACTIONS_MAX_FILE_SIZE + 1, &cur_len);
	if (!cur_raw || !state->expected_user_raw ||
	    cur_len != state->expected_user_len ||
	    memcmp(cur_raw, state->expected_user_raw, cur_len) != 0) {
		free(cur_raw);
		snprintf(err_buf, err_len,
		         "The actions file changed in another window. Reload before saving so nothing is lost.");
		return false;
	}

	/* 2. Parse & normalize chord trigger if provided */
	char chord_spec[160] = "";
	struct tam_action_key edit_chord = {0};
	bool has_chord = false;
	if (edit->chord[0]) {
		if (!normalize_chord_input(edit->chord, context, chord_spec,
		                           sizeof(chord_spec), &edit_chord,
		                           err_buf, err_len)) {
			free(cur_raw);
			return false;
		}
		has_chord = (chord_spec[0] != '\0');
	}

	const tk_action_t *self = NULL;
	for (size_t i = 0; i < state->count; i++) {
		if (strcmp(state->items[i].id, edit->id) == 0)
			self = &state->items[i];
	}
	if (refuse_bind(cur_raw, cur_len, edit->id, err_buf, err_len)) {
		free(cur_raw);
		return false;
	}
	if (has_chord) {
		bool kept = false;
		for (size_t t = 0; self && t < self->ntriggers; t++) {
			if (self->triggers[t].kind == TAM_ACTION_TRIGGER_CHORD &&
			    strcmp(self->triggers[t].spec, chord_spec) == 0)
				kept = true;
		}
		if (!kept && !chord_allowed(context, edit->kind, &edit_chord,
		                            err_buf, err_len)) {
			free(cur_raw);
			return false;
		}
	}

	/* 3. Conflict check against other actions & live compositor bindings */
	bool chord_needs_layer_replace = false;
	const tk_action_t *user_conflict_owner = NULL;
	if (has_chord) {
		for (size_t i = 0; i < state->count; i++) {
			const tk_action_t *other = &state->items[i];
			if (strcmp(other->id, edit->id) == 0)
				continue;
			if (!contexts_overlap(context, other->context))
				continue;
			for (size_t t = 0; t < other->ntriggers; t++) {
				if (other->triggers[t].kind != TAM_ACTION_TRIGGER_CHORD)
					continue;
				struct tam_action_key ok = {0};
				if (tam_actions_parse_key(other->triggers[t].spec, &ok) != 0)
					continue;
				if (ok.mods == edit_chord.mods &&
				    ok.keysym == edit_chord.keysym &&
				    ok.keycode == edit_chord.keycode) {
					if (!allow_replace) {
						if (out_needs_replace)
							*out_needs_replace = true;
						snprintf(err_buf, err_len,
						         "Conflict on %s: '%s' (%s) conflicts with '%s' (\"%s\", %s:%u). Confirm Replace existing to take over this chord.",
						         chord_spec, edit->id, context,
						         other->id, other->title,
						         other->file[0] ? other->file : "actions",
						         other->line);
						free(cur_raw);
						return false;
					}
					if (refuse_bind(cur_raw, cur_len, other->id,
					                err_buf, err_len)) {
						free(cur_raw);
						return false;
					}
					if (other->from_user_file)
						user_conflict_owner = other;
					else
						chord_needs_layer_replace = true;
				}
			}
		}

		for (size_t r = 0; r < nrows; r++) {
			if (rows[r].is_action ||
			    strcmp(rows[r].dispatcher, "action") == 0 ||
			    strncmp(rows[r].does, "Macro:", 6) == 0)
				continue;
			if (chord_matches_row(&edit_chord, &rows[r])) {
				if (!allow_replace) {
					if (out_needs_replace)
						*out_needs_replace = true;
					snprintf(err_buf, err_len,
					         "Conflict on %s: '%s' (%s) conflicts with compositor binding \"%s\". Confirm Replace existing to save anyway.",
					         chord_spec, edit->id, context, rows[r].does);
					free(cur_raw);
					return false;
				}
				break;
			}
		}
	}

	/* 4. Build candidate user buffer via libtam-actions preservation writer */
	char *work_buf = cur_raw;
	size_t work_len = cur_len;
	if (user_conflict_owner) {
		char *next_buf = NULL;
		size_t next_len = 0;
		if (!rewrite_user_action_without_chord(work_buf, work_len,
		                                       user_conflict_owner,
		                                       &edit_chord,
		                                       &next_buf, &next_len)) {
			free(work_buf);
			snprintf(err_buf, err_len,
			         "Could not remove taken chord from '%s'.",
			         user_conflict_owner->id);
			return false;
		}
		free(work_buf);
		work_buf = next_buf;
		work_len = next_len;
	}

	size_t max_trigs = 4 + edit->nextra_triggers;
	struct tam_action_write_trigger *wtrigs = calloc(max_trigs, sizeof(*wtrigs));
	if (!wtrigs) {
		free(work_buf);
		snprintf(err_buf, err_len, "Out of memory preparing action triggers.");
		return false;
	}
	size_t ntrigs = 0;
	if (has_chord && !edit->ordered) {
		wtrigs[ntrigs].kind = TAM_ACTION_TRIGGER_CHORD;
		wtrigs[ntrigs].spec = chord_spec;
		wtrigs[ntrigs].replace = chord_needs_layer_replace;
		ntrigs++;
	}
	if (edit->sequence[0]) {
		wtrigs[ntrigs].kind = TAM_ACTION_TRIGGER_SEQUENCE;
		wtrigs[ntrigs].spec = edit->sequence;
		wtrigs[ntrigs].replace = false;
		ntrigs++;
	}
	if (edit->token[0]) {
		wtrigs[ntrigs].kind = TAM_ACTION_TRIGGER_TOKEN;
		wtrigs[ntrigs].spec = edit->token;
		wtrigs[ntrigs].replace = false;
		ntrigs++;
	}
	for (size_t i = 0; i <= edit->nextra_triggers; i++) {
		if (edit->ordered && i == edit->chord_index) {
			if (has_chord) {
				wtrigs[ntrigs].kind = TAM_ACTION_TRIGGER_CHORD;
				wtrigs[ntrigs].spec = chord_spec;
				wtrigs[ntrigs].replace = chord_needs_layer_replace;
				ntrigs++;
			}
			continue;
		}
		if (i == edit->nextra_triggers)
			break;
		wtrigs[ntrigs].kind = edit->extra_triggers[i].kind;
		wtrigs[ntrigs].spec = edit->extra_triggers[i].spec;
		wtrigs[ntrigs].replace = edit->extra_triggers[i].replace;
		ntrigs++;
	}

	/* Check whether editing an entry from a lower layer requires `action <id> replace` */
	struct user_def def = scan_user_def(work_buf, work_len, edit->id);
	bool entry_replace = def.block ? def.replace
		: self && !self->from_user_file;

	struct tam_action_write_spec spec = {
		.id = edit->id,
		.replace = entry_replace,
		.title = edit->title[0] ? edit->title : NULL,
		.context = context,
		.triggers = wtrigs,
		.trigger_count = ntrigs,
		.kind = edit->kind,
		.text = edit->text,
		.text_len = edit->text ? strlen(edit->text) : 0,
		/* Payloads the editor does not show come from the loaded action. */
		.argv = self ? (const char *const *)self->argv : NULL,
		.argc = self ? self->argc : 0,
		.forward = self && self->forward_key[0] ? self->forward_key : NULL,
		.disabled = self && self->disabled,
	};

	char *cand_buf = NULL;
	size_t cand_len = 0;
	int wrc = tam_actions_write_entry_buf(work_buf, work_len, &spec,
	                                      &cand_buf, &cand_len);
	free(wtrigs);
	free(work_buf);
	if (wrc != 0 || !cand_buf) {
		snprintf(err_buf, err_len, "Could not format action '%s': %s",
		         edit->id, strerror(errno));
		return false;
	}

	/* 5. Validate merged set before writing to disk */
	struct tam_action_diag_list diags = {0};
	if (validate_candidate_user_buf(state->user_path, cand_buf, cand_len, &diags) != 0) {
		format_diag_message(&diags, err_buf, err_len);
		tam_action_diag_list_free(&diags);
		free(cand_buf);
		return false;
	}
	tam_action_diag_list_free(&diags);

	/* 6. Atomic write + reload tam-pane */
	if (tam_fs_write_atomic(state->user_path, cand_buf, cand_len,
	                        TAM_FS_KEEP_MODE, 0644) < 0) {
		snprintf(err_buf, err_len, "Could not write %s: %s",
		         state->user_path, strerror(errno));
		free(cand_buf);
		return false;
	}
	if (edit->undo) {
		tk_undo_free(edit->undo);
		edit->undo->before = malloc(state->expected_user_len + 1);
		if (edit->undo->before) {
			memcpy(edit->undo->before, state->expected_user_raw,
			       state->expected_user_len);
			edit->undo->before_len = state->expected_user_len;
			edit->undo->after = cand_buf;
			edit->undo->after_len = cand_len;
			cand_buf = NULL;
		}
	}
	free(cand_buf);
	reload_tam_pane_if_needed();
	return true;
}

bool tk_backend_set_chord(const tk_actions_state_t *state,
                          const tk_row_t *rows, size_t nrows,
                          const char *id, size_t index, const char *chord,
                          bool allow_replace, bool *out_needs_replace,
                          tk_undo_t *undo, char *err_buf, size_t err_len) {
	const tk_action_t *a = NULL;
	for (size_t i = 0; state && id && i < state->count; i++) {
		if (strcmp(state->items[i].id, id) == 0)
			a = &state->items[i];
	}
	if (out_needs_replace)
		*out_needs_replace = false;
	if (!a || !chord || index > a->ntriggers ||
	    (index < a->ntriggers &&
	     a->triggers[index].kind != TAM_ACTION_TRIGGER_CHORD)) {
		snprintf(err_buf, err_len, "That key binding is gone. Reload and try again.");
		return false;
	}

	tk_action_edit_t edit = {
		.kind = a->kind,
		.text = a->text,
		.extra_triggers = a->triggers,
		.nextra_triggers = a->ntriggers,
		.ordered = true,
		.chord_index = index,
		.undo = undo,
	};
	snprintf(edit.id, sizeof(edit.id), "%s", a->id);
	/* A title equal to the ID is libtam's default, not a line in the file. */
	if (strcmp(a->title, a->id) != 0)
		snprintf(edit.title, sizeof(edit.title), "%s", a->title);
	snprintf(edit.context, sizeof(edit.context), "%s", a->context);
	snprintf(edit.chord, sizeof(edit.chord), "%s", chord);
	/* A bare key in the editor means Meta+Alt+key only in the macro form. */
	if (chord[0] && !strchr(chord, '+')) {
		struct tam_action_key k;
		if (tam_actions_parse_key(chord, &k) == 0 &&
		    strcmp(a->context, "editor") == 0) {
			snprintf(err_buf, err_len,
			         "Editor chords need their modifiers, for example Meta+Alt+%s.",
			         chord);
			return false;
		}
	}
	return tk_backend_save_action(state, rows, nrows, &edit, allow_replace,
	                              out_needs_replace, err_buf, err_len);
}

bool tk_backend_undo_action(const tk_actions_state_t *state,
                            const tk_undo_t *undo,
                            char *err_buf, size_t err_len) {
	if (!state || !state->active || !undo || !undo->before) {
		snprintf(err_buf, err_len, "There is nothing to undo.");
		return false;
	}
	size_t len = 0;
	char *cur = tam_fs_read(state->user_path, TAM_ACTIONS_MAX_FILE_SIZE + 1, &len);
	bool same = cur && len == undo->after_len &&
		memcmp(cur, undo->after, len) == 0;
	free(cur);
	if (!same) {
		snprintf(err_buf, err_len,
		         "The actions file changed since that save, so undo would lose the change.");
		return false;
	}
	if (tam_fs_write_atomic(state->user_path, undo->before, undo->before_len,
	                        TAM_FS_KEEP_MODE, 0644) < 0) {
		snprintf(err_buf, err_len, "Could not write %s: %s",
		         state->user_path, strerror(errno));
		return false;
	}
	reload_tam_pane_if_needed();
	return true;
}

bool tk_backend_remove_action(const tk_actions_state_t *state,
                              const char *id,
                              char *err_buf, size_t err_len) {
	if (err_buf && err_len > 0)
		err_buf[0] = '\0';
	if (!state || !state->active || !state->user_path[0] || !id || !*id) {
		snprintf(err_buf, err_len, "Actions file is not active.");
		return false;
	}

	size_t cur_len = 0;
	char *cur_raw = tam_fs_read(state->user_path, TAM_ACTIONS_MAX_FILE_SIZE + 1, &cur_len);
	if (!cur_raw || !state->expected_user_raw ||
	    cur_len != state->expected_user_len ||
	    memcmp(cur_raw, state->expected_user_raw, cur_len) != 0) {
		free(cur_raw);
		snprintf(err_buf, err_len,
		         "The actions file changed in another window. Reload before deleting so nothing is lost.");
		return false;
	}

	char *cand_buf = NULL;
	size_t cand_len = 0;
	int rc = tam_actions_remove_entry_buf(cur_raw, cur_len, id, &cand_buf, &cand_len);
	free(cur_raw);
	if (rc != 0 || !cand_buf) {
		snprintf(err_buf, err_len, "Could not remove action '%s': %s",
		         id, strerror(errno));
		return false;
	}

	struct tam_action_diag_list diags = {0};
	if (validate_candidate_user_buf(state->user_path, cand_buf, cand_len, &diags) != 0) {
		format_diag_message(&diags, err_buf, err_len);
		tam_action_diag_list_free(&diags);
		free(cand_buf);
		return false;
	}
	tam_action_diag_list_free(&diags);

	if (tam_fs_write_atomic(state->user_path, cand_buf, cand_len,
	                        TAM_FS_KEEP_MODE, 0644) < 0) {
		snprintf(err_buf, err_len, "Could not write %s: %s",
		         state->user_path, strerror(errno));
		free(cand_buf);
		return false;
	}
	free(cand_buf);
	reload_tam_pane_if_needed();
	return true;
}
