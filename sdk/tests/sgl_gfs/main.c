/**
 *    Name:         main.c
 *    Description:  The GFS functions on libsgl (#932, #933, #948): the programs (SGL_GFS_PROGRAM) that make the calls
 *                  of spec/sgl/records/gfs.txt (1), of gfs2.txt (2) and of gfs3.txt (3, and 4 to 6 the ones that open
 *                  the drive's door) and print what they gave in those records' words. sdk/tests/sgl_gfs.py compares
 *                  the lines
 *    Version:      0.3.0
 *    Created:      21-12-2026
 *    Modified:     25-12-2026 (0.3.0: how many files can be open and the drive's door, #948);
 *                  24-12-2026 (0.2.0: the folders, GFS_Fread, GFS_Seek and what they need, #933)
 *    Author:       Sebastian Toyos
 *
 *    A control (CONTROL_<name>) replaces one function by nothing: its lines must differ then, and only that says they
 *    look at it.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>

#include <sega_gfs.h>
#include <sega_gfs_macros.h>

#define TEST_TV_320X224		0x0000

#ifdef CONTROL_GFS_Init
#define GFS_Init(n, w, t)	((void)(n), (void)(w), (void)(t), 0)
#endif
#ifdef CONTROL_GFS_NameToId
#define GFS_NameToId(s)		((void)(s), 0)
#endif
#ifdef CONTROL_GFS_Load
#define GFS_Load(i, o, b, n)	((void)(i), (void)(o), (void)(b), (void)(n), 0)
#endif
#ifdef CONTROL_GFS_Open
#define GFS_Open(i)		((void)(i), (GfsHn)NULL)
#endif
#ifdef CONTROL_GFS_Close
#define GFS_Close(h)		((void)(h))
#endif
#ifdef CONTROL_GFS_GetFileSize
#define GFS_GetFileSize(h, a, b, c)	((void)(h), (void)(a), (void)(b), (void)(c))
#endif

#ifdef CONTROL_GFS_GetFileInfo
#define GFS_GetFileInfo(h, a, b, c, d)	((void)(h), (void)(a), (void)(b), (void)(c), (void)(d))
#endif
#ifdef CONTROL_GFS_ByteToSct
#define GFS_ByteToSct(h, n)	((void)(h), (void)(n), 0)
#endif
#ifdef CONTROL_GFS_Fread
#define GFS_Fread(h, s, b, n)	((void)(h), (void)(s), (void)(b), (void)(n), 0)
#endif
#ifdef CONTROL_GFS_Seek
#define GFS_Seek(h, n, o)	((void)(h), (void)(n), (void)(o), 0)
#endif
#ifdef CONTROL_GFS_Tell
#define GFS_Tell(h)		((void)(h), 0)
#endif
#ifdef CONTROL_GFS_IsEof
#define GFS_IsEof(h)		((void)(h), false)
#endif
#ifdef CONTROL_GFS_LoadDir
#define GFS_LoadDir(i, t)	((void)(i), (void)(t), 0)
#endif
#ifdef CONTROL_GFS_SetDir
#define GFS_SetDir(t)		((void)(t), 0)
#endif
#ifdef CONTROL_GFS_GetDirInfo
#define GFS_GetDirInfo(i, d)	((void)(i), (void)(d), 0)
#endif

#if SGL_GFS_PROGRAM <= 2
/* The records' own: 4 files for GFS_Init, a table of 24 names, and the byte the buffer holds before a read. */
#define TEST_OPEN_MAX		4
#define TEST_ENTRIES		24
#define TEST_FILL		0x5A
#define TEST_SECTOR		2048
/* E204810.BIN and what is left of its last sector. */
#define TEST_BUFFER_BYTES	(101 * TEST_SECTOR)
#define TEST_FILES		6
/* DIRBIG's table, and the characters of a name in one. */
#define TEST_BIG_ENTRIES	100
#define TEST_NAME		12

static GfsDirTbl _table;
static GfsDirName _names[TEST_ENTRIES];
/* The records' second table of 24 names, a table by number, and DIRBIG's. */
static GfsDirTbl _other;
static GfsDirName _other_names[TEST_ENTRIES];
#if SGL_GFS_PROGRAM == 1
static GfsDirId _ids[TEST_ENTRIES];
#else
static GfsDirTbl _big;
static GfsDirName _big_names[TEST_BIG_ENTRIES];
#endif
static uint32_t _work[GFS_WORK_SIZE(TEST_OPEN_MAX) / sizeof(uint32_t)];
static uint8_t _buffer[TEST_BUFFER_BYTES] __aligned(4);

static const char * const _files[TEST_FILES] = {
	"A5000.BIN", "B4096.BIN", "C0.BIN", "D1.BIN", "E204810.BIN", "F2049.BIN"
};

static int32_t
name_to_id(const char *name)
{
	return GFS_NameToId((int8_t *)(uintptr_t)name);
}

static void
name_print(const char *name)
{
	printf("GFS_NameToId(\"%s\") -> %ld\n", name, (long)name_to_id(name));
}

