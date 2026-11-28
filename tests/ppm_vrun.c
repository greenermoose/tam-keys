/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * ppm_vrun FILE R G B TOL
 *
 * Print the longest vertical run of pixels within TOL of colour (R, G, B)
 * in a binary PPM (P6, maxval 255) image. The headless HiDPI test uses it
 * to find the list scrollbar thumb in a grim capture.
 */
#include <stdio.h>
#include <stdlib.h>

static int read_num(FILE *f) {
	int c, v = 0, got = 0;
	while ((c = fgetc(f)) != EOF) {
		if (c == '#') {
			while ((c = fgetc(f)) != EOF && c != '\n')
				;
			continue;
		}
		if (c >= '0' && c <= '9') {
			v = v * 10 + (c - '0');
			got = 1;
		} else if (got) {
			break;
		}
	}
	return got ? v : -1;
}

int main(int argc, char **argv) {
	if (argc != 6) {
		fprintf(stderr, "usage: ppm_vrun FILE R G B TOL\n");
		return 2;
	}
	FILE *f = fopen(argv[1], "rb");
	if (!f) {
		perror(argv[1]);
		return 2;
	}
	if (fgetc(f) != 'P' || fgetc(f) != '6') {
		fprintf(stderr, "ppm_vrun: not a P6 image\n");
		return 2;
	}
	int w = read_num(f), h = read_num(f), max = read_num(f);
	if (w <= 0 || h <= 0 || max != 255 || w > 32768 || h > 32768) {
		fprintf(stderr, "ppm_vrun: unsupported header\n");
		return 2;
	}
	int r = atoi(argv[2]), g = atoi(argv[3]), b = atoi(argv[4]);
	int tol = atoi(argv[5]);
	int *run = calloc((size_t)w, sizeof(*run));
	unsigned char *row = malloc((size_t)w * 3);
	if (!run || !row)
		return 2;
	int best = 0;
	for (int y = 0; y < h; y++) {
		if (fread(row, 3, (size_t)w, f) != (size_t)w)
			break;
		for (int x = 0; x < w; x++) {
			const unsigned char *p = row + (size_t)x * 3;
			if (abs(p[0] - r) <= tol && abs(p[1] - g) <= tol &&
			    abs(p[2] - b) <= tol) {
				if (++run[x] > best)
					best = run[x];
			} else {
				run[x] = 0;
			}
		}
	}
	printf("%d\n", best);
	free(run);
	free(row);
	fclose(f);
	return 0;
}
