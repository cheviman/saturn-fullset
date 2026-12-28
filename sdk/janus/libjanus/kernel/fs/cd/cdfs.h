/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_KERNEL_FS_CDFS_H_
#define _JANUS_KERNEL_FS_CDFS_H_

/// @file
/// @brief CDFS (ISO 9660) file-system types, configuration, directory reading and path lookup

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <sys/cdefs.h>
#include <sys/types.h>

#include <cd-block.h>

#include <gamemath/uint32.h>

__BEGIN_DECLS

/* The maximum number of file list entries to read */
/// @brief Maximum number of file-list entries the directory reader can hold (4096).
#define CDFS_FILELIST_ENTRIES_COUNT (4096)

/* CDFS limitations */
/// @brief Maximum ISO 9660 directory nesting level (8); not used in the SDK's sources.
#define ISO_DIR_LEVEL_MAX       8
/* The longest primary volume name an entry holds, without its ";1": a full ISO 9660 name, a file's name and
 * extension 30 characters together and the '.' between them (ECMA-119 7.5.1), a folder's 31 (7.6.3), as satdisc
 * --full-names and SaturnRingLib's xorrisofs -full-iso9660-filenames write them (#248). It was 11, one less than
 * a whole 8.3 name: "COVEROFF.TGA" put its terminator past name[], and a longer name its bytes over the entry's
 * other fields. */
/// @brief Longest primary volume name an entry holds, without its ";1" (31 characters).
#define ISO_FILENAME_MAX_LENGTH 31

/// @brief A CD sector number (uint32_t).
typedef uint32_t sector_t;

/// @brief A single CD sector's data, viewable as 32-bit, 16-bit or 8-bit arrays.
typedef union {
    /* Order matters to avoid GCC from padding */
    /// @brief The sector buffer as an array of 32-bit words.
    uint32_t buffer32[CDFS_SECTOR_SIZE / sizeof(uint32_t)];
    /// @brief The sector buffer as an array of 16-bit words.
    uint16_t buffer16[CDFS_SECTOR_SIZE / sizeof(uint16_t)];
    /// @brief The sector buffer as an array of bytes.
    uint8_t buffer8[CDFS_SECTOR_SIZE];
} __packed sector_buffer_t;

static_assert(sizeof(sector_buffer_t) == CDFS_SECTOR_SIZE);

/// @brief Callback that reads one CD sector into a sector buffer.
typedef void (*cdfs_sector_read_t)(sector_t sector, sector_buffer_t *sector_buffer);

/// @brief CDFS configuration: the sector-read callback and a sector buffer pool.
typedef struct cdfs_config {
    /// @brief Function used to read a CD sector by number.
    cdfs_sector_read_t sector_read;

    /// @brief Pointer to the pool of sector buffers available for reading.
    sector_buffer_t *sectors;
    /// @brief Number of sector buffers in the pool pointed to by sectors.
    uint32_t sector_count;
} cdfs_config_t;

/// @brief Entry type: invalid, file or directory.
typedef enum cdfs_entry_type {
    /// @brief The entry is invalid or unrecognised (value 0).
    CDFS_ENTRY_TYPE_INVALID   = 0,
    /// @brief The entry is a file (value 1).
    CDFS_ENTRY_TYPE_FILE      = 1,
    /// @brief The entry is a directory (value 2).
    CDFS_ENTRY_TYPE_DIRECTORY = 2
} cdfs_entry_type_t;

/// @brief A single file-list entry: type, name, starting FAD, size and sector count.
typedef struct {
    /// @brief Whether this entry is a file or a directory.
    cdfs_entry_type_t type;
    /// @brief Primary volume name, NUL-terminated, up to ISO_FILENAME_MAX_LENGTH characters.
    char name[ISO_FILENAME_MAX_LENGTH + 1];
    /// @brief First FAD (sector address) where the entry's data begins.
    fad_t starting_fad;
    /// @brief Size of the entry's data in bytes.
    size_t size;
    /// @brief Number of CD sectors the entry occupies, rounded up to 2048-byte sectors.
    uint16_t sector_count;
} __aligned(4) cdfs_filelist_entry_t;

/* 48 bytes since #248 (28 before): name[] went from 12 bytes to 32. */
static_assert(sizeof(cdfs_filelist_entry_t) == 48);

