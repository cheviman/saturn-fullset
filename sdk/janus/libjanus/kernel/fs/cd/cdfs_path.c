/**
 *    Name:         cdfs_path.c
 *    Description:  A file or folder of the disc by its path (#195): through the Joliet tree when the disc has
 *                  one (the names as they were in the build's folder), else through the ISO 9660 primary tree.
 *                  What a look-up read of the disc's folders serves the next ones while the disc is the same.
 *    Version:      0.3.0
 *    Created:      26-11-2026
 *    Modified:     28-12-2026 (0.3.0: a folder's files in an index in the program's memory, #1115);
 *                  21-12-2026 (0.2.0: the root, the last folder and the last sector read are kept, #942)
 *    Author:       Sebastian Toyos
 */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cd-block.h>

#include "cdfs.h"

#include <cd-block-internal.h>

/* ECMA-119 6.2.1: the volume descriptor set starts at sector 16 */
#define ISO_VD_FIRST_LBA 16
/* How far the set is read: 16 descriptors, ours (ECMA-119 doesn't bound the set; satdisc writes 3 at most) */
#define ISO_VD_LAST_LBA 31
/* ECMA-119 8.4: the primary volume descriptor type */
#define ISO_VD_TYPE_PRIMARY 1
/* ECMA-119 8.4: the supplementary volume descriptor type */
#define ISO_VD_TYPE_SUPPLEMENTARY 2
/* ECMA-119 8.4: the termination volume descriptor type */
#define ISO_VD_TYPE_TERMINATOR 255
/* ECMA-119 8.4: the volume descriptor identifier "CD001" */
#define ISO_VD_ID "CD001"
/* ECMA-119 8.4: the offset of the volume descriptor identifier */
#define ISO_VD_ID_OFFSET 1
/* ECMA-119 8.4: the length of the volume descriptor identifier */
#define ISO_VD_ID_LENGTH 5
/* ECMA-119 8.4.18: the offset of the root directory record in the volume descriptor */
#define ISO_VD_ROOT_RECORD_OFFSET 156
/* ECMA-119 9.1.3: the offset of the extent location in a directory record */
#define ISO_DIR_RECORD_EXTENT_OFFSET 2
/* ECMA-119 9.1.4: the offset of the data length in a directory record */
#define ISO_DIR_RECORD_DATA_LENGTH_OFFSET 10
/* ECMA-119 9.1.6: the offset of the flags in a directory record */
#define ISO_DIR_RECORD_FLAGS_OFFSET 25
/* ECMA-119 9.1.10: the offset of the file identifier length in a directory record */
#define ISO_DIR_RECORD_ID_LENGTH_OFFSET 32
/* ECMA-119 9.1.11: the offset of the file identifier in a directory record */
#define ISO_DIR_RECORD_ID_OFFSET 33
/* ECMA-119 9.1.6: the flag indicating a directory */
#define ISO_DIR_RECORD_FLAG_DIRECTORY 0x02
/* ECMA-119 8.5.6 and Joliet: the escape sequence for the Joliet tree */
#define JOLIET_ESCAPE_SEQ_AT "%/@"
#define JOLIET_ESCAPE_SEQ_C "%/C"
#define JOLIET_ESCAPE_SEQ_E "%/E"
/* ECMA-119 8.5.6: the offset of the escape sequence in the volume descriptor */
#define ISO_VD_ESCAPE_SEQ_OFFSET 88
/* ECMA-119 8.5.6: the length of the escape sequence */
#define ISO_VD_ESCAPE_SEQ_LENGTH 3
/* ECMA-119 9.1: the maximum length of a file identifier */
#define ISO_DIR_RECORD_ID_MAX_LENGTH 255

/* Aligned: the CD block's transfer writes it 16 bits at a time (cd_block_transfer_data), and sector_buffer_t is
   packed, so a plain one can land on an odd address (an address error, #195's first run). */
