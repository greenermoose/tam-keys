/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Keys that applications report for themselves (KB24).
 *
 * Only the programs listed here are run, each as `name --binds`, with no
 * shell, no input, a deadline and an output cap. Their answers are text
 * to show: nothing in them is ever run.
 */
#include "tam_keys.h"

#include <tam.h>
#include <tam_uni.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ASK_TIMEOUT_MS /* the test build waits less */
#define ASK_TIMEOUT_MS 1000
#endif

#define GUIDE(name) \
	"https://github.com/greenermoose/" name "/blob/dev/keys/keybindings.md"

static const struct {
	const char *name, *guide;
} programs[TK_APP_COUNT] = {
	{ "tam-clam", GUIDE("tam-clam") },
	{ "tam-clif", GUIDE("tam-clif") },
	{ "tam-edit", GUIDE("tam-edit") },
	{ "tam-file", GUIDE("tam-file") },
	{ "tam-last", NULL },
	{ "tam-view", NULL },
};

static bool field(char *out, size_t cap, const char *s, size_t len)
{
	if (len == 0 || len >= cap || !tam_utf8_valid(s, len))
		return false;
	for (size_t i = 0; i < len; i++)
		if ((unsigned char)s[i] < 0x20 || s[i] == 0x7f)
			return false;
	memcpy(out, s, len);
	out[len] = '\0';
	return true;
}

static bool parse_line(tk_app_bind_t *b, const char *s, size_t len)
{
	char *out[] = { b->context, b->key, b->action, b->title };
	const size_t cap[] = { sizeof b->context, sizeof b->key,
	                       sizeof b->action, sizeof b->title };
	const char *end = s + len;
	for (int i = 0; i < 4; i++) {
		const char *tab = memchr(s, '\t', (size_t)(end - s));
		if ((i < 3) != (tab != NULL))
			return false;
		const char *stop = tab ? tab : end;
		if (!field(out[i], cap[i], s, (size_t)(stop - s)))
			return false;
		s = tab ? tab + 1 : end;
	}
	return true;
}

static void reject(tk_app_t *app, const char *problem)
{
	free(app->binds);
	app->binds = NULL;
	app->count = 0;
	snprintf(app->problem, sizeof app->problem, "%s", problem);
}

/* Bring each context's lines together, contexts in first-seen order and
 * lines in the program's order. */
static bool group(tk_app_t *app)
{
	tk_app_bind_t *sorted = malloc(app->count * sizeof *sorted);
	bool *used = calloc(app->count, sizeof *used);
	if (!sorted || !used) {
		free(sorted);
		free(used);
		return false;
	}
	size_t n = 0;
	for (size_t i = 0; i < app->count; i++) {
		if (used[i])
			continue;
		for (size_t j = i; j < app->count; j++) {
			if (used[j] || strcmp(app->binds[i].context,
			                      app->binds[j].context) != 0)
				continue;
			sorted[n++] = app->binds[j];
			used[j] = true;
		}
	}
	free(used);
	free(app->binds);
	app->binds = sorted;
	return true;
}

bool tk_app_parse(tk_app_t *app, const char *text, size_t len)
{
	reject(app, "");
	app->binds = calloc(TK_APP_MAX_BINDS, sizeof *app->binds);
	if (!app->binds) {
		reject(app, "Out of memory");
		return false;
	}
	for (size_t at = 0; at < len;) {
		const char *nl = memchr(text + at, '\n', len - at);
		size_t n = nl ? (size_t)(nl - text) - at : len - at;
		if (app->count == TK_APP_MAX_BINDS) {
			reject(app, "Listed too many keys");
			return false;
		}
		if (!parse_line(&app->binds[app->count], text + at, n)) {
			char why[80];
			snprintf(why, sizeof why, "Line %zu of its list could not be read",
			         app->count + 1);
			reject(app, why);
			return false;
		}
		app->count++;
		at += n + 1;
	}
	if (app->count == 0) {
		reject(app, "Listed no keys");
		return false;
	}
	if (!group(app)) {
		reject(app, "Out of memory");
		return false;
	}
	return true;
}

