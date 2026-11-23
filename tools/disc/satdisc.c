/**
 *    Name:         satdisc.c
 *    Description:  Portable Sega Saturn disc image builder (ISO 9660 + CUE).
 *    Version:      0.2.0
 *    Created:      17-11-2026
 *    Modified:     23-11-2026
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

typedef struct {
	char name[MAX_FILENAME];
	size_t size;
	char identifier[MAX_FILENAME + 4]; /* upper-cased name + ";1" */
	size_t record_len;
	uint32_t extent_sector;
} FileEntry;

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

/* ISO 9660 Level 1: 8.3, A-Z 0-9 _ only */
static int is_valid_iso1_name(const char *name, int *len_out) {
	int len = (int)strlen(name);
	int dot_pos = -1;
	for (int i = 0; i < len; i++) {
		if (name[i] == '.') dot_pos = i;
	}

	int base_len = (dot_pos == -1) ? len : dot_pos;
	int ext_len = (dot_pos == -1) ? 0 : len - dot_pos - 1;

	if (base_len > 8 || ext_len > 3) return 0;
	if (base_len == 0) return 0;

	for (int i = 0; i < len; i++) {
		char c = name[i];
		if (c == '.') continue;
		if (isupper((unsigned char)c) || isdigit((unsigned char)c) || c == '_') continue;
		return 0;
	}
	*len_out = len;
	return 1;
}

static int cmp_files(const void *a, const void *b) {
	const FileEntry *fa = (const FileEntry *)a;
	const FileEntry *fb = (const FileEntry *)b;
	return strcmp(fa->identifier, fb->identifier);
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
		fprintf(stderr, "Usage: satdisc iso <cd-directory> <IP.BIN> <output-directory> <name>\n");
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
		if (argc != 6) {
			fprintf(stderr, "Usage: satdisc iso <cd-directory> <IP.BIN> <output-directory> <name>\n");
			return 1;
		}
		const char *cd_dir = argv[2];
		const char *ip_bin_path = argv[3];
		const char *out_dir = argv[4];
		const char *image_name = argv[5];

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

		/* Enumerate regular files in cd_dir (skip dotfiles and ~ backups) */
		/* Static, not on the stack: MAX_FILES entries are ~2.2 MB, past Windows' 1 MB default stack
		   (MSVC's satdisc died with 0xC00000FD on hello's disc; Linux's 8 MB hid it). */
		static FileEntry files[MAX_FILES];
		int file_count = 0;

#ifdef _WIN32
		WIN32_FIND_DATAA fd;
		char search_path[SATDISC_MAX_PATH];
		safe_snprintf(search_path, sizeof(search_path), "%s\\*", cd_dir);
		HANDLE hFind = FindFirstFileA(search_path, &fd);
		if (hFind == INVALID_HANDLE_VALUE) die("cannot open cd-directory");
		do {
			if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
			if (fd.cFileName[0] == '.') continue;
			if (fd.cFileName[strlen(fd.cFileName) - 1] == '~') continue;

			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				FindClose(hFind);
				die_fmt("subdirectories are not supported yet: %s", fd.cFileName);
			}
			//? subdirectory support would require recursive path tables and nested directory extents

			if (file_count >= MAX_FILES) die("too many files");

			FileEntry *fe = &files[file_count];
			size_t name_len = strlen(fd.cFileName);
			if (name_len >= MAX_FILENAME) {
				FindClose(hFind);
				die("filename too long");
			}
			memcpy(fe->name, fd.cFileName, name_len);
			fe->name[name_len] = 0;
			fe->size = fd.nFileSizeHigh * 0x100000000ULL + fd.nFileSizeLow;
			if (fe->size >= 0x100000000UL) die("file too large");

			int len;
			if (!is_valid_iso1_name(fe->name, &len)) {
				FindClose(hFind);
				die_fmt("invalid ISO 9660 Level 1 filename: %s", fe->name);
			}

			for (int i = 0; i < len; i++)
				fe->identifier[i] = (char)toupper((unsigned char)fe->name[i]);
			fe->identifier[len] = ';';
			fe->identifier[len + 1] = '1';
			fe->identifier[len + 2] = 0;
			file_count++;
		} while (FindNextFileA(hFind, &fd) != 0);
		FindClose(hFind);
