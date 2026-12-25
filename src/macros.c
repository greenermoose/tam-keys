/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Text macro model: key identity, conflict checks, validation, JSON parsing
 * and formatting, ported from KeybindingsModel.js.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include "json.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <tam.h>

static bool contains_icase(const char *haystack, const char *needle) {
	if (!needle || !*needle)
		return true;
	if (!haystack)
		return false;
	size_t nlen = strlen(needle);
	size_t hlen = strlen(haystack);
	if (nlen > hlen)
		return false;
	for (size_t i = 0; i + nlen <= hlen; i++) {
		size_t j = 0;
		for (; j < nlen; j++) {
			if (tolower((unsigned char)haystack[i + j]) !=
			    tolower((unsigned char)needle[j]))
				break;
		}
		if (j == nlen)
			return true;
	}
	return false;
}

void tk_macro_key_identity(const char *raw_key, char *out, size_t out_len) {
	if (!out || out_len == 0)
		return;
	out[0] = '\0';
	if (!raw_key || !*raw_key)
		return;

	static const struct {
		const char *sym;
		const char *name;
	} symbols[] = {
		{ "/", "SLASH" }, { ".", "PERIOD" }, { ",", "COMMA" },
		{ "-", "MINUS" }, { "=", "EQUAL" }, { ";", "SEMICOLON" },
		{ "'", "APOSTROPHE" }, { "[", "BRACKETLEFT" }, { "]", "BRACKETRIGHT" },
		{ "\\", "BACKSLASH" }, { "`", "GRAVE" }, { " ", "SPACE" },
		{ "+", "PLUS" }, { "*", "ASTERISK" }, { ":", "COLON" },
		{ "<", "LESS" }, { ">", "GREATER" }, { "?", "QUESTION" },
		{ "!", "EXCLAM" }, { "@", "AT" }, { "#", "NUMBERSIGN" },
		{ "$", "DOLLAR" }, { "%", "PERCENT" }, { "^", "ASCIICIRCUM" },
		{ "&", "AMPERSAND" }, { "(", "PARENLEFT" }, { ")", "PARENRIGHT" },
		{ "_", "UNDERSCORE" }, { "{", "BRACELEFT" }, { "}", "BRACERIGHT" },
		{ "|", "BAR" }, { "~", "ASCIITILDE" }, { "\"", "QUOTEDBL" },
	};
	for (size_t i = 0; i < sizeof(symbols) / sizeof(symbols[0]); i++) {
		if (strcmp(raw_key, symbols[i].sym) == 0) {
			snprintf(out, out_len, "%s", symbols[i].name);
			return;
		}
	}

	/* Trim whitespace and uppercase */
	const char *start = raw_key;
	while (*start && isspace((unsigned char)*start))
		start++;
	size_t len = strlen(start);
	while (len > 0 && isspace((unsigned char)start[len - 1]))
		len--;

	char upper[TK_MAX_KEY];
	if (len >= sizeof(upper))
		len = sizeof(upper) - 1;
	for (size_t i = 0; i < len; i++)
		upper[i] = (char)toupper((unsigned char)start[i]);
	upper[len] = '\0';

	static const struct {
		const char *alias;
		const char *canon;
	} aliases[] = {
		{ "ENTER", "RETURN" },
		{ "ESC", "ESCAPE" },
		{ "PAGEUP", "PRIOR" },
		{ "PAGE_UP", "PRIOR" },
		{ "PAGEDOWN", "NEXT" },
		{ "PAGE_DOWN", "NEXT" },
	};
	for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
		if (strcmp(upper, aliases[i].alias) == 0) {
			snprintf(out, out_len, "%s", aliases[i].canon);
			return;
		}
	}
	snprintf(out, out_len, "%s", upper);
}

void tk_macro_chord(const char *raw_key, char *out, size_t out_len) {
	if (!out || out_len == 0)
		return;
	char k[TK_MAX_KEY];
	tk_macro_key_identity(raw_key, k, sizeof(k));
	if (k[0] != '\0')
		snprintf(out, out_len, "Meta + Alt + %s", k);
	else
		snprintf(out, out_len, "Meta + Alt");
}

