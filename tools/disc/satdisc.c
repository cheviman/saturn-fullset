/**
 *    Name:         satdisc.c
 *    Description:  Portable Sega Saturn disc image builder (ISO 9660 + CUE).
 *    Version:      0.4.0
 *    Created:      17-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <stdint.h>
#include <stdarg.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define SECTOR_SIZE 2048
#define SYSTEM_AREA_SECTORS 16
#define PVD_SECTOR 16
#define VDS_TERM_SECTOR 17
#define L_PATH_TABLE_SECTOR 18
#define M_PATH_TABLE_SECTOR 19
#define ROOT_DIR_SECTOR 20

#define MAX_FILENAME 256
#define MAX_FILES 4096
#define SATDISC_MAX_PATH 1024

static void die(const char *msg) {
	fprintf(stderr, "satdisc: %s\n", msg);
	exit(1);
}

static void die_fmt(const char *fmt, const char *arg) {
	fprintf(stderr, "satdisc: ");
	fprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	exit(1);
}

static char *satdisc_strdup(const char *s) {
	size_t len = strlen(s) + 1;
	char *p = (char *)malloc(len);
	if (!p) die("out of memory");
	memcpy(p, s, len);
	return p;
}

/* ECMA-119 8.4.2: value stored little-endian then big-endian (8 bytes) */
static void put_s32(unsigned char *p, uint32_t v) {
	p[0] = (unsigned char)(v & 0xFF);
	p[1] = (unsigned char)((v >> 8) & 0xFF);
	p[2] = (unsigned char)((v >> 16) & 0xFF);
	p[3] = (unsigned char)((v >> 24) & 0xFF);
	p[4] = (unsigned char)((v >> 24) & 0xFF);
	p[5] = (unsigned char)((v >> 16) & 0xFF);
	p[6] = (unsigned char)((v >> 8) & 0xFF);
	p[7] = (unsigned char)(v & 0xFF);
}

/* ECMA-119 8.4.3: value stored little-endian then big-endian (4 bytes) */
static void put_s16(unsigned char *p, uint16_t v) {
	p[0] = (unsigned char)(v & 0xFF);
	p[1] = (unsigned char)((v >> 8) & 0xFF);
	p[2] = (unsigned char)((v >> 8) & 0xFF);
	p[3] = (unsigned char)(v & 0xFF);
}

static void put_le32(unsigned char *p, uint32_t v) {
	p[0] = (unsigned char)(v & 0xFF);
	p[1] = (unsigned char)((v >> 8) & 0xFF);
	p[2] = (unsigned char)((v >> 16) & 0xFF);
	p[3] = (unsigned char)((v >> 24) & 0xFF);
}

static void put_be32(unsigned char *p, uint32_t v) {
	p[0] = (unsigned char)((v >> 24) & 0xFF);
	p[1] = (unsigned char)((v >> 16) & 0xFF);
	p[2] = (unsigned char)((v >> 8) & 0xFF);
	p[3] = (unsigned char)(v & 0xFF);
}

static void get_time(time_t *t, struct tm *tm) {
	const char *epoch = getenv("SOURCE_DATE_EPOCH");
	if (epoch) {
		*t = (time_t)atol(epoch);
	} else {
		time(t);
	}
	struct tm *utc = gmtime(t);
	if (!utc) die("gmtime failed");
	*tm = *utc;
}

/* ECMA-119 8.4.1: 16 ASCII digits YYYYMMDDHHMMSScc + 1 timezone byte */
static void write_dec_datetime(unsigned char *p, const struct tm *tm) {
	char buf[17];
	int year = tm->tm_year + 1900;
	int mon = tm->tm_mon + 1;
	int mday = tm->tm_mday;
	int hour = tm->tm_hour;
	int min = tm->tm_min;
	int sec = tm->tm_sec;

	if (year < 1900) year = 1900;
	if (year > 9999) year = 9999;
	if (mon < 1) mon = 1;
	if (mon > 12) mon = 12;
	if (mday < 1) mday = 1;
	if (mday > 31) mday = 31;
	if (hour < 0) hour = 0;
	if (hour > 23) hour = 23;
	if (min < 0) min = 0;
	if (min > 59) min = 59;
	if (sec < 0) sec = 0;
	if (sec > 59) sec = 59;

	int len = snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d%02d00",
		year, mon, mday, hour, min, sec);
	if (len < 0 || len >= (int)sizeof(buf)) die("datetime format error");
	memcpy(p, buf, 16);
	p[16] = 0; /* timezone: UTC */
}

/* ECMA-119 9.1 byte 18-24: 7-byte directory record date */
static void write_dir_date(unsigned char *p, const struct tm *tm) {
	int year = tm->tm_year - 100; /* years since 1900 */
	int mon = tm->tm_mon + 1;
	int mday = tm->tm_mday;
	int hour = tm->tm_hour;
	int min = tm->tm_min;
	int sec = tm->tm_sec;

	if (year < 0) year = 0;
	if (year > 99) year = 99;
	if (mon < 1) mon = 1;
	if (mon > 12) mon = 12;
	if (mday < 1) mday = 1;
	if (mday > 31) mday = 31;
	if (hour < 0) hour = 0;
	if (hour > 23) hour = 23;
	if (min < 0) min = 0;
	if (min > 59) min = 59;
	if (sec < 0) sec = 0;
	if (sec > 59) sec = 59;

	p[0] = (unsigned char)year;
	p[1] = (unsigned char)mon;
	p[2] = (unsigned char)mday;
	p[3] = (unsigned char)hour;
	p[4] = (unsigned char)min;
	p[5] = (unsigned char)sec;
	p[6] = 0; /* UTC offset */
}

/*
 * ECMA-119 9.1 directory record layout (byte offsets within the record):
 *   0       length
 *   1       extended attribute length (0)
 *   2-9     extent location, both-endian 32 (LE at 2, BE at 6)
 *   10-17   data length, both-endian 32 (LE at 10, BE at 14)
 *   18-24   date (7 bytes)
 *   25      flags
 *   26      file unit size (0)
 *   27      inter-file gap size (0)
 *   28-31   volume sequence number, both-endian 16 (LE at 28, BE at 30)
 *   32      file identifier length
 *   33+     file identifier
 *   pad     one zero byte if identifier length is even (record must be even-length)
 *
 * For directories the data length is the extent size in bytes (a multiple
 * of the logical block size), not the sum of record lengths.
 */
