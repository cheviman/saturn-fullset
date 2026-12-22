/**
 *    Name:         main.c
 *    Description:  GFS_Init, GFS_NameToId, GFS_Load, GFS_Open, GFS_Close and GFS_GetFileSize on libsgl (#932): two
 *                  programs (SGL_GFS_PROGRAM), which make the calls of spec/sgl/records/gfs.txt and of gfs2.txt and
 *                  print what they gave in those records' words. sdk/tests/sgl_gfs.py compares the lines
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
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

/* The records' own: 4 files for GFS_Init, a table of 24 names, and the byte the buffer holds before a read. */
#define TEST_OPEN_MAX		4
#define TEST_ENTRIES		24
#define TEST_FILL		0x5A
#define TEST_SECTOR		2048
/* E204810.BIN and what is left of its last sector. */
#define TEST_BUFFER_BYTES	(101 * TEST_SECTOR)
#define TEST_FILES		6

static GfsDirTbl _table;
static GfsDirName _names[TEST_ENTRIES];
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
	/* Past what was written the fill may equal the file by chance: the records count what the read gave. */
	while ((right < written) && (_buffer[right] == file_byte(from + right, n))) {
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
	GFS_Close(handle);
}

static void
calls(void)
{
	static const char * const names[] = {
		"A5000.BIN", "B4096.BIN", "C0.BIN", "D1.BIN", "E204810.BIN", "F2049.BIN", "DIR1", "DIR2",
		"NOFILE.BIN", "a5000.bin", "A5000.BIN;1", ".", "..", "", "SUB1.BIN"
	};
	static GfsDirId ids[TEST_ENTRIES];

	printf("GFS_Init(4, work, names) -> %ld\n", (long)init_names(TEST_OPEN_MAX, _work, TEST_ENTRIES));
	printf("tbl.ndir after -> %ld\n", (long)GFS_DIRTBL_NDIR(&_table));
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

	/* A table of numbers holds no names: by number the file is read, by name nothing is found. */
	GFS_DIRTBL_TYPE(&_table) = GFS_DIR_ID;
	_table.dir.dir_i = ids;
	GFS_DIRTBL_NDIR(&_table) = TEST_ENTRIES;
	(void)GFS_Init(TEST_OPEN_MAX, _work, &_table);
	printf("GFS_NameToId(A5000.BIN) -> %ld\n", (long)name_to_id("A5000.BIN"));
	(void)memset(_buffer, TEST_FILL, sizeof(_buffer));
	printf("GFS_Load(3) -> %ld\n", (long)GFS_Load(3, 0, _buffer, 4 * TEST_SECTOR));
	buffer_print(1, 0);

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
	load_print("GFS_Load E204810 whole", 5, 0, 204810, true);
	load_print("GFS_Load E204810 from 7, 20000 bytes", 5, 7, 20000, true);
	load_print("GFS_Load A5000 from 3 (its end)", 1, 3, TEST_SECTOR, true);
	load_print("GFS_Load A5000 from 4", 1, 4, TEST_SECTOR, true);
	load_print("GFS_Load A5000 from 100", 1, 100, TEST_SECTOR, true);
	load_print("GFS_Load E204810 from 101 (its end)", 5, 101, TEST_SECTOR, false);
	load_print("GFS_Load E204810 from 102", 5, 102, TEST_SECTOR, false);

	handle = GFS_Open(name_to_id("A5000.BIN"));
	GFS_GetFileSize(handle, NULL, &sectors, NULL);
	printf("GFS_GetFileSize(h, NULL, &b, NULL): b %ld\n", (long)sectors);
	GFS_GetFileSize(handle, &sector, NULL, &last);
	printf("GFS_GetFileSize(h, &a, NULL, &c): a %ld c %ld\n", (long)sector, (long)last);
	GFS_Close(handle);
}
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