bool tk_validate_macro(const char *raw_key, const char *text,
                       char *err_buf, size_t err_len) {
	if (err_buf && err_len > 0)
		err_buf[0] = '\0';
	char k[TK_MAX_KEY];
	tk_macro_key_identity(raw_key, k, sizeof(k));
	if (k[0] == '\0') {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len, "Key is required");
		return false;
	}
	size_t klen = strlen(k);
	if (klen > 64) {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len, "Key name too long");
		return false;
	}

	bool valid_key = true;
	if (strncmp(k, "CODE:", 5) == 0) {
		size_t dlen = klen - 5;
		if (dlen < 1 || dlen > 3)
			valid_key = false;
		for (size_t i = 5; i < klen; i++) {
			if (!isdigit((unsigned char)k[i]))
				valid_key = false;
		}
	} else {
		for (size_t i = 0; i < klen; i++) {
			unsigned char c = (unsigned char)k[i];
			if (!(isupper(c) || isdigit(c) || c == '_')) {
				valid_key = false;
				break;
			}
		}
	}
	if (!valid_key) {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len, "Invalid key name: %s", k);
		return false;
	}

	if (!text) {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len, "Text expansion cannot be empty");
		return false;
	}
	bool has_non_ws = false;
	size_t tlen = strlen(text);
	for (size_t i = 0; i < tlen; i++) {
		if (!isspace((unsigned char)text[i])) {
			has_non_ws = true;
			break;
		}
	}
	if (!has_non_ws) {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len, "Text expansion cannot be empty");
		return false;
	}
	if (tlen > TK_MAX_MACRO_TEXT) {
		if (err_buf && err_len > 0)
			snprintf(err_buf, err_len,
			         "Text exceeds maximum length of 10,000 characters");
		return false;
	}
	return true;
}

bool tk_macro_conflict(const tk_row_t *rows, size_t nrows,
                       const char *raw_key,
                       char *conflict_buf, size_t conflict_len) {
	if (conflict_buf && conflict_len > 0)
		conflict_buf[0] = '\0';
	if (!rows || nrows == 0 || !raw_key || !*raw_key)
		return false;
	char k[TK_MAX_KEY];
	tk_macro_key_identity(raw_key, k, sizeof(k));
	if (k[0] == '\0')
		return false;

	bool found = false;
	for (size_t i = 0; i < nrows; i++) {
		if (rows[i].modmask != 72u)
			continue;
		if (strncmp(rows[i].does, "Macro:", 6) == 0)
			continue;
		char rk[TK_MAX_KEY];
		tk_macro_key_identity(rows[i].key, rk, sizeof(rk));
		if (strcmp(rk, k) == 0) {
			if (conflict_buf && conflict_len > 0) {
				if (!found) {
					snprintf(conflict_buf, conflict_len, "%s", rows[i].does);
				} else {
					size_t cur = strlen(conflict_buf);
					if (cur + 3 + strlen(rows[i].does) < conflict_len) {
						snprintf(conflict_buf + cur, conflict_len - cur,
						         "; %s", rows[i].does);
					}
				}
			}
			found = true;
		}
	}
	return found;
}

size_t tk_parse_macros(const char *json_text, tk_macro_t **out_macros) {
	*out_macros = NULL;
	if (!json_text || !*json_text)
		return 0;
	tam_json_t j;
	if (!tk_json_begin_array(&j, json_text, strlen(json_text)))
		return 0;

	tk_macro_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	int r = 0;
	while (count < TK_MAX_BINDS && (r = tk_json_next_object(&j)) == 1) {
		char *raw_key = NULL;
		char *raw_desc = NULL;
		char *raw_text = NULL;

		char kname[64];
		tam_json_type_t ev;
		int mr;
		while ((mr = tk_json_next_member(&j, kname, sizeof(kname), &ev)) == 1) {
			bool str = ev == TAM_JSON_STRING;
			if (strcmp(kname, "key") == 0 && str) {
				free(raw_key);
				raw_key = tk_json_str_alloc(&j, TK_MAX_KEY);
			} else if (strcmp(kname, "description") == 0 && str) {
				free(raw_desc);
				raw_desc = tk_json_str_alloc(&j, TK_MAX_FIELD);
			} else if (strcmp(kname, "text") == 0 && str) {
				free(raw_text);
				raw_text = tk_json_str_alloc(&j, TK_MAX_MACRO_TEXT);
			} else if (!tk_json_skip_value(&j, ev)) {
				mr = -1;
				break;
			}
		}
		if (mr < 0) {
			free(raw_key);
			free(raw_desc);
			free(raw_text);
			tk_macros_free(list, count);
			return 0;
		}

		char canon_key[TK_MAX_KEY] = "";
		if (raw_key)
			tk_macro_key_identity(raw_key, canon_key, sizeof(canon_key));

		if (canon_key[0] != '\0' && raw_text && raw_text[0] != '\0') {
			tk_macro_t *m = &list[count++];
			snprintf(m->key, sizeof(m->key), "%s", canon_key);
			if (raw_desc) {
				/* Trim description */
				const char *ds = raw_desc;
				while (*ds && isspace((unsigned char)*ds))
					ds++;
				size_t dlen = strlen(ds);
				while (dlen > 0 && isspace((unsigned char)ds[dlen - 1]))
					dlen--;
				if (dlen >= sizeof(m->description))
					dlen = sizeof(m->description) - 1;
				memcpy(m->description, ds, dlen);
				m->description[dlen] = '\0';
			}
			m->text = raw_text;
			raw_text = NULL;
			int n = snprintf(m->combo, sizeof(m->combo), "Meta + Alt + %.100s", m->key);
			(void)n;
		}
		free(raw_key);
		free(raw_desc);
		free(raw_text);
	}

	if (count < TK_MAX_BINDS && r < 0) {
		tk_macros_free(list, count);
		return 0;
	}

	if (count == 0) {
		free(list);
		return 0;
	}
	*out_macros = list;
	return count;
}

