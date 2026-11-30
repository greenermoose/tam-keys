/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * JSON reading on libtam's tam_json (see json.h). One reader for every
 * parser, so escapes, limits and errors behave the same for bindings,
 * catalog metadata and macros.
 */
#define _POSIX_C_SOURCE 200809L
#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char g_error[160];

static bool fail(const tam_json_t *j, const char *what) {
	tam_json_error_t e = tam_json_error(j);
	if (e.reason)
		snprintf(g_error, sizeof(g_error), "line %zu: %s", e.line, e.reason);
	else
		snprintf(g_error, sizeof(g_error), "%s", what);
	return false;
}

const char *tk_json_error(void) {
	return g_error;
}

bool tk_json_begin_array(tam_json_t *j, const char *text, size_t len) {
	g_error[0] = '\0';
	tam_json_opts_t opts = {TAM_JSON_JSONC, 0};
	if (!text || tam_json_init(j, text, len, &opts) != 0) {
		snprintf(g_error, sizeof(g_error), "cannot read the text");
		return false;
	}
	tam_json_type_t ev = tam_json_next(j);
	if (ev == TAM_JSON_ERROR)
		return fail(j, "not JSON");
	if (ev != TAM_JSON_ARRAY_START) {
		snprintf(g_error, sizeof(g_error), "line 1: expected a JSON array");
		return false;
	}
	return true;
}

int tk_json_next_object(tam_json_t *j) {
	for (;;) {
		tam_json_type_t ev = tam_json_next(j);
		switch (ev) {
		case TAM_JSON_OBJECT_START:
			return 1;
		case TAM_JSON_ARRAY_END:
			/* The array must be the whole input. */
			if (tam_json_next(j) != TAM_JSON_END)
				return fail(j, "text after the array") ? 0 : -1;
			return 0;
		case TAM_JSON_ARRAY_START:
			if (!tk_json_skip_value(j, ev))
				return -1;
			break;
		case TAM_JSON_STRING:
		case TAM_JSON_NUMBER:
		case TAM_JSON_TRUE:
		case TAM_JSON_FALSE:
		case TAM_JSON_NULL:
			break; /* not an object: skip it */
		default:
			fail(j, "unexpected end of input");
			return -1;
		}
	}
}

int tk_json_next_member(tam_json_t *j, char *kname, size_t klen,
                        tam_json_type_t *ev) {
	tam_json_type_t k = tam_json_next(j);
	if (k == TAM_JSON_OBJECT_END)
		return 0;
	if (k != TAM_JSON_KEY) {
		fail(j, "expected a member name");
		return -1;
	}
	tk_json_str(j, kname, klen);
	*ev = tam_json_next(j);
	if (*ev == TAM_JSON_ERROR || *ev == TAM_JSON_END) {
		fail(j, "expected a value");
		return -1;
	}
	return 1;
}

bool tk_json_skip_value(tam_json_t *j, tam_json_type_t ev) {
	if (ev != TAM_JSON_OBJECT_START && ev != TAM_JSON_ARRAY_START)
		return true;
	if (tam_json_skip(j) != 0)
		return fail(j, "bad nested value");
	return true;
}

/* Bytes of s[0..len) that fit in max bytes without splitting a UTF-8
 * character. */
static size_t clip_utf8(const char *s, size_t len, size_t max) {
	if (len <= max)
		return len;
	size_t n = max;
	while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80)
		n--;
	return n;
}

/* Decode the current string; \u0000 becomes U+FFFD, so the text never
 * holds a NUL byte. Allocated; NULL on ENOMEM or a non-string. */
static char *decode(const tam_json_t *j, size_t *out_len) {
	size_t n = 0;
	char *s = tam_json_string_dup(j, &n);
	if (!s)
		return NULL;
	size_t nuls = 0;
	for (size_t i = 0; i < n; i++)
		nuls += s[i] == '\0';
	if (nuls > 0) {
		char *r = malloc(n + 2 * nuls + 1);
		if (!r) {
			free(s);
			return NULL;
		}
		size_t o = 0;
		for (size_t i = 0; i < n; i++) {
			if (s[i] == '\0') {
				memcpy(r + o, "\xef\xbf\xbd", 3);
				o += 3;
			} else {
				r[o++] = s[i];
			}
		}
		r[o] = '\0';
		free(s);
		s = r;
		n = o;
	}
	*out_len = n;
	return s;
}

void tk_json_str(const tam_json_t *j, char *out, size_t out_len) {
	if (!out || out_len == 0)
		return;
	out[0] = '\0';
	size_t n = 0;
	char *full = decode(j, &n);
	if (!full)
		return;
	size_t keep = clip_utf8(full, n, out_len - 1);
	memcpy(out, full, keep);
	out[keep] = '\0';
	free(full);
}

char *tk_json_str_alloc(const tam_json_t *j, size_t max_len) {
	size_t n = 0;
	char *full = decode(j, &n);
	if (!full)
		return NULL;
	size_t keep = clip_utf8(full, n, max_len);
	full[keep] = '\0';
	return full;
}

bool tk_json_i64(const tam_json_t *j, int64_t *out) {
	return tam_json_i64(j, out) == 0;
}
