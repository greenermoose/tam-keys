/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Pure C17 keybinding explorer model, ported from KeybindingsModel.js.
 * No UI toolkit or process dependencies.
 */
#define _POSIX_C_SOURCE 200809L
#include "tam_keys.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <tam.h>

static void copy_clip(char *dst, size_t dst_size, const char *src) {
	if (!dst || dst_size == 0)
		return;
	if (!src) {
		dst[0] = '\0';
		return;
	}
	size_t len = strlen(src);
	if (len >= dst_size)
		len = dst_size - 1;
	if (len > TK_MAX_FIELD)
		len = TK_MAX_FIELD;
	if (len >= dst_size)
		len = dst_size - 1;
	memcpy(dst, src, len);
	dst[len] = '\0';
}

static void trim_inplace(char *s) {
	if (!s)
		return;
	char *p = s;
	while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
		p++;
	if (p != s)
		memmove(s, p, strlen(p) + 1);
	size_t len = strlen(s);
	while (len > 0 &&
	       (s[len - 1] == ' ' || s[len - 1] == '\t' ||
	        s[len - 1] == '\r' || s[len - 1] == '\n')) {
		s[--len] = '\0';
	}
}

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
			unsigned char hc = (unsigned char)haystack[i + j];
			unsigned char nc = (unsigned char)needle[j];
			if (tolower(hc) != tolower(nc))
				break;
		}
		if (j == nlen)
			return true;
	}
	return false;
}

uint32_t tk_modmask_from_names(const char *mods_text) {
	if (!mods_text || !*mods_text || strcasecmp(mods_text, "none") == 0)
		return 0;
	uint32_t mask = 0;
	const char *p = mods_text;
	while (*p) {
		while (*p == ' ' || *p == '\t' || *p == '+')
			p++;
		if (!*p)
			break;
		const char *start = p;
		while (*p && *p != '+' && *p != ' ' && *p != '\t')
			p++;
		size_t len = (size_t)(p - start);
		if (len == 5 && strncasecmp(start, "shift", 5) == 0)
			mask |= TK_MOD_SHIFT;
		else if ((len == 4 && strncasecmp(start, "ctrl", 4) == 0) ||
		         (len == 7 && strncasecmp(start, "control", 7) == 0))
			mask |= TK_MOD_CTRL;
		else if ((len == 3 && strncasecmp(start, "alt", 3) == 0) ||
		         (len == 4 && strncasecmp(start, "mod1", 4) == 0))
			mask |= TK_MOD_ALT;
		else if ((len == 4 && strncasecmp(start, "meta", 4) == 0) ||
		         (len == 5 && strncasecmp(start, "super", 5) == 0) ||
		         (len == 3 && strncasecmp(start, "win", 3) == 0) ||
		         (len == 4 && strncasecmp(start, "logo", 4) == 0) ||
		         (len == 4 && strncasecmp(start, "mod4", 4) == 0))
			mask |= TK_MOD_META;
	}
	return mask;
}

const char *tk_mods_text(uint32_t modmask, char *buf, size_t buflen) {
	static const struct {
		uint32_t mask;
		const char *text;
	} table[] = {
		{  0, "" },
		{  1, "SHIFT" },
		{  4, "CTRL" },
		{  5, "SHIFT CTRL" },
		{  8, "ALT" },
		{  9, "SHIFT ALT" },
		{ 12, "CTRL ALT" },
		{ 13, "SHIFT CTRL ALT" },
		{ 64, "Meta" },
		{ 65, "Meta Shift" },
		{ 68, "Meta Ctrl" },
		{ 69, "Meta Shift Ctrl" },
		{ 72, "Meta Alt" },
		{ 73, "Meta Shift Alt" },
		{ 76, "Meta Ctrl Alt" },
		{ 77, "Meta Shift Ctrl Alt" },
	};
	for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
		if (table[i].mask == modmask) {
			if (buf && buflen > 0)
				copy_clip(buf, buflen, table[i].text);
			return table[i].text;
		}
	}
	if (buf && buflen > 0) {
		snprintf(buf, buflen, "%u", (unsigned)modmask);
		return buf;
	}
	return "";
}

const char *tk_key_label(const char *key, char *buf, size_t buflen) {
	if (!key)
		key = "";
	static const struct {
		const char *from;
		const char *to;
	} renames[] = {
		{ "comma", "COMMA" },
		{ "period", "PERIOD" },
		{ "minus", "MINUS" },
		{ "equal", "EQUAL" },
		{ "slash", "SLASH" },
	};
	for (size_t i = 0; i < sizeof(renames) / sizeof(renames[0]); i++) {
		if (strcmp(key, renames[i].from) == 0) {
			if (buf && buflen > 0)
				copy_clip(buf, buflen, renames[i].to);
			return renames[i].to;
		}
	}

	if (strncmp(key, "code:", 5) == 0 && isdigit((unsigned char)key[5])) {
		char *end = NULL;
		long code = strtol(key + 5, &end, 10);
		if (end && *end == '\0') {
			static const struct {
				long code;
				const char *name;
			} codes[] = {
				{ 10, "1" }, { 11, "2" }, { 12, "3" }, { 13, "4" },
				{ 14, "5" }, { 15, "6" }, { 16, "7" }, { 17, "8" },
				{ 18, "9" }, { 19, "0" }, { 20, "MINUS" }, { 21, "EQUAL" },
				{ 34, "BRACKETLEFT" }, { 35, "BRACKETRIGHT" },
				{ 59, "COMMA" }, { 60, "PERIOD" }, { 61, "SLASH" },
				{ 79, "KP_HOME" }, { 80, "KP_UP" }, { 81, "KP_PRIOR" },
				{ 83, "KP_LEFT" }, { 84, "KP_BEGIN" }, { 85, "KP_RIGHT" },
				{ 87, "KP_END" }, { 88, "KP_DOWN" }, { 89, "KP_NEXT" },
				{ 90, "KP_INSERT" }, { 91, "KP_DELETE" },
			};
			for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
				if (codes[i].code == code) {
					if (buf && buflen > 0)
						copy_clip(buf, buflen, codes[i].name);
					return codes[i].name;
				}
			}
		}
	}

	if (strncmp(key, "mouse:", 6) == 0 && isdigit((unsigned char)key[6])) {
		char *end = NULL;
		long btn = strtol(key + 6, &end, 10);
		if (end && *end == '\0') {
			const char *mname = NULL;
			if (btn == 272)
				mname = "LEFT MOUSE BUTTON";
			else if (btn == 273)
				mname = "RIGHT MOUSE BUTTON";
			else if (btn == 274)
				mname = "MIDDLE MOUSE BUTTON";
			if (mname) {
				if (buf && buflen > 0)
					copy_clip(buf, buflen, mname);
				return mname;
			}
		}
	}

	if (buf && buflen > 0)
		copy_clip(buf, buflen, key);
	return key;
}