static int write_dir_record(unsigned char *p, uint32_t extent, uint32_t data_len,
	const struct tm *tm, unsigned char flags,
	const unsigned char *identifier, int id_len) {
	int rec_len = 33 + id_len;
	if (id_len % 2 == 0) rec_len++;

	p[0] = (unsigned char)rec_len;
	p[1] = 0;
	put_s32(p + 2, extent);
	put_s32(p + 10, data_len);
	write_dir_date(p + 18, tm);
	p[25] = flags;
	p[26] = 0;
	p[27] = 0;
	put_s16(p + 28, 1);
	p[32] = (unsigned char)id_len;
	memcpy(p + 33, identifier, (size_t)id_len);
	if (id_len % 2 == 0) p[33 + id_len] = 0;

	return rec_len;
}

/* sort -n on the leading digits, then byte order for the rest */
static int cmp_audio_files(const void *a, const void *b) {
	const char *na = *(const char *const *)a;
	const char *nb = *(const char *const *)b;

	int num_a = 0, num_b = 0;
	const char *pa = na, *pb = nb;
	while (isdigit((unsigned char)*pa)) { num_a = num_a * 10 + (*pa - '0'); pa++; }
	while (isdigit((unsigned char)*pb)) { num_b = num_b * 10 + (*pb - '0'); pb++; }

	if (num_a != num_b) return (num_a > num_b) - (num_a < num_b);
	return strcmp(na, nb);
}

static void safe_snprintf(char *buf, size_t size, const char *fmt, ...) {
	va_list args;
	va_start(args, fmt);
	int ret = vsnprintf(buf, size, fmt, args);
	va_end(args);
	if (ret < 0 || (size_t)ret >= size) die("path too long");
}

/* ---- The disc's tree (#195): folders, ISO 9660 Level 1 names and a Joliet tree ----
 *
 * The primary volume stays ISO 9660 Level 1 (8.3 names of A-Z, 0-9 and _), the tree the BIOS reads. A name that
 * isn't one is given one made from it: lower case to upper case, any other character to '_', the name cut to 8
 * and the extension to 3. The names as they are in the folder, lower case and up to JOLIET_NAME_MAX characters,
 * go in a Joliet tree (a supplementary volume descriptor with its own path tables and directories, pointing at
 * the same files), which is written only when some name needs it, so that a disc of 8.3 names keeps the layout it
 * had. Why Joliet, and not Rock Ridge or Level 2, is in docs/decisions.md (#195).
 *
 * With --full-names (#248) the primary volume takes full ISO 9660 names instead: the same d-characters, a file's
 * name and extension up to 30 together (31 with the '.') and a folder's up to 30, cut as xorriso 1.5.6's
 * -full-iso9660-filenames cuts them, the line SaturnRingLib makes its discs with. Why a switch and not
 * SaturnRingLib's own tool, and what the console hasn't said yet, is in docs/decisions.md (#248).
 */

/* Level 1 (ECMA-119 10.1): a file's name 8 d-characters at most, its extension 3, a folder's name 8. */
#define ISO_L1_NAME_CHARS 8
#define ISO_L1_EXT_CHARS 3
#define ISO_L1_DIR_CHARS 8
/* A full name's file (#248): its name and extension 30 d-characters at most together (ECMA-119 7.5.1). */
#define ISO_FULL_FILE_CHARS 30
/* A full name's extension is cut first when the two pass ISO_FULL_FILE_CHARS, but not below 3, and then the name:
   xorriso 1.5.6's -full-iso9660-filenames, measured 28-11-2026 on names of 1 to 36 characters with extensions of
   0 to 36 (docs/decisions.md, #248). */
#define ISO_FULL_EXT_KEPT 3
/* A full name's folder: 30 d-characters, as xorriso 1.5.6 cuts them (measured, #248); ECMA-119 7.6.3 allows 31. */
#define ISO_FULL_DIR_CHARS 30

/* Joliet's longest name: 64 characters (the Joliet specification, Microsoft, 1995). */
#define JOLIET_NAME_MAX 64
/* ECMA-119 6.8.2.1: a directory hierarchy is at most 8 levels deep, the root's included. */
#define ISO_DEPTH_MAX 8
/* Joliet's escape sequence for UCS-2 Level 3 (the Joliet specification), in the SVD's escape sequences field
 * (ECMA-119 8.5.6, bytes 89-120). */
#define JOLIET_ESCAPE "%/E"

typedef struct {
	char name[MAX_FILENAME];                        /* as in the folder, UTF-8 */
	char iso[ISO_FULL_FILE_CHARS + 4];              /* "NAME.EXT;1" for a file, "NAME" for a folder */
	unsigned char joliet[JOLIET_NAME_MAX * 2 + 4];  /* UCS-2 big-endian, ";1" after a file's name */
	int joliet_len;                                 /* in bytes */
	int needs_joliet;                               /* the name isn't its Level 1 name */
	int is_dir;
	int parent;                                     /* the folder that holds it; the root is its own */
	int depth;                                      /* a folder's level: the root is 1 */
	uint32_t size;                                  /* a file's bytes */
	uint32_t extent;                                /* a file's first sector; a folder's primary directory */
	uint32_t jextent;                               /* a folder's Joliet directory */
	uint32_t dir_bytes;                             /* a folder's primary directory, whole sectors */
	uint32_t jdir_bytes;                            /* and its Joliet directory */
	uint16_t pt;                                    /* a folder's number in the primary path tables, from 1 */
	uint16_t jpt;                                   /* and in the Joliet ones */
	int first_child;                                /* a folder's entries are nodes [first_child, +child_count) */
	int child_count;
	int *children;                                  /* those, in the primary directory's order */
	int *jchildren;                                 /* and in the Joliet directory's */
} Node;

/* Static, not on the stack (as the files were before): 4096 nodes are about 2 MB. */
static Node nodes[MAX_FILES];
static int node_count;
/* --full-names (#248): the primary volume's names are full ISO 9660 names, not Level 1. */
static int full_names;
/* The primary volume's names, as satdisc's messages call them. */
#define ISO_NAMES (full_names ? "full ISO 9660 names" : "ISO 9660 Level 1")

static int pt_order[MAX_FILES];   /* the folders in the primary path tables' order */
static int jpt_order[MAX_FILES];  /* and in the Joliet path tables' */
static int folder_count;

/* Dotfiles and ~ backups stay off the disc, as before. */
static int skip_name(const char *name) {
	size_t len = strlen(name);
	return len == 0 || name[0] == '.' || name[len - 1] == '~';
}

