/**
 *    Name:         framecheck.c
 *    Description:  The SDK's frame check, once (#658): sdk/tests/framecheck.py's load_expected and check_frame in C,
 *                  so janus check runs it with no Python and framecheck.py calls it through janus framecheck.
 *    Version:      0.4.0
 *    Created:      12-12-2026
 *    Modified:     26-12-2026 (0.4.0: a program's start under a boot ROM that runs no IP.BIN, chevoz's own,
 *                  cheviman/saturn-chevoz#335),
 *                  24-12-2026 (0.3.0: a count of frames from the program's start, #1017),
 *                  24-12-2026 (0.2.0: fc_expected_picture, #690),
 *                  17-12-2026 (0.1.1: expected.json read apart from its png, so janus check runs with none yet, #860),
 *                  12-12-2026
 *    Author:       Sebastian Toyos
 */

#include "framecheck.h"

#include "cJSON.h"
#include "stb_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#endif

/* Magenta: a colour Saturn text and backgrounds in the template do not use, so the marks stand out on any picture. */
#define FC_DIFF_MARK_R 255
#define FC_DIFF_MARK_G 0
#define FC_DIFF_MARK_B 255

/* framecheck.py compares 5 bits a channel, the VDP's colour depth: 8-bit channels are compared >> 3. */
#define FC_CHANNEL_SHIFT 3

/* framecheck.py lists the first 8 differing pixels of the reference under its FAIL line. */
#define FC_FIRST_LINES 8

/* Deflate's stored block holds at most 65535 bytes (RFC 1951 3.2.4: LEN is 16 bits). */
#define FC_STORED_MAX 65535
/* Adler-32's modulus, the largest prime below 65536 (RFC 1950 8.2). */
#define FC_ADLER_MOD 65521u

/* Python's json.load, then cJSON_Parse: the same error the SDK's frame check prints for a broken expected.json. */
#define FC_ERR_NOT_JSON "%s: not valid JSON"
#define FC_ERR_MEM "out of memory"

/* A duplicate of a NUL-terminated string; NULL on a memory error. */
static char *fc_dup(const char *s)
{
	size_t len = strlen(s) + 1;
	char *d = (char *)malloc(len);
	if (d != NULL)
		memcpy(d, s, len);
	return d;
}

/* The lines of a check, each without its newline, in the order framecheck.py printed them. */
static int fc_lines_add(fc_lines *l, const char *fmt, ...)
{
	va_list ap;
	char *s;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	if (n < 0)
		return -1;
	s = (char *)malloc((size_t)n + 1);
	if (s == NULL)
		return -1;
	va_start(ap, fmt);
	vsnprintf(s, (size_t)n + 1, fmt, ap);
	va_end(ap);
	if (l->n == l->cap) {
		size_t cap = l->cap ? l->cap * 2 : 16;
		char **lines = (char **)realloc(l->lines, cap * sizeof(*lines));
		if (lines == NULL) {
			free(s);
			return -1;
		}
		l->lines = lines;
		l->cap = cap;
	}
	l->lines[l->n++] = s;
	return 0;
}

/* A file opened by its UTF-8 path: on Windows fopen takes the ANSI code page, which loses any other character of a
   project's folder name, so the path goes to _wfopen as UTF-16 (as janus.c's open_rb). */
static FILE *fc_fopen(const char *path, const char *mode)
{
#ifdef _WIN32
	wchar_t wpath[MAX_PATH * 4], wmode[8];
	if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, (int)(sizeof(wpath) / sizeof(wpath[0]))) <= 0)
		return NULL;
	if (MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, (int)(sizeof(wmode) / sizeof(wmode[0]))) <= 0)
		return NULL;
	return _wfopen(wpath, wmode);
#else
	return fopen(path, mode);
#endif
}

/* The whole file, NUL-terminated; NULL without a file or on a memory error. len_out, when not NULL, its size. */
static char *fc_read_file_len(const char *path, size_t *len_out)
{
	FILE *f;
	char *buf;
	long len;

	f = fc_fopen(path, "rb");
	if (f == NULL)
		return NULL;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (len < 0) {
		fclose(f);
		return NULL;
	}
	buf = (char *)malloc((size_t)len + 1);
	if (buf == NULL) {
		fclose(f);
		return NULL;
	}
	if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
		free(buf);
		fclose(f);
		return NULL;
	}
	buf[len] = '\0';
	fclose(f);
	if (len_out != NULL)
		*len_out = (size_t)len;
	return buf;
}

static char *fc_read_file(const char *path)
{
	return fc_read_file_len(path, NULL);
}

/* Python's int on a float: a number is an integer when its value has no fraction. cJSON gives booleans their own
   type, so they are not numbers here (Python's isinstance(x, bool) check). */
static int fc_is_int(const cJSON *v)
{
	if (v == NULL || !cJSON_IsNumber(v))
		return 0;
	return v->valuedouble == (double)(long)v->valuedouble;
}