void tk_combo_text(uint32_t modmask, const char *key, char *buf, size_t buflen) {
	if (!buf || buflen == 0)
		return;
	char mbuf[64], kbuf[TK_MAX_KEY];
	tk_mods_text(modmask, mbuf, sizeof(mbuf));
	tk_key_label(key, kbuf, sizeof(kbuf));
	if (mbuf[0] == '\0')
		copy_clip(buf, buflen, kbuf);
	else
		snprintf(buf, buflen, "%s + %s", mbuf, kbuf);
}

size_t tk_chord_keys(uint32_t modmask, const char *key,
                     char out[TK_MAX_CHORD_PARTS][64]) {
	char mbuf[64], kbuf[TK_MAX_KEY];
	tk_mods_text(modmask, mbuf, sizeof(mbuf));
	tk_key_label(key, kbuf, sizeof(kbuf));
	size_t count = 0;
	const char *p = mbuf;
	while (*p && count < TK_MAX_CHORD_PARTS - 1) {
		while (*p == ' ')
			p++;
		if (!*p)
			break;
		const char *start = p;
		while (*p && *p != ' ')
			p++;
		size_t len = (size_t)(p - start);
		if (len >= 64)
			len = 63;
		memcpy(out[count], start, len);
		out[count][len] = '\0';
		count++;
	}
	if (kbuf[0] != '\0' && count < TK_MAX_CHORD_PARTS) {
		copy_clip(out[count], 64, kbuf);
		count++;
	}
	return count;
}

void tk_action_text(const char *dispatcher, const char *arg,
                    char *buf, size_t buflen) {
	if (!buf || buflen == 0)
		return;
	char tmp[TK_MAX_FIELD * 2 + 4];
	snprintf(tmp, sizeof(tmp), "%s %s",
	         dispatcher ? dispatcher : "", arg ? arg : "");
	trim_inplace(tmp);

	char *p = tmp;
	if (strncmp(p, "exec ", 5) == 0 || strncmp(p, "exec\t", 5) == 0) {
		p += 5;
		while (*p == ' ' || *p == '\t')
			p++;
	} else if (strncmp(p, "spawn ", 6) == 0 || strncmp(p, "spawn\t", 6) == 0) {
		p += 6;
		while (*p == ' ' || *p == '\t')
			p++;
	}

	/* Strip leading or whitespace-preceded "uwsm-app -- " or "uwsm app -- " */
	char cleaned[TK_MAX_FIELD * 2 + 4];
	size_t ci = 0;
	for (size_t i = 0; p[i] && ci + 1 < sizeof(cleaned);) {
		bool at_bound = (i == 0 || p[i - 1] == ' ' || p[i - 1] == '\t');
		if (at_bound) {
			if (strncmp(p + i, "uwsm-app", 8) == 0 &&
			    (p[i + 8] == ' ' || p[i + 8] == '\t')) {
				size_t j = i + 8;
				while (p[j] == ' ' || p[j] == '\t')
					j++;
				if (p[j] == '-' && p[j + 1] == '-' &&
				    (p[j + 2] == ' ' || p[j + 2] == '\t')) {
					j += 2;
					while (p[j] == ' ' || p[j] == '\t')
						j++;
					i = j;
					continue;
				}
			} else if (strncmp(p + i, "uwsm", 4) == 0 &&
			           (p[i + 4] == ' ' || p[i + 4] == '\t')) {
				size_t j = i + 4;
				while (p[j] == ' ' || p[j] == '\t')
					j++;
				if (strncmp(p + j, "app", 3) == 0 &&
				    (p[j + 3] == ' ' || p[j + 3] == '\t')) {
					j += 3;
					while (p[j] == ' ' || p[j] == '\t')
						j++;
					if (p[j] == '-' && p[j + 1] == '-' &&
					    (p[j + 2] == ' ' || p[j + 2] == '\t')) {
						j += 2;
						while (p[j] == ' ' || p[j] == '\t')
							j++;
						i = j;
						continue;
					}
				}
			}
		}
		cleaned[ci++] = p[i++];
	}
	cleaned[ci] = '\0';
	trim_inplace(cleaned);
	copy_clip(buf, buflen, cleaned);
}

const char *tk_action_group(const char *text) {
	if (!text)
		return "Other";
	if (contains_icase(text, "workspace") || contains_icase(text, "tag ")) {
		return "Workspaces";
	}
	for (size_t i = 0; text[i]; i++) {
		if (strncasecmp(text + i, "desktop ", 8) == 0 &&
		    isdigit((unsigned char)text[i + 8]))
			return "Workspaces";
	}
	if (contains_icase(text, "window") || contains_icase(text, "focus") ||
	    contains_icase(text, "tile") || contains_icase(text, "floating") ||
	    contains_icase(text, "fullscreen") || contains_icase(text, "scratchpad"))
		return "Windows";
	if (contains_icase(text, "audio") || contains_icase(text, "volume") ||
	    contains_icase(text, "mute") || contains_icase(text, "media") ||
	    contains_icase(text, "brightness") || contains_icase(text, "track") ||
	    contains_icase(text, "monitor") || contains_icase(text, "nightlight"))
		return "Media and display";
	if (contains_icase(text, "terminal") || contains_icase(text, "browser") ||
	    contains_icase(text, "application") || contains_icase(text, "apps menu") ||
	    contains_icase(text, "file manager") || contains_icase(text, "editor") ||
	    contains_icase(text, "micro"))
		return "Applications";
	return "Other";
}

