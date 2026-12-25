/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * State of tam-pane's one-handed composer, built from its `chord.*` event
 * lines. Only what the composer itself shows is read; typed text is never
 * sent to us.
 */
#include "tam_keys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* tam-pane holds `next` in a 256-byte buffer, so this length means cut. */
#define NEXT_CUT_LEN 255u

/* Copy the escaped field `name` into out, unescaped. Returns the unescaped
 * length, which may exceed what fits. */
static size_t field(const char *line, const char *name, char *out, size_t cap) {
	size_t nlen = strlen(name), len = 0;
	out[0] = '\0';
	for (const char *p = strchr(line, '\t'); p; p = strchr(p, '\t')) {
		p++;
		if (strncmp(p, name, nlen) != 0 || p[nlen] != '=')
			continue;
		for (p += nlen + 1; *p && *p != '\t'; p++) {
			char c = *p;
			if (c == '\\' && p[1]) {
				c = *++p;
				c = c == 't' ? '\t' : c == 'n' ? '\n' : c == 'r' ? '\r' : c;
			}
			if (len + 1 < cap) {
				out[len] = c;
				out[len + 1] = '\0';
			}
			len++;
		}
		break;
	}
	return len;
}

static bool key_char(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		(c >= '0' && c <= '9') || c == '_' || c == '+';
}

/* A comma starts the next item only when a key name and ':' follow, so a
 * title may contain commas. */
static const char *item_end(const char *p) {
	for (const char *c = strchr(p, ','); c; c = strchr(c + 1, ',')) {
		const char *k = c + 1;
		while (key_char(*k))
			k++;
		if (k > c + 1 && *k == ':')
			return c;
	}
	return p + strlen(p);
}

static void parse_next(tk_composer_t *out, const char *text, bool cut) {
	for (const char *p = text; *p && out->nnext < TK_COMPOSER_MAX_NEXT;) {
		const char *end = item_end(p);
		const char *colon = memchr(p, ':', (size_t)(end - p));
		/* The last item of a cut list may be incomplete. */
		if (cut && !*end)
			break;
		if (colon) {
			tk_composer_next_t *n = &out->next[out->nnext++];
			snprintf(n->key, sizeof(n->key), "%.*s", (int)(colon - p), p);
			snprintf(n->label, sizeof(n->label), "%.*s",
			         (int)(end - colon - 1), colon + 1);
		}
		p = *end ? end + 1 : end;
	}
}

void tk_composer_clear(tk_composer_t *composer) {
	memset(composer, 0, sizeof(*composer));
}

bool tk_composer_apply(tk_composer_t *composer, const char *line) {
	static const char prefix[] = "event\tchord.";
	if (strncmp(line, prefix, sizeof(prefix) - 1) != 0)
		return false;
	const char *kind = line + sizeof(prefix) - 1;
	tk_composer_t next;
	tk_composer_clear(&next);
	if (strncmp(kind, "start\t", 6) == 0 || strncmp(kind, "update\t", 7) == 0) {
		field(line, "mode", next.mode, sizeof(next.mode));
		next.active = strcmp(next.mode, "pluripotent") == 0 ||
			strcmp(next.mode, "building") == 0 ||
			strcmp(next.mode, "sequence") == 0;
	}
	if (next.active) {
		char number[32], list[512];
		field(line, "chord", next.chord, sizeof(next.chord));
		field(line, "filter", next.filter, sizeof(next.filter));
		field(line, "sequence", next.sequence, sizeof(next.sequence));
		field(line, "matches", number, sizeof(number));
		next.matches = strtoul(number, NULL, 10);
		size_t len = field(line, "next", list, sizeof(list));
		parse_next(&next, list, len >= NEXT_CUT_LEN);
	} else {
		tk_composer_clear(&next);
	}
	bool changed = memcmp(composer, &next, sizeof(next)) != 0;
	*composer = next;
	return changed;
}

bool tk_composer_feed(tk_composer_stream_t *stream, tk_composer_t *composer,
                      const char *bytes, size_t n) {
	bool changed = false;
	for (size_t i = 0; i < n; i++) {
		if (bytes[i] != '\n') {
			if (stream->len + 1 < sizeof(stream->line))
				stream->line[stream->len++] = bytes[i];
			else
				stream->overlong = true;
			continue;
		}
		stream->line[stream->len] = '\0';
		if (!stream->overlong)
			changed |= tk_composer_apply(composer, stream->line);
		stream->len = 0;
		stream->overlong = false;
	}
	return changed;
}
