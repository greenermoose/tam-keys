/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * JSON reading for the catalog, macro and binding files, on libtam's
 * tam_json pull reader in JSONC mode: comments and trailing commas are
 * accepted; anything else that is not JSON stops the read, and
 * tk_json_error() says where. Each file is an array of objects.
 */
#ifndef TK_JSON_H
#define TK_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <tam_json.h>

/* Open text as JSONC and step into its top-level array. False (with
 * tk_json_error() set) when it is not JSONC or not an array. */
bool tk_json_begin_array(tam_json_t *j, const char *text, size_t len);

/*
 * Step to the next object in the array: 1 inside an object, 0 after the
 * array and the end of input, -1 on an error. Elements that are not
 * objects are skipped.
 */
int tk_json_next_object(tam_json_t *j);

/*
 * Step to the next member of the current object: 1 with its name in kname
 * (clipped to klen - 1 bytes) and its value's event in *ev, 0 at the end of
 * the object, -1 on an error. An object or array value must be passed to
 * tk_json_skip_value before the next call.
 */
int tk_json_next_member(tam_json_t *j, char *kname, size_t klen,
                        tam_json_type_t *ev);

/* Skip the object or array value whose start was just read. Scalars need
 * no skipping. False on an error. */
bool tk_json_skip_value(tam_json_t *j, tam_json_type_t ev);

/* Copy the current string into out, decoding escapes; text that does not
 * fit in out_len - 1 bytes is dropped at a UTF-8 character boundary. */
void tk_json_str(const tam_json_t *j, char *out, size_t out_len);

/* As tk_json_str, but allocated (at most max_len bytes). NULL on ENOMEM. */
char *tk_json_str_alloc(const tam_json_t *j, size_t max_len);

/* The current number as an integer: false unless it is a whole decimal
 * number in range. */
bool tk_json_i64(const tam_json_t *j, int64_t *out);

/* Why the last read stopped ("line 3: expected ',' or ']'"), or "" when
 * it did not fail. */
const char *tk_json_error(void);

#endif /* TK_JSON_H */