static void ask(tk_app_t *app)
{
	const char *const argv[] = { app->name, "--binds", NULL };
	const tam_exec_opts_t opts = {
		.timeout_ms = ASK_TIMEOUT_MS,
		.max_output = TK_APP_MAX_OUTPUT,
	};
	tam_exec_result_t res = tam_exec_opts(argv, &opts);
	if (res.error == ENOENT)
		reject(app, "Not installed");
	else if (res.timed_out)
		reject(app, "Did not answer in time");
	else if (res.truncated)
		reject(app, "Answered with too much text");
	else if (res.exit_code == 2)
		reject(app, "This version does not list its keys");
	else if (res.exit_code != 0) {
		/* The first line of what it said, made safe to show. */
		char said[160] = "", why[200];
		size_t n = 0;
		while (res.stderr_buf && n < res.stderr_len && n + 1 < sizeof said &&
		       res.stderr_buf[n] != '\n') {
			unsigned char c = (unsigned char)res.stderr_buf[n];
			said[n] = c < 0x20 || c > 0x7e ? ' ' : (char)c;
			n++;
		}
		said[n] = '\0';
		snprintf(why, sizeof why, "Failed (%d)%s%s", res.exit_code,
		         n ? ": " : "", said);
		reject(app, why);
	} else
		(void)tk_app_parse(app, res.stdout_buf, res.stdout_len);
	tam_exec_result_free(&res);
}

void tk_apps_load(tk_app_t apps[TK_APP_COUNT])
{
	tk_apps_free(apps);
	for (size_t i = 0; i < TK_APP_COUNT; i++) {
		apps[i].name = programs[i].name;
		apps[i].guide = programs[i].guide;
		ask(&apps[i]);
	}
}

void tk_apps_free(tk_app_t apps[TK_APP_COUNT])
{
	for (size_t i = 0; i < TK_APP_COUNT; i++) {
		free(apps[i].binds);
		apps[i] = (tk_app_t){0};
	}
}

static bool has(const char *text, const char *query)
{
	size_t n = strlen(query);
	for (; *text; text++) {
		size_t i = 0;
		while (i < n && text[i] &&
		       tolower((unsigned char)text[i]) == tolower((unsigned char)query[i]))
			i++;
		if (i == n)
			return true;
	}
	return n == 0;
}

size_t tk_apps_filter(const tk_app_t apps[TK_APP_COUNT], const char *query,
                      tk_app_row_t **out_rows)
{
	if (!query)
		query = "";
	size_t cap = TK_APP_COUNT;
	for (size_t a = 0; a < TK_APP_COUNT; a++)
		cap += 2 * apps[a].count;
	tk_app_row_t *rows = calloc(cap, sizeof *rows);
	*out_rows = rows;
	if (!rows)
		return 0;
	size_t n = 0;
	for (size_t a = 0; a < TK_APP_COUNT; a++) {
		const tk_app_t *app = &apps[a];
		if (!app->name)
			continue;
		const char *context = NULL;
		for (size_t i = 0; i < app->count; i++) {
			const tk_app_bind_t *b = &app->binds[i];
			if (!has(app->name, query) && !has(b->context, query) &&
			    !has(b->key, query) && !has(b->action, query) &&
			    !has(b->title, query))
				continue;
			if (!context || strcmp(context, b->context) != 0) {
				context = b->context;
				rows[n++] = (tk_app_row_t){ .app = a, .bind = i,
				                            .heading = true };
			}
			rows[n++] = (tk_app_row_t){ .app = a, .bind = i };
		}
	}
	/* Programs without keys come last, so each can say why. */
	for (size_t a = 0; a < TK_APP_COUNT; a++)
		if (apps[a].name && !apps[a].count && has(apps[a].name, query))
			rows[n++] = (tk_app_row_t){ .app = a, .heading = true };
	return n;
}