static _Alignas(4) sector_buffer_t _sector;

/* The longest path of a folder that is kept: ours, for the folders games have */
#define KEPT_FOLDER_LENGTH 31

/* What the look-ups found, good while the disc's mark is the one it was found with (__cd_block_disc_mark_get(), #942):
   the tree's root, the last folder a path went into, and which sector _sector holds. Each look-up used to read the
   volume descriptors, three sectors on satdisc's discs, and every folder of its path again, away from the files. */
static struct {
	uint32_t mark;                   /* 0: nothing is kept */
	uint32_t root_extent;
	uint32_t root_data_length;
	uint32_t sector_lba;             /* 0: _sector holds none (0 is the disc's first sector, no folder's) */
	uint32_t folder_extent;
	uint32_t folder_data_length;
	uint8_t folder_length;           /* 0: no folder is kept */
	char folder[KEPT_FOLDER_LENGTH]; /* Its path, as it was given */
	bool joliet;
} _kept;

/* FNV-1a's, 32 bits */
#define NAME_HASH_START 0x811C9DC5UL
#define NAME_HASH_PRIME 0x01000193UL
/* An entry of the index two names have: the look-up reads the disc (0 is no FAD of a file, the first is 150) */
#define INDEX_SHARED 0

/* cdfs_index_make()'s, in the program's memory; none while the mark is 0 or isn't the disc's */
static struct {
	const cdfs_index_entry_t *entries;
	uint32_t count;
	uint32_t mark;
	uint8_t folder_length;
	char folder[KEPT_FOLDER_LENGTH];
} _index;

/* Whether this look-up has read a sector */
static bool _sector_read;

/* A sector into _sector, unless it is there */
static int
_read_sector(uint32_t lba)
{
	int ret;

	if ((_kept.mark != 0) && (_kept.sector_lba == lba)) {
		return 0;
	}

	_sector_read = true;
	_kept.sector_lba = 0;
	ret = cd_block_sector_read(LBA2FAD(lba), _sector.buffer8);
	if (ret != 0) {
		return -EIO;
	}
	_kept.sector_lba = lba;
	return 0;
}

static uint32_t
_read_le32(const uint8_t *p)
{
	return (uint32_t)p[0] |
	       ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static bool
_is_joliet_vd(const uint8_t *vd)
{
	/* Check bytes 88-90 for Joliet escape sequences */
	if (memcmp(&vd[ISO_VD_ESCAPE_SEQ_OFFSET], JOLIET_ESCAPE_SEQ_AT, ISO_VD_ESCAPE_SEQ_LENGTH) == 0) {
		return true;
	}
	if (memcmp(&vd[ISO_VD_ESCAPE_SEQ_OFFSET], JOLIET_ESCAPE_SEQ_C, ISO_VD_ESCAPE_SEQ_LENGTH) == 0) {
		return true;
	}
	if (memcmp(&vd[ISO_VD_ESCAPE_SEQ_OFFSET], JOLIET_ESCAPE_SEQ_E, ISO_VD_ESCAPE_SEQ_LENGTH) == 0) {
		return true;
	}
	return false;
}

/*
 * Decodes the next UTF-8 code point from s, which has at most len bytes left.
 * Returns the number of bytes consumed on success, 0 on failure.
 * Code points above 0xFFFF are rejected (Joliet uses UCS-2).
 */
static size_t
_utf8_next(const char *s, size_t len, uint32_t *codepoint)
{
	uint8_t first = (uint8_t)s[0];
	uint32_t cp;

	if (len == 0) {
		return 0;
	}

	if (first < 0x80) {
		cp = first;
		*codepoint = cp;
		return 1;
	}

	if ((first & 0xE0) == 0xC0) {
		if (len < 2) {
			return 0;
		}
		uint8_t b1 = (uint8_t)s[1];
		if ((b1 & 0xC0) != 0x80) {
			return 0;
		}
		cp = ((uint32_t)(first & 0x1F) << 6) | (uint32_t)(b1 & 0x3F);
		if (cp > 0xFFFF) {
			return 0;
		}
		*codepoint = cp;
		return 2;
	}

	if ((first & 0xF0) == 0xE0) {
		if (len < 3) {
			return 0;
		}
		uint8_t b1 = (uint8_t)s[1];
		uint8_t b2 = (uint8_t)s[2];
		if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) {
			return 0;
		}
		cp = ((uint32_t)(first & 0x0F) << 12) |
		     ((uint32_t)(b1 & 0x3F) << 6) |
		     (uint32_t)(b2 & 0x3F);
		if (cp > 0xFFFF) {
			return 0;
		}
		*codepoint = cp;
		return 3;
	}

	return 0;
}