#else
		DIR *dir = opendir(cd_dir);
		if (!dir) die("cannot open cd-directory");
		struct dirent *ent;
		while ((ent = readdir(dir)) != NULL) {
			if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
			if (ent->d_name[0] == '.') continue;
			if (ent->d_name[strlen(ent->d_name) - 1] == '~') continue;

			char full_path[SATDISC_MAX_PATH];
			safe_snprintf(full_path, sizeof(full_path), "%s/%s", cd_dir, ent->d_name);
			struct stat st;
			if (stat(full_path, &st) != 0) die("stat failed");

			if (S_ISDIR(st.st_mode)) {
				closedir(dir);
				die_fmt("subdirectories are not supported yet: %s", ent->d_name);
			}
			//? subdirectory support would require recursive path tables and nested directory extents
			if (!S_ISREG(st.st_mode)) continue;

			if (file_count >= MAX_FILES) die("too many files");

			FileEntry *fe = &files[file_count];
			size_t name_len = strlen(ent->d_name);
			if (name_len >= MAX_FILENAME) {
				closedir(dir);
				die("filename too long");
			}
			memcpy(fe->name, ent->d_name, name_len);
			fe->name[name_len] = 0;
			fe->size = (size_t)st.st_size;
			if (fe->size >= 0x100000000UL) die("file too large");

			int len;
			if (!is_valid_iso1_name(fe->name, &len)) {
				closedir(dir);
				die_fmt("invalid ISO 9660 Level 1 filename: %s", fe->name);
			}

			for (int i = 0; i < len; i++)
				fe->identifier[i] = (char)toupper((unsigned char)fe->name[i]);
			fe->identifier[len] = ';';
			fe->identifier[len + 1] = '1';
			fe->identifier[len + 2] = 0;
			file_count++;
		}
		closedir(dir);