void tk_macros_free(tk_macro_t *macros, size_t nmacros) {
	if (!macros)
		return;
	for (size_t i = 0; i < nmacros; i++)
		free(macros[i].text);
	free(macros);
}

char *tk_format_macros_json(const tk_macro_t *macros, size_t nmacros) {
	if (!macros || nmacros == 0)
		return strdup("[]\n");
	tam_str_t s = tam_str_new("[\n");
	if (!s)
		return NULL;
	for (size_t i = 0; i < nmacros; i++) {
		char k[TK_MAX_KEY];
		tk_macro_key_identity(macros[i].key, k, sizeof(k));
		tam_str_t next = tam_str_cat(s, "  {\n    ");
		if (!next) { tam_str_free(s); return NULL; }
		s = next;
		next = tam_str_cat_json_kv(s, "key", k);
		if (!next) { tam_str_free(s); return NULL; }
		s = next;
		next = tam_str_cat(s, ",\n    ");
		if (!next) { tam_str_free(s); return NULL; }
		s = next;
		next = tam_str_cat_json_kv(s, "description", macros[i].description);
		if (!next) { tam_str_free(s); return NULL; }
		s = next;
		next = tam_str_cat(s, ",\n    ");
		if (!next) { tam_str_free(s); return NULL; }
		s = next;
		next = tam_str_cat_json_kv(s, "text", macros[i].text ? macros[i].text : "");
		if (!next) { tam_str_free(s); return NULL; }
		s = next;
		next = tam_str_cat(s, i + 1 < nmacros ? "\n  },\n" : "\n  }\n");
		if (!next) { tam_str_free(s); return NULL; }
		s = next;
	}
	tam_str_t end = tam_str_cat(s, "]\n");
	if (!end) {
		tam_str_free(s);
		return NULL;
	}
	char *out = strdup(end);
	tam_str_free(end);
	return out;
}

size_t tk_filter_macros(const tk_macro_t *macros, size_t nmacros,
                        const char *query, tk_macro_t **out_filtered) {
	*out_filtered = NULL;
	if (!macros || nmacros == 0)
		return 0;

	char qbuf[TK_MAX_FIELD];
	snprintf(qbuf, sizeof(qbuf), "%s", query ? query : "");
	const char *words[32];
	size_t nwords = 0;
	char *saveptr = NULL;
	for (char *tok = strtok_r(qbuf, " \t\r\n", &saveptr);
	     tok && nwords < 32;
	     tok = strtok_r(NULL, " \t\r\n", &saveptr)) {
		words[nwords++] = tok;
	}

	tk_macro_t *out = calloc(nmacros, sizeof(*out));
	if (!out)
		return 0;
	size_t count = 0;

	for (size_t i = 0; i < nmacros; i++) {
		const tk_macro_t *m = &macros[i];
		bool match = true;
		for (size_t w = 0; w < nwords; w++) {
			const char *wd = words[w];
			if (!contains_icase(m->key, wd) &&
			    !contains_icase(m->description, wd) &&
			    !contains_icase(m->text, wd) &&
			    !contains_icase(m->combo, wd)) {
				match = false;
				break;
			}
		}
		if (!match)
			continue;
		out[count] = *m;
		out[count].text = strdup(m->text ? m->text : "");
		count++;
	}
	if (count == 0) {
		free(out);
		return 0;
	}
	*out_filtered = out;
	return count;
}

