/**
 *    Name:         framecheck.h
 *    Description:  The SDK's frame check, once (#658): a frame against expected.json, the whole frame against a
 *                  reference PNG (its pixels of alpha 0 left undecided, #120) and/or named regions, in 5 bits a
 *                  channel. janus check and sdk/tests/framecheck.py (through janus framecheck) both judge with it.
 *    Version:      0.4.0
 *    Created:      12-12-2026
 *    Modified:     28-12-2026 (0.4.0: fc_encode_png, #1090), 24-12-2026 (0.3.0: a count of frames from the program's start, #1017), 24-12-2026 (0.2.0: fc_expected_picture, #690), 17-12-2026 (0.1.1: fc_load_expected_json and fc_load_png, #860), 12-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FRAMECHECK_H
#define FRAMECHECK_H

#include <stddef.h>

/* One region of expected.json: either every pixel is rgb555, or every pixel is one of `allowed` (and, with
   at_least_count >= 0, at least that many are at_least_rgb). */
typedef struct {
	char *name;
	long x, y, w, h;
	int has_rgb;          /* 1: rgb is the colour of every pixel; 0: allowed is the set */
	int rgb[3];
	int (*allowed)[3];
	size_t nallowed;
	int has_at_least;
	int at_least_rgb[3];
	long at_least_count;
} fc_region;

typedef struct {
	long frames;
	/* 1 when expected.json says "from": "program": frames is counted from the program's start (fc_program_start), and
	   the run lasts that many more. 0 without it or with "power on": frames is the run's (#1017). */
	int from_program;
	fc_region *regions;
	size_t nregions;
	/* The reference frame, when expected.json names a "png": its path as framecheck.py printed it (the folder of
	   expected.json joined with "png" and normalised, os.path.normpath) and its pixels, RGBA row after row. */
	char *png_path;
	int rw, rh;
	unsigned char *ref_rgba;
} fc_expected;

/* The lines of a check, each without its newline, in the order framecheck.py printed them. */
typedef struct {
	char **lines;
	size_t n, cap;
} fc_lines;

/* Reads and validates expected.json. 0, or -1 with the reason in err (the text framecheck.py's ValueError had). */
int fc_load_expected(const char *path, fc_expected *out, char *err, size_t errlen);
/* fc_load_expected without reading the "png": png_path is set, ref_rgba stays NULL until fc_load_png reads it. For
   janus check, which runs a project whose expected frame isn't there yet and leaves the frame to accept (#860). */
int fc_load_expected_json(const char *path, fc_expected *out, char *err, size_t errlen);
/* Reads the reference frame fc_load_expected_json left: 0 (also when there is no "png", or it is read already), or
   -1 with err, as fc_load_expected. */
int fc_load_png(fc_expected *e, char *err, size_t errlen);
void fc_free_expected(fc_expected *e);

/* The frame a program starts in, from the headless's --trace, a line "f=<frame> m=0x<the master SH-2's PC> ..." at the
   end of each frame: the first one that ends in the program after some that ended in the IP.BIN, whose code waits at
   06002000H for the BIOS to read the program; or, when none did, the first one that ends outside the ROM after only
   frames in it, as under a boot ROM that runs no IP.BIN (chevoz's own for the checks, cheviman/saturn-chevoz#335). -1
   when the trace has neither (it ends before, or the disc has no IP.BIN's wait to see). The run that shows the program's frame n lasts this plus n frames: every frame before the program is
   the BIOS's, the drive's and the program's size, which an emulator's or a console's timing moves (#1017). */
long fc_program_start(const char *trace);

/* The frames of a run that has to see a program start: the BIOS starts the largest program work RAM-H holds, 1,008 KB,
   by frame 920 with the console's drive (decisions.md, #910); and those of a second try, for a slower one. */
#define FC_START_FRAMES 1000
#define FC_START_FRAMES_MORE 4000

/* Checks a frame. Returns 1 when everything matches, 0 when not, -1 on a memory error. The lines go to `lines`;
   `marks`, when not NULL, is w*h bytes set to 1 at every pixel that made a FAIL (a differing pixel of the reference,
   a pixel of an rgb555 region of another colour, a pixel of an allowed region outside its colours). */
int fc_check(const fc_expected *e, int w, int h, const unsigned char *rgba, fc_lines *lines, unsigned char *marks);
void fc_free_lines(fc_lines *l);

/* A PNG read as 8-bit RGBA (stb_image; a picture without alpha takes 255). 0, or -1 with err. */
int fc_read_png(const char *path, int *w, int *h, unsigned char **rgba, char *err, size_t errlen);

/* The same PNG fc_write_png writes, in memory: malloc'd, its bytes in *size; NULL with no memory (#1090). */
unsigned char *fc_encode_png(int w, int h, const unsigned char *rgba, size_t *size);

/* An 8-bit RGBA PNG (colour type 6), its rows stored in deflate's uncompressed blocks. 0, or -1. */
int fc_write_png(const char *path, int w, int h, const unsigned char *rgba);

/* Where the frame differs: the marked pixels in FC_DIFF_MARK, every other pixel the frame's own at a third of its
   brightness, so the marks stand out on any picture and the picture is still recognisable. */
void fc_diff_picture(int w, int h, const unsigned char *rgba, const unsigned char *marks, unsigned char *out);

/* The frame as it should be: the frame's own pixels, and where marks says one is wrong the reference's, the region's
   colour, or the first of an allowed region's, which it can't know better. w x h is the frame's, as fc_check had it. */
void fc_expected_picture(const fc_expected *e, int w, int h, const unsigned char *rgba, const unsigned char *marks,
	unsigned char *out);

#endif