static int node_add(const char *name, int parent, int is_dir, uint64_t size) {
	if (node_count >= MAX_FILES) die("too many files");
	Node *n = &nodes[node_count];
	memset(n, 0, sizeof *n);
	size_t len = strlen(name);
	if (len >= MAX_FILENAME) die_fmt("name too long: %s", name);
	memcpy(n->name, name, len + 1);
	n->is_dir = is_dir;
	n->parent = parent;
	n->depth = nodes[parent].depth + (is_dir ? 1 : 0);
	if (is_dir && n->depth > ISO_DEPTH_MAX)
		die_fmt("the folder %s is past ISO 9660's 8 levels (ECMA-119 6.8.2.1, the root's included)", name);
	if (!is_dir && size >= 0x100000000ULL) die_fmt("file too large: %s", name);
	n->size = (uint32_t)size;
	return node_count++;
}

/* The node's path on the PC: the disc folder, then each folder down to it. */
static void node_path(int i, const char *cd_dir, char *buf, size_t size) {
	if (i == 0) {
		safe_snprintf(buf, size, "%s", cd_dir);
		return;
	}
	char parent[SATDISC_MAX_PATH];
	node_path(nodes[i].parent, cd_dir, parent, sizeof parent);
	safe_snprintf(buf, size, "%s/%s", parent, nodes[i].name);
}

#ifdef _WIN32
/* Paths are UTF-8 inside satdisc, and go to Windows as UTF-16: a name outside the ANSI code page reaches the
   Joliet tree whole. */
static wchar_t *to_wide(const char *utf8) {
	int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, NULL, 0);
	if (n <= 0) die_fmt("not UTF-8: %s", utf8);
	wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
	if (!w) die("out of memory");
	MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, n);
	return w;
}

/* The command line's folder, from the ANSI code page Windows gives argv in, to UTF-8. */
static void acp_to_utf8(const char *acp, char *out, size_t size) {
	wchar_t w[SATDISC_MAX_PATH];
	if (MultiByteToWideChar(CP_ACP, 0, acp, -1, w, SATDISC_MAX_PATH) <= 0) die("path too long");
	if (WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)size, NULL, NULL) <= 0) die("path too long");
}

static FILE *open_rb(const char *path) {
	wchar_t *w = to_wide(path);
	FILE *f = _wfopen(w, L"rb");
	free(w);
	return f;
}

/* Adds the folder's entries as nodes, then each subfolder's. */
static void scan(int folder, const char *cd_dir) {
	char path[SATDISC_MAX_PATH], pattern[SATDISC_MAX_PATH];
	node_path(folder, cd_dir, path, sizeof path);
	safe_snprintf(pattern, sizeof pattern, "%s\\*", path);
	wchar_t *w = to_wide(pattern);
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW(w, &fd);
	free(w);
	if (h == INVALID_HANDLE_VALUE) die_fmt("cannot open %s", path);
	int first = node_count;
	do {
		char name[MAX_FILENAME * 4];
		if (WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, (int)sizeof name, NULL, NULL) <= 0)
			die("a name doesn't convert to UTF-8");
		if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || skip_name(name)) continue;
		int is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
		node_add(name, folder, is_dir, ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow);
	} while (FindNextFileW(h, &fd) != 0);
	FindClose(h);
	nodes[folder].first_child = first;
	nodes[folder].child_count = node_count - first;
	for (int i = first; i < first + nodes[folder].child_count; i++)
		if (nodes[i].is_dir) scan(i, cd_dir);
}
#else
static FILE *open_rb(const char *path) {
	return fopen(path, "rb");
}

/* Adds the folder's entries as nodes, then each subfolder's. Anything but files and folders is left out. */
static void scan(int folder, const char *cd_dir) {
	char path[SATDISC_MAX_PATH];
	node_path(folder, cd_dir, path, sizeof path);
	DIR *dir = opendir(path);
	if (!dir) die_fmt("cannot open %s", path);
	int first = node_count;
	struct dirent *ent;
	while ((ent = readdir(dir)) != NULL) {
		if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0 || skip_name(ent->d_name)) continue;
		char full_path[SATDISC_MAX_PATH];
		safe_snprintf(full_path, sizeof(full_path), "%s/%s", path, ent->d_name);
		struct stat st;
		if (stat(full_path, &st) != 0) die_fmt("stat failed: %s", full_path);
		if (S_ISDIR(st.st_mode))
			node_add(ent->d_name, folder, 1, 0);
		else if (S_ISREG(st.st_mode))
			node_add(ent->d_name, folder, 0, (uint64_t)st.st_size);
	}
	closedir(dir);
	nodes[folder].first_child = first;
	nodes[folder].child_count = node_count - first;
	for (int i = first; i < first + nodes[folder].child_count; i++)
		if (nodes[i].is_dir) scan(i, cd_dir);
}
#endif

/* A d-character (ECMA-119 7.4.1): A-Z, 0-9 and _. A lower-case letter becomes its capital; anything else, each
   byte of a UTF-8 sequence included, becomes '_'. Returns the length written, at most max. */
static size_t d_chars(const char *src, size_t len, char *dst, size_t max) {
	size_t o = 0;
	for (size_t i = 0; i < len && o < max; i++) {
		char c = src[i];
		if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
		else if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) c = '_';
		dst[o++] = c;
	}
	dst[o] = 0;
	return o;
}

/* The node's primary volume name (ECMA-119 7.5 and 7.6): Level 1, or with --full-names a full one (#248); and
   whether it differs from the name in the folder. A file's is "NAME.EXT;1", with the '.' even when there is no
   extension (SEPARATOR 1 is not optional, 7.5.1). The lengths are the folder name's bytes, each of which
   d_chars() makes one character. */