/* ---- Shared keyboard actions (KB11) ---- */

const char *tk_action_kind_label(enum tam_action_kind kind) {
	switch (kind) {
	case TAM_ACTION_TEXT:     return "Text";
	case TAM_ACTION_TEMPLATE: return "Template";
	case TAM_ACTION_COMMAND:  return "Command";
	case TAM_ACTION_FORWARD:  return "Forward";
	}
	return "Action";
}

void tk_action_format_trigger(const struct tam_action_trigger *trig,
                              tk_action_trigger_t *out) {
	if (!trig || !out)
		return;
	memset(out, 0, sizeof(*out));
	out->kind = trig->kind;
	out->replace = trig->replace;

	switch (trig->kind) {
	case TAM_ACTION_TRIGGER_CHORD:
		if (tam_actions_format_key(&trig->chord, out->spec, sizeof(out->spec)) < 0)
			snprintf(out->spec, sizeof(out->spec), "(invalid chord)");
		snprintf(out->label, sizeof(out->label), "Chord: %.120s (held or composer)",
		         out->spec);
		break;

	case TAM_ACTION_TRIGGER_SEQUENCE: {
		size_t pos = 0;
		size_t lpos = (size_t)snprintf(out->label, sizeof(out->label), "Sequence: ");
		for (uint8_t i = 0; i < trig->sequence.count; i++) {
			char step[64];
			if (tam_actions_format_key(&trig->sequence.steps[i],
			                           step, sizeof(step)) < 0)
				snprintf(step, sizeof(step), "?");
			if (i > 0 && pos + 1 < sizeof(out->spec))
				out->spec[pos++] = ' ';
			int n = snprintf(out->spec + pos, sizeof(out->spec) - pos, "%s", step);
			if (n > 0)
				pos += (size_t)n < sizeof(out->spec) - pos
				       ? (size_t)n : sizeof(out->spec) - pos - 1;
			if (lpos < sizeof(out->label)) {
				int ln = snprintf(out->label + lpos, sizeof(out->label) - lpos,
				                  "%s%s", i > 0 ? " -> " : "", step);
				if (ln > 0)
					lpos += (size_t)ln < sizeof(out->label) - lpos
					        ? (size_t)ln : sizeof(out->label) - lpos - 1;
			}
		}
		out->spec[pos] = '\0';
		break;
	}

	case TAM_ACTION_TRIGGER_COMPOSE: {
		size_t pos = 0;
		for (uint8_t i = 0; i < trig->compose.count; i++) {
			char sym[64];
			if (tam_keysym_to_name(trig->compose.syms[i], sym, sizeof(sym)) < 0)
				snprintf(sym, sizeof(sym), "0x%x",
				         (unsigned)trig->compose.syms[i]);
			if (i > 0 && pos + 1 < sizeof(out->spec))
				out->spec[pos++] = ' ';
			int n = snprintf(out->spec + pos, sizeof(out->spec) - pos, "%s", sym);
			if (n > 0)
				pos += (size_t)n < sizeof(out->spec) - pos
				       ? (size_t)n : sizeof(out->spec) - pos - 1;
		}
		out->spec[pos] = '\0';
		snprintf(out->label, sizeof(out->label), "Compose: %.120s", out->spec);
		break;
	}

	case TAM_ACTION_TRIGGER_TOKEN:
		snprintf(out->spec, sizeof(out->spec), "%s",
		         trig->token ? trig->token : "");
		snprintf(out->label, sizeof(out->label), "Token: %.120s + Space",
		         out->spec);
		break;
	}
}

static void append_reason(char *buf, size_t cap, const char *msg) {
	if (!buf || cap == 0 || !msg || !*msg)
		return;
	size_t cur = strlen(buf);
	size_t mlen = strlen(msg);
	if (cur == 0) {
		size_t n = mlen < cap - 1 ? mlen : cap - 1;
		memcpy(buf, msg, n);
		buf[n] = '\0';
	} else if (cur + 2 < cap) {
		size_t avail = cap - cur - 1;
		buf[cur++] = ';';
		buf[cur++] = ' ';
		avail -= 2;
		size_t n = mlen < avail ? mlen : avail;
		memcpy(buf + cur, msg, n);
		buf[cur + n] = '\0';
	}
}