const char *tk_find_explanation(const char *dispatcher, const char *arg) {
	static const struct {
		const char *cmd;
		const char *expl;
	} table[] = {
		{ "tam-hyprland-window-single-square-aspect-toggle",
		  "Toggle a square aspect ratio for the only window on the current workspace." },
		{ "tam-hyprland-window-gaps-toggle",
		  "Toggle outer and inner window gaps on the active workspace." },
		{ "tam-hyprland-window-opacity-toggle",
		  "Toggle window opacity between translucent and solid." },
		{ "tam-hyprland-window-close-all",
		  "Close all open windows on the current workspace." },
		{ "tam-hyprland-window-tiled-fullscreen-toggle",
		  "Toggle full screen within the tiled boundary without obscuring the bar." },
		{ "tam-hyprland-window-pop",
		  "Pop active window out of tiling layout into a floating and pinned window." },
		{ "tam-hyprland-workspace-layout-toggle",
		  "Toggle between master/stack and dwindle workspace tiling layouts." },
		{ "tam-shell clipboard toggle",
		  "Open the clipboard history manager to search and paste recent clips." },
		{ "tam-shell media playPause",
		  "Toggle media playback between play and pause." },
		{ "tam-shell media next",
		  "Skip forward to the next media track." },
		{ "tam-shell media previous",
		  "Return to the previous media track." },
		{ "tam-audio-output-volume raise",
		  "Increase master audio output volume." },
		{ "tam-audio-output-volume lower",
		  "Decrease master audio output volume." },
		{ "tam-audio-output-volume mute-toggle",
		  "Mute or unmute master audio output." },
		{ "tam-audio-input-mute",
		  "Mute or unmute microphone audio input." },
		{ "tam-audio-output-switch",
		  "Switch active audio output sink (headphones, speakers, HDMI)." },
		{ "tam-audio-source-switch",
		  "Switch active media player audio source." },
		{ "tam-brightness-display +5%",
		  "Increase primary display backlight brightness by 5%." },
		{ "tam-brightness-display 5%-",
		  "Decrease primary display backlight brightness by 5%." },
		{ "tam-brightness-display 100%",
		  "Set display brightness to maximum." },
		{ "tam-brightness-display 1%",
		  "Set display brightness to minimum." },
		{ "tam-brightness-keyboard up",
		  "Increase keyboard backlight brightness." },
		{ "tam-brightness-keyboard down",
		  "Decrease keyboard backlight brightness." },
		{ "tam-brightness-keyboard cycle",
		  "Cycle keyboard backlight brightness through presets." },
		{ "tam-toggle-input-device touchpad",
		  "Toggle touchpad input device on or off." },
		{ "foot",
		  "Launch Foot, the fast Wayland terminal emulator." },
		{ "/usr/bin/tamlinux/tam-launch-terminal --tam-last",
		  "Launch the Tamlinux terminal emulator (tam-last)." },
		{ "micro",
		  "Launch Micro, the terminal text editor." },
		{ "tam-menu",
		  "Open the Tamlinux application menu." },
		{ "tam-menu toggle",
		  "Open the Tamlinux application menu." },
		{ "tam-menu-keybindings",
		  "Open the interactive keybinding explorer." },
		{ "tam-keys",
		  "Open the interactive keybinding explorer." },
		{ "hl.dsp.window.close()",
		  "Safely close the focused persistent window." },
		{ "close",
		  "Safely close the focused persistent window." },
		{ "hl.dsp.layout(\"togglesplit\")",
		  "Toggle the tiling split orientation between horizontal and vertical." },
		{ "layout next",
		  "Cycle the active workspace tiling layout." },
		{ "hl.dsp.window.float({ action = \"toggle\" })",
		  "Toggle the active window between floating and tiled mode." },
		{ "toggle_float",
		  "Toggle the active window between floating and tiled mode." },
		{ "hl.dsp.window.fullscreen({ mode = \"fullscreen\" })",
		  "Toggle true full screen display for the focused window." },
		{ "toggle_fullscreen",
		  "Toggle true full screen display for the focused window." },
		{ "hl.dsp.window.fullscreen({ mode = \"maximized\" })",
		  "Maximize window to the full display area while retaining the top bar." },
	};
	if ((!arg || !*arg) && (!dispatcher || !*dispatcher))
		return "";
	if (arg && *arg) {
		for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
			if (strcmp(arg, table[i].cmd) == 0)
				return table[i].expl;
		}
	}
	char full[TK_MAX_FIELD * 2 + 4];
	snprintf(full, sizeof(full), "%s %s",
	         dispatcher ? dispatcher : "", arg ? arg : "");
	trim_inplace(full);
	for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
		if (strcmp(full, table[i].cmd) == 0)
			return table[i].expl;
	}
	char clean[TK_MAX_FIELD];
	tk_action_text(dispatcher, arg, clean, sizeof(clean));
	if (clean[0]) {
		for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
			if (strcmp(clean, table[i].cmd) == 0)
				return table[i].expl;
		}
	}
	return "";
}

int tk_natural_compare(const char *a, const char *b) {
	if (!a)
		a = "";
	if (!b)
		b = "";
	size_t ia = 0, ib = 0;
	while (a[ia] && b[ib]) {
		bool da = isdigit((unsigned char)a[ia]);
		bool db = isdigit((unsigned char)b[ib]);
		if (da && db) {
			/* Compare digit runs numerically */
			size_t sa = ia, sb = ib;
			while (isdigit((unsigned char)a[ia]))
				ia++;
			while (isdigit((unsigned char)b[ib]))
				ib++;
			char *ea = NULL, *eb = NULL;
			unsigned long long na = strtoull(a + sa, &ea, 10);
			unsigned long long nb = strtoull(b + sb, &eb, 10);
			if (na != nb)
				return na < nb ? -1 : 1;
			continue;
		}
		if (da != db) {
			unsigned char ca = (unsigned char)tolower((unsigned char)a[ia]);
			unsigned char cb = (unsigned char)tolower((unsigned char)b[ib]);
			return ca < cb ? -1 : 1;
		}
		/* Both non-digit runs */
		while (a[ia] && b[ib] &&
		       !isdigit((unsigned char)a[ia]) &&
		       !isdigit((unsigned char)b[ib])) {
			unsigned char ca = (unsigned char)tolower((unsigned char)a[ia]);
			unsigned char cb = (unsigned char)tolower((unsigned char)b[ib]);
			if (ca != cb)
				return ca < cb ? -1 : 1;
			ia++;
			ib++;
		}
		if ((!a[ia] || isdigit((unsigned char)a[ia])) !=
		    (!b[ib] || isdigit((unsigned char)b[ib]))) {
			if (!a[ia] || isdigit((unsigned char)a[ia]))
				return -1;
			return 1;
		}
	}
	if (!a[ia] && !b[ib])
		return 0;
	return a[ia] ? 1 : -1;
}

static void normalize_bind_key(const char *raw_key, const char *keycode,
                               char *out, size_t out_len) {
	char tmp[TK_MAX_FIELD];
	copy_clip(tmp, sizeof(tmp), raw_key ? raw_key : "");
	/* Keep only the part after the last " + " */
	char *last = NULL;
	for (char *p = tmp; (p = strstr(p, " + ")) != NULL; p += 3)
		last = p + 3;
	const char *k = last ? last : tmp;
	if (k[0] == '\0' && keycode && keycode[0] != '\0' &&
	    strcmp(keycode, "0") != 0) {
		snprintf(out, out_len, "code:%s", keycode);
	} else {
		copy_clip(out, out_len, k);
	}
}