static void iso_name_make(Node *n) {
	char base[ISO_FULL_FILE_CHARS + 1], ext[ISO_FULL_FILE_CHARS + 1], plain[sizeof n->iso];
	const char *dot = n->is_dir ? NULL : strrchr(n->name, '.');
	size_t name_len = strlen(n->name);
	size_t base_len = dot ? (size_t)(dot - n->name) : name_len;
	size_t ext_len = dot ? name_len - base_len - 1 : 0;
	size_t base_max, ext_max;
	if (!full_names) {
		base_max = n->is_dir ? ISO_L1_DIR_CHARS : ISO_L1_NAME_CHARS;
		ext_max = ISO_L1_EXT_CHARS;
	} else if (n->is_dir) {
		base_max = ISO_FULL_DIR_CHARS;
		ext_max = 0;
	} else {
		/* The extension first, not below ISO_FULL_EXT_KEPT; then the name takes what is left. */
		ext_max = ext_len;
		if (ext_len > ISO_FULL_EXT_KEPT && base_len + ext_len > ISO_FULL_FILE_CHARS)
			ext_max = base_len + ISO_FULL_EXT_KEPT < ISO_FULL_FILE_CHARS ? ISO_FULL_FILE_CHARS - base_len : ISO_FULL_EXT_KEPT;
		base_max = ISO_FULL_FILE_CHARS - ext_max;
	}
	if (d_chars(n->name, base_len, base, base_max) == 0)
		die_fmt(full_names ? "%s has no name before its extension for full ISO 9660 names" :
			"%s has no name before its extension for ISO 9660 Level 1", n->name);
	d_chars(dot ? dot + 1 : "", ext_len, ext, ext_max);
	if (n->is_dir) {
		safe_snprintf(n->iso, sizeof n->iso, "%s", base);
		safe_snprintf(plain, sizeof plain, "%s", base);
	} else {
		safe_snprintf(n->iso, sizeof n->iso, "%s.%s;1", base, ext);
		safe_snprintf(plain, sizeof plain, dot ? "%s.%s" : "%s", base, ext);
	}
	n->needs_joliet = strcmp(plain, n->name) != 0;
}

/* The node's Joliet name: its UTF-8 name as UCS-2 big-endian (the Joliet specification), ";1" after a
   file's. Refused: a name that isn't UTF-8, a character outside UCS-2, one Joliet excludes (control characters and
   * / : ; ? \) and a name of more than JOLIET_NAME_MAX characters. */
static void joliet_name_make(Node *n) {
	const unsigned char *p = (const unsigned char *)n->name;
	int chars = 0, o = 0;
	while (*p) {
		uint32_t c;
		int len;
		if (p[0] < 0x80) { c = p[0]; len = 1; }
		else if ((p[0] & 0xE0) == 0xC0) { c = p[0] & 0x1Fu; len = 2; }
		else if ((p[0] & 0xF0) == 0xE0) { c = p[0] & 0x0Fu; len = 3; }
		else if ((p[0] & 0xF8) == 0xF0) { c = p[0] & 0x07u; len = 4; }
		else die_fmt("not UTF-8: %s", n->name);
		for (int i = 1; i < len; i++) {
			if ((p[i] & 0xC0) != 0x80) die_fmt("not UTF-8: %s", n->name);
			c = (c << 6) | (p[i] & 0x3Fu);
		}
		/* Overlong forms and the surrogates are not UTF-8 (RFC 3629, section 3). */
		if ((len == 2 && c < 0x80) || (len == 3 && c < 0x800) || (len == 4 && c < 0x10000) ||
			(c >= 0xD800 && c <= 0xDFFF))
			die_fmt("not UTF-8: %s", n->name);
		if (c > 0xFFFF) die_fmt("%s has a character outside UCS-2, which Joliet can't hold", n->name);
		if (c < 0x20 || c == '*' || c == '/' || c == ':' || c == ';' || c == '?' || c == '\\')
			die_fmt("%s has a character Joliet doesn't allow (control, * / : ; ? or \\)", n->name);
		if (++chars > JOLIET_NAME_MAX) die_fmt("%s is longer than Joliet's 64 characters", n->name);
		n->joliet[o++] = (unsigned char)(c >> 8);
		n->joliet[o++] = (unsigned char)(c & 0xFF);
		p += len;
	}
	if (!n->is_dir) {
		n->joliet[o++] = 0; n->joliet[o++] = ';';
		n->joliet[o++] = 0; n->joliet[o++] = '1';
	}
	n->joliet_len = o;
}

/* Directory records in byte order of their identifiers (ECMA-119 9.3, as before: strcmp of "NAME.EXT;1"). */
static int cmp_iso(const void *a, const void *b) {
	return strcmp(nodes[*(const int *)a].iso, nodes[*(const int *)b].iso);
}

/* The Joliet directory's order: the identifiers' bytes, a shorter one first when one begins the other. */
static int cmp_joliet(const void *a, const void *b) {
	const Node *na = &nodes[*(const int *)a], *nb = &nodes[*(const int *)b];
	int len = na->joliet_len < nb->joliet_len ? na->joliet_len : nb->joliet_len;
	int c = memcmp(na->joliet, nb->joliet, (size_t)len);
	return c ? c : (na->joliet_len > nb->joliet_len) - (na->joliet_len < nb->joliet_len);
}

/* Each folder's entries in both orders. Two entries of a folder with the same Level 1 name are refused, naming
   both; so is a root whose first entry would be a folder: the BIOS boots the root's first file, A.BIN. */
static void tree_sort(void) {
	for (int f = 0; f < node_count; f++) {
		Node *n = &nodes[f];
		if (!n->is_dir) continue;
		n->children = (int *)malloc(sizeof(int) * (size_t)(n->child_count + 1));
		n->jchildren = (int *)malloc(sizeof(int) * (size_t)(n->child_count + 1));
		if (!n->children || !n->jchildren) die("out of memory");
		for (int i = 0; i < n->child_count; i++)
			n->children[i] = n->jchildren[i] = n->first_child + i;
		qsort(n->children, (size_t)n->child_count, sizeof(int), cmp_iso);
		qsort(n->jchildren, (size_t)n->child_count, sizeof(int), cmp_joliet);
		for (int i = 1; i < n->child_count; i++) {
			const Node *a = &nodes[n->children[i - 1]], *b = &nodes[n->children[i]];
			if (strcmp(a->iso, b->iso) == 0) {
				fprintf(stderr, "satdisc: %s and %s are both %s in %s: rename one\n", a->name, b->name, a->iso, ISO_NAMES);
				exit(1);
			}
		}
	}
	//? The 1st read file is the root's first file record as libyaul's make-iso and the emulators' CD blocks take
	//  it; the console's rule is not measured. A folder there would be read instead, so it is refused.
	if (nodes[0].child_count > 0 && nodes[nodes[0].children[0]].is_dir)
		die_fmt("the folder %s comes before every file of the disc's root in ISO 9660 order, where the BIOS reads "
			"the first file (A.BIN): rename it", nodes[nodes[0].children[0]].name);
}

/* The folders in path table order (ECMA-119 6.9.1): by level, then by parent's number, then by
   identifier, which is breadth first with each folder's entries in its directory's order. */