static bool
_record_matches(const uint8_t *record, const char *component, size_t component_len, bool joliet)
{
	uint8_t id_len;
	const uint8_t *id;

	id_len = record[ISO_DIR_RECORD_ID_LENGTH_OFFSET];
	if (id_len == 0) {
		return false;
	}

	id = &record[ISO_DIR_RECORD_ID_OFFSET];

	/* Skip "." and ".." */
	if (id_len == 1 && (id[0] == 0x00 || id[0] == 0x01)) {
		return false;
	}

	if (joliet) {
		/* Joliet: UCS-2 big-endian, drop from first ';' */
		size_t id_chars = id_len / 2;
		size_t i;

		/* Find the semicolon in UCS-2 (0x00 0x3B) */
		for (i = 0; i < id_chars; i++) {
			if (id[i * 2] == 0x00 && id[i * 2 + 1] == 0x3B) {
				id_chars = i;
				break;
			}
		}

		/* Compare character by character */
		size_t comp_pos = 0;
		for (i = 0; i < id_chars; i++) {
			uint32_t cp;
			size_t consumed = _utf8_next(&component[comp_pos], component_len - comp_pos, &cp);
			if (consumed == 0) {
				return false;
			}
			uint16_t ucs2 = (uint16_t)((id[i * 2] << 8) | id[i * 2 + 1]);
			if (cp != ucs2) {
				return false;
			}
			comp_pos += consumed;
		}
		return comp_pos == component_len;
	} else {
		/* Primary: ASCII, drop from first ';', then trailing '.' */
		size_t match_len = 0;
		size_t i;

		/* Find the semicolon */
		for (i = 0; i < id_len; i++) {
			if (id[i] == ';') {
				break;
			}
		}
		/* If no semicolon, use full length */
		if (i >= id_len) {
			i = id_len;
		}
		match_len = i;

		/* Drop trailing '.' */
		if (match_len > 0 && id[match_len - 1] == '.') {
			match_len--;
		}

		/* Compare byte for byte */
		if (component_len != match_len) {
			return false;
		}
		for (i = 0; i < component_len; i++) {
			if ((uint8_t)component[i] != id[i]) {
				return false;
			}
		}
		return true;
	}
}

static uint32_t
_hash_byte(uint32_t hash, uint32_t byte)
{
	return (hash ^ byte) * NAME_HASH_PRIME;
}

static uint32_t
_hash_name(const char *name, size_t length)
{
	uint32_t hash = NAME_HASH_START;

	for (size_t i = 0; i < length; i++) {
		hash = _hash_byte(hash, (uint8_t)name[i]);
	}
	return hash;
}