static void unescape_ipc_field(const char *raw, char *out, size_t out_len) {
	if (!out || out_len == 0)
		return;
	size_t oi = 0;
	for (size_t i = 0; raw && raw[i] && oi + 1 < out_len; i++) {
		if (raw[i] == '\\' && raw[i + 1]) {
			char n = raw[i + 1];
			if (n == '\\') {
				out[oi++] = '\\';
				i++;
				continue;
			}
			if (n == 't') {
				out[oi++] = '\t';
				i++;
				continue;
			}
			if (n == 'n') {
				out[oi++] = '\n';
				i++;
				continue;
			}
			if (n == 'r') {
				out[oi++] = '\r';
				i++;
				continue;
			}
		}
		out[oi++] = raw[i];
	}
	out[oi] = '\0';
}

size_t tk_parse_pane_binds(const char *text, tk_bind_t **out_binds) {
	*out_binds = NULL;
	if (!text || !*text)
		return 0;
	size_t slen = strlen(text);
	if (slen > TK_MAX_TEXT)
		return 0;

	tk_bind_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	const char *line = text;
	while (*line && count < TK_MAX_BINDS) {
		const char *nl = strchr(line, '\n');
		size_t llen = nl ? (size_t)(nl - line) : strlen(line);
		if (llen > 0 && line[llen - 1] == '\r')
			llen--;
		if (llen >= 5 && strncmp(line, "bind\t", 5) == 0) {
			char lbuf[TK_MAX_FIELD * 3];
			size_t clen = llen < sizeof(lbuf) - 1 ? llen : sizeof(lbuf) - 1;
			memcpy(lbuf, line, clen);
			lbuf[clen] = '\0';

			char mods[128] = "";
			char key[TK_MAX_KEY] = "";
			char action[TK_MAX_FIELD] = "";
			char desc[TK_MAX_FIELD] = "";
			bool locked = false;

			char *saveptr = NULL;
			char *tok = strtok_r(lbuf, "\t", &saveptr);
			tok = strtok_r(NULL, "\t", &saveptr);
			while (tok) {
				char *eq = strchr(tok, '=');
				if (eq) {
					*eq = '\0';
					const char *k = tok;
					const char *v = eq + 1;
					if (strcmp(k, "mods") == 0)
						unescape_ipc_field(v, mods, sizeof(mods));
					else if (strcmp(k, "key") == 0)
						unescape_ipc_field(v, key, sizeof(key));
					else if (strcmp(k, "action") == 0)
						unescape_ipc_field(v, action, sizeof(action));
					else if (strcmp(k, "desc") == 0)
						unescape_ipc_field(v, desc, sizeof(desc));
					else if (strcmp(k, "locked") == 0)
						locked = (strcmp(v, "1") == 0);
				}
				tok = strtok_r(NULL, "\t", &saveptr);
			}
			trim_inplace(key);
			trim_inplace(action);
			trim_inplace(desc);
			if (key[0] != '\0') {
				tk_bind_t *b = &list[count++];
				b->modmask = tk_modmask_from_names(mods);
				normalize_bind_key(key, NULL, b->key, sizeof(b->key));
				b->locked = locked;

				const char *sp = strchr(action, ' ');
				if (sp) {
					size_t dlen = (size_t)(sp - action);
					if (dlen >= sizeof(b->dispatcher))
						dlen = sizeof(b->dispatcher) - 1;
					memcpy(b->dispatcher, action, dlen);
					b->dispatcher[dlen] = '\0';
					while (*sp == ' ')
						sp++;
					copy_clip(b->arg, sizeof(b->arg), sp);
				} else {
					copy_clip(b->dispatcher, sizeof(b->dispatcher), action);
					b->arg[0] = '\0';
				}
				/* Map tam-pane "spawn" to "exec" so BindingCatalog entries match */
				if (strcmp(b->dispatcher, "spawn") == 0)
					copy_clip(b->dispatcher, sizeof(b->dispatcher), "exec");

				if (desc[0] != '\0')
					copy_clip(b->description, sizeof(b->description), desc);
				else
					copy_clip(b->description, sizeof(b->description), action);
			}
		}
		if (!nl)
			break;
		line = nl + 1;
	}

	if (count == 0) {
		free(list);
		return 0;
	}
	*out_binds = list;
	return count;
}

size_t tk_parse_hypr_binds(const char *text, tk_bind_t **out_binds) {
	*out_binds = NULL;
	if (!text || !*text)
		return 0;
	size_t slen = strlen(text);
	if (slen > TK_MAX_TEXT)
		return 0;

	tk_bind_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	bool in_bind = false;
	uint32_t cur_mask = 0;
	char cur_key[TK_MAX_FIELD] = "";
	char cur_keycode[64] = "";
	char cur_desc[TK_MAX_FIELD] = "";
	char cur_disp[TK_MAX_KEY] = "";
	char cur_arg[TK_MAX_FIELD] = "";

	const char *line = text;
	while (*line) {
		const char *nl = strchr(line, '\n');
		size_t llen = nl ? (size_t)(nl - line) : strlen(line);
		if (llen > 0 && line[llen - 1] == '\r')
			llen--;

		if (llen == 0 || line[0] != '\t') {
			if (in_bind && count < TK_MAX_BINDS) {
				tk_bind_t *b = &list[count++];
				b->modmask = cur_mask & 0xffu;
				normalize_bind_key(cur_key, cur_keycode, b->key, sizeof(b->key));
				copy_clip(b->description, sizeof(b->description), cur_desc);
				copy_clip(b->dispatcher, sizeof(b->dispatcher), cur_disp);
				copy_clip(b->arg, sizeof(b->arg), cur_arg);
			}
			in_bind = (llen >= 4 && strncmp(line, "bind", 4) == 0);
			cur_mask = 0;
			cur_key[0] = cur_keycode[0] = cur_desc[0] = cur_disp[0] = cur_arg[0] = '\0';
		} else if (in_bind) {
			const char *p = line + 1;
			const char *end = line + llen;
			const char *colon = memchr(p, ':', (size_t)(end - p));
			if (colon) {
				size_t klen = (size_t)(colon - p);
				const char *val = colon + 1;
				if (val < end && *val == ' ')
					val++;
				size_t vlen = (size_t)(end - val);
				char vbuf[TK_MAX_FIELD + 4];
				if (vlen > TK_MAX_FIELD)
					vlen = TK_MAX_FIELD;
				memcpy(vbuf, val, vlen);
				vbuf[vlen] = '\0';

				if (klen == 7 && strncmp(p, "modmask", 7) == 0)
					cur_mask = (uint32_t)strtoul(vbuf, NULL, 10);
				else if (klen == 3 && strncmp(p, "key", 3) == 0)
					copy_clip(cur_key, sizeof(cur_key), vbuf);
				else if (klen == 7 && strncmp(p, "keycode", 7) == 0)
					copy_clip(cur_keycode, sizeof(cur_keycode), vbuf);
				else if (klen == 11 && strncmp(p, "description", 11) == 0)
					copy_clip(cur_desc, sizeof(cur_desc), vbuf);
				else if (klen == 10 && strncmp(p, "dispatcher", 10) == 0)
					copy_clip(cur_disp, sizeof(cur_disp), vbuf);
				else if (klen == 3 && strncmp(p, "arg", 3) == 0)
					copy_clip(cur_arg, sizeof(cur_arg), vbuf);
			}
		}

		if (!nl)
			break;
		line = nl + 1;
	}
	if (in_bind && count < TK_MAX_BINDS) {
		tk_bind_t *b = &list[count++];
		b->modmask = cur_mask & 0xffu;
		normalize_bind_key(cur_key, cur_keycode, b->key, sizeof(b->key));
		copy_clip(b->description, sizeof(b->description), cur_desc);
		copy_clip(b->dispatcher, sizeof(b->dispatcher), cur_disp);
		copy_clip(b->arg, sizeof(b->arg), cur_arg);
	}

	if (count == 0) {
		free(list);
		return 0;
	}
	*out_binds = list;
	return count;
}