static void path_table_order(int joliet) {
	int *order = joliet ? jpt_order : pt_order;
	int n = 0;
	order[n++] = 0;
	if (joliet) nodes[0].jpt = 1; else nodes[0].pt = 1;
	for (int k = 0; k < n; k++) {
		const Node *f = &nodes[order[k]];
		const int *ch = joliet ? f->jchildren : f->children;
		for (int i = 0; i < f->child_count; i++) {
			if (!nodes[ch[i]].is_dir) continue;
			order[n] = ch[i];
			if (n + 1 > 0xFFFF) die("too many folders for a path table's 16-bit numbers");
			if (joliet) nodes[ch[i]].jpt = (uint16_t)(n + 1); else nodes[ch[i]].pt = (uint16_t)(n + 1);
			n++;
		}
	}
	folder_count = n;
}

/* A directory record's length: 33 bytes, the identifier, and a byte to make it even (ECMA-119 9.1.12). */
static int record_len(int id_len) {
	return 33 + id_len + (id_len % 2 == 0 ? 1 : 0);
}

static const unsigned char *node_id(const Node *n, int joliet, int *len) {
	if (joliet) { *len = n->joliet_len; return n->joliet; }
	*len = (int)strlen(n->iso);
	return (const unsigned char *)n->iso;
}

/* A folder's directory in whole sectors: "." and "..", then its entries, none crossing a sector (ECMA-119
   6.8.1.1). */
static uint32_t dir_bytes(const Node *f, int joliet) {
	uint32_t off = 34 + 34;
	const int *ch = joliet ? f->jchildren : f->children;
	for (int i = 0; i < f->child_count; i++) {
		int id_len;
		node_id(&nodes[ch[i]], joliet, &id_len);
		uint32_t rec = (uint32_t)record_len(id_len);
		if (off % SECTOR_SIZE + rec > SECTOR_SIZE) off += SECTOR_SIZE - off % SECTOR_SIZE;
		off += rec;
	}
	return (off + SECTOR_SIZE - 1) / SECTOR_SIZE * SECTOR_SIZE;
}

/* A path table's bytes: per folder its identifier's length, 0, the extent, the parent's number and the identifier,
   padded to even (ECMA-119 9.4). The root's identifier is one 0 byte and it is its own parent. */
static uint32_t path_table_bytes(int joliet) {
	uint32_t size = 0;
	const int *order = joliet ? jpt_order : pt_order;
	for (int k = 0; k < folder_count; k++) {
		int id_len = 1;
		if (k > 0) node_id(&nodes[order[k]], joliet, &id_len);
		size += 8 + (uint32_t)id_len + (uint32_t)(id_len & 1);
	}
	return size;
}

static void path_table_write(FILE *f, int joliet, int big_endian, uint32_t sectors) {
	unsigned char *buf = (unsigned char *)calloc(sectors, SECTOR_SIZE);
	if (!buf) die("out of memory");
	const int *order = joliet ? jpt_order : pt_order;
	uint32_t off = 0;
	for (int k = 0; k < folder_count; k++) {
		const Node *n = &nodes[order[k]];
		int id_len = 1;
		const unsigned char *id = (const unsigned char *)"";
		if (k > 0) id = node_id(n, joliet, &id_len);
		uint32_t extent = joliet ? n->jextent : n->extent;
		uint16_t parent = joliet ? nodes[n->parent].jpt : nodes[n->parent].pt;
		buf[off] = (unsigned char)id_len;
		buf[off + 1] = 0;
		if (big_endian) {
			put_be32(buf + off + 2, extent);
			buf[off + 6] = (unsigned char)(parent >> 8);
			buf[off + 7] = (unsigned char)(parent & 0xFF);
		} else {
			put_le32(buf + off + 2, extent);
			buf[off + 6] = (unsigned char)(parent & 0xFF);
			buf[off + 7] = (unsigned char)(parent >> 8);
		}
		memcpy(buf + off + 8, id, (size_t)id_len);
		off += 8 + (uint32_t)id_len + (uint32_t)(id_len & 1);
	}
	fwrite(buf, SECTOR_SIZE, sectors, f);
	free(buf);
}

static void dir_write(FILE *f, const Node *d, int joliet, const struct tm *tm) {
	uint32_t bytes = joliet ? d->jdir_bytes : d->dir_bytes;
	unsigned char *buf = (unsigned char *)calloc(1, bytes);
	if (!buf) die("out of memory");
	const Node *parent = &nodes[d->parent];
	uint32_t off = 0;
	off += (uint32_t)write_dir_record(buf + off, joliet ? d->jextent : d->extent, bytes, tm, 0x02,
		(const unsigned char[]){ 0x00 }, 1);
	off += (uint32_t)write_dir_record(buf + off, joliet ? parent->jextent : parent->extent,
		joliet ? parent->jdir_bytes : parent->dir_bytes, tm, 0x02, (const unsigned char[]){ 0x01 }, 1);
	const int *ch = joliet ? d->jchildren : d->children;
	for (int i = 0; i < d->child_count; i++) {
		const Node *n = &nodes[ch[i]];
		int id_len;
		const unsigned char *id = node_id(n, joliet, &id_len);
		uint32_t rec = (uint32_t)record_len(id_len);
		if (off % SECTOR_SIZE + rec > SECTOR_SIZE) off += SECTOR_SIZE - off % SECTOR_SIZE;
		if (n->is_dir)
			write_dir_record(buf + off, joliet ? n->jextent : n->extent, joliet ? n->jdir_bytes : n->dir_bytes,
				tm, 0x02, id, id_len);
		else
			write_dir_record(buf + off, n->extent, n->size, tm, 0x00, id, id_len);
		off += rec;
	}
	fwrite(buf, 1, bytes, f);
	free(buf);
}

/* An a-character field of the Joliet SVD: the text as UCS-2 big-endian, then UCS-2 spaces; the last byte of a
   field of odd length, which no character fills, stays 0. */
static void put_ucs2(unsigned char *p, size_t field, const char *ascii) {
	size_t len = strlen(ascii);
	for (size_t i = 0; i + 1 < field; i += 2) {
		p[i] = 0;
		p[i + 1] = (unsigned char)(i / 2 < len ? ascii[i / 2] : ' ');
	}
	if (field % 2) p[field - 1] = 0;
}