void tk_action_build_unavailable(tk_action_t *action,
                                 const char *file_sha256,
                                 const char *pane_sha256) {
	if (!action)
		return;
	action->unavailable_reason[0] = '\0';

	if (action->disabled)
		append_reason(action->unavailable_reason, sizeof(action->unavailable_reason),
		              "Disabled (pending review)");

	if (action->conflict[0])
		append_reason(action->unavailable_reason, sizeof(action->unavailable_reason),
		              action->conflict);

	if (pane_sha256 && pane_sha256[0] && file_sha256 && file_sha256[0] &&
	    strcmp(pane_sha256, file_sha256) != 0) {
		append_reason(action->unavailable_reason, sizeof(action->unavailable_reason),
		              "Compositor is running an older actions file (reload needed)");
	}

	if (strcmp(action->context, "editor") == 0) {
		append_reason(action->unavailable_reason, sizeof(action->unavailable_reason),
		              "Requires a non-sensitive text editor (inactive on lock screen or password fields)");
	}

	bool has_token = false;
	for (size_t i = 0; i < action->ntriggers; i++) {
		if (action->triggers[i].kind == TAM_ACTION_TRIGGER_TOKEN)
			has_token = true;
	}
	if (has_token) {
		append_reason(action->unavailable_reason, sizeof(action->unavailable_reason),
		              "Typed token expansion requires tam-input in an eligible editor");
	}
}

void tk_actions_list_free(tk_action_t *actions, size_t count) {
	if (!actions)
		return;
	for (size_t i = 0; i < count; i++) {
		free(actions[i].triggers);
		for (size_t a = 0; a < actions[i].argc; a++)
			free(actions[i].argv[a]);
		free(actions[i].argv);
		free(actions[i].text);
	}
	free(actions);
}

void tk_undo_free(tk_undo_t *undo) {
	if (!undo)
		return;
	free(undo->before);
	free(undo->after);
	memset(undo, 0, sizeof(*undo));
}

void tk_actions_state_free(tk_actions_state_t *state) {
	if (!state)
		return;
	free(state->expected_user_raw);
	tk_actions_list_free(state->items, state->count);
	memset(state, 0, sizeof(*state));
}

static bool clone_action(const tk_action_t *src, tk_action_t *dst) {
	*dst = *src;
	dst->triggers = NULL;
	dst->text = NULL;
	dst->argv = NULL; /* filtered copies are only shown */
	dst->argc = 0;
	if (src->ntriggers > 0) {
		dst->triggers = calloc(src->ntriggers, sizeof(*dst->triggers));
		if (!dst->triggers)
			return false;
		memcpy(dst->triggers, src->triggers, src->ntriggers * sizeof(*dst->triggers));
	}
	if (src->text) {
		dst->text = strdup(src->text);
		if (!dst->text) {
			free(dst->triggers);
			dst->triggers = NULL;
			return false;
		}
	}
	return true;
}

size_t tk_filter_actions(const tk_action_t *actions, size_t count,
                         const char *query, tk_action_t **out_filtered) {
	*out_filtered = NULL;
	if (!actions || count == 0)
		return 0;

	char qbuf[TK_MAX_FIELD];
	snprintf(qbuf, sizeof(qbuf), "%s", query ? query : "");
	const char *words[32];
	size_t nwords = 0;
	char *saveptr = NULL;
	for (char *tok = strtok_r(qbuf, " \t\r\n", &saveptr);
	     tok && nwords < 32;
	     tok = strtok_r(NULL, " \t\r\n", &saveptr)) {
		words[nwords++] = tok;
	}

	tk_action_t *out = calloc(count, sizeof(*out));
	if (!out)
		return 0;
	size_t n = 0;

	for (size_t i = 0; i < count; i++) {
		const tk_action_t *a = &actions[i];
		const char *klabel = tk_action_kind_label(a->kind);
		bool match = true;
		for (size_t w = 0; w < nwords; w++) {
			const char *wd = words[w];
			if (!contains_icase(a->id, wd) &&
			    !contains_icase(a->title, wd) &&
			    !contains_icase(a->context, wd) &&
			    !contains_icase(a->all_triggers, wd) &&
			    !contains_icase(a->primary_trigger, wd) &&
			    !contains_icase(klabel, wd) &&
			    !contains_icase(a->text, wd) &&
			    !contains_icase(a->command_display, wd) &&
			    !contains_icase(a->forward_key, wd)) {
				match = false;
				break;
			}
		}
		if (!match)
			continue;
		if (!clone_action(a, &out[n])) {
			tk_actions_list_free(out, n);
			return 0;
		}
		n++;
	}

	if (n == 0) {
		free(out);
		return 0;
	}
	*out_filtered = out;
	return n;
}