/* The hash of the name a path would find a record by: _record_matches()'s rules, a Joliet name in UTF-8 */
static uint32_t
_hash_record(const uint8_t *record, bool joliet)
{
	const uint8_t * const id = &record[ISO_DIR_RECORD_ID_OFFSET];
	const uint32_t id_length = record[ISO_DIR_RECORD_ID_LENGTH_OFFSET];
	uint32_t hash = NAME_HASH_START;

	if (joliet) {
		for (uint32_t i = 0; (i + 1) < id_length; i += 2) {
			const uint32_t c = ((uint32_t)id[i] << 8) | id[i + 1];

			if (c == ';') {
				break;
			}
			if (c < 0x80) {
				hash = _hash_byte(hash, c);
			} else if (c < 0x800) {
				hash = _hash_byte(hash, 0xC0 | (c >> 6));
				hash = _hash_byte(hash, 0x80 | (c & 0x3F));
			} else {
				hash = _hash_byte(hash, 0xE0 | (c >> 12));
				hash = _hash_byte(hash, 0x80 | ((c >> 6) & 0x3F));
				hash = _hash_byte(hash, 0x80 | (c & 0x3F));
			}
		}
		return hash;
	}

	uint32_t length = 0;

	while ((length < id_length) && (id[length] != ';')) {
		length++;
	}
	if ((length > 0) && (id[length - 1] == '.')) {
		length--;
	}
	return _hash_name((const char *)id, length);
}

/* A path without the "/" and "./" it begins with */
static const char *
_path_start(const char *path)
{
	while ((path[0] == '/') || ((path[0] == '.') && (path[1] == '/'))) {
		path++;
	}
	return path;
}

/* A file of the index's folder, without the disc. False, the disc says: it's another folder's, a folder, two names have
   the same hash, or it isn't there */
static bool
_index_find(const char *path, cdfs_path_entry_t *entry)
{
	if ((_index.mark == 0) || (__cd_block_disc_mark_any_get() != _index.mark)) {
		return false;
	}

	const char *name = _path_start(path);

	if (_index.folder_length != 0) {
		if ((strncmp(name, _index.folder, _index.folder_length) != 0) || (name[_index.folder_length] != '/')) {
			return false;
		}
		name = _path_start(&name[_index.folder_length]);
	}
	if (strchr(name, '/') != NULL) {
		return false;
	}

	const uint32_t hash = _hash_name(name, strlen(name));

	for (uint32_t i = 0; i < _index.count; i++) {
		const cdfs_index_entry_t * const e = &_index.entries[i];

		if (e->name == hash) {
			if (e->starting_fad == INDEX_SHARED) {
				return false;
			}
			entry->type = CDFS_ENTRY_TYPE_FILE;
			entry->starting_fad = e->starting_fad;
			entry->size = e->size;
			return true;
		}
	}
	return false;
}

/* The root of the disc's tree, from its volume descriptors, into _kept */
static int
_root_find(void)
{
	bool found_primary = false;
	int ret;
	uint32_t lba;

	_kept.joliet = false;

	for (lba = ISO_VD_FIRST_LBA; lba <= ISO_VD_LAST_LBA; lba++) {
		ret = _read_sector(lba);
		if (ret != 0) {
			return ret;
		}

		uint8_t type = _sector.buffer8[0];

		/* Check for "CD001" */
		if (memcmp(&_sector.buffer8[ISO_VD_ID_OFFSET], ISO_VD_ID, ISO_VD_ID_LENGTH) != 0) {
			break;
		}

		/* Type 255 ends the set */
		if (type == ISO_VD_TYPE_TERMINATOR) {
			break;
		}

		/* LBA 16 must be type 1 */
		if (lba == ISO_VD_FIRST_LBA && type != ISO_VD_TYPE_PRIMARY) {
			return -EIO;
		}

		if (type == ISO_VD_TYPE_PRIMARY) {
			found_primary = true;
			_kept.root_extent = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_EXTENT_OFFSET]);
			_kept.root_data_length = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_DATA_LENGTH_OFFSET]);
		} else if (type == ISO_VD_TYPE_SUPPLEMENTARY) {
			if (_is_joliet_vd(_sector.buffer8)) {
				_kept.joliet = true;
				_kept.root_extent = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_EXTENT_OFFSET]);
				_kept.root_data_length = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_DATA_LENGTH_OFFSET]);
			}
		}
	}

	if (!found_primary) {
		return -EIO;
	}

	return 0;
}

