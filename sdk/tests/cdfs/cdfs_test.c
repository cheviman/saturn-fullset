/**
 *    Name:         cdfs_test.c
 *    Description:  Host-side test for Janus's CD file system: checks that cdfs_filelist_root_read stops
 *                  with an assert when the primary volume descriptor's identifier is not "CD001" (#187),
 *                  and that it returns with no assert when the identifier is intact; that the walk lists
 *                  the longest full ISO 9660 names and a whole 8.3 name whole, each with its own sector
 *                  and size, and a record that ends on its sector's last byte (#248).
 *    Version:      0.2.0
 *    Created:      26-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <cd-block.h>
#include <cdfs.h>

// Defined here so cdfs.c (linked from the measured copy) finds it through its extern declaration in
// cdfs.h. The test never calls it; if it is called, the test's own sector_read is in use.
void cdfs_sector_read(sector_t sector, sector_buffer_t *sector_buffer) {
	(void)sector;
	(void)sector_buffer;
	fprintf(stderr, "FAIL: cdfs_sector_read called (sector %u)\n", (unsigned)sector);
	exit(1);
}

// The disc the test hands cdfs: sector 16 is the primary volume descriptor, and one directory sector
// after it. The identifier is the only field the test changes between cases.
static sector_buffer_t g_sector_pvd;
static sector_buffer_t g_sector_dir;
static sector_t g_sectors_read[8];
static int g_sectors_read_count = 0;

// cdfs's own work buffers: cdfs.c reads each sector into these, not into the test's disc sectors.
static sector_buffer_t g_cdfs_buffers[2];

static void test_sector_read(sector_t sector, sector_buffer_t *out) {
	if (g_sectors_read_count >= 8) {
		fprintf(stderr, "FAIL: test_sector_read: more than 8 reads in one case (walk does not end)\n");
		exit(1);
	}
	g_sectors_read[g_sectors_read_count] = sector;
	g_sectors_read_count++;
	if (sector == 16) {
		memcpy(out, &g_sector_pvd, CDFS_SECTOR_SIZE);
	} else if (sector == 17) {
		memcpy(out, &g_sector_dir, CDFS_SECTOR_SIZE);
	} else {
		memset(out, 0, CDFS_SECTOR_SIZE);
	}
}

// Builds the PVD sector: type 1, identifier at bytes 1-5, version 1 at byte 6, logical block size 2048
// both-endian at bytes 128-131, root directory record at bytes 156-189 pointing to LBA 17, data length
// 2048. The root directory is at LBA 17: _dirent_root_walk passes isonum_733 of the root record's
// extent as is to _dirent_walk, which reads it directly as an LBA.
static void build_pvd(const char *id) {
	memset(&g_sector_pvd, 0, CDFS_SECTOR_SIZE);
	uint8_t *p = g_sector_pvd.buffer8;
	p[0] = 1; // type: primary volume descriptor
	memcpy(&p[1], id, 5);
	p[6] = 1; // version
	// logical_block_size at offset 128: 2048 as a both-endian 16-bit number (ECMA-119 7.3.3, cdfs.c's
	// isonum_723): little-endian, then big-endian
	p[128] = 0x00;
	p[129] = 0x08;
	p[130] = 0x08;
	p[131] = 0x00;
	// root_directory_record at offset 156:
	//   length (1 byte) at 156
	//   ext_attr_length (1 byte) at 157
	//   extent (8 bytes, both-endian 32-bit) at 158-165: LBA 17
	//   data_length (8 bytes, both-endian 32-bit) at 166-173: 2048
	//   date (7 bytes) at 174-180
	//   file_flags (1 byte) at 181
	//   file_unit_size (1 byte) at 182
	//   interleave (1 byte) at 183
	//   volume_sequence_number (4 bytes) at 184-187
	//   file_id_len (1 byte) at 188
	//   name (1 byte) at 189
	p[156] = 34; // length: 34 bytes (minimum directory record)
	p[157] = 0;  // ext_attr_length
	// extent: LBA 17, both-endian 32-bit
	p[158] = 0x11; // little-endian low byte
	p[159] = 0x00;
	p[160] = 0x00;
	p[161] = 0x00;
	p[162] = 0x00; // big-endian low byte
	p[163] = 0x00;
	p[164] = 0x00;
	p[165] = 0x11;
	// data_length: 2048, both-endian 32-bit
	p[166] = 0x00; // little-endian low byte
	p[167] = 0x08;
	p[168] = 0x00;
	p[169] = 0x00;
	p[170] = 0x00; // big-endian low byte
	p[171] = 0x00;
	p[172] = 0x08;
	p[173] = 0x00;
	// file_flags: 0x02 (DIRENT_FILE_FLAGS_DIRECTORY)
	p[181] = 0x02;
	// file_id_len: 1
	p[188] = 1;
	// identifier: 0x00 (current directory, ECMA-119 6.8.2.2)
	p[189] = 0x00;
}

// Builds the directory sector at LBA 17: the '.' record (identifier 0x00, extent LBA 17, data length
// 2048, directory), then the '..' record (identifier 0x01, extent LBA 17, data length 2048,
// directory), then a zero byte that ends the walk. _dirent_walk reads the directory's size from the
// data length of the record whose name[0] is 0x00.
static void build_dir(void) {
	memset(&g_sector_dir, 0, CDFS_SECTOR_SIZE);
	uint8_t *p = g_sector_dir.buffer8;

	// '.' record at offset 0
	p[0] = 34;   // length
	p[1] = 0;    // ext_attr_length
	// extent: LBA 17, both-endian 32-bit
	p[2] = 0x11; p[3] = 0x00; p[4] = 0x00; p[5] = 0x00;
	p[6] = 0x00; p[7] = 0x00; p[8] = 0x00; p[9] = 0x11;
	// data_length: 2048, both-endian 32-bit
	p[10] = 0x00; p[11] = 0x08; p[12] = 0x00; p[13] = 0x00;
	p[14] = 0x00; p[15] = 0x00; p[16] = 0x08; p[17] = 0x00;
	// file_flags: 0x02 (DIRENT_FILE_FLAGS_DIRECTORY)
	p[25] = 0x02;
	// file_id_len: 1
	p[32] = 1;
	// identifier: 0x00 (current directory)
	p[33] = 0x00;

	// '..' record at offset 34
	p[34] = 34;  // length
	p[35] = 0;   // ext_attr_length
	// extent: LBA 17, both-endian 32-bit
	p[36] = 0x11; p[37] = 0x00; p[38] = 0x00; p[39] = 0x00;
	p[40] = 0x00; p[41] = 0x00; p[42] = 0x00; p[43] = 0x11;
	// data_length: 2048, both-endian 32-bit
	p[44] = 0x00; p[45] = 0x08; p[46] = 0x00; p[47] = 0x00;
	p[48] = 0x00; p[49] = 0x00; p[50] = 0x08; p[51] = 0x00;
	// file_flags: 0x02 (DIRENT_FILE_FLAGS_DIRECTORY)
	p[59] = 0x02;
	// file_id_len: 1
	p[66] = 1;
	// identifier: 0x01 (parent directory)
	p[67] = 0x01;

	// After the '..' record at offset 68, the next byte is 0 (zero length), which ends the walk.
}

static int g_checks = 0;
static int g_failures = 0;

static jmp_buf g_assert_jump;
static volatile bool g_assert_armed = false;
static const char *volatile g_assert_text = NULL;

void cdfs_test_assert_failed(const char *file, int line, const char *expression) {
	if (g_assert_armed) {
		g_assert_text = expression;
		longjmp(g_assert_jump, 1);
	}
	fprintf(stderr, "%s:%d: assert failed: %s\n", file, line, expression);
	abort();
}

static bool asserts(void (*fn)(void), const char *text) {
	g_assert_text = NULL;
	g_assert_armed = true;
	if (setjmp(g_assert_jump) == 0) {
		fn();
		g_assert_armed = false;
		return false;
	}
	g_assert_armed = false;
	return (g_assert_text != NULL) && (strstr(g_assert_text, text) != NULL);
}

static void check(const char *case_name, const char *what, bool passed) {
	g_checks++;
	if (passed) {
		printf("PASS %s: %s\n", case_name, what);
	} else {
		printf("FAIL %s: %s\n", case_name, what);
		g_failures++;
	}
}

static cdfs_filelist_t g_filelist;
#define TEST_ENTRIES_MAX 64
static cdfs_filelist_entry_t g_entries[TEST_ENTRIES_MAX];

static void run_root_read(void) {
	cdfs_filelist_init(&g_filelist, g_entries, TEST_ENTRIES_MAX);
	cdfs_filelist_root_read(&g_filelist);
}

// A both-endian 32-bit number (ECMA-119 7.3.3): little-endian, then big-endian.
static void put_733(uint8_t *p, uint32_t v) {
	for (int i = 0; i < 4; i++) {
		p[i] = (uint8_t)(v >> (8 * i));
		p[7 - i] = (uint8_t)(v >> (8 * i));
	}
}

// A directory record at p (ECMA-119 9.1): its length is 33 bytes, the identifier, and a zero byte when the
// identifier's length is even. Returns that length.
static int put_record(uint8_t *p, const char *id, uint32_t extent, uint32_t size, uint8_t flags) {
	int id_len = (int)strlen(id);
	int len = 33 + id_len + ((id_len % 2 == 0) ? 1 : 0);
	memset(p, 0, (size_t)len);
	p[0] = (uint8_t)len;
	put_733(&p[2], extent);
	put_733(&p[10], size);
	p[25] = flags;
	p[32] = (uint8_t)id_len;
	memcpy(&p[33], id, (size_t)id_len);
	return len;
}

// The entry the walk gave for name, or NULL.
static const cdfs_filelist_entry_t *entry_named(const char *name) {
	for (uint32_t i = 0; i < g_filelist.entries_count; i++) {
		if (strcmp(g_entries[i].name, name) == 0) {
			return &g_entries[i];
		}
	}
	return NULL;
}

// One entry as the walk must give it: its name, its type, its first sector (as a FAD, LBA + 150) and its size.
static void check_entry(const char *case_name, const char *name, cdfs_entry_type_t type, uint32_t lba, uint32_t size) {
	char what[160];
	const cdfs_filelist_entry_t *e = entry_named(name);
	snprintf(what, sizeof what, "%s is listed, type %d, LBA %u, %u bytes", name, (int)type, (unsigned)lba, (unsigned)size);
	bool ok = (e != NULL) && (e->type == type) && (e->starting_fad == LBA2FAD(lba)) && (e->size == size);
	check(case_name, what, ok);
	if (!ok && e != NULL) {
		printf("     got type %d, FAD %u (LBA %u), %u bytes\n", (int)e->type, (unsigned)e->starting_fad,
			(unsigned)FAD2LBA(e->starting_fad), (unsigned)e->size);
	}
}

// The longest names full ISO 9660 names give (#248): a file's 31 characters with the '.' and without ";1"
// (ECMA-119 7.5.1: name and extension 30 at most), a folder's 31 (7.6.3); and a whole 8.3 name, 12 characters,
// which before #248 filled name[] with no room for its terminator.
static const char *const g_long_file = "OVERWORLD_TILESET_GRASS.ASEPRIT";
static const char *const g_long_folder = "A_DIRECTORY_NAME_OF_THIRTY_ONE_";

static void build_dir_long_names(void) {
	build_dir();
	uint8_t *p = g_sector_dir.buffer8;
	int off = 68;
	char id[40];
	snprintf(id, sizeof id, "%s;1", g_long_file);
	off += put_record(&p[off], id, 0x123456, 70001, 0x00);
	off += put_record(&p[off], g_long_folder, 0x000234, 2048, 0x02);
	off += put_record(&p[off], "COVEROFF.TGA;1", 0x0000FF, 12, 0x00);
	off += put_record(&p[off], "GROUND.BIN;1", 0x000040, 4096, 0x00);
	p[off] = 0;
}

// A directory sector whose last record ends on the sector's last byte, as satdisc lays one out when a record
// fits exactly (its dir_bytes: a record goes to the next sector only when it would cross this one's end).
static int g_fill_count;

static void build_dir_exact_fill(void) {
	build_dir();
	uint8_t *p = g_sector_dir.buffer8;
	int off = 68;
	char id[40];
	g_fill_count = 0;
	// Records of 48 bytes (an identifier of 14 bytes and its padding byte, "F0000000.BIN;1") until fewer than 48 are left, then
	// one that takes what is left exactly.
	while ((int)CDFS_SECTOR_SIZE - off >= 48 + 34) {
		snprintf(id, sizeof id, "F%07d.BIN;1", g_fill_count);
		off += put_record(&p[off], id, 0x100 + (uint32_t)g_fill_count, 1, 0x00);
		g_fill_count++;
	}
	int left = (int)CDFS_SECTOR_SIZE - off;
	// An identifier of left - 33 bytes, odd so no padding byte: the record is left bytes long.
	int id_len = left - 33;
	if (id_len % 2 == 0) {
		fprintf(stderr, "FAIL: build_dir_exact_fill: %d bytes left, an odd identifier can't fill them\n", left);
		exit(1);
	}
	memset(id, 'L', sizeof id);
	memcpy(&id[id_len - 6], ".BIN;1", 7);
	off += put_record(&p[off], id, 0x999, 2, 0x00);
	if (off != (int)CDFS_SECTOR_SIZE) {
		fprintf(stderr, "FAIL: build_dir_exact_fill: the records end at %d, not %d\n", off, CDFS_SECTOR_SIZE);
		exit(1);
	}
}

int main(void) {
	cdfs_config_t config;
	config.sector_read = test_sector_read;
	config.sectors = g_cdfs_buffers;
	config.sector_count = 2;
	cdfs_config_set(&config);

	// Case 1: intact identifier. cdfs_filelist_root_read returns with no assert, and the root's sector
	// was read (the walk ran).
	build_pvd("CD001");
	build_dir();
	g_sectors_read_count = 0;
	bool intact_no_assert = !asserts(run_root_read, "");
	check("intact_identifier", "cdfs_filelist_root_read returns with no assert", intact_no_assert);
	if (!intact_no_assert) {
		printf("     the assert: %s\n", (g_assert_text != NULL) ? g_assert_text : "(none)");
	}
	bool intact_walked = (g_sectors_read_count >= 2) && (g_sectors_read[0] == 16) && (g_sectors_read[1] == 17);
	check("intact_identifier", "the root's sector was read (the walk ran)", intact_walked);

	// Case 3: the longest names full ISO 9660 names give (#248), and a whole 8.3 name: each listed whole, with
	// the sector and size of its own record.
	build_pvd("CD001");
	build_dir_long_names();
	g_sectors_read_count = 0;
	bool long_no_assert = !asserts(run_root_read, "");
	check("long_names", "cdfs_filelist_root_read returns with no assert", long_no_assert);
	check("long_names", "4 entries", g_filelist.entries_count == 4);
	check_entry("long_names", g_long_file, CDFS_ENTRY_TYPE_FILE, 0x123456, 70001);
	check_entry("long_names", g_long_folder, CDFS_ENTRY_TYPE_DIRECTORY, 0x000234, 2048);
	check_entry("long_names", "COVEROFF.TGA", CDFS_ENTRY_TYPE_FILE, 0x0000FF, 12);
	check_entry("long_names", "GROUND.BIN", CDFS_ENTRY_TYPE_FILE, 0x000040, 4096);

	// Case 4: a record that ends on the sector's last byte is listed.
	build_pvd("CD001");
	build_dir_exact_fill();
	g_sectors_read_count = 0;
	bool fill_no_assert = !asserts(run_root_read, "");
	check("exact_fill", "cdfs_filelist_root_read returns with no assert", fill_no_assert);
	char fill_what[64];
	snprintf(fill_what, sizeof fill_what, "%d entries", g_fill_count + 1);
	check("exact_fill", fill_what, g_filelist.entries_count == (uint32_t)g_fill_count + 1);
	if (g_filelist.entries_count != (uint32_t)g_fill_count + 1) {
		printf("     got %u\n", (unsigned)g_filelist.entries_count);
	}
	check_entry("exact_fill", "F0000000.BIN", CDFS_ENTRY_TYPE_FILE, 0x100, 1);
	const cdfs_filelist_entry_t *fill_last =
		(g_filelist.entries_count > 0) ? &g_entries[g_filelist.entries_count - 1] : NULL;
	check("exact_fill", "the record that ends on the sector's last byte is the last entry (LBA 0x999, 2 bytes)",
		(fill_last != NULL) && (fill_last->starting_fad == LBA2FAD(0x999)) && (fill_last->size == 2));

	// Case 2: altered identifier. The same call stops on an assert whose expression names pvd.id.
	// Runs last: after an assert's longjmp cdfs's state is left mid-walk.
	build_pvd("CD002");
	build_dir();
	g_sectors_read_count = 0;
	bool altered_asserted = asserts(run_root_read, "pvd.id");
	check("altered_identifier", "cdfs_filelist_root_read stops on an assert naming pvd.id", altered_asserted);

	if (g_failures == 0) {
		printf("all %d checks ok\n", g_checks);
	} else {
		printf("%d of %d checks failed\n", g_failures, g_checks);
	}
	return g_failures ? 1 : 0;
}