/// @brief A file list: a pointer to its entries, the pool capacity and the current count.
typedef struct {
    /// @brief Pointer to the array of file-list entries.
    cdfs_filelist_entry_t *entries;
    /// @brief Total capacity of the entries array (number of slots).
    uint32_t entries_pooled_count;
    /// @brief Number of entries currently filled in the array.
    uint32_t entries_count;
} cdfs_filelist_t;

/// @brief Callback invoked for each entry during a file-list walk.
typedef void (*cdfs_filelist_walk_t)(cdfs_filelist_t *filelist,
  const cdfs_filelist_entry_t *entry, void *args);

/// @brief Rounds a byte length up to the next whole number of 2048-byte CD sectors.
/// @param length Byte length to round up.
/// @return The number of 2048-byte sectors needed to hold length bytes.
///
/// ### Example
/// @code{.c}
/// uint32_t length = 5000u;
/// uint32_t sectors = cdfs_sector_count_round(length);
/// @endcode
static inline uint32_t __always_inline
cdfs_sector_count_round(uint32_t length)
{
    return (uint32_pow2_round(length, 11) >> 11);
}

/// @brief Initializes the CDFS subsystem with the default configuration.
/// @details Calls cdfs_config_default_set(), which installs the built-in
/// sector-read function and the default sector buffer pool.
///
/// ### Example
/// @code{.c}
/// cdfs_init();
/// @endcode
extern void cdfs_init(void);

/// @brief Installs a caller-provided CDFS configuration.
/// @details config must be non-NULL, config->sectors must be non-NULL and
/// config->sector_count must be greater than zero. The configuration is copied
/// into module state and the sector buffer pointer is set to config->sectors.
/// @param config Pointer to the configuration to install.
///
/// ### Example
/// @code{.c}
/// static sector_buffer_t sectors[4];
/// cdfs_config_t cfg = { .sector_read = cdfs_sector_read, .sectors = sectors, .sector_count = 4 };
/// cdfs_config_set(&cfg);
/// @endcode
extern void cdfs_config_set(const cdfs_config_t *config);

/// @brief Restores the default CDFS configuration.
/// @details Calls cdfs_config_set() with the built-in configuration.
///
/// ### Example
/// @code{.c}
/// cdfs_config_default_set();
/// @endcode
extern void cdfs_config_default_set(void);

/// @brief Initializes a file list with a caller-provided entry pool.
/// @details filelist and entries must be non-NULL. count is clamped to the
/// maximum entry count and entries_count is reset to zero.
/// @param filelist File list to initialize.
/// @param entries Entry pool that backs the file list.
/// @param count Number of entries in the pool, clamped to the maximum.
///
/// ### Example
/// @code{.c}
/// static cdfs_filelist_entry_t pool[16];
/// cdfs_filelist_t flist;
/// cdfs_filelist_init(&flist, pool, 16);
/// @endcode
extern void cdfs_filelist_init(cdfs_filelist_t *filelist,
  cdfs_filelist_entry_t *entries, int32_t count);

/// @brief Allocates a file-list entry pool with malloc.
/// @details count is clamped to the maximum entry count before the allocation.
/// @param count Number of entries to allocate, clamped to the maximum.
/// @return Pointer to the allocated entries, or NULL if malloc fails.
///
/// ### Example
/// @code{.c}
/// cdfs_filelist_entry_t *entries = cdfs_entries_alloc(32);
/// @endcode
extern cdfs_filelist_entry_t *cdfs_entries_alloc(int32_t count);
/// @brief Frees a file-list entry pool returned by cdfs_entries_alloc.
/// @details entries must be non-NULL.
/// @param entries Pointer to the entry pool to free.
///
/// ### Example
/// @code{.c}
/// cdfs_filelist_entry_t *entries = cdfs_entries_alloc(1);
/// cdfs_entries_free(entries);
/// @endcode
extern void cdfs_entries_free(cdfs_filelist_entry_t *entries);

