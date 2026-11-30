/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Built-in shortcut metadata catalog and optional user JSON catalog parser
 * ($XDG_CONFIG_HOME/tamlinux/keybindings-metadata.json).
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include "json.h"
#include "catalog_data.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

size_t tk_parse_custom_catalog(const char *json_text,
                               tk_custom_catalog_entry_t **out_entries) {
	*out_entries = NULL;
	if (!json_text || !*json_text)
		return 0;
	size_t slen = strlen(json_text);
	if (slen == 0 || slen > TK_MAX_TEXT)
		return 0;

	tam_json_t j;
	if (!tk_json_begin_array(&j, json_text, slen))
		return 0;

	tk_custom_catalog_entry_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	int r = 0;
	while (count < TK_MAX_BINDS && (r = tk_json_next_object(&j)) == 1) {
		tk_custom_catalog_entry_t item;
		memset(&item, 0, sizeof(item));
		bool has_mask = false, has_key = false, has_disp = false,
		     has_arg = false, has_act = false, has_why = false,
		     has_mnem = false;

		char kname[64];
		tam_json_type_t ev;
		int m;
		while ((m = tk_json_next_member(&j, kname, sizeof(kname), &ev)) == 1) {
			bool str = ev == TAM_JSON_STRING;
			int64_t v;
			if (strcmp(kname, "mask") == 0 && ev == TAM_JSON_NUMBER &&
			    tk_json_i64(&j, &v)) {
				item.mask = (uint32_t)v;
				has_mask = true;
			} else if (strcmp(kname, "key") == 0 && str) {
				tk_json_str(&j, item.key, sizeof(item.key));
				has_key = true;
			} else if (strcmp(kname, "dispatcher") == 0 && str) {
				tk_json_str(&j, item.dispatcher, sizeof(item.dispatcher));
				has_disp = true;
			} else if (strcmp(kname, "arg") == 0 && str) {
				tk_json_str(&j, item.arg, sizeof(item.arg));
				has_arg = true;
			} else if (strcmp(kname, "action") == 0 && str) {
				tk_json_str(&j, item.action, sizeof(item.action));
				has_act = true;
			} else if (strcmp(kname, "why") == 0 && str) {
				tk_json_str(&j, item.why, sizeof(item.why));
				has_why = true;
			} else if (strcmp(kname, "mnemonic") == 0 && str) {
				tk_json_str(&j, item.mnemonic, sizeof(item.mnemonic));
				has_mnem = true;
			} else if (!tk_json_skip_value(&j, ev)) {
				m = -1;
				break;
			}
		}
		if (m < 0) {
			free(list);
			return 0;
		}

		if (has_mask && has_key && has_disp && has_arg &&
		    has_act && has_why && has_mnem) {
			list[count++] = item;
		}
	}
	if (count < TK_MAX_BINDS && r < 0) {
		free(list);
		return 0;
	}

	if (count == 0) {
		free(list);
		return 0;
	}
	*out_entries = list;
	return count;
}

const tk_custom_catalog_entry_t *tk_find_custom_metadata(
	const tk_custom_catalog_entry_t *custom, size_t ncustom,
	uint32_t modmask, const char *key,
	const char *dispatcher, const char *arg) {
	if (!custom || ncustom == 0 || !key || !*key ||
	    !dispatcher || !*dispatcher || !arg || !*arg)
		return NULL;
	for (size_t i = 0; i < ncustom; i++) {
		if (custom[i].mask == modmask &&
		    strcasecmp(custom[i].key, key) == 0 &&
		    strcmp(custom[i].dispatcher, dispatcher) == 0 &&
		    strcmp(custom[i].arg, arg) == 0)
			return &custom[i];
	}
	return NULL;
}

const tk_catalog_entry_t *tk_find_builtin_metadata(uint32_t modmask,
                                                   const char *key,
                                                   const char *dispatcher,
                                                   const char *arg) {
	if (!key || !*key || !dispatcher || !*dispatcher || !arg || !*arg)
		return NULL;
	for (size_t i = 0; i < tk_builtin_catalog_count; i++) {
		const tk_catalog_entry_t *item = &tk_builtin_catalog[i];
		if (item->mask == modmask &&
		    strcasecmp(item->key, key) == 0 &&
		    strcmp(item->dispatcher, dispatcher) == 0 &&
		    strcmp(item->arg, arg) == 0)
			return item;
	}
	return NULL;
}
