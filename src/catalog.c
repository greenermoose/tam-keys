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

	const char *p = tk_json_skip_ws(json_text);
	if (*p != '[')
		return 0;
	p++;

	tk_custom_catalog_entry_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	while (*p && count < TK_MAX_BINDS) {
		p = tk_json_skip_ws(p);
		if (*p == ']') {
			p++;
			break;
		}
		if (*p == ',') {
			p++;
			continue;
		}
		if (*p != '{') {
			const char *next = tk_json_skip_value(p);
			if (!next || next == p) {
				free(list);
				return 0;
			}
			p = tk_json_skip_ws(next);
			if (*p != ',' && *p != ']') {
				free(list);
				return 0;
			}
			continue;
		}
		p++;

		tk_custom_catalog_entry_t item;
		memset(&item, 0, sizeof(item));
		bool has_mask = false, has_key = false, has_disp = false,
		     has_arg = false, has_act = false, has_why = false,
		     has_mnem = false;

		while (*p) {
			p = tk_json_skip_ws(p);
			if (*p == '}') {
				p++;
				break;
			}
			if (*p == ',') {
				p++;
				continue;
			}
			char kname[64] = "";
			p = tk_json_parse_str(p, kname, sizeof(kname));
			if (!p) {
				free(list);
				return 0;
			}
			p = tk_json_skip_ws(p);
			if (*p != ':') {
				free(list);
				return 0;
			}
			p = tk_json_skip_ws(p + 1);

			if (strcmp(kname, "mask") == 0 &&
			    (isdigit((unsigned char)*p) || *p == '-')) {
				char *end = NULL;
				long v = strtol(p, &end, 10);
				if (end && end != p) {
					item.mask = (uint32_t)v;
					has_mask = true;
					p = end;
				} else {
					p = tk_json_skip_value(p);
				}
			} else if (strcmp(kname, "key") == 0 && *p == '"') {
				p = tk_json_parse_str(p, item.key, sizeof(item.key));
				has_key = true;
			} else if (strcmp(kname, "dispatcher") == 0 && *p == '"') {
				p = tk_json_parse_str(p, item.dispatcher, sizeof(item.dispatcher));
				has_disp = true;
			} else if (strcmp(kname, "arg") == 0 && *p == '"') {
				p = tk_json_parse_str(p, item.arg, sizeof(item.arg));
				has_arg = true;
			} else if (strcmp(kname, "action") == 0 && *p == '"') {
				p = tk_json_parse_str(p, item.action, sizeof(item.action));
				has_act = true;
			} else if (strcmp(kname, "why") == 0 && *p == '"') {
				p = tk_json_parse_str(p, item.why, sizeof(item.why));
				has_why = true;
			} else if (strcmp(kname, "mnemonic") == 0 && *p == '"') {
				p = tk_json_parse_str(p, item.mnemonic, sizeof(item.mnemonic));
				has_mnem = true;
			} else {
				p = tk_json_skip_value(p);
			}
			if (!p) {
				free(list);
				return 0;
			}
		}

		if (has_mask && has_key && has_disp && has_arg &&
		    has_act && has_why && has_mnem) {
			list[count++] = item;
		}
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