/// @brief Reads the disc's root directory into a file list.
/// @details filelist must be non-NULL. Walks the root directory with the
/// configured sector_read function and fills the list through the read walker.
/// @param filelist File list to fill with the root directory's entries.
///
/// ### Example
/// @code{.c}
/// static cdfs_filelist_entry_t pool[16];
/// cdfs_filelist_t flist;
/// cdfs_filelist_init(&flist, pool, 16);
/// cdfs_filelist_root_read(&flist);
/// @endcode
extern void cdfs_filelist_root_read(cdfs_filelist_t *filelist);
/// @brief Reads the directory named by a root entry into a file list.
/// @details filelist must be non-NULL. root_entry's starting_fad is converted
/// from FAD to LBA and that directory is walked with the configured sector_read.
/// @param filelist File list to fill with the directory's entries.
/// @param root_entry Entry whose directory is read.
///
/// ### Example
/// @code{.c}
/// static cdfs_filelist_entry_t pool[16];
/// cdfs_filelist_t flist;
/// cdfs_filelist_init(&flist, pool, 16);
/// cdfs_filelist_root_read(&flist);
/// cdfs_filelist_read(&flist, flist.entries[0]);
/// @endcode
extern void cdfs_filelist_read(cdfs_filelist_t *filelist,
  const cdfs_filelist_entry_t root_entry);
/// @brief Walks a directory, calling walker for each entry found.
/// @details filelist must be non-NULL. With filelist_entry NULL it reads the
/// Primary Volume Descriptor from sector 16 and walks the root directory;
/// otherwise it walks the directory at filelist_entry's starting_fad. It takes
/// one sector buffer from the configured pool and asserts the pool has room.
/// @param filelist File list populated during the walk.
/// @param filelist_entry Entry whose directory is walked, or NULL for the root.
/// @param walker Callback called for each directory entry found.
/// @param args Opaque pointer passed through to walker.
///
/// ### Example
/// @code{.c}
/// static cdfs_filelist_entry_t pool[16];
/// cdfs_filelist_t flist;
/// cdfs_filelist_init(&flist, pool, 16);
/// extern void my_walker(cdfs_filelist_t *, const cdfs_filelist_entry_t *, void *);
/// cdfs_filelist_walk(&flist, NULL, my_walker, NULL);
/// @endcode
extern void cdfs_filelist_walk(cdfs_filelist_t *filelist,
  const cdfs_filelist_entry_t *filelist_entry,
  cdfs_filelist_walk_t walker,
  void *args);
/// @brief Walks a directory as cdfs_filelist_walk() does, with its own record and its parent's too.
/// @details The two records every directory starts with, which cdfs_filelist_walk() leaves out: the first is named
/// "." and the second "..", both of type CDFS_ENTRY_TYPE_DIRECTORY. In the root both are the root. A program that
/// keeps a directory's entries by their place on the disc counts them.
/// @param filelist File list populated during the walk.
/// @param filelist_entry Entry whose directory is walked, or NULL for the root.
/// @param walker Callback called for each directory entry found.
/// @param args Opaque pointer passed through to walker.
///
/// ### Example
/// @code{.c}
/// static cdfs_filelist_entry_t pool[16];
/// cdfs_filelist_t flist;
/// cdfs_filelist_init(&flist, pool, 16);
/// extern void my_walker(cdfs_filelist_t *, const cdfs_filelist_entry_t *, void *);
/// cdfs_filelist_walk_all(&flist, NULL, my_walker, NULL); // "." is the first entry my_walker gets
/// @endcode
extern void cdfs_filelist_walk_all(cdfs_filelist_t *filelist,
  const cdfs_filelist_entry_t *filelist_entry,
  cdfs_filelist_walk_t walker,
  void *args);

/// @brief Reads one CD sector, converting its LBA to a FAD.
/// @chip CD block, through cd_block_sector_read()
/// @param sector Logical block address (LBA) of the sector to read.
/// @param sector_buffer Buffer that receives the sector's data.
///
/// ### Example
/// @code{.c}
/// sector_buffer_t buf;
/// cdfs_sector_read(16, &buf);
/// @endcode
void cdfs_sector_read(sector_t sector, sector_buffer_t *sector_buffer);

/* An entry cdfs_path_find() found (#195, cdfs_path.c). */
/// @brief A file or folder found by cdfs_path_find(): its type, starting FAD and data length.
typedef struct {
    /// @brief The found entry's type: CDFS_ENTRY_TYPE_FILE or CDFS_ENTRY_TYPE_DIRECTORY.
    cdfs_entry_type_t type;
    /// @brief The entry's starting FAD, from the directory record's extent by LBA2FAD().
    fad_t starting_fad;
    /// @brief The entry's data length in bytes, from the directory record's data length field.
    uint32_t size;
} cdfs_path_entry_t;

