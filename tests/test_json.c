/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Unit tests for src/json.c on libtam's tam_json: escape decoding (\u and
 * surrogate pairs to UTF-8, \u0000 to U+FFFD), truncation at character
 * boundaries, JSONC comments and trailing commas, skipping, and the
 * errors that stop a read.
 */
#define _POSIX_C_SOURCE 200809L
#include "json.h"
#include "tam_keys.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Read the first member of the first object of text into out. */
static void first_string(const char *text, char *out, size_t out_len) {
	tam_json_t j;
	assert(tk_json_begin_array(&j, text, strlen(text)));
	assert(tk_json_next_object(&j) == 1);
	char k[16];
	tam_json_type_t ev;
	assert(tk_json_next_member(&j, k, sizeof(k), &ev) == 1);
	assert(ev == TAM_JSON_STRING);
	tk_json_str(&j, out, out_len);
}

static void test_escapes(void) {
	char out[64];
	first_string("[{\"s\": \"a\\n\\t\\\"\\\\\\/b\"}]", out, sizeof(out));
	assert(strcmp(out, "a\n\t\"\\/b") == 0);

	/* \u escapes become UTF-8: e-acute, euro sign, and a surrogate pair. */
	first_string("[{\"s\": \"caf\\u00e9 \\u20ac \\ud83d\\ude00\"}]", out, sizeof(out));
	assert(strcmp(out, "caf\xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80") == 0);

	/* \u0000 becomes U+FFFD, never a NUL byte. */
	first_string("[{\"s\": \"x\\u0000y\"}]", out, sizeof(out));
	assert(strcmp(out, "x\xef\xbf\xbdy") == 0);

	/* Raw UTF-8 passes through unchanged. */
	first_string("[{\"s\": \"\xc3\xa9t\xc3\xa9\"}]", out, sizeof(out));
	assert(strcmp(out, "\xc3\xa9t\xc3\xa9") == 0);
}

static void test_truncation(void) {
	/* Room for 3 bytes + NUL: "ab" fits, the 2-byte e-acute does not. */
	char out[4];
	first_string("[{\"s\": \"ab\xc3\xa9z\"}]", out, sizeof(out));
	assert(strcmp(out, "ab") == 0);

	tam_json_t j;
	const char *text = "[{\"s\": \"\xe2\x82\xac\xe2\x82\xac\"}]";
	assert(tk_json_begin_array(&j, text, strlen(text)));
	assert(tk_json_next_object(&j) == 1);
	char k[8];
	tam_json_type_t ev;
	assert(tk_json_next_member(&j, k, sizeof(k), &ev) == 1);
	char *s = tk_json_str_alloc(&j, 4);
	assert(s && strcmp(s, "\xe2\x82\xac") == 0);
	free(s);
}

static void test_jsonc_and_skipping(void) {
	const char *text =
		"// bindings\n"
		"[ 7, \"x\", [1, {\"a\": 2}],\n"
		"  { /* one */ \"a\": [1, \"]}\", {\"b\": null}], \"k\": \"v\", },\n"
		"]\n";
	tam_json_t j;
	assert(tk_json_begin_array(&j, text, strlen(text)));
	assert(tk_json_next_object(&j) == 1); /* 7, "x" and [...] skipped */
	char k[16], v[16] = "";
	tam_json_type_t ev;
	int m;
	while ((m = tk_json_next_member(&j, k, sizeof(k), &ev)) == 1) {
		if (strcmp(k, "k") == 0 && ev == TAM_JSON_STRING)
			tk_json_str(&j, v, sizeof(v));
		else
			assert(tk_json_skip_value(&j, ev));
	}
	assert(m == 0 && strcmp(v, "v") == 0);
	assert(tk_json_next_object(&j) == 0);
	assert(tk_json_error()[0] == '\0');
}

static void test_errors(void) {
	tam_json_t j;
	/* Not an array. */
	assert(!tk_json_begin_array(&j, "{}", 2));
	assert(strstr(tk_json_error(), "array"));

	/* Unterminated string, bad escape, and text after the array. */
	const char *bad[] = {
		"[{\"s\": \"unterminated}]",
		"[{\"s\": \"bad \\u12g4\"}]",
		"[{\"s\": \"x\"}] tail",
		"[{s: 'json5'}]",
	};
	for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		int r = 0;
		if (tk_json_begin_array(&j, bad[i], strlen(bad[i]))) {
			while ((r = tk_json_next_object(&j)) == 1) {
				char k[8];
				tam_json_type_t ev;
				int m;
				while ((m = tk_json_next_member(&j, k, sizeof(k), &ev)) == 1)
					(void)tk_json_skip_value(&j, ev);
				if (m < 0) {
					r = -1;
					break;
				}
			}
		} else {
			r = -1;
		}
		assert(r == -1);
		assert(strncmp(tk_json_error(), "line 1", 6) == 0);
	}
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

	/* A file that is not JSONC loads nothing and says why. */
	n = tk_parse_macros("[{\"key\":\"S\",\"text\":\"a\"} x]", &macros);
	assert(n == 0 && macros == NULL);
	assert(strncmp(tk_json_error(), "line 1", 6) == 0);
}

int main(void) {
	test_escapes();
	test_truncation();
	test_jsonc_and_skipping();
	test_errors();
	test_macro_unicode();
	printf("test_json: all checks passed\n");
	return 0;
}