static long fc_long(const cJSON *v)
{
	return (long)v->valuedouble;
}

/* Python's os.path.dirname: everything before the last separator, "" without one. On Windows both '/' and '\\'
   separate. */
static char *fc_dirname(const char *path)
{
	const char *sep = NULL;
	const char *p = path;
	size_t len;
	char *dir;

	for (; *p; p++) {
#ifdef _WIN32
		if (*p == '/' || *p == '\\')
#else
		if (*p == '/')
#endif
			sep = p;
	}
	len = sep ? (size_t)(sep - path) : 0;
	dir = (char *)malloc(len + 1);
	if (dir == NULL)
		return NULL;
	memcpy(dir, path, len);
	dir[len] = '\0';
	return dir;
}

/* Python's os.path.isabs: an absolute path starts with a separator or, on Windows, with a drive "X:". */
static int fc_isabs(const char *p)
{
#ifdef _WIN32
	if (p[0] == '\\' || p[0] == '/')
		return 1;
	return p[0] != '\0' && p[1] == ':' &&
		((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z'));
#else
	(void)p;
	return p[0] == '/';
#endif
}

/* os.path.join: png alone when it is absolute, dirname + separator + png otherwise, png alone when dirname is "". */
static char *fc_join(const char *dir, const char *png)
{
	char *joined;
	size_t dlen, plen;

	if (fc_isabs(png))
		return fc_dup(png);
	if (dir[0] == '\0')
		return fc_dup(png);
	dlen = strlen(dir);
	plen = strlen(png);
	joined = (char *)malloc(dlen + 1 + plen + 1);
	if (joined == NULL)
		return NULL;
	memcpy(joined, dir, dlen);
	joined[dlen] = '/';
	memcpy(joined + dlen + 1, png, plen);
	joined[dlen + 1 + plen] = '\0';
	return joined;
}

/* The components of a path around its separators; a leading separator or drive is the root. */
static char **fc_split(const char *path, size_t *out)
{
	char **parts;
	size_t cap, n, i;

	cap = 16;
	n = 0;
	parts = (char **)calloc(cap, sizeof(*parts));
	if (parts == NULL)
		return NULL;
	{
		size_t len = strlen(path);
		for (i = 0; i < len; ) {
			size_t start = i;
			size_t j;
			while (i < len && path[i] != '/' && path[i] != '\\')
				i++;
			if (i > start) {
				char *part = (char *)malloc(i - start + 1);
				if (part == NULL) {
					for (j = 0; j < n; j++)
						free(parts[j]);
					free(parts);
					return NULL;
				}
				memcpy(part, path + start, i - start);
				part[i - start] = '\0';
				if (n == cap) {
					char **grown;
					cap *= 2;
					grown = (char **)realloc(parts, cap * sizeof(*parts));
					if (grown == NULL) {
						free(part);
						for (j = 0; j < n; j++)
							free(parts[j]);
						free(parts);
						return NULL;
					}
					parts = grown;
				}
				parts[n++] = part;
			}
			while (i < len && (path[i] == '/' || path[i] == '\\'))
				i++;
		}
	}
	*out = n;
	return parts;
}

/* The platform's separator, the one os.path.normpath writes. */
#ifdef _WIN32
#define FC_SEP '\\'
#else
#define FC_SEP '/'
#endif

/* os.path.normpath: separators become the platform's, empty and "." components go, ".." removes the previous kept
   component (kept when the path is relative and there is none to remove, dropped when the path has a root), an empty
   result is ".". The root stays in front: "/" on POSIX; on Windows a drive "X:" and a separator after it. */
static char *fc_normpath(const char *path)
{
	char prefix[4];
	size_t plen = 0, i, keep = 0, n = 0, total;
	char **parts, *out;
	int has_root;

#ifdef _WIN32
	if (path[0] != '\0' && path[1] == ':') {
		prefix[plen++] = path[0];
		prefix[plen++] = ':';
		path += 2;
	}
#endif
	has_root = path[0] == '/' || path[0] == '\\';
	if (has_root)
		prefix[plen++] = FC_SEP;
	prefix[plen] = '\0';

	parts = fc_split(path, &n);
	if (parts == NULL)
		return NULL;
	/* parts is reused in place as the kept list: a kept component is never ahead of the one being read. */
	for (i = 0; i < n; i++) {
		char *c = parts[i];
		if (strcmp(c, ".") == 0) {
			free(c);
		} else if (strcmp(c, "..") == 0 && keep > 0 && strcmp(parts[keep - 1], "..") != 0) {
			free(c);
			free(parts[--keep]);
		} else if (strcmp(c, "..") == 0 && has_root) {
			free(c);
		} else {
			parts[keep++] = c;
		}
	}
	total = plen + 2;
	for (i = 0; i < keep; i++)
		total += strlen(parts[i]) + 1;
	out = (char *)malloc(total);
	if (out != NULL) {
		size_t o = plen;
		memcpy(out, prefix, plen);
		for (i = 0; i < keep; i++) {
			size_t l = strlen(parts[i]);
			if (i > 0)
				out[o++] = FC_SEP;
			memcpy(out + o, parts[i], l);
			o += l;
		}
		if (o == 0)
			out[o++] = '.';
		out[o] = '\0';
	}
	for (i = 0; i < keep; i++)
		free(parts[i]);
	free(parts);
	return out;
}

/* The integer of a region's key, or 0 when it is missing or not an integer (Python would crash on a float x). */
static int fc_int_field(const cJSON *r, const char *key, long *out)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(r, key);
	if (!fc_is_int(v))
		return 0;
	*out = fc_long(v);
	return 1;
}

/* The three integers of a region's "rgb555" or of an "allowed" entry, 5 bits a channel. */
static int fc_rgb_field(const cJSON *r, const char *key, int out[3])
{
	const cJSON *v = (key != NULL && key[0] != '\0') ? cJSON_GetObjectItemCaseSensitive(r, key) : r;
	int i;
	if (v == NULL || !cJSON_IsArray(v) || cJSON_GetArraySize(v) != 3)
		return 0;
	for (i = 0; i < 3; i++) {
		const cJSON *c = cJSON_GetArrayItem(v, i);
		if (!fc_is_int(c))
			return 0;
		out[i] = (int)fc_long(c);
	}
	return 1;
}

/* read_png 0 leaves the reference frame unread: png_path set, ref_rgba NULL (fc_load_expected_json). */
static int fc_load(const char *path, fc_expected *out, int read_png, char *err, size_t errlen)
{
	char *text;
	cJSON *root;
	const cJSON *frames, *from, *regions_json, *png;
	fc_region *regions = NULL;
	size_t nregions = 0, nalloc = 0, i;

	memset(out, 0, sizeof(*out));
	text = fc_read_file(path);
	if (text == NULL) {
		snprintf(err, errlen, FC_ERR_NOT_JSON, path);
		return -1;
	}
	root = cJSON_Parse(text);
	free(text);
	if (root == NULL) {
		snprintf(err, errlen, FC_ERR_NOT_JSON, path);
		return -1;
	}

	frames = cJSON_GetObjectItemCaseSensitive(root, "frames");
	if (!fc_is_int(frames) || fc_long(frames) < 1) {
		snprintf(err, errlen, "%s: 'frames' must be a positive integer", path);
		cJSON_Delete(root);
		return -1;
	}
	out->frames = fc_long(frames);

	from = cJSON_GetObjectItemCaseSensitive(root, "from");
	if (from != NULL && (!cJSON_IsString(from) ||
			(strcmp(from->valuestring, "program") != 0 && strcmp(from->valuestring, "power on") != 0))) {
		snprintf(err, errlen, "%s: 'from' must be \"program\" or \"power on\"", path);
		cJSON_Delete(root);
		return -1;
	}
	out->from_program = from != NULL && strcmp(from->valuestring, "program") == 0;

	png = cJSON_GetObjectItemCaseSensitive(root, "png");
	regions_json = cJSON_GetObjectItemCaseSensitive(root, "regions");
	if (png == NULL && (regions_json == NULL || !cJSON_IsArray(regions_json) || cJSON_GetArraySize(regions_json) == 0)) {
		snprintf(err, errlen, "%s: 'regions' must be a non-empty list", path);
		cJSON_Delete(root);
		return -1;
	}

	/* "regions" when present but not an array is taken as no regions, as Python's isinstance check. */
	if (regions_json != NULL && cJSON_IsArray(regions_json)) {
		nalloc = (size_t)cJSON_GetArraySize(regions_json);
		if (nalloc > 0) {
			regions = (fc_region *)calloc(nalloc, sizeof(*regions));
			if (regions == NULL) {
				snprintf(err, errlen, FC_ERR_MEM);
				cJSON_Delete(root);
				return -1;
			}
			/* Owned by out from here, so fc_free_expected frees whatever an error leaves half built. */
			out->regions = regions;
			out->nregions = nregions = nalloc;
		}
	}

	for (i = 0; regions_json != NULL && cJSON_IsArray(regions_json) && i < nalloc; i++) {
		const cJSON *r = cJSON_GetArrayItem(regions_json, (int)i);
		const cJSON *name = cJSON_GetObjectItemCaseSensitive(r, "name");
		const cJSON *rgb555 = cJSON_GetObjectItemCaseSensitive(r, "rgb555");
		const cJSON *allowed = cJSON_GetObjectItemCaseSensitive(r, "allowed");
		const cJSON *atleast = cJSON_GetObjectItemCaseSensitive(r, "atLeast");
		int has_rgb = rgb555 != NULL;
		int has_allowed = allowed != NULL;
		char namebuf[256];
		size_t k;
		fc_region *reg;

		if (name == NULL || !cJSON_IsString(name) || name->valuestring[0] == '\0') {
			snprintf(err, errlen, "%s: region missing 'name'", path);
			cJSON_Delete(root);
			fc_free_expected(out);
			return -1;
		}
		snprintf(namebuf, sizeof(namebuf), "%s", name->valuestring);
		if (has_rgb == has_allowed) {
			snprintf(err, errlen, "%s: region '%s' must have either 'rgb555' or 'allowed'", path, namebuf);
			cJSON_Delete(root);
			fc_free_expected(out);
			return -1;
		}
		reg = &regions[i];
		reg->name = fc_dup(namebuf);
		if (reg->name == NULL) {
			snprintf(err, errlen, FC_ERR_MEM);
			cJSON_Delete(root);
			fc_free_expected(out);
			return -1;
		}
		if (has_allowed) {
			if (!cJSON_IsArray(allowed) || cJSON_GetArraySize(allowed) == 0) {
				snprintf(err, errlen, "%s: region '%s' 'allowed' must be a non-empty list", path, namebuf);
				cJSON_Delete(root);
				fc_free_expected(out);
				return -1;
			}
			reg->nallowed = (size_t)cJSON_GetArraySize(allowed);
			reg->allowed = (int (*)[3])calloc(reg->nallowed, 3 * sizeof(int));
			if (reg->allowed == NULL) {
				snprintf(err, errlen, FC_ERR_MEM);
				cJSON_Delete(root);
				fc_free_expected(out);
				return -1;
			}
			for (k = 0; k < reg->nallowed; k++) {
				const cJSON *c = cJSON_GetArrayItem(allowed, (int)k);
				if (!fc_rgb_field(c, NULL, reg->allowed[k])) {
					snprintf(err, errlen, "%s: region '%s' 'allowed' entries must be [r,g,b]", path, namebuf);
					cJSON_Delete(root);
					fc_free_expected(out);
					return -1;
				}
			}
			if (atleast != NULL) {
				const cJSON *alrgb = cJSON_GetObjectItemCaseSensitive(atleast, "rgb555");
				const cJSON *alcount = cJSON_GetObjectItemCaseSensitive(atleast, "count");
				if (!fc_rgb_field(alrgb, NULL, reg->at_least_rgb)) {
					snprintf(err, errlen, "%s: region '%s' 'atLeast.rgb555' must be [r,g,b]", path, namebuf);
					cJSON_Delete(root);
					fc_free_expected(out);
					return -1;
				}
				if (!fc_is_int(alcount) || fc_long(alcount) < 0) {
					snprintf(err, errlen, "%s: region '%s' 'atLeast.count' must be a non-negative integer", path, namebuf);
					cJSON_Delete(root);
					fc_free_expected(out);
					return -1;
				}
				reg->has_at_least = 1;
				reg->at_least_count = fc_long(alcount);
			}
		} else {
			if (!fc_rgb_field(rgb555, NULL, reg->rgb)) {
				snprintf(err, errlen, "%s: region '%s' 'rgb555' must be [r,g,b]", path, namebuf);
				cJSON_Delete(root);
				fc_free_expected(out);
				return -1;
			}
			reg->has_rgb = 1;
		}
		{
			static const char *keys[4] = { "x", "y", "w", "h" };
			long *vals[4];
			int j;
			vals[0] = &reg->x;
			vals[1] = &reg->y;
			vals[2] = &reg->w;
			vals[3] = &reg->h;
			for (j = 0; j < 4; j++) {
				if (!fc_int_field(r, keys[j], vals[j])) {
					snprintf(err, errlen, "%s: region '%s' '%s' must be an integer", path, namebuf, keys[j]);
					cJSON_Delete(root);
					fc_free_expected(out);
					return -1;
				}
			}
		}
	}
	if (png != NULL) {
		char *dir, *joined, *norm;
		if (!cJSON_IsString(png) || png->valuestring[0] == '\0') {
			snprintf(err, errlen, "%s: 'png' must be a path", path);
			cJSON_Delete(root);
			fc_free_expected(out);
			return -1;
		}
		dir = fc_dirname(path);
		joined = dir ? fc_join(dir, png->valuestring) : NULL;
		free(dir);
		if (joined == NULL) {
			snprintf(err, errlen, FC_ERR_MEM);
			cJSON_Delete(root);
			fc_free_expected(out);
			return -1;
		}
		norm = fc_normpath(joined);
		free(joined);
		if (norm == NULL) {
			snprintf(err, errlen, FC_ERR_MEM);
			cJSON_Delete(root);
			fc_free_expected(out);
			return -1;
		}
		out->png_path = norm;
		if (read_png && fc_read_png(norm, &out->rw, &out->rh, &out->ref_rgba, err, errlen) != 0) {
			cJSON_Delete(root);
			fc_free_expected(out);
			return -1;
		}
	}
	cJSON_Delete(root);
	return 0;
}

int fc_load_expected(const char *path, fc_expected *out, char *err, size_t errlen)
{
	return fc_load(path, out, 1, err, errlen);
}

int fc_load_expected_json(const char *path, fc_expected *out, char *err, size_t errlen)
{
	return fc_load(path, out, 0, err, errlen);
}

int fc_load_png(fc_expected *e, char *err, size_t errlen)
{
	if (e->png_path == NULL || e->ref_rgba != NULL)
		return 0;
	return fc_read_png(e->png_path, &e->rw, &e->rh, &e->ref_rgba, err, errlen);
}

/* The SH-2's address without the bits that choose the cache, which name the same memory. */
#define FC_ADDRESS_MASK 0x1FFFFFFFul
/* The BIOS puts the IP.BIN at 06002000H and runs its code there (the SDK's ip.sx); the program it reads goes after it,
   and nothing of the disc's is below. The BIOS's own ROM ends far before, at 0007FFFFH. */
#define FC_HWRAM_FIRST 0x06000000ul
#define FC_IP_FIRST 0x06002000ul
#define FC_IP_END 0x06004000ul
#define FC_BIOS_END 0x00080000ul

long fc_program_start(const char *trace)
{
	int in_ip = 0, in_rom = 0, in_ram = 0;
	const char *line = trace;
	while (line != NULL && *line != '\0') {
		long frame;
		unsigned long pc;
		if (sscanf(line, "f=%ld m=0x%lx", &frame, &pc) == 2) {
			pc &= FC_ADDRESS_MASK;
			if (pc < FC_BIOS_END)
				in_rom = 1;
			else {
				if (pc >= FC_IP_FIRST && pc < FC_IP_END)
					in_ip = 1;
				/* The IP.BIN calls the BIOS for its read, and a frame can end there. With no frame in the IP.BIN at all:
				   chevoz's boot ROM for the checks (cheviman/saturn-chevoz#335) runs none and reads the program from ROM,
				   so the first frame that ends outside the ROM is the program's, unless it is in the system's own RAM below the
				   IP.BIN's address. */
				else if (in_ip || (in_rom && !in_ram && (pc >= FC_IP_END || pc < FC_HWRAM_FIRST)))
					return frame;
				in_ram = 1;
			}
		}
		line = strchr(line, '\n');
		if (line != NULL)
			line++;
	}
	return -1;
}

void fc_free_expected(fc_expected *e)
{
	size_t i;
	for (i = 0; i < e->nregions; i++) {
		free(e->regions[i].name);
		free(e->regions[i].allowed);
	}
	free(e->regions);
	free(e->png_path);
	stbi_image_free(e->ref_rgba);
	memset(e, 0, sizeof(*e));
}

int fc_check(const fc_expected *e, int w, int h, const unsigned char *rgba, fc_lines *lines, unsigned char *marks)
{
	int all_ok = 1;
	long i;

	if (e->ref_rgba != NULL) {
		long diff = 0, decided = 0;
		long first_x[FC_FIRST_LINES], first_y[FC_FIRST_LINES];
		int first_got[FC_FIRST_LINES][3], first_want[FC_FIRST_LINES][3];
		int nfirst = 0;
		if (e->rw != w || e->rh != h) {
			if (fc_lines_add(lines, "FAIL frame: %s is %dx%d, the frame is %dx%d",
					e->png_path, e->rw, e->rh, w, h) != 0)
				return -1;
			all_ok = 0;
		} else {
			long y, x;
			for (y = 0; y < h; y++) {
				for (x = 0; x < w; x++) {
					long idx = (y * w + x) * 4;
					if (e->ref_rgba[idx + 3] == 0)
						continue;
					decided++;
					{
						int got[3], want[3], j;
						for (j = 0; j < 3; j++) {
							got[j] = rgba[idx + j] >> FC_CHANNEL_SHIFT;
							want[j] = e->ref_rgba[idx + j] >> FC_CHANNEL_SHIFT;
						}
						if (got[0] != want[0] || got[1] != want[1] || got[2] != want[2]) {
							if (nfirst < FC_FIRST_LINES) {
								first_x[nfirst] = x;
								first_y[nfirst] = y;
								memcpy(first_got[nfirst], got, sizeof(got));
								memcpy(first_want[nfirst], want, sizeof(want));
								nfirst++;
							}
							if (marks != NULL)
								marks[y * w + x] = 1;
							diff++;
						}
					}
				}
			}
			{
				long undecided = (long)w * h - decided;
				if (diff == 0) {
					if (undecided > 0) {
						if (fc_lines_add(lines, "ok   frame (%s, %ld undecided)", e->png_path, undecided) != 0)
							return -1;
					} else {
						if (fc_lines_add(lines, "ok   frame (%s)", e->png_path) != 0)
							return -1;
					}
				} else {
					int rc = undecided > 0
						? fc_lines_add(lines, "FAIL frame: %ld of %ld pixels differ from %s, %ld undecided", diff, decided, e->png_path, undecided)
						: fc_lines_add(lines, "FAIL frame: %ld of %ld pixels differ from %s", diff, decided, e->png_path);
					if (rc != 0)
						return -1;
					for (i = 0; i < nfirst; i++) {
						if (fc_lines_add(lines, "     (%ld,%ld) = [%d,%d,%d], expected [%d,%d,%d]",
								first_x[i], first_y[i],
								first_got[i][0], first_got[i][1], first_got[i][2],
								first_want[i][0], first_want[i][1], first_want[i][2]) != 0)
							return -1;
					}
					all_ok = 0;
				}
			}
		}
	}

	for (i = 0; i < (long)e->nregions; i++) {
		const fc_region *r = &e->regions[i];
		if (r->x < 0 || r->y < 0 || r->x + r->w > w || r->y + r->h > h) {
			if (fc_lines_add(lines, "FAIL %s: region %ld,%ld %ldx%ld outside the %dx%d frame",
					r->name, r->x, r->y, r->w, r->h, w, h) != 0)
				return -1;
			all_ok = 0;
			continue;
		}
		if (r->has_rgb) {
			long diff = 0;
			long first_x = -1, first_y = -1;
			int first_got[3] = { 0, 0, 0 };
			long y, x;
			for (y = r->y; y < r->y + r->h; y++) {
				for (x = r->x; x < r->x + r->w; x++) {
					long idx = (y * w + x) * 4;
					int got[3], j;
					for (j = 0; j < 3; j++)
						got[j] = rgba[idx + j] >> FC_CHANNEL_SHIFT;
					if (got[0] != r->rgb[0] || got[1] != r->rgb[1] || got[2] != r->rgb[2]) {
						if (first_x < 0) {
							first_x = x;
							first_y = y;
							memcpy(first_got, got, sizeof(got));
						}
						if (marks != NULL)
							marks[y * w + x] = 1;
						diff++;
					}
				}
			}
			if (diff == 0) {
				if (fc_lines_add(lines, "ok   %s", r->name) != 0)
					return -1;
			} else {
				if (fc_lines_add(lines, "FAIL %s: %ld of %ld pixels differ; first at (%ld,%ld) = [%d,%d,%d] (5-bit), expected [%d,%d,%d]",
						r->name, diff, r->w * r->h, first_x, first_y,
						first_got[0], first_got[1], first_got[2],
						r->rgb[0], r->rgb[1], r->rgb[2]) != 0)
					return -1;
				all_ok = 0;
			}
		} else {
			long outside = 0, at_least_count = 0;
			long first_out_x = -1, first_out_y = -1;
			int first_out_got[3] = { 0, 0, 0 };
			long y, x;
			size_t k;

			/* framecheck.py's two passes: the atLeast count first, then the outside pixels. */
			if (r->has_at_least) {
				for (y = r->y; y < r->y + r->h; y++) {
					for (x = r->x; x < r->x + r->w; x++) {
						long idx = (y * w + x) * 4;
						if ((rgba[idx] >> FC_CHANNEL_SHIFT) == r->at_least_rgb[0] &&
								(rgba[idx + 1] >> FC_CHANNEL_SHIFT) == r->at_least_rgb[1] &&
								(rgba[idx + 2] >> FC_CHANNEL_SHIFT) == r->at_least_rgb[2])
							at_least_count++;
					}
				}
			}
			for (y = r->y; y < r->y + r->h; y++) {
				for (x = r->x; x < r->x + r->w; x++) {
					long idx = (y * w + x) * 4;
					int pr = rgba[idx] >> FC_CHANNEL_SHIFT;
					int pg = rgba[idx + 1] >> FC_CHANNEL_SHIFT;
					int pb = rgba[idx + 2] >> FC_CHANNEL_SHIFT;
					int in = 0;
					for (k = 0; k < r->nallowed; k++) {
						if (r->allowed[k][0] == pr && r->allowed[k][1] == pg && r->allowed[k][2] == pb) {
							in = 1;
							break;
						}
					}
					if (!in) {
						if (first_out_x < 0) {
							first_out_x = x;
							first_out_y = y;
							first_out_got[0] = rgba[idx] >> FC_CHANNEL_SHIFT;
							first_out_got[1] = rgba[idx + 1] >> FC_CHANNEL_SHIFT;
							first_out_got[2] = rgba[idx + 2] >> FC_CHANNEL_SHIFT;
						}
						if (marks != NULL)
							marks[y * w + x] = 1;
						outside++;
					}
				}
			}

			{
				int has_reason = 0;
				char reason[512];
				reason[0] = '\0';
				if (outside > 0) {
					snprintf(reason, sizeof(reason), "%ld pixels outside the allowed colours; first at (%ld,%ld) = [%d,%d,%d]",
							outside, first_out_x, first_out_y,
							first_out_got[0], first_out_got[1], first_out_got[2]);
					has_reason = 1;
				}
				if (r->has_at_least && at_least_count < r->at_least_count) {
					if (has_reason)
						strcat(reason, "; ");
					snprintf(reason + strlen(reason), sizeof(reason) - strlen(reason),
							"%ld pixels of [%d,%d,%d], at least %ld expected",
							at_least_count, r->at_least_rgb[0], r->at_least_rgb[1], r->at_least_rgb[2], r->at_least_count);
					has_reason = 1;
				}
				if (!has_reason) {
					if (fc_lines_add(lines, "ok   %s", r->name) != 0)
						return -1;
				} else {
					if (fc_lines_add(lines, "FAIL %s: %s", r->name, reason) != 0)
						return -1;
					all_ok = 0;
				}
			}
		}
	}
	return all_ok;
}

void fc_free_lines(fc_lines *l)
{
	size_t i;
	for (i = 0; i < l->n; i++)
		free(l->lines[i]);
	free(l->lines);
	memset(l, 0, sizeof(*l));
}

int fc_read_png(const char *path, int *w, int *h, unsigned char **rgba, char *err, size_t errlen)
{
	int n;
	size_t len;
	unsigned char *data;
	char *file = fc_read_file_len(path, &len);
	if (file == NULL) {
		snprintf(err, errlen, "%s: cannot read the file", path);
		return -1;
	}
	data = stbi_load_from_memory((const unsigned char *)file, (int)len, w, h, &n, 4);
	free(file);
	if (data == NULL) {
		snprintf(err, errlen, "%s: %s", path, stbi_failure_reason());
		return -1;
	}
	*rgba = data;
	return 0;
}

/* CRC-32, the polynomial PNG uses (0xEDB88320 reflected); the table is built once. */
static uint32_t fc_crc_table[256];
static int fc_crc_ready = 0;

static void fc_crc_build(void)
{
	uint32_t i, j, c;
	for (i = 0; i < 256; i++) {
		c = i;
		for (j = 0; j < 8; j++)
			c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
		fc_crc_table[i] = c;
	}
	fc_crc_ready = 1;
}

static uint32_t fc_crc32(const unsigned char *data, size_t len)
{
	uint32_t c = 0xFFFFFFFFu;
	size_t i;
	if (!fc_crc_ready)
		fc_crc_build();
	for (i = 0; i < len; i++)
		c = fc_crc_table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
	return c ^ 0xFFFFFFFFu;
}

/* One PNG chunk: length, type, data, then the CRC over type and data. */
static int fc_write_chunk(FILE *f, const char *type, const unsigned char *data, size_t len)
{
	unsigned char buf[4];
	uint32_t crc;
	unsigned char *all;

	buf[0] = (unsigned char)(len >> 24);
	buf[1] = (unsigned char)(len >> 16);
	buf[2] = (unsigned char)(len >> 8);
	buf[3] = (unsigned char)len;
	if (fwrite(buf, 1, 4, f) != 4)
		return -1;
	if (fwrite(type, 1, 4, f) != 4)
		return -1;
	if (len > 0 && fwrite(data, 1, len, f) != len)
		return -1;
	all = (unsigned char *)malloc(len + 4);
	if (all == NULL)
		return -1;
	memcpy(all, type, 4);
	if (len > 0)
		memcpy(all + 4, data, len);
	crc = fc_crc32(all, len + 4);
	free(all);
	buf[0] = (unsigned char)(crc >> 24);
	buf[1] = (unsigned char)(crc >> 16);
	buf[2] = (unsigned char)(crc >> 8);
	buf[3] = (unsigned char)crc;
	if (fwrite(buf, 1, 4, f) != 4)
		return -1;
	return 0;
}

int fc_write_png(const char *path, int w, int h, const unsigned char *rgba)
{
	FILE *f;
	unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
	unsigned char ihdr[13];
	unsigned char *raw;
	size_t rawlen, rowlen, i, pos;
	uint32_t adler_a = 1, adler_b = 0, adler;

	f = fc_fopen(path, "wb");
	if (f == NULL)
		return -1;
	if (fwrite(sig, 1, 8, f) != 8) {
		fclose(f);
		return -1;
	}
	ihdr[0] = (unsigned char)((unsigned)w >> 24);
	ihdr[1] = (unsigned char)((unsigned)w >> 16);
	ihdr[2] = (unsigned char)((unsigned)w >> 8);
	ihdr[3] = (unsigned char)w;
	ihdr[4] = (unsigned char)((unsigned)h >> 24);
	ihdr[5] = (unsigned char)((unsigned)h >> 16);
	ihdr[6] = (unsigned char)((unsigned)h >> 8);
	ihdr[7] = (unsigned char)h;
	ihdr[8] = 8;   /* bit depth */
	ihdr[9] = 6;   /* colour type 6, RGBA */
	ihdr[10] = 0;
	ihdr[11] = 0;
	ihdr[12] = 0;
	if (fc_write_chunk(f, "IHDR", ihdr, sizeof(ihdr)) != 0) {
		fclose(f);
		return -1;
	}
	/* The raw rows: each led by filter byte 0, the deflate stream stores them. */
	rowlen = (size_t)w * 4 + 1;
	rawlen = rowlen * (size_t)h;
	raw = (unsigned char *)malloc(rawlen);
	if (raw == NULL) {
		fclose(f);
		return -1;
	}
	for (i = 0; i < (size_t)h; i++) {
		size_t j;
		raw[i * rowlen] = 0;
		memcpy(raw + i * rowlen + 1, rgba + (size_t)i * (size_t)w * 4, (size_t)w * 4);
		for (j = 0; j < rowlen; j++) {
			adler_a = (adler_a + raw[i * rowlen + j]) % FC_ADLER_MOD;
			adler_b = (adler_b + adler_a) % FC_ADLER_MOD;
		}
	}
	adler = (adler_b << 16) | adler_a;
	{
		unsigned char adlerbuf[4];
		unsigned char *z;
		size_t left = rawlen;
		size_t blk = 0;
		adlerbuf[0] = (unsigned char)(adler >> 24);
		adlerbuf[1] = (unsigned char)(adler >> 16);
		adlerbuf[2] = (unsigned char)(adler >> 8);
		adlerbuf[3] = (unsigned char)adler;
		/* zlib's header, then the stored blocks, then the Adler-32 of the raw rows. */
		/* 5 bytes of header for each stored block, the 2 of zlib's header and the 4 of its Adler-32. */
		z = (unsigned char *)malloc(rawlen + (rawlen / FC_STORED_MAX + 1) * 5 + 6);
		if (z == NULL) {
			free(raw);
			fclose(f);
			return -1;
		}
		z[0] = 0x78;
		z[1] = 0x01;
		pos = 2;
		do {
			size_t take = left > FC_STORED_MAX ? FC_STORED_MAX : left;
			int final = (take == left) ? 1 : 0;
			z[pos++] = (unsigned char)(final ? 1 : 0);
			z[pos++] = (unsigned char)(take & 0xFF);
			z[pos++] = (unsigned char)((take >> 8) & 0xFF);
			z[pos++] = (unsigned char)(~take & 0xFF);
			z[pos++] = (unsigned char)((~take >> 8) & 0xFF);
			memcpy(z + pos, raw + blk, take);
			pos += take;
			blk += take;
			left -= take;
		} while (left > 0);
		memcpy(z + pos, adlerbuf, 4);
		pos += 4;
		if (fc_write_chunk(f, "IDAT", z, pos) != 0) {
			free(z);
			free(raw);
			fclose(f);
			return -1;
		}
		free(z);
	}
	free(raw);
	if (fc_write_chunk(f, "IEND", NULL, 0) != 0) {
		fclose(f);
		return -1;
	}
	fclose(f);
	return 0;
}

/* A 5-bit channel as the emulators widen it, 31 to 255. */
static unsigned char fc_widen(int channel)
{
	return (unsigned char)(channel << FC_CHANNEL_SHIFT | channel >> 2);
}

void fc_expected_picture(const fc_expected *e, int w, int h, const unsigned char *rgba, const unsigned char *marks,
	unsigned char *out)
{
	size_t i;
	int x, y, j;
	memcpy(out, rgba, (size_t)w * (size_t)h * 4);
	/* The regions first: where a reference frame decides a pixel too, it is the whole picture's. */
	for (i = 0; i < e->nregions; i++) {
		const fc_region *r = &e->regions[i];
		const int *want = r->has_rgb ? r->rgb : r->allowed[0];
		if (r->x < 0 || r->y < 0 || r->x + r->w > w || r->y + r->h > h)
			continue;
		for (y = (int)r->y; y < r->y + r->h; y++) {
			for (x = (int)r->x; x < r->x + r->w; x++) {
				if (!marks[y * w + x])
					continue;
				for (j = 0; j < 3; j++)
					out[(y * w + x) * 4 + j] = fc_widen(want[j]);
			}
		}
	}
	if (e->ref_rgba == NULL || e->rw != w || e->rh != h)
		return;
	for (i = 0; i < (size_t)w * (size_t)h; i++) {
		if (marks[i] && e->ref_rgba[i * 4 + 3] != 0)
			memcpy(&out[i * 4], &e->ref_rgba[i * 4], 3);
	}
}

void fc_diff_picture(int w, int h, const unsigned char *rgba, const unsigned char *marks, unsigned char *out)
{
	int i;
	for (i = 0; i < w * h; i++) {
		if (marks != NULL && marks[i]) {
			out[i * 4 + 0] = FC_DIFF_MARK_R;
			out[i * 4 + 1] = FC_DIFF_MARK_G;
			out[i * 4 + 2] = FC_DIFF_MARK_B;
		} else {
			out[i * 4 + 0] = (unsigned char)(rgba[i * 4 + 0] / 3);
			out[i * 4 + 1] = (unsigned char)(rgba[i * 4 + 1] / 3);
			out[i * 4 + 2] = (unsigned char)(rgba[i * 4 + 2] / 3);
		}
		out[i * 4 + 3] = 255;
	}
}
