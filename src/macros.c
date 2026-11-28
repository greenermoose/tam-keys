/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Text macro model: key identity, conflict checks, validation, JSON parsing
 * and formatting, ported from KeybindingsModel.js.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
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

static const char *skip_ws(const char *p) {
	while (*p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
		p++;
	return p;
}

static const char *parse_str_alloc(const char *p, char **out, size_t max_len) {
	if (out)
		*out = NULL;
	if (*p != '"')
		return NULL;
	p++;
	tam_str_t s = tam_str_new("");
	if (!s)
		return NULL;
	while (*p && *p != '"') {
		char c = *p;
		if (c == '\\') {
			p++;
			if (!*p) {
				tam_str_free(s);
				return NULL;
			}
			c = *p;
			if (c == 'n')
				c = '\n';
			else if (c == 'r')
				c = '\r';
			else if (c == 't')
				c = '\t';
			else if (c == 'u' && isxdigit((unsigned char)p[1]) &&
			         isxdigit((unsigned char)p[2]) &&
			         isxdigit((unsigned char)p[3]) &&
			         isxdigit((unsigned char)p[4])) {
				char hex[5] = { p[1], p[2], p[3], p[4], '\0' };
				unsigned int cp = (unsigned int)strtoul(hex, NULL, 16);
				p += 4;
				if (cp > 0 && cp < 0x80)
					c = (char)cp;
				else
					c = '?';
			}
		}
		if (tam_str_len(s) < max_len) {
			tam_str_t next = tam_str_cat_len(s, &c, 1);
			if (!next) {
				tam_str_free(s);
				return NULL;
			}
			s = next;
		}
		p++;
	}
	if (*p != '"') {
		tam_str_free(s);
		return NULL;
	}
	if (out)
		*out = strdup(s);
	tam_str_free(s);
	return p + 1;
}

static const char *skip_val(const char *p);

static const char *skip_comp(const char *p, char open_ch, char close_ch) {
	p++;
	int depth = 1;
	while (*p && depth > 0) {
		if (*p == '"') {
			p = parse_str_alloc(p, NULL, 0);
			if (!p)
				return NULL;
		} else if (*p == open_ch) {
			depth++;
			p++;
		} else if (*p == close_ch) {
			depth--;
			p++;
		} else {
			p++;
		}
	}
	return depth == 0 ? p : NULL;
}

static const char *skip_val(const char *p) {
	p = skip_ws(p);
	if (*p == '"')
		return parse_str_alloc(p, NULL, 0);
	if (*p == '{')
		return skip_comp(p, '{', '}');
	if (*p == '[')
		return skip_comp(p, '[', ']');
	while (*p && *p != ',' && *p != '}' && *p != ']' &&
	       *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
		p++;
	return p;
}

size_t tk_parse_macros(const char *json_text, tk_macro_t **out_macros) {
	*out_macros = NULL;
	if (!json_text || !*json_text)
		return 0;
	const char *p = skip_ws(json_text);
	if (*p != '[')
		return 0;
	p++;

	tk_macro_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	while (*p && count < TK_MAX_BINDS) {
		p = skip_ws(p);
		if (*p == ']') {
			p++;
			break;
		}
		if (*p == ',') {
			p++;
			continue;
		}
		if (*p != '{') {
			const char *next = skip_val(p);
			if (!next || next == p) {
				tk_macros_free(list, count);
				return 0;
			}
			p = skip_ws(next);
			if (*p != ',' && *p != ']') {
				tk_macros_free(list, count);
				return 0;
			}
			continue;
		}
		p++;

		char *raw_key = NULL;
		char *raw_desc = NULL;
		char *raw_text = NULL;

		while (*p) {
			p = skip_ws(p);
			if (*p == '}') {
				p++;
				break;
			}
			if (*p == ',') {
				p++;
				continue;
			}
			char *kname = NULL;
			p = parse_str_alloc(p, &kname, 64);
			if (!p || !kname) {
				free(kname);
				free(raw_key);
				free(raw_desc);
				free(raw_text);
				tk_macros_free(list, count);
				return 0;
			}
			p = skip_ws(p);
			if (*p != ':') {
				free(kname);
				free(raw_key);
				free(raw_desc);
				free(raw_text);
				tk_macros_free(list, count);
				return 0;
			}
			p = skip_ws(p + 1);

			if (strcmp(kname, "key") == 0 && *p == '"') {
				free(raw_key);
				p = parse_str_alloc(p, &raw_key, TK_MAX_KEY);
			} else if (strcmp(kname, "description") == 0 && *p == '"') {
				free(raw_desc);
				p = parse_str_alloc(p, &raw_desc, TK_MAX_FIELD);
			} else if (strcmp(kname, "text") == 0 && *p == '"') {
				free(raw_text);
				p = parse_str_alloc(p, &raw_text, TK_MAX_MACRO_TEXT);
			} else {
				p = skip_val(p);
			}
			free(kname);
			if (!p) {
				free(raw_key);
				free(raw_desc);
				free(raw_text);
				tk_macros_free(list, count);
				return 0;
			}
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
