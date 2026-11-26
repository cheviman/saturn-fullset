/**
 *    Name:         cdfs_path.c
 *    Description:  A file or folder of the disc by its path (#195): through the Joliet tree when the disc has
 *                  one (the names as they were in the build's folder), else through the ISO 9660 primary tree.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cd-block.h>

#include "cdfs.h"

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

static int
_read_sector(uint32_t lba, uint8_t *out)
{
	int ret;

	ret = cd_block_sector_read(LBA2FAD(lba), out);
	if (ret != 0) {
		return -EIO;
	}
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

int
cdfs_path_find(const char *path, cdfs_path_entry_t *entry)
{
	uint32_t root_extent;
	uint32_t root_data_length;
	bool joliet = false;
	int ret;
	uint32_t lba;

	/* Step 1: Read volume descriptors */
	root_extent = 0;
	root_data_length = 0;
	bool found_primary = false;

	for (lba = ISO_VD_FIRST_LBA; lba <= ISO_VD_LAST_LBA; lba++) {
		ret = _read_sector(lba, _sector.buffer8);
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
			root_extent = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_EXTENT_OFFSET]);
			root_data_length = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_DATA_LENGTH_OFFSET]);
		} else if (type == ISO_VD_TYPE_SUPPLEMENTARY) {
			if (_is_joliet_vd(_sector.buffer8)) {
				joliet = true;
				root_extent = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_EXTENT_OFFSET]);
				root_data_length = _read_le32(&_sector.buffer8[ISO_VD_ROOT_RECORD_OFFSET + ISO_DIR_RECORD_DATA_LENGTH_OFFSET]);
			}
		}
	}

	if (!found_primary) {
		return -EIO;
	}

	/* Step 2 and 3: Walk the path */
	uint32_t current_extent = root_extent;
	uint32_t current_data_length = root_data_length;
	bool found_any_component = false;

	const char *start = path;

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

		found_any_component = true;

		/* Read directory sectors and find the component */
		bool found = false;
		uint32_t sector_count = (current_data_length + CDFS_SECTOR_SIZE - 1) / CDFS_SECTOR_SIZE;
		uint32_t s;
		uint32_t match_offset = 0;

		for (s = 0; s < sector_count && !found; s++) {
			uint32_t sector_lba = current_extent + s;
			ret = _read_sector(sector_lba, _sector.buffer8);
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
				if (_record_matches(&_sector.buffer8[offset], start, component_len, joliet)) {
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
		}

		start = end;
	}

	/* The path ended on a folder: the root when it named none ("", "/", "."), or the last one it went into when
	   only "." and '/' came after it ("data/."). */
	(void)found_any_component;
	entry->type = CDFS_ENTRY_TYPE_DIRECTORY;
	entry->starting_fad = LBA2FAD(current_extent);
	entry->size = current_data_length;
	return 0;
}