static int32_t
init_names(int32_t open_max, void *work, int32_t entries)
{
	GFS_DIRTBL_TYPE(&_table) = GFS_DIR_NAME;
	GFS_DIRTBL_DIRNAME(&_table) = _names;
	GFS_DIRTBL_NDIR(&_table) = entries;

	return GFS_Init(open_max, work, &_table);
}

/* The files' formula, as the records give it: byte i of file number n. */
static uint8_t
file_byte(uint32_t i, uint32_t n)
{
	return (uint8_t)((7 * i) + (13 * (i >> 8)) + n);
}

static void
buffer_print(uint32_t n, uint32_t from)
{
	uint32_t right = 0;
	uint32_t written = TEST_BUFFER_BYTES;

	while ((written > 0) && (_buffer[written - 1] == TEST_FILL)) {
		written--;
	}
	/* As the records' program counts: past what was written the fill may equal the file by chance, and it did in
	 * gfs2.txt's F000.BIN, "right 11, written up to 10". */
	while ((right < TEST_BUFFER_BYTES) && (_buffer[right] == file_byte(from + right, n))) {
		right++;
	}

	printf("  right %lu, written up to %lu\n", (unsigned long)right, (unsigned long)written);
}

static int32_t
load(const char *name, int32_t sector, int32_t size)
{
	(void)memset(_buffer, TEST_FILL, sizeof(_buffer));

	return GFS_Load(name_to_id(name), sector, _buffer, size);
}

/* How many of the six opened with the ones before them still open; all are closed after. */
static int32_t
open_at_once(void)
{
	GfsHn handles[TEST_FILES];
	int32_t opened = 0;

	for (uint32_t i = 0; i < TEST_FILES; i++) {
		handles[i] = GFS_Open(name_to_id(_files[i]));
		opened += (handles[i] != NULL) ? 1 : 0;
	}
	for (uint32_t i = 0; i < TEST_FILES; i++) {
		if (handles[i] != NULL) {
			GFS_Close(handles[i]);
		}
	}

	return opened;
}

static void
place_print(GfsHn handle, const char *tell, const char *eof)
{
	printf("  %s -> %ld\n", tell, (long)GFS_Tell(handle));
	printf("  %s -> %d\n", eof, GFS_IsEof(handle) ? 1 : 0);
}

/* A read as the records print it: file number n, from the place it is at. */
static void
fread_print(GfsHn handle, uint32_t n, int32_t sectors, int32_t size)
{
	const uint32_t from = (uint32_t)GFS_Tell(handle) * TEST_SECTOR;

	(void)memset(_buffer, TEST_FILL, sizeof(_buffer));
	printf("GFS_Fread sct %ld bytes %ld -> %ld\n", (long)sectors, (long)size,
	    (long)GFS_Fread(handle, sectors, _buffer, size));
	buffer_print(n, from);
	place_print(handle, "GFS_Tell", "GFS_IsEof");
}

static void
table_names(GfsDirTbl *table, GfsDirName *names, int32_t entries)
{
	GFS_DIRTBL_TYPE(table) = GFS_DIR_NAME;
	GFS_DIRTBL_DIRNAME(table) = names;
	GFS_DIRTBL_NDIR(table) = entries;
}

/* A folder read into a table whose entries are 0 first, as the records' programs did. */
static int32_t
folder_load(int32_t id, GfsDirTbl *table, GfsDirName *names, int32_t entries)
{
	(void)memset(names, 0, sizeof(*names) * (uint32_t)entries);
	table_names(table, names, entries);

	return GFS_LoadDir(id, table);
}

/* Entries first to last of the folder in use, with the names its table holds. */
static void
listing(const GfsDirName *names, int32_t first, int32_t last, bool whole)
{
	for (int32_t i = first; i <= last; i++) {
		GfsDirId info;
		char name[TEST_NAME + 1] = "";

		(void)memset(&info, 0, sizeof(info));

		const int32_t result = GFS_GetDirInfo(i, &info);

		if (names != NULL) {
			(void)memcpy(name, names[i].fname, TEST_NAME);
		}
		if (whole) {
			printf("  [%ld] %ld fad %ld size %ld unit %u gap %u fn %u atr %u name %s\n", (long)i, (long)result,
			    (long)info.dirrec.fad, (long)info.dirrec.size, info.dirrec.unit, info.dirrec.gap, info.dirrec.fn,
			    info.dirrec.atr, name);
		} else {
			printf("  [%ld] %ld size %ld atr %u name %s\n", (long)i, (long)result, (long)info.dirrec.size,
			    info.dirrec.atr, name);
		}
	}
}

#if SGL_GFS_PROGRAM == 1
static void
load_print(uint32_t n, int32_t sector, int32_t size)
{
	const char * const name = _files[n - 1];
	const int32_t result = load(name, sector, size);

	printf("%s ofs %ld size %ld GFS_Load -> %ld\n", name, (long)sector, (long)size, (long)result);
	buffer_print(n, (sector < 0) ? 0 : ((uint32_t)sector * TEST_SECTOR));
}