/* An audio track's sector: 588 stereo samples of 16 bits, 2352 bytes (#177). */
#define AUDIO_SECTOR_SIZE 2352
/* A stereo sample of 16 bits: the unit an audio file is made of (#177). */
#define AUDIO_FRAME_SIZE 4
/* The pregap the cue gives every audio track: INDEX 00 at 00:00:00 and INDEX 01 at 00:02:00 of its file,
 * 2 seconds of 75 sectors (the cue's lines below, as libyaul's make-cue writes them) (#177). */
#define AUDIO_PREGAP_SECTORS 150

/* Write an audio track's file for the cue: the pregap's silence, the audio as it is, and its last sector
 * padded with silence (#177). */
static void write_track(const char *in_path, const char *out_path) {
	FILE *f_in = fopen(in_path, "rb");
	if (!f_in) die_fmt("cannot open %s", in_path);
	fseek(f_in, 0, SEEK_END);
	long size = ftell(f_in);
	fseek(f_in, 0, SEEK_SET);
	if (size < 0) { fclose(f_in); die_fmt("cannot read %s", in_path); }
	if (size == 0) { fclose(f_in); die_fmt("%s: an audio track can't be empty", in_path); }
	if (size % AUDIO_FRAME_SIZE) { fclose(f_in); die_fmt("%s: not whole stereo samples of 16 bits", in_path); }
	FILE *f_out = fopen(out_path, "wb");
	if (!f_out) { fclose(f_in); die_fmt("cannot create %s", out_path); }
	unsigned char buf[AUDIO_SECTOR_SIZE];
	int failed = 0;
	memset(buf, 0, sizeof(buf));
	for (int i = 0; i < AUDIO_PREGAP_SECTORS; i++)
		failed |= fwrite(buf, 1, sizeof(buf), f_out) != sizeof(buf);
	size_t n;
	long total = 0;
	while ((n = fread(buf, 1, sizeof(buf), f_in)) > 0) {
		failed |= fwrite(buf, 1, n, f_out) != n;
		total += (long)n;
	}
	failed |= ferror(f_in) || total != size;
	memset(buf, 0, sizeof(buf));
	long pad = (AUDIO_SECTOR_SIZE - total % AUDIO_SECTOR_SIZE) % AUDIO_SECTOR_SIZE;
	if (pad) failed |= fwrite(buf, 1, (size_t)pad, f_out) != (size_t)pad;
	fclose(f_in);
	failed |= fclose(f_out) != 0;
	/* A track cut short would play as a shorter one: nothing is left behind. */
	if (failed) { remove(out_path); die_fmt("cannot write %s", out_path); }
}

