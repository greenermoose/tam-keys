/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Minimal JSON scanning helpers shared by the catalog, macro and binding
 * parsers. They read strings and skip values; they build no tree.
 */
#ifndef TK_JSON_H
#define TK_JSON_H

#include <stddef.h>

/* Skip JSON whitespace. */
const char *tk_json_skip_ws(const char *p);

/*
 * Parse the JSON string at p (which must start with '"') into out, decoding
 * escapes (\uXXXX and surrogate pairs become UTF-8). Text that does not fit
 * in out_len - 1 bytes is dropped at a UTF-8 character boundary. out may be
 * NULL to skip the string. Returns the position after the closing quote, or
 * NULL when the string is malformed.
 */
const char *tk_json_parse_str(const char *p, char *out, size_t out_len);

/*
 * As tk_json_parse_str, but allocates *out (keeping at most max_len bytes,
 * cut at a character boundary). out may be NULL to skip the string.
 */
const char *tk_json_parse_str_alloc(const char *p, char **out, size_t max_len);

/* Skip one JSON value (string, object, array or scalar). NULL if malformed. */
const char *tk_json_skip_value(const char *p);

#endif /* TK_JSON_H */