static void
info_print(GfsHn handle)
{
	int32_t id = -1;
	int32_t number = -1;
	int32_t size = -1;
	int32_t attribute = -1;

	GFS_GetFileInfo(handle, &id, &number, &size, &attribute);
	printf("  GFS_GetFileInfo: %ld %ld %ld %ld\n", (long)id, (long)number, (long)size, (long)attribute);
}

static void
open_print(const char *name)
{
	const GfsHn handle = GFS_Open(name_to_id(name));
	int32_t sector = -1;
	int32_t sectors = -1;
	int32_t last = -1;

	if (handle == NULL) {
		printf("%s NULL\n", name);
		return;
	}

	printf("%s opened\n", name);
	GFS_GetFileSize(handle, &sector, &sectors, &last);
	printf("  GFS_GetFileSize: %ld %ld %ld\n", (long)sector, (long)sectors, (long)last);
	info_print(handle);
	place_print(handle, "tell", "eof");
	GFS_Close(handle);
}

static GfsHn
read_open(const char *name)
{
	printf("GFS_Open %s\n", name);

	return GFS_Open(name_to_id(name));
}

/* The reads of one open file, a pair of sectors and bytes each. */
static void
reads(uint32_t n, const int32_t (*read)[2], uint32_t count)
{
	const GfsHn handle = read_open(_files[n - 1]);

	for (uint32_t i = 0; i < count; i++) {
		fread_print(handle, n, read[i][0], read[i][1]);
	}
	GFS_Close(handle);
}

static void
seek_print(GfsHn handle, int32_t offset, int32_t origin, const char *name, bool place)
{
	printf("GFS_Seek %ld %s -> %ld\n", (long)offset, name, (long)GFS_Seek(handle, offset, origin));
	if (place) {
		place_print(handle, "tell", "eof");
	}
}

static void
seeks(void)
{
	static const int32_t bytes[] = { 0, 1, 2047, 2048, 2049, 4096, 5000, 204810, -1 };
	int32_t sector = -1;
	int32_t sectors = -1;
	int32_t last = -1;
	GfsHn handle = read_open("E204810.BIN");

	GFS_GetFileSize(handle, &sector, &sectors, &last);
	printf("  GFS_GetFileSize: %ld %ld %ld\n", (long)sector, (long)sectors, (long)last);
	info_print(handle);
	seek_print(handle, 5, GFS_SEEK_SET, "SET", true);
	seek_print(handle, 2, GFS_SEEK_CUR, "CUR", true);
	seek_print(handle, -3, GFS_SEEK_CUR, "CUR", true);
	seek_print(handle, -1, GFS_SEEK_END, "END", true);
	seek_print(handle, 0, GFS_SEEK_END, "END", true);
	seek_print(handle, 0, GFS_SEEK_SET, "SET", true);
	seek_print(handle, -1, GFS_SEEK_SET, "SET", true);
	seek_print(handle, 100, GFS_SEEK_SET, "SET", true);
	seek_print(handle, 101, GFS_SEEK_SET, "SET", true);
	seek_print(handle, 102, GFS_SEEK_SET, "SET", true);
	seek_print(handle, 50, GFS_SEEK_SET, "SET", true);
	seek_print(handle, -60, GFS_SEEK_CUR, "CUR", true);
	seek_print(handle, 1, GFS_SEEK_END, "END", true);
	seek_print(handle, 3, 9, "9", true);
	seek_print(handle, 7, GFS_SEEK_SET, "SET", false);
	fread_print(handle, 5, 2, 2 * TEST_SECTOR);
	seek_print(handle, 100, GFS_SEEK_SET, "SET", false);
	fread_print(handle, 5, 1, TEST_SECTOR);
	for (uint32_t i = 0; i < (sizeof(bytes) / sizeof(bytes[0])); i++) {
		printf("GFS_ByteToSct %ld -> %ld\n", (long)bytes[i], (long)GFS_ByteToSct(handle, bytes[i]));
	}
	GFS_Close(handle);

	handle = read_open("E204810.BIN");
	(void)memset(_buffer, TEST_FILL, sizeof(_buffer));
	printf("GFS_Fread of all 101 sectors -> %ld\n", (long)GFS_Fread(handle, 101, _buffer, TEST_BUFFER_BYTES));
	buffer_print(5, 0);
	GFS_Close(handle);
}

static void
id_print(const char *label, const char *name)
{
	printf("%s -> %ld\n", label, (long)name_to_id(name));
}

static void
set_print(GfsDirTbl *table)
{
	printf("GFS_SetDir -> %ld\n", (long)GFS_SetDir(table));
}

static void
load_named(const char *name, uint32_t n, int32_t size)
{
	printf("%s ofs 0 size %ld GFS_Load -> %ld\n", name, (long)size, (long)load(name, 0, size));
	buffer_print(n, 0);
}

