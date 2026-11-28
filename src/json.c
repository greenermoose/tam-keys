/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Minimal JSON scanning helpers (see json.h). One decoder for every parser,
 * so escapes and limits behave the same for bindings, catalog metadata and
 * macros.
 */
#define _POSIX_C_SOURCE 200809L
#include "json.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

const char *tk_json_skip_ws(const char *p) {
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
		p++;
	return p;
}

static int hex4(const char *p, uint32_t *out) {
	uint32_t v = 0;
	for (int i = 0; i < 4; i++) {
		char c = p[i];
		v <<= 4;
		if (c >= '0' && c <= '9')
			v |= (uint32_t)(c - '0');
		else if (c >= 'a' && c <= 'f')
			v |= (uint32_t)(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F')
			v |= (uint32_t)(c - 'A' + 10);
		else
			return 0;
	}
	*out = v;
	return 1;
}

static size_t utf8_encode(uint32_t cp, char buf[4]) {
	if (cp < 0x80) {
		buf[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		buf[0] = (char)(0xC0 | (cp >> 6));
		buf[1] = (char)(0x80 | (cp & 0x3F));
		return 2;
	}
	if (cp < 0x10000) {
		buf[0] = (char)(0xE0 | (cp >> 12));
		buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
		buf[2] = (char)(0x80 | (cp & 0x3F));
		return 3;
	}
	buf[0] = (char)(0xF0 | (cp >> 18));
	buf[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
	buf[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
	buf[3] = (char)(0x80 | (cp & 0x3F));
	return 4;
}

/* Length of the UTF-8 sequence a lead byte starts (1 for stray bytes). */
static size_t utf8_seq_len(unsigned char c) {
	if (c < 0x80)
		return 1;
	if ((c & 0xE0) == 0xC0)
		return 2;
	if ((c & 0xF0) == 0xE0)
		return 3;
	if ((c & 0xF8) == 0xF0)
		return 4;
	return 1;
}

/*
 * Decode the next unit of a JSON string body at *pp into buf. Returns the
 * number of bytes produced (0 at the closing quote), or -1 if malformed.
 * A raw multi-byte UTF-8 character is returned whole, so callers can stop
 * at character boundaries.
 */
static int next_unit(const char **pp, char buf[4]) {
	const char *p = *pp;
	if (*p == '"')
		return 0;
	if (*p == '\0')
		return -1;
	if (*p != '\\') {
		size_t n = utf8_seq_len((unsigned char)*p);
		size_t k = 0;
		while (k < n && p[k] && p[k] != '"') {
			buf[k] = p[k];
			k++;
		}
		if (k == 0)
			k = 1, buf[0] = *p;
		*pp = p + k;
		return (int)k;
	}
	p++;
	char c = *p;
	if (c == '\0')
		return -1;
	p++;
	switch (c) {
	case 'n': buf[0] = '\n'; break;
	case 'r': buf[0] = '\r'; break;
	case 't': buf[0] = '\t'; break;
	case 'b': buf[0] = '\b'; break;
	case 'f': buf[0] = '\f'; break;
	case 'u': {
		uint32_t cp = 0;
		if (!hex4(p, &cp))
			return -1;
		p += 4;
		if (cp >= 0xD800 && cp <= 0xDBFF) {
			uint32_t lo = 0;
			if (p[0] == '\\' && p[1] == 'u' && hex4(p + 2, &lo) &&
			    lo >= 0xDC00 && lo <= 0xDFFF) {
				p += 6;
				cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
			} else {
				cp = 0xFFFD;
			}
		} else if (cp >= 0xDC00 && cp <= 0xDFFF) {
			cp = 0xFFFD;
		} else if (cp == 0) {
			cp = 0xFFFD; /* keep C strings intact */
		}
		*pp = p;
		return (int)utf8_encode(cp, buf);
	}
	default: /* '"', '\\', '/' and anything else map to themselves */
		buf[0] = c;
		break;
	}
	*pp = p;
	return 1;
}

const char *tk_json_parse_str(const char *p, char *out, size_t out_len) {
	if (!p || *p != '"')
		return NULL;
	p++;
	size_t oi = 0;
	bool full = false;
	for (;;) {
		char buf[4];
		int n = next_unit(&p, buf);
		if (n < 0)
			return NULL;
		if (n == 0)
			break;
		if (!out || full)
			continue;
		if (oi + (size_t)n + 1 > out_len) {
			full = true;
			continue;
		}
		memcpy(out + oi, buf, (size_t)n);
		oi += (size_t)n;
	}
	if (out && out_len > 0)
		out[oi] = '\0';
	return p + 1;
}

const char *tk_json_parse_str_alloc(const char *p, char **out, size_t max_len) {
	if (out)
		*out = NULL;
	if (!p || *p != '"')
		return NULL;
	p++;
	char *buf = NULL;
	size_t len = 0, cap = 0;
	bool full = false;
	for (;;) {
		char u[4];
		int n = next_unit(&p, u);
		if (n < 0) {
			free(buf);
			return NULL;
		}
		if (n == 0)
			break;
		if (!out || full)
			continue;
		if (len + (size_t)n > max_len) {
			full = true;
			continue;
		}
		if (len + (size_t)n + 1 > cap) {
			size_t ncap = cap ? cap * 2 : 64;
			while (ncap < len + (size_t)n + 1)
				ncap *= 2;
			char *nb = realloc(buf, ncap);
			if (!nb) {
				free(buf);
				return NULL;
			}
			buf = nb;
			cap = ncap;
		}
		memcpy(buf + len, u, (size_t)n);
		len += (size_t)n;
	}
	if (out) {
		if (!buf) {
			buf = strdup("");
			if (!buf)
				return NULL;
		} else {
			buf[len] = '\0';
		}
		*out = buf;
	}
	return p + 1;
}

static const char *skip_compound(const char *p, char open_ch, char close_ch) {
	p++;
	int depth = 1;
	while (*p && depth > 0) {
		if (*p == '"') {
			p = tk_json_parse_str(p, NULL, 0);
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

const char *tk_json_skip_value(const char *p) {
	p = tk_json_skip_ws(p);
	if (*p == '"')
		return tk_json_parse_str(p, NULL, 0);
	if (*p == '{')
		return skip_compound(p, '{', '}');
	if (*p == '[')
		return skip_compound(p, '[', ']');
	while (*p && *p != ',' && *p != '}' && *p != ']' &&
	       *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
		p++;
	return p;
}