static int
_path_find(const char *path, cdfs_path_entry_t *entry)
{
	int ret;

	/* Step 1: the root, kept or from the volume descriptors */
	const uint32_t mark = __cd_block_disc_mark_get();

	if ((mark == 0) || (_kept.mark != mark)) {
		_kept.mark = 0;
		_kept.folder_length = 0;
		ret = _root_find();
		if (ret != 0) {
			return ret;
		}
		_kept.mark = mark;
	}

	/* Step 2 and 3: Walk the path */
	uint32_t current_extent = _kept.root_extent;
	uint32_t current_data_length = _kept.root_data_length;

	const char *start = path;

	/* From the last folder, when the path goes through it */
	if (_kept.folder_length != 0 && strncmp(path, _kept.folder, _kept.folder_length) == 0 &&
	    path[_kept.folder_length] == '/') {
		current_extent = _kept.folder_extent;
		current_data_length = _kept.folder_data_length;
		start = &path[_kept.folder_length];
	}

	while (true) {
		/* Skip '/' */
		while (*start == '/') {
			start++;
		}
		if (*start == '\0') {
			break;
		}

		/* Find end of component */
		const char *end = start;
		while (*end && *end != '/') {
			end++;
		}
		size_t component_len = (size_t)(end - start);

		/* Skip "." */
		if (component_len == 1 && start[0] == '.') {
			start = end;
			continue;
		}

		/* ".." gives -ENOENT */
		if (component_len == 2 && start[0] == '.' && start[1] == '.') {
			return -ENOENT;
		}

		/* Component longer than 255 bytes */
		if (component_len > ISO_DIR_RECORD_ID_MAX_LENGTH) {
			return -ENAMETOOLONG;
		}

		/* Read directory sectors and find the component */
		bool found = false;
		uint32_t sector_count = (current_data_length + CDFS_SECTOR_SIZE - 1) / CDFS_SECTOR_SIZE;
		uint32_t s;
		uint32_t match_offset = 0;

		for (s = 0; s < sector_count && !found; s++) {
			uint32_t sector_lba = current_extent + s;
			ret = _read_sector(sector_lba);
			if (ret != 0) {
				return ret;
			}

			uint32_t offset = 0;
			while (offset < CDFS_SECTOR_SIZE) {
				uint8_t record_len = _sector.buffer8[offset];
				if (record_len == 0) {
					break;
				}

				/* Check if this record matches */
				if (_record_matches(&_sector.buffer8[offset], start, component_len, _kept.joliet)) {
					found = true;
					match_offset = offset;
					break;
				}

				offset += record_len;
			}
		}

		if (!found) {
			return -ENOENT;
		}

		/* Take extent, data length and flags from the buffer now */
		uint32_t new_extent = _read_le32(&_sector.buffer8[match_offset + ISO_DIR_RECORD_EXTENT_OFFSET]);
		uint32_t new_data_length = _read_le32(&_sector.buffer8[match_offset + ISO_DIR_RECORD_DATA_LENGTH_OFFSET]);
		uint8_t flags = _sector.buffer8[match_offset + ISO_DIR_RECORD_FLAGS_OFFSET];
		bool is_dir = (flags & ISO_DIR_RECORD_FLAG_DIRECTORY) != 0;

		/* Check if this is the last component */
		const char *next = end;
		while (*next == '/') {
			next++;
		}
		bool is_last = (*next == '\0');

		if (is_last) {
			entry->type = is_dir ? CDFS_ENTRY_TYPE_DIRECTORY : CDFS_ENTRY_TYPE_FILE;
			entry->starting_fad = LBA2FAD(new_extent);
			entry->size = new_data_length;
			return 0;
		} else {
			/* Must be a folder */
			if (!is_dir) {
				return -ENOTDIR;
			}
			current_extent = new_extent;
			current_data_length = new_data_length;

			const size_t folder_length = (size_t)(end - path);

			if (folder_length <= KEPT_FOLDER_LENGTH) {
				(void)memcpy(_kept.folder, path, folder_length);
				_kept.folder_length = (uint8_t)folder_length;
				_kept.folder_extent = new_extent;
				_kept.folder_data_length = new_data_length;
			}
		}

		start = end;
	}

	/* The path ended on a folder: the root when it named none ("", "/", "."), or the last one it went into when
	   only "." and '/' came after it ("data/."). */
	entry->type = CDFS_ENTRY_TYPE_DIRECTORY;
	entry->starting_fad = LBA2FAD(current_extent);
	entry->size = current_data_length;
	return 0;
}