/* The record's folders, the two tables of 24 names in turn: a folder goes in the one not in use. */
static void
folders(void)
{
	printf("GFS_LoadDir(DIR1) -> %ld\n", (long)folder_load(name_to_id("DIR1"), &_other, _other_names, TEST_ENTRIES));
	id_print("before GFS_SetDir, SUB1.BIN", "SUB1.BIN");
	id_print("before GFS_SetDir, A5000.BIN", "A5000.BIN");
	set_print(&_other);
	printf("ndir -> %ld\n", (long)GFS_DIRTBL_NDIR(&_other));
	listing(_other_names, 0, 5, true);
	id_print("SUB1.BIN", "SUB1.BIN");
	id_print("A5000.BIN", "A5000.BIN");
	load_named("SUB1.BIN", 7, 3000);

	const int32_t deep = name_to_id("DEEP");

	printf("GFS_LoadDir(DEEP) -> %ld\n", (long)folder_load(deep, &_table, _names, TEST_ENTRIES));
	set_print(&_table);
	listing(_names, 0, 3, true);
	load_named("X.BIN", 9, 100);

	printf("GFS_LoadDir(..) -> %ld\n", (long)folder_load(1, &_other, _other_names, TEST_ENTRIES));
	set_print(&_other);
	id_print("SUB2.BIN", "SUB2.BIN");
	printf("GFS_LoadDir(SUB2.BIN), a file -> %ld\n",
	    (long)folder_load(name_to_id("SUB2.BIN"), &_table, _names, TEST_ENTRIES));
	printf("GFS_LoadDir(-1) -> %ld\n", (long)folder_load(-1, &_table, _names, TEST_ENTRIES));
	printf("GFS_LoadDir(50) -> %ld\n", (long)folder_load(50, &_table, _names, TEST_ENTRIES));
	id_print("SUB2.BIN after them, no GFS_SetDir", "SUB2.BIN");
	printf("GFS_LoadDir(1), the parent -> %ld\n", (long)folder_load(1, &_table, _names, TEST_ENTRIES));
	set_print(&_table);
	id_print("A5000.BIN", "A5000.BIN");

	const GfsHn handle = read_open("A5000.BIN");

	printf("GFS_LoadDir(0) with ndir 4 -> %ld\n", (long)folder_load(0, &_other, _other_names, 4));
	set_print(&_other);
	printf("ndir -> %ld\n", (long)GFS_DIRTBL_NDIR(&_other));
	id_print("A5000.BIN", "A5000.BIN");
	id_print("B4096.BIN", "B4096.BIN");
	(void)memset(&_other_names[4], 0, sizeof(_other_names[0]) * 2);
	listing(_other_names, 0, 5, true);
	printf("GFS_Load(5) -> %ld\n", (long)GFS_Load(5, 0, _buffer, TEST_SECTOR));
	printf("a file opened before the folder changed\n");
	fread_print(handle, 1, 1, TEST_SECTOR);
	GFS_Close(handle);
}

