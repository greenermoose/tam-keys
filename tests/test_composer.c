/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Recorded tam-pane composer events (arch/ipc.md) against the preview state. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "tam_keys.h"

#define EVENT(kind, mode, chord, filter, matches, result, sequence, next) \
	"event\tchord." kind "\tmode=" mode "\tchord=" chord "\tfilter=" filter \
	"\tmatches=" matches "\tselected=0\tresult=" result "\taction=" \
	"\tsequence=" sequence "\tnext=" next

static tk_composer_t c;

static void open_sequence(void)
{
	tk_composer_apply(&c, EVENT("update", "sequence", "Return", "", "1", "",
		"m", "s:Signature"));
	assert(c.active);
}

int main(void)
{
	/* Each step */
	assert(tk_composer_apply(&c, EVENT("start", "pluripotent", "", "", "12",
		"", "", "")));
	assert(c.active && c.matches == 12 && c.nnext == 0);
	assert(tk_composer_apply(&c, EVENT("update", "building", "Meta+Shift",
		"ter", "2", "", "", "")));
	assert(strcmp(c.chord, "Meta+Shift") == 0 && strcmp(c.filter, "ter") == 0);
	assert(tk_composer_apply(&c, EVENT("update", "sequence", "Return", "", "2",
		"", "", "m:+2 actions,x:Extra")));
	assert(c.nnext == 2 && strcmp(c.next[0].key, "m") == 0);
	assert(strcmp(c.next[0].label, "+2 actions") == 0);
	open_sequence();
	assert(c.nnext == 1 && strcmp(c.sequence, "m") == 0);
	assert(!tk_composer_apply(&c, EVENT("update", "sequence", "Return", "",
		"1", "", "m", "s:Signature")));

	/* Each way of clearing */
	static const char *const clearing[] = {
		EVENT("end", "idle", "", "", "0", "sequence", "", ""),
		EVENT("end", "idle", "", "", "0", "menu", "", ""),
		EVENT("cancel", "idle", "", "", "0", "", "", ""),
		EVENT("update", "idle", "", "", "0", "", "", ""),
		EVENT("update", "caps_lock", "", "", "0", "", "", ""),
	};
	for (size_t i = 0; i < sizeof(clearing) / sizeof(clearing[0]); i++) {
		open_sequence();
		assert(tk_composer_apply(&c, clearing[i]));
		assert(!c.active && c.nnext == 0 && !c.sequence[0]);
	}

	/* Replies and other events change nothing */
	open_sequence();
	assert(!tk_composer_apply(&c, "OK"));
	assert(!tk_composer_apply(&c, "event\twindow.focus\ttitle=mode=idle"));
	assert(c.active);

	/* Escaped text and commas in titles */
	tk_composer_apply(&c, EVENT("update", "sequence", "Return", "a\\\\b", "3",
		"", "m", "a:Copy, paste,comma:C:\\\\tmp,s:Sign\\tnow"));
	assert(strcmp(c.filter, "a\\b") == 0 && c.nnext == 3);
	assert(strcmp(c.next[0].label, "Copy, paste") == 0);
	assert(strcmp(c.next[1].key, "comma") == 0);
	assert(strcmp(c.next[1].label, "C:\\tmp") == 0);
	assert(strcmp(c.next[2].label, "Sign\tnow") == 0);

	/* A cut list drops its partial item and keeps the true count */
	char list[256] = "", line[512];
	for (char k = 'a'; k <= 'z'; k++) {
		size_t used = strlen(list);
		snprintf(list + used, sizeof(list) - used, "%s%c:Greeting %c",
			used ? "," : "", k, k);
	}
	assert(strlen(list) == 255);
	snprintf(line, sizeof(line), EVENT("update", "sequence", "Return", "",
		"26", "", "", "%s"), list);
	tk_composer_apply(&c, line);
	assert(c.nnext > 0 && c.nnext < c.matches && c.matches == 26);
	assert(strcmp(c.next[c.nnext - 1].label, "Greeting s") == 0);

	/* Events split across reads, and an overlong line */
	static const char stream_text[] = "OK\n"
		EVENT("start", "building", "Meta", "", "4", "", "", "") "\n";
	tk_composer_stream_t stream = {0};
	tk_composer_clear(&c);
	bool changed = false;
	for (size_t i = 0; i < sizeof(stream_text) - 1; i++)
		changed |= tk_composer_feed(&stream, &c, stream_text + i, 1);
	assert(changed && c.active && c.matches == 4);
	char big[5000];
	memset(big, 'x', sizeof(big));
	assert(!tk_composer_feed(&stream, &c, big, sizeof(big)));
	assert(!tk_composer_feed(&stream, &c, "\n", 1));
	static const char cancel[] =
		EVENT("cancel", "idle", "", "", "0", "", "", "") "\n";
	assert(tk_composer_feed(&stream, &c, cancel, sizeof(cancel) - 1));
	assert(!c.active);

	puts("test_composer: all checks passed");
}
