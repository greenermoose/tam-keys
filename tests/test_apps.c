/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Application keys (KB24). The fixtures are what tam-edit 1.3.5 and
 * tam-file 0.2.5 printed with one key each changed in a temporary config:
 * Ctrl+S saves by command in tam-edit, and Ctrl+X quits tam-file.
 */
#include "tam_keys.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *slurp(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	assert(f);
	char *text = calloc(1, TK_APP_MAX_OUTPUT);
	assert(text);
	*len = fread(text, 1, TK_APP_MAX_OUTPUT - 1, f);
	fclose(f);
	return text;
}

static const tk_app_bind_t *by_key(const tk_app_t *app, const char *key)
{
	for (size_t i = 0; i < app->count; i++)
		if (strcmp(app->binds[i].key, key) == 0)
			return &app->binds[i];
	return NULL;
}

static void stub(const char *dir, const char *name, const char *body)
{
	char path[512];
	snprintf(path, sizeof path, "%s/%s", dir, name);
	FILE *f = fopen(path, "w");
	assert(f);
	fprintf(f, "#!/bin/sh\n[ \"$1\" = --binds ] || exit 9\n%s\n", body);
	assert(fclose(f) == 0);
	assert(chmod(path, 0700) == 0);
}

static void check_recorded(void)
{
	tk_app_t apps[TK_APP_COUNT] = {0};
	apps[0].name = "tam-edit";
	apps[1].name = "tam-file";
	size_t len;
	char *text = slurp("tests/fixtures/tam-edit.binds", &len);
	assert(tk_app_parse(&apps[0], text, len));
	free(text);
	text = slurp("tests/fixtures/tam-file.binds", &len);
	assert(tk_app_parse(&apps[1], text, len));
	free(text);

	assert(strcmp(by_key(&apps[0], "Ctrl+S")->action, "command:save") == 0);
	assert(strcmp(by_key(&apps[1], "Ctrl+X")->action, "quit") == 0);
	assert(!by_key(&apps[1], "Ctrl+Q"));

	/* One heading per program and context, then its keys. */
	tk_app_row_t *rows = NULL;
	size_t n = tk_apps_filter(apps, "", &rows);
	assert(n == apps[0].count + apps[1].count + 2);
	assert(rows[0].heading && rows[0].app == 0 && !rows[1].heading);
	assert(rows[apps[0].count + 1].heading && rows[apps[0].count + 1].app == 1);
	free(rows);

	n = tk_apps_filter(apps, "CTRL+X", &rows);
	assert(n == 4); /* cut in tam-edit, quit in tam-file */
	free(rows);
	n = tk_apps_filter(apps, "no such key", &rows);
	assert(n == 0);
	free(rows);

	tk_apps_free(apps);
}

static void check_bad_text(void)
{
	static const char *const bad[] = {
		"", "Editor\tCtrl+S\tsave\n", "a\tb\tc\td\te\n",
		"Editor\t\tsave\tSave\n", "Editor\tCtrl+S\tsave\tSa\033ve\n",
		"Editor\tCtrl+S\tsave\t\xff\n",
		"Editor\tCtrl+S\tsave\tSave\nnot a binding\n",
	};
	tk_app_t app = {0};
	for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		assert(!tk_app_parse(&app, bad[i], strlen(bad[i])));
		assert(!app.binds && !app.count && app.problem[0]);
	}
	/* Contexts are brought together; a last line needs no newline. */
	static const char mixed[] =
		"A\t1\tx\tX\nB\t2\ty\tY\nA\t3\tz\tZ";
	assert(tk_app_parse(&app, mixed, strlen(mixed)));
	assert(app.count == 3 && strcmp(app.binds[1].key, "3") == 0 &&
	       strcmp(app.binds[2].context, "B") == 0);
	free(app.binds);
}

/* The programs are found on PATH, here a folder of stand-ins. */
static void check_asking(void)
{
	char dir[] = "/tmp/tk-apps.XXXXXX";
	assert(mkdtemp(dir));
	stub(dir, "tam-edit", "printf 'Editor\\tCtrl+S\\tsave\\tSave\\n'");
	stub(dir, "tam-file", "echo 'tam-file: bad keymap' >&2; exit 1");
	stub(dir, "tam-clam", "exit 2");
	stub(dir, "tam-clif", "exec /bin/sleep 5");
	stub(dir, "tam-view",
		"while :; do echo 0123456789012345678901234567890123456789; done");
	const char *old = getenv("PATH");
	char *path = strdup(old ? old : "");
	assert(setenv("PATH", dir, 1) == 0);
	tk_app_t apps[TK_APP_COUNT] = {0};
	tk_apps_load(apps);
	assert(setenv("PATH", path, 1) == 0);
	free(path);

	for (size_t i = 0; i < TK_APP_COUNT; i++) {
		const tk_app_t *a = &apps[i];
		if (strcmp(a->name, "tam-edit") == 0)
			assert(a->count == 1 && !a->problem[0]);
		else if (strcmp(a->name, "tam-file") == 0)
			assert(strcmp(a->problem,
				"Failed (1): tam-file: bad keymap") == 0);
		else if (strcmp(a->name, "tam-clam") == 0)
			assert(strstr(a->problem, "does not list"));
		else if (strcmp(a->name, "tam-clif") == 0)
			assert(strstr(a->problem, "in time"));
		else if (strcmp(a->name, "tam-view") == 0)
			assert(strstr(a->problem, "too much"));
		else
			assert(strcmp(a->problem, "Not installed") == 0);
	}
	/* A program without keys keeps a row that can explain itself. */
	tk_app_row_t *rows = NULL;
	assert(tk_apps_filter(apps, "", &rows) == TK_APP_COUNT + 1);
	assert(strcmp(apps[rows[0].app].name, "tam-edit") == 0 && !rows[1].heading);
	free(rows);
	tk_apps_free(apps);

	static const char *const made[] = {
		"tam-edit", "tam-file", "tam-clam", "tam-clif", "tam-view"
	};
	for (size_t i = 0; i < sizeof made / sizeof made[0]; i++) {
		char file[512];
		snprintf(file, sizeof file, "%s/%s", dir, made[i]);
		assert(unlink(file) == 0);
	}
	assert(rmdir(dir) == 0);
}

int main(void)
{
	check_recorded();
	check_bad_text();
	check_asking();
	puts("test_apps: all checks passed");
	return 0;
}