static void
calls(void)
{
	static const char * const names[] = {
		"A5000.BIN", "B4096.BIN", "C0.BIN", "D1.BIN", "E204810.BIN", "F2049.BIN", "DIR1", "DIR2",
		"NOFILE.BIN", "a5000.bin", "A5000.BIN;1", ".", "..", "", "SUB1.BIN"
	};
	static const int32_t read_1[][2] = { { 1, 2048 }, { 1, 2048 }, { 1, 2048 }, { 1, 2048 } };
	static const int32_t read_2[][2] = { { 3, 6144 }, { 1, 2048 } };
	static const int32_t read_3[][2] = { { 3, 5000 } };
	static const int32_t read_4[][2] = { { 2, 3000 }, { 1, 2048 } };
	static const int32_t read_5[][2] = { { 5, 10240 } };
	static const int32_t read_6[][2] = { { 0, 2048 }, { 2, 4096 }, { 1, 2048 } };
	static const int32_t read_7[][2] = { { 1, 2048 } };

	printf("GFS_Init(4, work, names) -> %ld\n", (long)init_names(TEST_OPEN_MAX, _work, TEST_ENTRIES));
	printf("tbl.ndir after -> %ld\n", (long)GFS_DIRTBL_NDIR(&_table));
	printf("root\n");
	listing(_names, 0, 13, true);
	for (uint32_t i = 0; i < (sizeof(names) / sizeof(names[0])); i++) {
		name_print(names[i]);
	}

	load_print(1, 0, 5000);
	load_print(1, 0, 8192);
	load_print(1, 1, 3000);
	load_print(1, 2, 2048);
	load_print(1, 0, 100);
	load_print(1, 0, 2049);
	load_print(1, 3, 2048);
	load_print(2, 0, 4096);
	load_print(3, 0, 2048);
	load_print(4, 0, 1);
	load_print(4, 0, 2048);
	load_print(1, -1, 2048);
	load_print(1, 0, 0);
	printf("GFS_Load(-1) -> %ld\n", (long)GFS_Load(-1, 0, _buffer, TEST_SECTOR));
	printf("GFS_Load(99) -> %ld\n", (long)GFS_Load(99, 0, _buffer, TEST_SECTOR));
	printf("GFS_Load of a folder -> %ld\n", (long)load("DIR1", 0, TEST_SECTOR));

	for (uint32_t i = 0; i < TEST_FILES; i++) {
		open_print(_files[i]);
	}
	printf("GFS_Open(-1) %s\n", (GFS_Open(-1) == NULL) ? "NULL" : "opened");
	printf("GFS_Open(99) %s\n", (GFS_Open(99) == NULL) ? "NULL" : "opened");
	printf("opened at once, of 6, with 4 in GFS_Init -> %ld\n", (long)open_at_once());

	const GfsHn again = GFS_Open(name_to_id("A5000.BIN"));

	printf("opened again after closing -> %d\n", (again != NULL) ? 1 : 0);
	if (again != NULL) {
		GFS_Close(again);
	}

	reads(1, read_1, 4);
	reads(1, read_2, 2);
	reads(1, read_3, 1);
	reads(1, read_4, 2);
	reads(1, read_5, 1);
	reads(2, read_6, 3);
	reads(3, read_7, 1);
	seeks();
	folders();

	/* A table of numbers holds no names: by number the file is read, by name nothing is found. */
	GFS_DIRTBL_TYPE(&_table) = GFS_DIR_ID;
	_table.dir.dir_i = _ids;
	GFS_DIRTBL_NDIR(&_table) = TEST_ENTRIES;
	printf("GFS_LoadDir(0) by id -> %ld\n", (long)GFS_LoadDir(0, &_table));
	set_print(&_table);
	printf("ndir -> %ld\n", (long)GFS_DIRTBL_NDIR(&_table));
	printf("GFS_NameToId(A5000.BIN) -> %ld\n", (long)name_to_id("A5000.BIN"));
	listing(NULL, 0, 3, true);
	(void)memset(_buffer, TEST_FILL, sizeof(_buffer));
	printf("GFS_Load(3) -> %ld\n", (long)GFS_Load(3, 0, _buffer, 4 * TEST_SECTOR));
	buffer_print(1, 0);

	GfsDirId none;

	printf("GFS_GetDirInfo(-1) -> %ld\n", (long)GFS_GetDirInfo(-1, &none));
	printf("GFS_GetDirInfo(60) -> %ld\n", (long)GFS_GetDirInfo(60, &none));

	printf("GFS_Init again -> %ld\n", (long)init_names(TEST_OPEN_MAX, _work, TEST_ENTRIES));
	printf("A5000.BIN -> %ld\n", (long)name_to_id("A5000.BIN"));
	printf("GFS_Init with ndir 3 -> %ld\n", (long)init_names(TEST_OPEN_MAX, _work, 3));
	printf("A5000.BIN -> %ld\n", (long)name_to_id("A5000.BIN"));
	printf("GFS_Init(0) -> %ld\n", (long)init_names(0, _work, TEST_ENTRIES));
	printf("GFS_Init(25) -> %ld\n", (long)init_names(25, _work, TEST_ENTRIES));
	printf("GFS_Init, work + 1 -> %ld\n", (long)init_names(TEST_OPEN_MAX, (uint8_t *)_work + 1, TEST_ENTRIES));
}
#else
static void
load_print(const char *label, uint32_t n, int32_t sector, int32_t size, bool look)
{
	printf("%s -> %ld\n", label, (long)load(_files[n - 1], sector, size));
	if (look) {
		buffer_print(n, (uint32_t)sector * TEST_SECTOR);
	}
}

static void
found_print(const char *name)
{
	printf("  %s -> %ld\n", name, (long)name_to_id(name));
}

static void
found_before_print(const char *name)
{
	printf("  %s before GFS_SetDir -> %ld\n", name, (long)name_to_id(name));
}

/* A read of fewer bytes than its sectors hold, then one sector more. */
static void
fread_short(int32_t sectors, int32_t size)
{
	const GfsHn handle = GFS_Open(name_to_id("A5000.BIN"));

	fread_print(handle, 1, sectors, size);

	const uint32_t from = (uint32_t)GFS_Tell(handle) * TEST_SECTOR;

	(void)memset(_buffer, TEST_FILL, sizeof(_buffer));
	printf("  then GFS_Fread 1 sector -> %ld\n", (long)GFS_Fread(handle, 1, _buffer, TEST_SECTOR));
	buffer_print(1, from);
	GFS_Close(handle);
}

static void
folder_open(void)
{
	const GfsHn handle = GFS_Open(name_to_id("DIR1"));
	int32_t sector = -1;
	int32_t sectors = -1;
	int32_t last = -1;

	printf("GFS_Open(DIR1) %s\n", (handle != NULL) ? "opened" : "NULL");
	GFS_GetFileSize(handle, &sector, &sectors, &last);
	printf("  GFS_GetFileSize %ld %ld %ld\n", (long)sector, (long)sectors, (long)last);
	place_print(handle, "GFS_Tell", "GFS_IsEof");
	printf("  GFS_Fread 1 sector -> %ld\n", (long)GFS_Fread(handle, 1, _buffer, TEST_SECTOR));
	printf("  first bytes %u %u %u %u \n", _buffer[0], _buffer[1], _buffer[2], _buffer[3]);
	place_print(handle, "GFS_Tell", "GFS_IsEof");
	GFS_Close(handle);
}

