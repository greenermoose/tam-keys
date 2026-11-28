/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Unit tests for src/json.c: escape decoding (including \u and surrogate
 * pairs to UTF-8), truncation at character boundaries, and value skipping.
 */
#define _POSIX_C_SOURCE 200809L
#include "json.h"
#include "tam_keys.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_escapes(void) {
	char out[64];
	const char *end = tk_json_parse_str(
		"\"a\\n\\t\\\"\\\\\\/b\" rest", out, sizeof(out));
	assert(end && strcmp(end, " rest") == 0);
	assert(strcmp(out, "a\n\t\"\\/b") == 0);

	/* \u escapes become UTF-8: e-acute, euro sign, and a surrogate pair. */
	end = tk_json_parse_str("\"caf\\u00e9 \\u20ac \\ud83d\\ude00\"", out,
	                        sizeof(out));
	assert(end);
	assert(strcmp(out, "caf\xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80") == 0);

	/* A lone surrogate and \u0000 become U+FFFD, never a NUL byte. */
	end = tk_json_parse_str("\"x\\ud800y\\u0000\"", out, sizeof(out));
	assert(end);
	assert(strcmp(out, "x\xef\xbf\xbdy\xef\xbf\xbd") == 0);

	/* Raw UTF-8 passes through unchanged. */
	end = tk_json_parse_str("\"\xc3\xa9t\xc3\xa9\"", out, sizeof(out));
	assert(end && strcmp(out, "\xc3\xa9t\xc3\xa9") == 0);
}

static void test_malformed(void) {
	char out[16];
	assert(tk_json_parse_str("\"unterminated", out, sizeof(out)) == NULL);
	assert(tk_json_parse_str("\"bad \\u12g4\"", out, sizeof(out)) == NULL);
	assert(tk_json_parse_str("not a string", out, sizeof(out)) == NULL);
	assert(tk_json_parse_str("\"trailing backslash\\", out, sizeof(out)) ==
	       NULL);
}

static void test_truncation(void) {
	/* "ab" then a 2-byte character: with room for 3 bytes + NUL only
	 * "ab" fits whole... the e-acute (2 bytes) would need 5. */
	char out[4];
	const char *end = tk_json_parse_str("\"ab\xc3\xa9z\"", out, sizeof(out));
	assert(end && *end == '\0');
	assert(strcmp(out, "ab") == 0);

	char *s = NULL;
	end = tk_json_parse_str_alloc("\"\xe2\x82\xac\xe2\x82\xac\" tail", &s, 4);
	assert(end && strcmp(end, " tail") == 0);
	assert(s && strcmp(s, "\xe2\x82\xac") == 0);
	free(s);

	s = NULL;
	end = tk_json_parse_str_alloc("\"\"", &s, 10);
	assert(end && s && s[0] == '\0');
	free(s);

	/* Skipping (out == NULL) still validates and advances. */
	end = tk_json_parse_str_alloc("\"skip \\u00e9\",", NULL, 0);
	assert(end && *end == ',');
}

static void test_skip_value(void) {
	const char *p = tk_json_skip_value(
		"  {\"a\": [1, \"]}\", {\"b\": null}], \"c\": \"}\"} , next");
	assert(p && strcmp(p, " , next") == 0);
	p = tk_json_skip_value("123.5e3]");
	assert(p && *p == ']');
	p = tk_json_skip_value("\"str\"x");
	assert(p && *p == 'x');
	assert(tk_json_skip_value("[1, 2") == NULL);
}

static void test_macro_unicode(void) {
	tk_macro_t *macros = NULL;
	size_t n = tk_parse_macros(
		"[{\"key\":\"S\",\"description\":\"Sig\","
		"\"text\":\"Caf\\u00e9 \\u2014 Fred\"}]",
		&macros);
	assert(n == 1);
	assert(strcmp(macros[0].text, "Caf\xc3\xa9 \xe2\x80\x94 Fred") == 0);
	tk_macros_free(macros, n);
}

int main(void) {
	test_escapes();
	test_malformed();
	test_truncation();
	test_skip_value();
	test_macro_unicode();
	printf("test_json: all checks passed\n");
	return 0;
}