/* Finds a file or folder by its path ('/' between names; "", "/" and "." are the root; ".." is not followed):
 * through the disc's Joliet tree when it has one, by the names as they were in the build's folder, exactly; else
 * through the ISO 9660 primary tree, by its Level 1 names without ";1" (and without the '.' of a name with no
 * extension). Returns 0 and fills entry, or -ENOENT, -ENOTDIR, -ENAMETOOLONG or -EIO. Reads the sectors it needs
 * with cd_block_sector_read(), into a buffer of its own, and keeps the root, the last folder and the last sector for
 * the next look-ups (#942): files of one folder looked up in a row read it once. */
/// @brief Finds a file or folder by its path on the disc.
/// @chip CD block, reading sectors through cd_block_sector_read().
/// @details Reads the volume descriptors to find the root directory, then walks
/// each path component through the directory sectors. It uses the Joliet tree
/// when a Joliet supplementary volume descriptor is present, else the ISO 9660
/// primary tree. It reads into a buffer of its own, not the configured pool.
/// The root, the last folder and the last sector read serve the next calls, until cd_block_init(), an
/// authentication, a disc change or an open tray (HIRQ's DCHG). While a read hook is set nothing is kept.
/// A program that clears DCHG itself after a disc change calls cd_block_init() before it looks for a file.
/// @param path Slash-separated path; "", "/" and "." name the root, ".." is not followed.
/// @param entry On success, filled with the found entry's type, starting_fad and size.
/// @return 0 on success, -ENOENT when not found, -ENOTDIR when a component is not
/// a directory, -ENAMETOOLONG when a component is too long, or -EIO on a read error.
///
/// ### Example
/// @code{.c}
/// cdfs_path_entry_t pe;
/// int rc = cdfs_path_find("/DATA/FILE.BIN", &pe);
/// @endcode
extern int cdfs_path_find(const char *path, cdfs_path_entry_t *entry);

/// @brief A file of a folder's index (cdfs_index_make()): what cdfs_path_find() gives of it, by its name's hash.
typedef struct {
    /// @brief The name's hash.
    uint32_t name;
    /// @brief The file's starting FAD, or 0 when two names of the folder have that hash.
    fad_t starting_fad;
    /// @brief The file's length in bytes.
    uint32_t size;
} cdfs_index_entry_t;

/// @brief Reads a folder once, and finds its files from memory from then on.
/// @chip CD block, reading sectors through cd_block_sector_read().
/// @details cdfs_path_find() reads the folder's sectors again whenever another folder was looked at, or a read hook is
/// set, as it is while libcodec plays a stream from the disc. On the console's drive that is a seek to the folder and
/// another back for each file opened: some 0.4 s in the middle of a level's load. With the folder's index it finds the
/// folder's files, for every caller (fs_load(), codec_stream_file_open(), fopen()), without the disc. What the index
/// doesn't have, a folder's folders among it, is looked for on the disc as ever.
///
/// The memory is the program's and stays its own until the next call: 12 bytes a file. There is one index at a time. It
/// starts the CD block if nothing has, and is no longer used after cd_block_init(), an authentication, a disc change or an
/// open tray. It is used with a read hook too: a program whose hook gives another disc's sectors takes it off. Only the
/// names' hashes are kept, of 32 bits: two files of the folder with the same one are looked for on the disc, but a name
/// that isn't on the disc could, once in some millions, be taken for one that is.
/// @param folder The folder's path, 31 characters at most; "", "/" and "." name the root.
/// @param entries Where the index goes, or NULL to use none.
/// @param capacity How many files fit in entries.
/// @return How many files the index has, or -ENOSPC when they don't fit, -ENAMETOOLONG, or an error of
/// cdfs_path_find()'s. After an error there is no index.
///
/// ### Example
/// @code{.c}
/// static cdfs_index_entry_t files[256];
///
/// if (cdfs_index_make("/", files, 256) < 0) {
///     // More files than fit, or no disc: they are found on the disc, as without it.
/// }
/// @endcode
extern int cdfs_index_make(const char *folder, cdfs_index_entry_t *entries, uint32_t capacity);

__END_DECLS

#endif /* _JANUS_KERNEL_FS_CDFS_H_ */