int main(int argc, char *argv[]) {
	if (argc < 2) {
		fprintf(stderr, "Usage: satdisc iso [--full-names] <cd-directory> <IP.BIN> <output-directory> <name>\n");
		fprintf(stderr, "       satdisc cue <audio-tracks-directory> <image.iso>\n");
		fprintf(stderr, "       satdisc track <audio> <track.bin>\n");
		return 1;
	}

	if (strcmp(argv[1], "track") == 0) {
		if (argc != 4) {
			fprintf(stderr, "Usage: satdisc track <audio> <track.bin>\n");
			return 1;
		}
		write_track(argv[2], argv[3]);
		return 0;
	}

	if (strcmp(argv[1], "iso") == 0) {
		/* --full-names (#248): full ISO 9660 names in the primary volume; without it, Level 1 as before. */
		int arg = 2;
		full_names = argc > arg && strcmp(argv[arg], "--full-names") == 0;
		if (full_names) arg++;
		if (argc != arg + 4) {
			fprintf(stderr, "Usage: satdisc iso [--full-names] <cd-directory> <IP.BIN> <output-directory> <name>\n");
			return 1;
		}
		const char *cd_dir = argv[arg];
		const char *ip_bin_path = argv[arg + 1];
		const char *out_dir = argv[arg + 2];
		const char *image_name = argv[arg + 3];

		/* Read IP.BIN into a 32768-byte buffer, zero-padded (xorrisofs -generic-boot) */
		FILE *f_ip = fopen(ip_bin_path, "rb");
		if (!f_ip) die("cannot open IP.BIN");
		fseek(f_ip, 0, SEEK_END);
		long ip_size = ftell(f_ip);
		fseek(f_ip, 0, SEEK_SET);
		if (ip_size <= 0 || ip_size > 32768) {
			fclose(f_ip);
			die("IP.BIN must be 1-32768 bytes");
		}
		unsigned char *ip_data = (unsigned char *)malloc(SYSTEM_AREA_SECTORS * SECTOR_SIZE);
		if (!ip_data) die("out of memory");
		memset(ip_data, 0, SYSTEM_AREA_SECTORS * SECTOR_SIZE);
		if (fread(ip_data, 1, (size_t)ip_size, f_ip) != (size_t)ip_size) {
			free(ip_data);
			fclose(f_ip);
			die("failed to read IP.BIN");
		}
		fclose(f_ip);

		/* Verify required text files exist (xorrisofs -abstract/-biblio/-copyright) */
		char abs_path[SATDISC_MAX_PATH], bib_path[SATDISC_MAX_PATH], cpy_path[SATDISC_MAX_PATH];
		safe_snprintf(abs_path, sizeof(abs_path), "%s/ABS.TXT", cd_dir);
		safe_snprintf(bib_path, sizeof(bib_path), "%s/BIB.TXT", cd_dir);
		safe_snprintf(cpy_path, sizeof(cpy_path), "%s/CPY.TXT", cd_dir);

		FILE *f_check;
		f_check = fopen(abs_path, "rb"); if (!f_check) die("ABS.TXT not found"); fclose(f_check);
		f_check = fopen(bib_path, "rb"); if (!f_check) die("BIB.TXT not found"); fclose(f_check);
		f_check = fopen(cpy_path, "rb"); if (!f_check) die("CPY.TXT not found"); fclose(f_check);

		/* The disc's tree: every file and folder under cd_dir (#195), dotfiles and ~ backups left out. */
		char cd_root[SATDISC_MAX_PATH];
#ifdef _WIN32
		acp_to_utf8(cd_dir, cd_root, sizeof cd_root);
#else
		safe_snprintf(cd_root, sizeof cd_root, "%s", cd_dir);
#endif
		node_count = 0;
		memset(&nodes[0], 0, sizeof nodes[0]);
		nodes[0].is_dir = 1;
		nodes[0].depth = 1;
		node_count = 1;
		scan(0, cd_root);

		int joliet = 0;
		for (int i = 1; i < node_count; i++) {
			iso_name_make(&nodes[i]);
			joliet_name_make(&nodes[i]);
			joliet |= nodes[i].needs_joliet;
		}
		tree_sort();

		/* The layout: the system area, the volume descriptors (the PVD, the Joliet SVD when there is one, the
		   terminator), the path tables, the directories and the files, each folder's files in its directory's
		   order. A disc of 8.3 names in one folder gets the sectors it had before: PVD 16, terminator 17, path
		   tables 18 and 19, root directory from 20, then the files. */
		path_table_order(0);
		uint32_t pt_size = path_table_bytes(0);
		uint32_t pt_sectors = (pt_size + SECTOR_SIZE - 1) / SECTOR_SIZE;
		uint32_t jpt_size = 0, jpt_sectors = 0;
		int folders = folder_count;
		if (joliet) {
			path_table_order(1);
			jpt_size = path_table_bytes(1);
			jpt_sectors = (jpt_size + SECTOR_SIZE - 1) / SECTOR_SIZE;
		}
		uint32_t s = PVD_SECTOR + 1 + (uint32_t)joliet + 1;
		uint32_t pt_l = s; s += pt_sectors;
		uint32_t pt_m = s; s += pt_sectors;
		uint32_t jpt_l = s; s += jpt_sectors;
		uint32_t jpt_m = s; s += jpt_sectors;
		for (int k = 0; k < folders; k++) {
			Node *d = &nodes[pt_order[k]];
			d->dir_bytes = dir_bytes(d, 0);
			d->extent = s;
			s += d->dir_bytes / SECTOR_SIZE;
		}
		if (joliet) {
			for (int k = 0; k < folders; k++) {
				Node *d = &nodes[jpt_order[k]];
				d->jdir_bytes = dir_bytes(d, 1);
				d->jextent = s;
				s += d->jdir_bytes / SECTOR_SIZE;
			}
		}
		for (int k = 0; k < folders; k++) {
			const Node *d = &nodes[pt_order[k]];
			for (int i = 0; i < d->child_count; i++) {
				Node *n = &nodes[d->children[i]];
				if (n->is_dir) continue;
				n->extent = s;
				uint32_t file_sectors = (n->size + SECTOR_SIZE - 1) / SECTOR_SIZE;
				s += file_sectors ? file_sectors : 1;
			}
		}
		uint32_t total_sectors = s;

		/* Open output */
		char out_path[SATDISC_MAX_PATH];
		safe_snprintf(out_path, sizeof(out_path), "%s/%s.iso", out_dir, image_name);
		FILE *f_out = fopen(out_path, "wb");
		if (!f_out) die("cannot create output file");

		time_t t;
		struct tm tm;
		get_time(&t, &tm);

		/* Sectors 0-15: IP.BIN zero-padded to 32768 bytes (system area) */
		fwrite(ip_data, 1, SYSTEM_AREA_SECTORS * SECTOR_SIZE, f_out);
		free(ip_data);

		/* Sector 16: Primary Volume Descriptor (ECMA-119 8.4); with a Joliet tree, sector 17 is its
		   Supplementary Volume Descriptor (ECMA-119 8.5): the same fields with its own path tables and root, its
		   escape sequence, and its text fields in UCS-2. */
		unsigned char sector[SECTOR_SIZE];
		for (int vd = 0; vd <= joliet; vd++) {
			memset(sector, 0, SECTOR_SIZE);
			sector[0] = vd ? 2 : 1;
			memcpy(sector + 1, "CD001", 5);
			sector[6] = 1;

			if (vd) {
				put_ucs2(sector + 8, 32, "SEGA SEGASATURN");
				put_ucs2(sector + 40, 32, "");
				memcpy(sector + 88, JOLIET_ESCAPE, 3);
			} else {
				memcpy(sector + 8, "SEGA SEGASATURN", 15);
				memset(sector + 23, ' ', 32 - 15);
				memset(sector + 40, ' ', 32); /* volid "" -> 32 spaces */
			}

			put_s32(sector + 80, total_sectors);

			put_s16(sector + 120, 1);
			put_s16(sector + 124, 1);
			put_s16(sector + 128, SECTOR_SIZE);

			/* The path tables: their size, then the L table's sector, little-endian, and the M table's,
			   big-endian (8.4.14-8.4.18); the optional copies stay 0. */
			put_s32(sector + 132, vd ? jpt_size : pt_size);
			put_le32(sector + 140, vd ? jpt_l : pt_l);
			put_be32(sector + 148, vd ? jpt_m : pt_m);

			/* 156-189: the root directory's record (34 bytes, identifier = single 0x00 byte) */
			write_dir_record(sector + 156, vd ? nodes[0].jextent : nodes[0].extent,
				vd ? nodes[0].jdir_bytes : nodes[0].dir_bytes, &tm, 0x02, (const unsigned char[]){ 0x00 }, 1);

			if (vd) {
				put_ucs2(sector + 190, 128, "");
				put_ucs2(sector + 318, 128, "SEGA ENTERPRISES, LTD.");
				put_ucs2(sector + 446, 128, "SEGA ENTERPRISES, LTD.");
				put_ucs2(sector + 574, 128, "SEGA ENTERPRISES, LTD.");
				put_ucs2(sector + 702, 37, "CPY.TXT");
				put_ucs2(sector + 739, 37, "ABS.TXT");
				put_ucs2(sector + 776, 37, "BIB.TXT");
			} else {
				memset(sector + 190, ' ', 128); /* volume set id */

				memcpy(sector + 318, "SEGA ENTERPRISES, LTD.", 22);
				memset(sector + 340, ' ', 128 - 22);

				memcpy(sector + 446, "SEGA ENTERPRISES, LTD.", 22);
				memset(sector + 468, ' ', 128 - 22);

				memcpy(sector + 574, "SEGA ENTERPRISES, LTD.", 22);
				memset(sector + 596, ' ', 128 - 22);

				memcpy(sector + 702, "CPY.TXT", 7);
				memset(sector + 709, ' ', 37 - 7);

				memcpy(sector + 739, "ABS.TXT", 7);
				memset(sector + 746, ' ', 37 - 7);

				memcpy(sector + 776, "BIB.TXT", 7);
				memset(sector + 783, ' ', 37 - 7);
			}

			write_dec_datetime(sector + 813, &tm);
			write_dec_datetime(sector + 830, &tm);

			memset(sector + 847, '0', 16);
			sector[863] = 0;

			memset(sector + 864, '0', 16);
			sector[880] = 0;

			sector[881] = 1; /* file structure version */

			fwrite(sector, 1, SECTOR_SIZE, f_out);
		}

		/* Volume Descriptor Set Terminator */
		memset(sector, 0, SECTOR_SIZE);
		sector[0] = 255;
		memcpy(sector + 1, "CD001", 5);
		sector[6] = 1;
		fwrite(sector, 1, SECTOR_SIZE, f_out);

		/* The path tables (ECMA-119 9.4), L then M, the Joliet tree's after the primary's. Before #195 the one
		   entry began with the root's sector where the identifier's length goes, so the tables read as an entry
		   with a 20-byte name (L) or none (M); no reader we had used them. */
		path_table_write(f_out, 0, 0, pt_sectors);
		path_table_write(f_out, 0, 1, pt_sectors);
		if (joliet) {
			path_table_write(f_out, 1, 0, jpt_sectors);
			path_table_write(f_out, 1, 1, jpt_sectors);
		}

		/* The directories, in path table order: the primary tree's, then the Joliet tree's. */
		for (int k = 0; k < folders; k++)
			dir_write(f_out, &nodes[pt_order[k]], 0, &tm);
		if (joliet)
			for (int k = 0; k < folders; k++)
				dir_write(f_out, &nodes[jpt_order[k]], 1, &tm);

		/* File data: each file starts on a new sector, zero-padded; an empty one takes a sector */
		unsigned char *buf = (unsigned char *)malloc(SECTOR_SIZE);
		if (!buf) die("out of memory");
		for (int k = 0; k < folders; k++) {
			const Node *d = &nodes[pt_order[k]];
			for (int i = 0; i < d->child_count; i++) {
				const Node *n = &nodes[d->children[i]];
				if (n->is_dir) continue;
				char full_path[SATDISC_MAX_PATH];
				node_path(d->children[i], cd_root, full_path, sizeof full_path);
				FILE *f_file = open_rb(full_path);
				if (!f_file) die_fmt("cannot open %s", full_path);

				size_t remaining = n->size;
				while (remaining > 0) {
					size_t to_read = (remaining < SECTOR_SIZE) ? remaining : SECTOR_SIZE;
					if (fread(buf, 1, to_read, f_file) != to_read) {
						fclose(f_file);
						die_fmt("read error: %s", full_path);
					}
					if (to_read < SECTOR_SIZE)
						memset(buf + to_read, 0, SECTOR_SIZE - to_read);
					fwrite(buf, 1, SECTOR_SIZE, f_out);
					remaining -= to_read;
				}
				if (n->size == 0) {
					memset(buf, 0, SECTOR_SIZE);
					fwrite(buf, 1, SECTOR_SIZE, f_out);
				}
				fclose(f_file);
			}
		}
		free(buf);

		if (fclose(f_out) != 0) die("cannot write the image");
		return 0;

	} else if (strcmp(argv[1], "cue") == 0) {
		if (argc != 4) {
			fprintf(stderr, "Usage: satdisc cue <audio-tracks-directory> <image.iso>\n");
			return 1;
		}
		const char *audio_dir = argv[2];
		const char *image_path = argv[3];

		FILE *f_img = fopen(image_path, "rb");
		if (!f_img) die("image not found");
		fclose(f_img);

		const char *base = strrchr(image_path, '/');
		if (!base) base = strrchr(image_path, '\\');
		if (base) base++;
		else base = image_path;

		const char *audio_base = strrchr(audio_dir, '/');
		if (!audio_base) audio_base = strrchr(audio_dir, '\\');
		if (audio_base) audio_base++;
		else audio_base = audio_dir;

		char cue_path[SATDISC_MAX_PATH];
		size_t len = strlen(image_path);
		if (len >= 4 && strcmp(image_path + len - 4, ".iso") == 0) {
			memcpy(cue_path, image_path, len - 4);
			strcpy(cue_path + len - 4, ".cue");
		} else {
			strcpy(cue_path, image_path);
			strcat(cue_path, ".cue");
		}

		/* Binary mode so LF is the only line ending on every platform */
		FILE *f_cue = fopen(cue_path, "wb");
		if (!f_cue) die("cannot create cue file");

		fprintf(f_cue, "FILE \"%s\" BINARY\n", base);
		fprintf(f_cue, "  TRACK 01 MODE1/2048\n");
		fprintf(f_cue, "    INDEX 01 00:00:00\n");

		char **files = (char **)malloc(MAX_FILES * sizeof(char *));
		if (!files) die("out of memory");
		int count = 0;

#ifdef _WIN32
		WIN32_FIND_DATAA fd;
		char search_path[SATDISC_MAX_PATH];
		safe_snprintf(search_path, sizeof(search_path), "%s\\*", audio_dir);
		HANDLE hFind = FindFirstFileA(search_path, &fd);
		if (hFind == INVALID_HANDLE_VALUE) die("cannot open audio directory");
		do {
			if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

			if (count >= MAX_FILES) die("too many files");
			files[count] = satdisc_strdup(fd.cFileName);
			count++;
		} while (FindNextFileA(hFind, &fd) != 0);
		FindClose(hFind);
#else
		DIR *dir = opendir(audio_dir);
		if (!dir) die("cannot open audio directory");
		struct dirent *ent;
		while ((ent = readdir(dir)) != NULL) {
			if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
			char full_path[SATDISC_MAX_PATH];
			safe_snprintf(full_path, sizeof(full_path), "%s/%s", audio_dir, ent->d_name);
			struct stat st;
			if (stat(full_path, &st) != 0) continue;
			if (!S_ISREG(st.st_mode)) continue;

			if (count >= MAX_FILES) die("too many files");
			files[count] = satdisc_strdup(ent->d_name);
			count++;
		}
		closedir(dir);
#endif

		qsort(files, (size_t)count, sizeof(char *), cmp_audio_files);

		int track_no = 2;
		for (int i = 0; i < count; i++) {
			fprintf(f_cue, "FILE \"%s/%s\" BINARY\n", audio_base, files[i]);
			fprintf(f_cue, "  TRACK %02d AUDIO\n", track_no);
			fprintf(f_cue, "    INDEX 00 00:00:00\n");
			fprintf(f_cue, "    INDEX 01 00:02:00\n");
			track_no++;
			free(files[i]);
		}
		free(files);
		fclose(f_cue);
		return 0;
	} else {
		fprintf(stderr, "Unknown command: %s\n", argv[1]);
		return 1;
	}
}