static void
byte_to_sector(void)
{
	static const int32_t bytes[] = {
		-2, -2047, -2048, -2049, -4096, -100000, INT32_MIN, INT32_MAX, 2147481600
	};
	const GfsHn handle = GFS_Open(name_to_id("A5000.BIN"));

	for (uint32_t i = 0; i < (sizeof(bytes) / sizeof(bytes[0])); i++) {
		printf("GFS_ByteToSct %ld -> %ld\n", (long)bytes[i], (long)GFS_ByteToSct(handle, bytes[i]));
	}
	GFS_Close(handle);
}

/* DIRBIG's file i is number 20 + i of the formula and 10 + i bytes. */
static void
big_load(uint32_t i)
{
	char name[TEST_NAME];

	(void)snprintf(name, sizeof(name), "F%03lu.BIN", (unsigned long)i);
	printf("%s id -> %ld\n", name, (long)name_to_id(name));
	printf("  GFS_Load -> %ld\n", (long)load(name, 0, TEST_SECTOR));
	buffer_print(20 + i, 0);
}

static void
big_folder(void)
{
	static const uint32_t loaded[] = { 0, 40, 41, 42, 60, 89 };
	GfsDirId info;

	printf("GFS_LoadDir(DIRBIG) -> %ld\n", (long)folder_load(name_to_id("DIRBIG"), &_big, _big_names, TEST_BIG_ENTRIES));
	printf("GFS_SetDir -> %ld\n", (long)GFS_SetDir(&_big));
	(void)memset(&info, 0, sizeof(info));
	printf("GFS_GetDirInfo(0), the folder's own record -> %ld\n", (long)GFS_GetDirInfo(0, &info));
	printf("  size %ld\n", (long)info.dirrec.size);
	for (uint32_t i = 0; i < (sizeof(loaded) / sizeof(loaded[0])); i++) {
		big_load(loaded[i]);
	}
	printf("F090.BIN id -> %ld\n", (long)name_to_id("F090.BIN"));
	listing(_big_names, 85, 93, false);

	/* Without clearing it: the table is the one in use. */
	printf("GFS_LoadDir(1), the root, into the table in use, without clearing it -> %ld\n", (long)GFS_LoadDir(1, &_big));
	found_before_print("A5000.BIN");
	found_before_print("F000.BIN");
	found_before_print("F050.BIN");
	printf("  GFS_SetDir -> %ld\n", (long)GFS_SetDir(&_big));
	found_print("A5000.BIN");
	found_print("F050.BIN");
	printf("  GFS_Load A5000.BIN -> %ld\n", (long)load("A5000.BIN", 0, 5000));
	buffer_print(1, 0);
}

static void
no_folder(void)
{
	GfsDirId info;

	(void)memset(_other_names, 0, sizeof(_other_names));
	table_names(&_other, _other_names, TEST_ENTRIES);
	printf("GFS_SetDir of a table never read, ndir 24 -> %ld\n", (long)GFS_SetDir(&_other));
	found_print("A5000.BIN");
	found_print(".");
	printf("  GFS_GetDirInfo(0) -> %ld\n", (long)GFS_GetDirInfo(0, &info));
	printf("  GFS_Load(2) -> %ld\n", (long)GFS_Load(2, 0, _buffer, TEST_SECTOR));

	const GfsHn handle = GFS_Open(2);

	printf("  GFS_Open(2) -> %d\n", (handle != NULL) ? 1 : 0);
	if (handle != NULL) {
		GFS_Close(handle);
	}
	GFS_DIRTBL_NDIR(&_other) = 0;
	printf("GFS_SetDir of a table with ndir 0 -> %ld\n", (long)GFS_SetDir(&_other));
	found_print("A5000.BIN");
	printf("GFS_Init again -> %ld\n", (long)init_names(TEST_OPEN_MAX, _work, TEST_ENTRIES));
	found_print("A5000.BIN");
	printf("GFS_LoadDir(-1) into a new table -> %ld\n", (long)folder_load(-1, &_other, _other_names, TEST_ENTRIES));
	printf("  GFS_SetDir of it -> %ld\n", (long)GFS_SetDir(&_other));
	found_print("A5000.BIN");
	printf("GFS_Init again -> %ld\n", (long)init_names(TEST_OPEN_MAX, _work, TEST_ENTRIES));
}