/* Lightweight JSON helpers for JSON bind arrays */
static const char *json_skip_ws(const char *p) {
	while (*p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
		p++;
	return p;
}

static const char *json_parse_str(const char *p, char *out, size_t out_len) {
	if (*p != '"')
		return NULL;
	p++;
	size_t oi = 0;
	while (*p && *p != '"') {
		if (*p == '\\') {
			p++;
			if (!*p)
				return NULL;
			char c = *p;
			if (c == 'n')
				c = '\n';
			else if (c == 'r')
				c = '\r';
			else if (c == 't')
				c = '\t';
			if (out && oi + 1 < out_len && oi < TK_MAX_FIELD)
				out[oi++] = c;
			p++;
		} else {
			if (out && oi + 1 < out_len && oi < TK_MAX_FIELD)
				out[oi++] = *p;
			p++;
		}
	}
	if (*p != '"')
		return NULL;
	if (out && out_len > 0)
		out[oi] = '\0';
	return p + 1;
}

static const char *json_skip_value(const char *p);

static const char *json_skip_compound(const char *p, char open_ch, char close_ch) {
	p++;
	int depth = 1;
	while (*p && depth > 0) {
		if (*p == '"') {
			p = json_parse_str(p, NULL, 0);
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

static const char *json_skip_value(const char *p) {
	p = json_skip_ws(p);
	if (*p == '"')
		return json_parse_str(p, NULL, 0);
	if (*p == '{')
		return json_skip_compound(p, '{', '}');
	if (*p == '[')
		return json_skip_compound(p, '[', ']');
	while (*p && *p != ',' && *p != '}' && *p != ']' &&
	       *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
		p++;
	return p;
}

size_t tk_parse_json_binds(const char *text, tk_bind_t **out_binds) {
	*out_binds = NULL;
	if (!text || !*text)
		return 0;
	size_t slen = strlen(text);
	if (slen == 0 || slen > TK_MAX_TEXT)
		return 0;

	const char *p = json_skip_ws(text);
	if (*p != '[')
		return 0;
	p++;

	tk_bind_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	while (*p && count < TK_MAX_BINDS) {
		p = json_skip_ws(p);
		if (*p == ']') {
			p++;
			break;
		}
		if (*p == ',') {
			p++;
			continue;
		}
		if (*p != '{') {
			/* Skip non-object array element */
			const char *next = json_skip_value(p);
			if (!next || next == p) {
				free(list);
				return 0;
			}
			p = json_skip_ws(next);
			if (*p != ',' && *p != ']') {
				free(list);
				return 0;
			}
			continue;
		}
		p++; /* inside object */
		uint32_t modmask = 0;
		char key[TK_MAX_FIELD] = "";
		char keycode[64] = "";
		char desc[TK_MAX_FIELD] = "";
		char disp[TK_MAX_KEY] = "";
		char arg[TK_MAX_FIELD] = "";

		while (*p) {
			p = json_skip_ws(p);
			if (*p == '}') {
				p++;
				break;
			}
			if (*p == ',') {
				p++;
				continue;
			}
			char kname[64] = "";
			p = json_parse_str(p, kname, sizeof(kname));
			if (!p) {
				free(list);
				return 0;
			}
			p = json_skip_ws(p);
			if (*p != ':') {
				free(list);
				return 0;
			}
			p = json_skip_ws(p + 1);

			if (strcmp(kname, "modmask") == 0) {
				if (*p == '"') {
					char nbuf[32] = "";
					p = json_parse_str(p, nbuf, sizeof(nbuf));
					if (!p) {
						free(list);
						return 0;
					}
					modmask = (uint32_t)strtoul(nbuf, NULL, 10);
				} else {
					char *end = NULL;
					long val = strtol(p, &end, 10);
					if (end && end != p) {
						modmask = (uint32_t)val;
						p = end;
					} else {
						p = json_skip_value(p);
					}
				}
			} else if (strcmp(kname, "key") == 0 && *p == '"') {
				p = json_parse_str(p, key, sizeof(key));
			} else if (strcmp(kname, "keycode") == 0) {
				if (*p == '"') {
					p = json_parse_str(p, keycode, sizeof(keycode));
				} else if (isdigit((unsigned char)*p)) {
					char *end = NULL;
					long kc = strtol(p, &end, 10);
					snprintf(keycode, sizeof(keycode), "%ld", kc);
					p = end;
				} else {
					p = json_skip_value(p);
				}
			} else if (strcmp(kname, "description") == 0 && *p == '"') {
				p = json_parse_str(p, desc, sizeof(desc));
			} else if (strcmp(kname, "dispatcher") == 0 && *p == '"') {
				p = json_parse_str(p, disp, sizeof(disp));
			} else if (strcmp(kname, "arg") == 0 && *p == '"') {
				p = json_parse_str(p, arg, sizeof(arg));
			} else {
				p = json_skip_value(p);
			}
			if (!p) {
				free(list);
				return 0;
			}
		}

		tk_bind_t *b = &list[count++];
		b->modmask = modmask & 0xffu;
		normalize_bind_key(key, keycode, b->key, sizeof(b->key));
		copy_clip(b->description, sizeof(b->description), desc);
		copy_clip(b->dispatcher, sizeof(b->dispatcher), disp);
		copy_clip(b->arg, sizeof(b->arg), arg);
	}

	if (count == 0) {
		free(list);
		return 0;
	}
	*out_binds = list;
	return count;
}

size_t tk_parse_binds(const char *text, tk_bind_t **out_binds) {
	*out_binds = NULL;
	if (!text || !*text)
		return 0;
	size_t len = strlen(text);
	if (len == 0 || len > TK_MAX_TEXT)
		return 0;
	if (text[0] == '[')
		return tk_parse_json_binds(text, out_binds);
	if (strncmp(text, "bind\t", 5) == 0 || strstr(text, "\nbind\t") != NULL)
		return tk_parse_pane_binds(text, out_binds);
	return tk_parse_hypr_binds(text, out_binds);
}

typedef struct {
	uint32_t modmask;
	char desc[TK_MAX_FIELD];
	char key[TK_MAX_KEY];
	char dispatcher[TK_MAX_KEY];
	char arg[TK_MAX_FIELD];
} cmd_scan_entry_t;

static size_t parse_commands_tsv(const char *text, cmd_scan_entry_t **out) {
	*out = NULL;
	if (!text || !*text || strlen(text) > TK_MAX_TEXT)
		return 0;
	cmd_scan_entry_t *list = calloc(TK_MAX_BINDS, sizeof(*list));
	if (!list)
		return 0;
	size_t count = 0;

	const char *line = text;
	while (*line && count < TK_MAX_BINDS) {
		const char *nl = strchr(line, '\n');
		size_t llen = nl ? (size_t)(nl - line) : strlen(line);
		if (llen > 0 && line[llen - 1] == '\r')
			llen--;

		const char *t1 = memchr(line, '\t', llen);
		if (t1 && t1 > line) {
			size_t r1 = llen - (size_t)(t1 + 1 - line);
			const char *t2 = memchr(t1 + 1, '\t', r1);
			if (t2 && t2 > t1 + 1) {
				size_t r2 = llen - (size_t)(t2 + 1 - line);
				const char *t3 = memchr(t2 + 1, '\t', r2);
				size_t klen = t3 ? (size_t)(t3 - (t2 + 1)) : r2;
				if (klen > 0) {
					cmd_scan_entry_t *e = &list[count++];
					char mbuf[32];
					size_t mlen = (size_t)(t1 - line);
					if (mlen >= sizeof(mbuf))
						mlen = sizeof(mbuf) - 1;
					memcpy(mbuf, line, mlen);
					mbuf[mlen] = '\0';
					e->modmask = (uint32_t)strtoul(mbuf, NULL, 10);

					size_t dlen = (size_t)(t2 - (t1 + 1));
					if (dlen >= sizeof(e->desc))
						dlen = sizeof(e->desc) - 1;
					memcpy(e->desc, t1 + 1, dlen);
					e->desc[dlen] = '\0';

					if (klen >= sizeof(e->key))
						klen = sizeof(e->key) - 1;
					memcpy(e->key, t2 + 1, klen);
					e->key[klen] = '\0';

					if (t3) {
						size_t r3 = llen - (size_t)(t3 + 1 - line);
						const char *t4 = memchr(t3 + 1, '\t', r3);
						size_t dislen = t4 ? (size_t)(t4 - (t3 + 1)) : r3;
						if (dislen >= sizeof(e->dispatcher))
							dislen = sizeof(e->dispatcher) - 1;
						memcpy(e->dispatcher, t3 + 1, dislen);
						e->dispatcher[dislen] = '\0';
						if (t4) {
							size_t alen = llen - (size_t)(t4 + 1 - line);
							if (alen >= sizeof(e->arg))
								alen = sizeof(e->arg) - 1;
							memcpy(e->arg, t4 + 1, alen);
							e->arg[alen] = '\0';
						}
					}
				}
			}
		}
		if (!nl)
			break;
		line = nl + 1;
	}
	if (count == 0) {
		free(list);
		return 0;
	}
	*out = list;
	return count;
}

static void format_display_col(uint32_t modmask, const char *key,
                               const char *does, char *out, size_t out_len) {
	char combo[TK_MAX_KEY];
	tk_combo_text(modmask, key, combo, sizeof(combo));
	size_t clen = strlen(combo);
	char padded[128];
	copy_clip(padded, sizeof(padded), combo);
	while (clen < 35 && clen + 1 < sizeof(padded)) {
		padded[clen++] = ' ';
		padded[clen] = '\0';
	}
	int n = snprintf(out, out_len, "%s \xe2\x86\x92 %.850s", padded, does ? does : "");
	(void)n;
}

static int compare_rows_default(const void *pa, const void *pb) {
	const tk_row_t *a = pa;
	const tk_row_t *b = pb;
	int c = tk_natural_compare(a->does, b->does);
	if (c != 0)
		return c;
	c = tk_natural_compare(a->combo, b->combo);
	if (c != 0)
		return c;
	return strcmp(a->display, b->display);
}

static int compare_rows_by_key(const void *pa, const void *pb) {
	const tk_row_t *a = pa;
	const tk_row_t *b = pb;
	char ka[TK_MAX_KEY], kb[TK_MAX_KEY];
	tk_key_label(a->key, ka, sizeof(ka));
	tk_key_label(b->key, kb, sizeof(kb));
	int c = tk_natural_compare(ka, kb);
	if (c != 0)
		return c;
	if (a->modmask != b->modmask)
		return a->modmask < b->modmask ? -1 : 1;
	return tk_natural_compare(a->does, b->does);
}

static void add_explorer_row(tk_row_t *rows, size_t *nrows,
                             const tk_bind_t *b, bool unlabeled,
                             const tk_custom_catalog_entry_t *custom_catalog,
                             size_t ncustom) {
	if (*nrows >= TK_MAX_BINDS)
		return;
	char text[TK_MAX_FIELD];
	if (b->description[0] != '\0')
		copy_clip(text, sizeof(text), b->description);
	else
		tk_action_text(b->dispatcher, b->arg, text, sizeof(text));
	if (text[0] == '\0')
		return;

	char display[TK_MAX_FIELD];
	format_display_col(b->modmask, b->key, text, display, sizeof(display));

	/* Deduplicate by (display, dispatcher, arg) */
	for (size_t i = 0; i < *nrows; i++) {
		if (strcmp(rows[i].display, display) == 0 &&
		    strcmp(rows[i].dispatcher, b->dispatcher) == 0 &&
		    strcmp(rows[i].arg, b->arg) == 0)
			return;
	}

	tk_row_t *r = &rows[(*nrows)++];
	memset(r, 0, sizeof(*r));
	copy_clip(r->display, sizeof(r->display), display);
	copy_clip(r->dispatcher, sizeof(r->dispatcher), b->dispatcher);
	copy_clip(r->arg, sizeof(r->arg), b->arg);
	copy_clip(r->does, sizeof(r->does), text);
	tk_combo_text(b->modmask, b->key, r->combo, sizeof(r->combo));
	r->chord_len = tk_chord_keys(b->modmask, b->key, r->chord);
	r->modmask = b->modmask;
	copy_clip(r->key, sizeof(r->key), b->key);
	copy_clip(r->group, sizeof(r->group), tk_action_group(text));
	r->unlabeled = unlabeled;

	const tk_custom_catalog_entry_t *cmeta = tk_find_custom_metadata(
		custom_catalog, ncustom, b->modmask, b->key, b->dispatcher, b->arg);
	if (cmeta) {
		copy_clip(r->explanation, sizeof(r->explanation), cmeta->action);
		copy_clip(r->rationale, sizeof(r->rationale), cmeta->why);
		copy_clip(r->mnemonic, sizeof(r->mnemonic), cmeta->mnemonic);
	} else {
		const tk_catalog_entry_t *bmeta = tk_find_builtin_metadata(
			b->modmask, b->key, b->dispatcher, b->arg);
		if (bmeta) {
			copy_clip(r->explanation, sizeof(r->explanation), bmeta->action);
			copy_clip(r->rationale, sizeof(r->rationale), bmeta->why);
			copy_clip(r->mnemonic, sizeof(r->mnemonic), bmeta->mnemonic);
		} else {
			copy_clip(r->explanation, sizeof(r->explanation),
			          tk_find_explanation(b->dispatcher, b->arg));
		}
	}
}

size_t tk_explorer_records(const char *bindings_text,
                           const char *commands_text,
                           bool include_static,
                           const tk_custom_catalog_entry_t *custom_catalog,
                           size_t ncustom,
                           tk_row_t **out_rows) {
	*out_rows = NULL;
	tk_bind_t *binds = NULL;
	size_t nbinds = tk_parse_binds(bindings_text, &binds);

	cmd_scan_entry_t *cmds = NULL;
	size_t ncmds = parse_commands_tsv(commands_text, &cmds);

	tk_row_t *rows = calloc(TK_MAX_BINDS + 4, sizeof(*rows));
	if (!rows) {
		free(binds);
		free(cmds);
		return 0;
	}
	size_t nrows = 0;

	for (size_t i = 0; i < nbinds; i++) {
		tk_bind_t b = binds[i];
		if (b.key[0] == '\0' && b.description[0] != '\0') {
			for (size_t c = 0; c < ncmds; c++) {
				if (cmds[c].modmask == b.modmask &&
				    strcmp(cmds[c].desc, b.description) == 0) {
					copy_clip(b.key, sizeof(b.key), cmds[c].key);
					break;
				}
			}
		}
		bool unlabeled = false;
		if (strcmp(b.dispatcher, "__lua") == 0 ||
		    (strcmp(b.dispatcher, "lua") == 0 && b.arg[0] == '\0')) {
			if (b.description[0] == '\0' || strcmp(b.description, "lua") == 0) {
				copy_clip(b.description, sizeof(b.description),
				          "Unlabeled compositor binding");
				unlabeled = true;
				b.dispatcher[0] = '\0';
				b.arg[0] = '\0';
				add_explorer_row(rows, &nrows, &b, unlabeled,
				                 custom_catalog, ncustom);
				continue;
			}
			const cmd_scan_entry_t *found = NULL;
			for (size_t c = 0; c < ncmds; c++) {
				if (cmds[c].modmask == b.modmask &&
				    strcmp(cmds[c].desc, b.description) == 0 &&
				    strcmp(cmds[c].key, b.key) == 0) {
					found = &cmds[c];
					break;
				}
			}
			if (found) {
				copy_clip(b.dispatcher, sizeof(b.dispatcher), found->dispatcher);
				copy_clip(b.arg, sizeof(b.arg), found->arg);
			} else {
				b.dispatcher[0] = '\0';
				b.arg[0] = '\0';
			}
		}
		if (strcmp(b.key, "code:201") == 0)
			continue; /* Copilot key repeats another binding */
		add_explorer_row(rows, &nrows, &b, unlabeled, custom_catalog, ncustom);
	}

	if (include_static) {
		tk_bind_t s1 = {
			.modmask = 9,
			.key = "L",
			.description = "Copy URL from Web App",
			.dispatcher = "sendshortcut",
			.arg = "SHIFT ALT,L,",
		};
		tk_bind_t s2 = {
			.modmask = 9,
			.key = "D",
			.description = "Download Video from Web App",
			.dispatcher = "sendshortcut",
			.arg = "SHIFT ALT,D,",
		};
		add_explorer_row(rows, &nrows, &s1, false, custom_catalog, ncustom);
		add_explorer_row(rows, &nrows, &s2, false, custom_catalog, ncustom);
	}

	free(binds);
	free(cmds);

	if (nrows > 1)
		qsort(rows, nrows, sizeof(*rows), compare_rows_default);

	*out_rows = rows;
	return nrows;
}

size_t tk_filter_explorer(const tk_row_t *rows, size_t nrows,
                          const char *modifier, const char *group,
                          const char *query, const char *sort_order,
                          tk_row_t **out_filtered) {
	*out_filtered = NULL;
	if (!rows || nrows == 0)
		return 0;

	/* Split query by whitespace into up to 32 words */
	char qbuf[TK_MAX_FIELD];
	copy_clip(qbuf, sizeof(qbuf), query ? query : "");
	const char *words[32];
	size_t nwords = 0;
	char *saveptr = NULL;
	for (char *tok = strtok_r(qbuf, " \t\r\n", &saveptr);
	     tok && nwords < 32;
	     tok = strtok_r(NULL, " \t\r\n", &saveptr)) {
		words[nwords++] = tok;
	}

	tk_row_t *out = calloc(nrows, sizeof(*out));
	if (!out)
		return 0;
	size_t count = 0;

	for (size_t i = 0; i < nrows; i++) {
		const tk_row_t *r = &rows[i];
		uint32_t mask = r->modmask;

		if (modifier && *modifier) {
			if ((strcasecmp(modifier, "super") == 0 ||
			     strcasecmp(modifier, "meta") == 0) &&
			    mask != 64u)
				continue;
			if (strcasecmp(modifier, "alt") == 0 && (mask & 72u) != 72u)
				continue;
			if (strcasecmp(modifier, "ctrl") == 0 && (mask & 68u) != 68u)
				continue;
			if (strcasecmp(modifier, "shift") == 0 && (mask & 65u) != 65u)
				continue;
		}

		if (group && *group && strcasecmp(group, "All groups") != 0) {
			if (strcasecmp(r->group, group) != 0)
				continue;
		}

		bool all_match = true;
		for (size_t w = 0; w < nwords; w++) {
			const char *wd = words[w];
			if (!contains_icase(r->combo, wd) &&
			    !contains_icase(r->does, wd) &&
			    !contains_icase(r->dispatcher, wd) &&
			    !contains_icase(r->arg, wd) &&
			    !contains_icase(r->group, wd) &&
			    !contains_icase(r->explanation, wd) &&
			    !contains_icase(r->rationale, wd) &&
			    !contains_icase(r->mnemonic, wd)) {
				all_match = false;
				break;
			}
		}
		if (!all_match)
			continue;

		out[count++] = *r;
	}

	if (count > 1) {
		if (sort_order && strcasecmp(sort_order, "key") == 0)
			qsort(out, count, sizeof(*out), compare_rows_by_key);
		else
			qsort(out, count, sizeof(*out), compare_rows_default);
	}

	*out_filtered = out;
	return count;
}

const char *tk_availability_key_label(const char *key) {
	if (!key)
		return "";
	static const struct {
		const char *k;
		const char *v;
	} sym[] = {
		{ "BRACKETLEFT", "[" },
		{ "BRACKETRIGHT", "]" },
		{ "BACKSLASH", "\\" },
		{ "SLASH", "/" },
		{ "MINUS", "-" },
		{ "EQUAL", "=" },
		{ "GRAVE", "`" },
		{ "PRINT", "PrtSc" },
	};
	for (size_t i = 0; i < sizeof(sym) / sizeof(sym[0]); i++) {
		if (strcmp(key, sym[i].k) == 0)
			return sym[i].v;
	}
	return key;
}

static const char *avail_key_alias(const char *key) {
	static const struct {
		const char *k;
		const char *v;
	} aliases[] = {
		{ "PRIOR", "PAGE_UP" },
		{ "NEXT", "PAGE_DOWN" },
		{ "PAGEUP", "PAGE_UP" },
		{ "PAGEDOWN", "PAGE_DOWN" },
		{ "GRAVE", "GRAVE" },
		{ "LESS", "COMMA" },
		{ "GREATER", "PERIOD" },
	};
	for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
		if (strcmp(key, aliases[i].k) == 0)
			return aliases[i].v;
	}
	return key;
}

void tk_availability_build(const tk_row_t *rows, size_t nrows,
                           tk_availability_t *out) {
	memset(out, 0, sizeof(*out));
	static const char *base_keys[] = {
		"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
		"N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
		"GRAVE", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
		"MINUS", "EQUAL", "BRACKETLEFT", "BRACKETRIGHT", "BACKSLASH",
		"COMMA", "PERIOD", "SLASH", "SPACE", "RETURN", "BACKSPACE",
		"HOME", "END", "DELETE", "PAGE_UP", "PAGE_DOWN",
		"UP", "LEFT", "DOWN", "RIGHT"
	};
	size_t nbase = sizeof(base_keys) / sizeof(base_keys[0]);
	size_t cap_rows = nbase + nrows + 8;
	out->rows = calloc(cap_rows, sizeof(*out->rows));
	out->other = calloc(nrows + 1, sizeof(*out->other));
	if (!out->rows || !out->other) {
		tk_availability_free(out);
		return;
	}

	for (size_t i = 0; i < nbase; i++) {
		tk_avail_row_t *ar = &out->rows[out->nrows++];
		copy_clip(ar->key, sizeof(ar->key), base_keys[i]);
		copy_clip(ar->label, sizeof(ar->label),
		          tk_availability_key_label(base_keys[i]));
	}

	static const uint32_t masks[4] = { 64u, 72u, 68u, 65u };
	for (size_t i = 0; i < nrows; i++) {
		const tk_row_t *r = &rows[i];
		char kbuf[TK_MAX_KEY];
		tk_key_label(r->key, kbuf, sizeof(kbuf));
		for (size_t c = 0; kbuf[c]; c++)
			kbuf[c] = (char)toupper((unsigned char)kbuf[c]);
		const char *canon = avail_key_alias(kbuf);

		int mask_idx = -1;
		for (int m = 0; m < 4; m++) {
			if (r->modmask == masks[m]) {
				mask_idx = m;
				break;
			}
		}
		if (mask_idx < 0 || canon[0] == '\0') {
			out->other[out->nother++] = *r;
			continue;
		}

		/* Find or append key row */
		ssize_t row_idx = -1;
		for (size_t k = 0; k < out->nrows; k++) {
			if (strcmp(out->rows[k].key, canon) == 0) {
				row_idx = (ssize_t)k;
				break;
			}
		}
		if (row_idx < 0 && out->nrows < cap_rows) {
			row_idx = (ssize_t)out->nrows++;
			copy_clip(out->rows[row_idx].key, sizeof(out->rows[row_idx].key), canon);
			copy_clip(out->rows[row_idx].label, sizeof(out->rows[row_idx].label),
			          tk_availability_key_label(canon));
		}
		if (row_idx >= 0) {
			char *cell = out->rows[row_idx].cells[mask_idx];
			/* Append r->does if not already present */
			if (cell[0] == '\0') {
				copy_clip(cell, TK_MAX_FIELD, r->does);
			} else if (strstr(cell, r->does) == NULL) {
				size_t cur = strlen(cell);
				if (cur + 3 + strlen(r->does) < TK_MAX_FIELD) {
					snprintf(cell + cur, TK_MAX_FIELD - cur, "; %s", r->does);
				}
			}
		}
	}
}

void tk_availability_free(tk_availability_t *avail) {
	if (!avail)
		return;
	free(avail->rows);
	free(avail->other);
	memset(avail, 0, sizeof(*avail));
}

size_t tk_captured_bindings(const tk_row_t *rows, size_t nrows,
                            uint32_t modmask, const char *key,
                            uint32_t native_scancode,
                            tk_row_t **out_matches) {
	*out_matches = NULL;
	if (!rows || nrows == 0)
		return 0;

	char code_str[32];
	snprintf(code_str, sizeof(code_str), "code:%u", (unsigned)native_scancode);

	tk_row_t *matches = calloc(nrows, sizeof(*matches));
	if (!matches)
		return 0;
	size_t count = 0;

	for (size_t i = 0; i < nrows; i++) {
		if (rows[i].modmask != modmask)
			continue;
		if ((key && *key && strcasecmp(rows[i].key, key) == 0) ||
		    (native_scancode > 0 && strcasecmp(rows[i].key, code_str) == 0)) {
			matches[count++] = rows[i];
		}
	}
	if (count == 0) {
		free(matches);
		return 0;
	}
	*out_matches = matches;
	return count;
}

char *tk_format_records(const tk_row_t *rows, size_t nrows, bool display_only) {
	tam_str_t s = tam_str_new("");
	if (!s)
		return NULL;
	for (size_t i = 0; i < nrows; i++) {
		if (rows[i].unlabeled)
			continue;
		tam_str_t next;
		if (display_only) {
			next = tam_str_cat_printf(s, "%s\n", rows[i].display);
		} else {
			next = tam_str_cat_printf(s, "%s\t%s\t%s\n",
			                          rows[i].display,
			                          rows[i].dispatcher,
			                          rows[i].arg);
		}
		if (!next) {
			tam_str_free(s);
			return NULL;
		}
		s = next;
	}
	char *out = strdup(s);
	tam_str_free(s);
	return out;
}