int
cdfs_path_find(const char *path, cdfs_path_entry_t *entry)
{
	_sector_read = false;

	const int ret = _index_find(path, entry) ? 0 : _path_find(path, entry);

	/* cd_block_sector_read() leaves the CD block giving 2048-byte sectors, and fs_load() and the others read the file
	   counting on it: a look-up that read nothing asks for them itself, and so sees a CD block that doesn't answer */
	if (!_sector_read && cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048) != 0) {
		return -EIO;
	}
	return ret;
}

int
cdfs_index_make(const char *folder, cdfs_index_entry_t *entries, uint32_t capacity)
{
	cdfs_path_entry_t found;
	uint32_t count = 0;

	_index.mark = 0;
	if (entries == NULL) {
		return 0;
	}

	const char * const start = _path_start(folder);
	size_t length = strlen(start);

	while ((length > 0) && (start[length - 1] == '/')) {
		length--;
	}
	if ((length == 1) && (start[0] == '.')) {
		length = 0;
	}
	if (length > KEPT_FOLDER_LENGTH) {
		return -ENAMETOOLONG;
	}

	/* As the overlays' loader and fopen(): the first of them would start the block, and the index would end there. */
	if (!cd_block_initialized() && (cd_block_init() != 0)) {
		return -EIO;
	}

	const int ret = cdfs_path_find(folder, &found);

	if (ret != 0) {
		return ret;
	}
	if (found.type != CDFS_ENTRY_TYPE_DIRECTORY) {
		return -ENOTDIR;
	}

	const uint32_t sectors = (found.size + CDFS_SECTOR_SIZE - 1) / CDFS_SECTOR_SIZE;

	for (uint32_t s = 0; s < sectors; s++) {
		if (_read_sector(FAD2LBA(found.starting_fad) + s) != 0) {
			return -EIO;
		}
		for (uint32_t offset = 0; (offset < CDFS_SECTOR_SIZE) && (_sector.buffer8[offset] != 0);
		    offset += _sector.buffer8[offset]) {
			const uint8_t * const record = &_sector.buffer8[offset];

			if ((record[ISO_DIR_RECORD_FLAGS_OFFSET] & ISO_DIR_RECORD_FLAG_DIRECTORY) != 0) {
				continue;
			}

			const uint32_t hash = _hash_record(record, _kept.joliet);
			uint32_t i = 0;

			while ((i < count) && (entries[i].name != hash)) {
				i++;
			}
			if (i < count) {
				entries[i].starting_fad = INDEX_SHARED;
				continue;
			}
			if (count == capacity) {
				return -ENOSPC;
			}
			entries[count].name = hash;
			entries[count].starting_fad = LBA2FAD(_read_le32(&record[ISO_DIR_RECORD_EXTENT_OFFSET]));
			entries[count].size = _read_le32(&record[ISO_DIR_RECORD_DATA_LENGTH_OFFSET]);
			count++;
		}
	}

	(void)memcpy(_index.folder, start, length);
	_index.folder_length = (uint8_t)length;
	_index.entries = entries;
	_index.count = count;
	_index.mark = __cd_block_disc_mark_any_get();
	return (int)count;
}