static void
calls(void)
{
	static const char * const names[] = {
		"ABCDEFGH.BIN", "ABCDEFGH.BINX", "ABCDEFGH.BIN;1", "ABCDEFGH.BINABCDEFGH", "A5000.BIN", "A5000.BINXXXX",
		"ABCDEFGH.BI", "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", "DIRBIG", "DIRBIGXXXXXXX"
	};
	int32_t sector = -1;
	int32_t sectors = -1;
	int32_t last = -1;

	printf("GFS_Init -> %ld\n", (long)init_names(TEST_OPEN_MAX, _work, TEST_ENTRIES));
	for (uint32_t i = 0; i < (sizeof(names) / sizeof(names[0])); i++) {
		name_print(names[i]);
	}

	folder_open();

	GfsHn handle = GFS_Open(name_to_id("A5000.BIN"));

	printf("opened -> %d\n", (handle != NULL) ? 1 : 0);
	GFS_Close(handle);
	printf("closed once\n");
	GFS_Close(handle);
	printf("closed twice\n");
	printf("then opened at once, of 6 -> %ld\n", (long)open_at_once());
	printf("GFS_Load after them -> %ld\n", (long)load("A5000.BIN", 0, 5000));
	buffer_print(1, 0);

	/* The table afresh, as the record's program did: the double close leaves its count. */
	(void)init_names(TEST_OPEN_MAX, _work, TEST_ENTRIES);
	fread_short(2, 1000);
	fread_short(3, 100);
	fread_short(3, 2047);
	fread_short(2, 1);
	load_print("GFS_Load E204810 whole", 5, 0, 204810, true);
	load_print("GFS_Load E204810 from 7, 20000 bytes", 5, 7, 20000, true);
	load_print("GFS_Load A5000 from 3 (its end)", 1, 3, TEST_SECTOR, true);
	load_print("GFS_Load A5000 from 4", 1, 4, TEST_SECTOR, true);
	load_print("GFS_Load A5000 from 100", 1, 100, TEST_SECTOR, true);
	load_print("GFS_Load E204810 from 101 (its end)", 5, 101, TEST_SECTOR, false);
	load_print("GFS_Load E204810 from 102", 5, 102, TEST_SECTOR, false);

	byte_to_sector();
	big_folder();
	no_folder();

	handle = GFS_Open(name_to_id("A5000.BIN"));
	GFS_GetFileSize(handle, NULL, &sectors, NULL);
	printf("GFS_GetFileSize(h, NULL, &b, NULL): b %ld\n", (long)sectors);
	GFS_GetFileSize(handle, &sector, NULL, &last);
	printf("GFS_GetFileSize(h, &a, NULL, &c): a %ld c %ld\n", (long)sector, (long)last);

	int32_t id = -1;
	int32_t number = -1;
	int32_t size = -1;
	int32_t attribute = -1;

	GFS_GetFileInfo(handle, NULL, &number, NULL, &attribute);
	printf("GFS_GetFileInfo(h, NULL, &b, NULL, &d): b %ld d %ld\n", (long)number, (long)attribute);
	GFS_GetFileInfo(handle, &id, NULL, &size, NULL);
	printf("GFS_GetFileInfo(h, &a, NULL, &c, NULL): a %ld c %ld\n", (long)id, (long)size);
	GFS_Close(handle);
}
#endif
#else /* SGL_GFS_PROGRAM: gfs3.txt */

/* The records' own: a table of 24 names, the files GFS_Init is asked for, 1 to 25, the 4 of the other parts, and the
 * bytes the work area and the buffer hold before. */
#define TEST_ENTRIES		24
#define TEST_OPEN_LAST		25
#define TEST_OPEN_ROOM		24
#define TEST_OPEN_MAX		4
#define TEST_WORK_FILL		0xA5
#define TEST_FILL		0x5A
#define TEST_SECTOR		2048
#define TEST_WHOLE		5000
#define TEST_BYTES_SHOWN	8
/* The drive's state in the status byte, and the fields the door has to open. */
#define TEST_STATE		0x0F
#define TEST_DOOR_FIELDS	600

static GfsDirTbl _table;
static GfsDirName _names[TEST_ENTRIES];
static uint32_t _work[GFS_WORK_SIZE(TEST_OPEN_ROOM) / sizeof(uint32_t)];
static uint8_t _buffer[4 * TEST_SECTOR] __aligned(4);

static int32_t
name_to_id(const char *name)
{
	return GFS_NameToId((int8_t *)(uintptr_t)name);
}

static int32_t
init_names(int32_t open_max)
{
	GFS_DIRTBL_TYPE(&_table) = GFS_DIR_NAME;
	GFS_DIRTBL_DIRNAME(&_table) = _names;
	GFS_DIRTBL_NDIR(&_table) = TEST_ENTRIES;

	return GFS_Init(open_max, _work, &_table);
}

#if SGL_GFS_PROGRAM == 3
/* How many times a file opens until NULL, all left open. */
static int32_t
open_until_null(GfsHn *handles)
{
	const int32_t id = name_to_id("A5000.BIN");
	int32_t opened = 0;

	while ((opened < TEST_OPEN_ROOM) && ((handles[opened] = GFS_Open(id)) != NULL)) {
		opened++;
	}

	return opened;
}