#endif

		/* Sort by identifier in byte order (ECMA-119 9.3) */
		qsort(files, (size_t)file_count, sizeof(FileEntry), cmp_files);

		/* Compute record lengths and extent layout */
		for (int i = 0; i < file_count; i++) {
			int id_len = (int)strlen(files[i].identifier);
			files[i].record_len = (size_t)(33 + id_len + (id_len % 2 == 0 ? 1 : 0));
		}

		/* Root directory: "." (34) + ".." (34) + all file records */
		int root_dir_size = 34 + 34;
		for (int i = 0; i < file_count; i++)
			root_dir_size += (int)files[i].record_len;
		int root_dir_sectors = (root_dir_size + SECTOR_SIZE - 1) / SECTOR_SIZE;
		/* Directory data length is the extent size in bytes, a multiple of SECTOR_SIZE */
		uint32_t root_dir_data_len = (uint32_t)root_dir_sectors * SECTOR_SIZE;

		int current_sector = ROOT_DIR_SECTOR + root_dir_sectors;
		for (int i = 0; i < file_count; i++) {
			files[i].extent_sector = (uint32_t)current_sector;
			int file_sectors = (int)((files[i].size + SECTOR_SIZE - 1) / SECTOR_SIZE);
			if (file_sectors == 0) file_sectors = 1;
			current_sector += file_sectors;
		}

		int total_sectors = current_sector;
		if (total_sectors == 0) total_sectors = 1;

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

		/* Sector 16: Primary Volume Descriptor (ECMA-119 8.4) */
		unsigned char sector[SECTOR_SIZE];
		memset(sector, 0, SECTOR_SIZE);
		sector[0] = 1;
		memcpy(sector + 1, "CD001", 5);
		sector[6] = 1;

		memcpy(sector + 8, "SEGA SEGASATURN", 15);
		memset(sector + 23, ' ', 32 - 15);

		memset(sector + 40, ' ', 32); /* volid "" -> 32 spaces */

		put_s32(sector + 80, (uint32_t)total_sectors);

		put_s16(sector + 120, 1);
		put_s16(sector + 124, 1);
		put_s16(sector + 128, SECTOR_SIZE);

		/* Path table size: 8 (fixed) + 1 (root id) + 1 (pad) = 10 */
		put_s32(sector + 132, 10);

		put_le32(sector + 140, L_PATH_TABLE_SECTOR);
		/* 144-147: optional L path table, zero */
		put_be32(sector + 148, M_PATH_TABLE_SECTOR);
		/* 152-155: optional M path table, zero */

		/* 156-189: root directory record (34 bytes, identifier = single 0x00 byte) */
		write_dir_record(sector + 156, ROOT_DIR_SECTOR, root_dir_data_len,
			&tm, 0x02, (const unsigned char[]){ 0x00 }, 1);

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

		write_dec_datetime(sector + 813, &tm);
		write_dec_datetime(sector + 830, &tm);

		memset(sector + 847, '0', 16);
		sector[863] = 0;

		memset(sector + 864, '0', 16);
		sector[880] = 0;

		sector[881] = 1; /* file structure version */

		fwrite(sector, 1, SECTOR_SIZE, f_out);

		/* Sector 17: Volume Descriptor Set Terminator */
		memset(sector, 0, SECTOR_SIZE);
		sector[0] = 255;
		memcpy(sector + 1, "CD001", 5);
		sector[6] = 1;
		fwrite(sector, 1, SECTOR_SIZE, f_out);

		/* Sector 18: L Path Table (ECMA-119 9.4)
		 * One entry, 10 bytes: location(4) + ext_attr_len(1) + ext_attr(1)
		 * + id_len(1) + id(1) + pad(1) + pad(1) */
		memset(sector, 0, SECTOR_SIZE);
		put_le32(sector + 0, ROOT_DIR_SECTOR);
		sector[4] = 0;  /* extended attribute record length */
		sector[5] = 0;  /* extended attribute record */
		sector[6] = 1;  /* directory identifier length */
		sector[7] = 0;  /* directory identifier (root) */
		sector[8] = 0;  /* padding */
		sector[9] = 0;  /* padding */
		fwrite(sector, 1, SECTOR_SIZE, f_out);

		/* Sector 19: M Path Table (big-endian location) */
		memset(sector, 0, SECTOR_SIZE);
		put_be32(sector + 0, ROOT_DIR_SECTOR);
		sector[4] = 0;
		sector[5] = 0;
		sector[6] = 1;
		sector[7] = 0;
		sector[8] = 0;
		sector[9] = 0;
		fwrite(sector, 1, SECTOR_SIZE, f_out);

		/* Sectors 20+: Root Directory */
		unsigned char dir_sector[SECTOR_SIZE];
		memset(dir_sector, 0, SECTOR_SIZE);
		int dir_off = 0;
		int dir_sectors_flushed = 0;

		/* "." record: identifier is single byte 0x00, flags 0x02 (directory) */
		dir_off += write_dir_record(dir_sector + dir_off, ROOT_DIR_SECTOR,
			root_dir_data_len, &tm, 0x02,
			(const unsigned char[]){ 0x00 }, 1);

		/* ".." record: identifier is single byte 0x01, points to itself */
		dir_off += write_dir_record(dir_sector + dir_off, ROOT_DIR_SECTOR,
			root_dir_data_len, &tm, 0x02,
			(const unsigned char[]){ 0x01 }, 1);

		for (int i = 0; i < file_count; i++) {
			int id_len = (int)strlen(files[i].identifier);
			int rec_len = 33 + id_len + (id_len % 2 == 0 ? 1 : 0);

			if (dir_off + rec_len > SECTOR_SIZE) {
				/* A record must not cross a sector boundary (ECMA-119 9.1) */
				fwrite(dir_sector, 1, SECTOR_SIZE, f_out);
				memset(dir_sector, 0, SECTOR_SIZE);
				dir_off = 0;
				dir_sectors_flushed++;
			}

			dir_off += write_dir_record(dir_sector + dir_off, files[i].extent_sector,
				(uint32_t)files[i].size, &tm, 0x00,
				(const unsigned char *)files[i].identifier, id_len);
		}

		/* Flush remaining sectors (last partial + any trailing zeros) */
		while (dir_sectors_flushed < root_dir_sectors) {
			fwrite(dir_sector, 1, SECTOR_SIZE, f_out);
			memset(dir_sector, 0, SECTOR_SIZE);
			dir_off = 0;
			dir_sectors_flushed++;
		}

		/* File data: each file starts on a new sector, zero-padded */
		for (int i = 0; i < file_count; i++) {
			char full_path[SATDISC_MAX_PATH];
			safe_snprintf(full_path, sizeof(full_path), "%s/%s", cd_dir, files[i].name);
			FILE *f_file = fopen(full_path, "rb");
			if (!f_file) die("cannot open file");

			unsigned char *buf = (unsigned char *)malloc(SECTOR_SIZE);
			if (!buf) die("out of memory");

			size_t remaining = files[i].size;
			while (remaining > 0) {
				size_t to_read = (remaining < SECTOR_SIZE) ? remaining : SECTOR_SIZE;
				if (fread(buf, 1, to_read, f_file) != to_read) {
					free(buf);
					fclose(f_file);
					die("read error");
				}
				if (to_read < SECTOR_SIZE)
					memset(buf + to_read, 0, SECTOR_SIZE - to_read);
				fwrite(buf, 1, SECTOR_SIZE, f_out);
				remaining -= to_read;
			}
			if (files[i].size == 0) {
				memset(buf, 0, SECTOR_SIZE);
				fwrite(buf, 1, SECTOR_SIZE, f_out);
			}

			free(buf);
			fclose(f_file);
		}

		fclose(f_out);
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