static void
numbers(void)
{
	static GfsHn handles[TEST_OPEN_ROOM];

	for (int32_t n = 1; n <= TEST_OPEN_LAST; n++) {
		(void)memset(_work, TEST_WORK_FILL, sizeof(_work));

		const int32_t entries = init_names(n);

		if (entries < 0) {
			printf("GFS_Init(%ld) -> %ld\n", (long)n, (long)entries);
			continue;
		}

		const int32_t opened = open_until_null(handles);
		const int32_t id = name_to_id("A5000.BIN");
		const int32_t none_free = GFS_Load(id, 0, _buffer, TEST_SECTOR);
		const int32_t last = GFS_Fread(handles[opened - 1], 1, _buffer, TEST_SECTOR);

		GFS_Close(handles[0]);

		const int32_t one_free = GFS_Load(id, 0, _buffer, TEST_SECTOR);
		uint32_t written = sizeof(_work);

		while ((written > 0) && (((const uint8_t *)_work)[written - 1] == TEST_WORK_FILL)) {
			written--;
		}
		printf("GFS_Init(%ld) -> %ld, open at once %ld, GFS_Load with them open -> %ld, ", (long)n, (long)entries,
		    (long)opened, (long)none_free);
		printf("with one closed -> %ld, GFS_Fread of the last -> %ld, ", (long)one_free, (long)last);
		printf("work written up to byte %lu of %lu\n", (unsigned long)written, (unsigned long)GFS_WORK_SIZE(n));
	}
}

static int32_t
one_call(uint32_t which)
{
	switch (which) {
	case 1:
		return GFS_Load(name_to_id("A5000.BIN"), 0, _buffer, TEST_WHOLE);
	case 2:
		return GFS_Load(name_to_id("A5000.BIN"), -1, _buffer, TEST_SECTOR);
	case 3:
		return GFS_Load(name_to_id("A5000.BIN"), 100, _buffer, TEST_SECTOR);
	case 4:
		return GFS_Load(name_to_id("A5000.BIN"), 0, _buffer, 0);
	case 5:
		return GFS_Load(-1, 0, _buffer, TEST_SECTOR);
	case 6:
		return GFS_Load(99, 0, _buffer, TEST_SECTOR);
	case 7:
		return GFS_Load(name_to_id("DIR1"), 0, _buffer, TEST_SECTOR);
	case 8:
		return (GFS_Open(-1) != NULL) ? 1 : 0;
	case 9:
		return (GFS_Open(99) != NULL) ? 1 : 0;
	case 10:
		return GFS_Load(name_to_id("C0.BIN"), 0, _buffer, TEST_SECTOR);
	default:
		return 0;
	}
}

static void
calls(void)
{
	static const char * const names[] = {
		"nothing", "GFS_Load, 5000 bytes", "GFS_Load, ofs -1", "GFS_Load past the end", "GFS_Load, size 0",
		"GFS_Load(-1)", "GFS_Load(99)", "GFS_Load of a folder", "GFS_Open(-1)", "GFS_Open(99)",
		"GFS_Load of an empty file"
	};
	GfsHn handles[TEST_OPEN_ROOM];

	numbers();

	for (uint32_t i = 0; i < (sizeof(names) / sizeof(names[0])); i++) {
		(void)init_names(TEST_OPEN_MAX);

		const int32_t returned = one_call(i);

		printf("%s -> %ld, then open at once %ld\n", names[i], (long)returned, (long)open_until_null(handles));
	}
}
#else /* the door */
static uint32_t
drive_state(void)
{
	cd_block_status_t status;

	return (cd_block_cmd_status_get(&status) == 0) ? (status.cd_status & TEST_STATE) : 0xFFFFFFFF;
}

static void
load_print(int32_t id)
{
	(void)memset(_buffer, TEST_FILL, sizeof(_buffer));
	printf("A5000.BIN -> %ld\n  first bytes:", (long)GFS_Load(id, 0, _buffer, TEST_SECTOR));
	for (uint32_t i = 0; i < TEST_BYTES_SHOWN; i++) {
		printf("%02X", _buffer[i]);
	}
	printf("\n");
}

static void
calls(void)
{
	printf("before drive status=%08lX\n", (unsigned long)drive_state());
	printf("GFS_Init(4) -> %ld\n", (long)init_names(TEST_OPEN_MAX));

	const int32_t id = name_to_id("A5000.BIN");

	load_print(id);

	const GfsHn handle = GFS_Open(id);

	printf("GFS_Fread before -> %ld\n", (long)GFS_Fread(handle, 1, _buffer, TEST_SECTOR));

	(void)cd_block_cmd_tray_open(0);
	for (uint32_t i = 0; (i < TEST_DOOR_FIELDS) && (drive_state() != CD_STATUS_OPEN); i++) {
		slSynch();
	}
	printf("tray open drive status=%08lX\n", (unsigned long)drive_state());

#if SGL_GFS_PROGRAM == 4
	load_print(id);
	printf("again\n");
	load_print(id);
#elif SGL_GFS_PROGRAM == 5
	printf("GFS_Fread -> %ld\n", (long)GFS_Fread(handle, 1, _buffer, TEST_SECTOR));
	printf("GFS_Tell -> %ld\n", (long)GFS_Tell(handle));
	printf("GFS_Open %s\n", (GFS_Open(id) == NULL) ? "NULL" : "a handle");
#else
	printf("GFS_Init -> %ld\n", (long)init_names(TEST_OPEN_MAX));
	printf("GFS_NameToId -> %ld\n", (long)name_to_id("A5000.BIN"));
#endif
	printf("after drive status=%08lX\n", (unsigned long)drive_state());
}
#endif
#endif

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	printf("start\n");
	calls();
	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
