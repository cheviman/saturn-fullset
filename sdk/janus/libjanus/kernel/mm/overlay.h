/**
 *    Name:         overlay.h
 *    Description:  Code overlays (#905): a program's code split into a resident part and overlays that take turns in
 *                  one region of memory, each a file of the disc that overlay_load() reads into the region.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_KERNEL_MM_OVERLAY_H_
#define _JANUS_KERNEL_MM_OVERLAY_H_

/// @file
/// @brief Code overlays: overlay_load() reads one of the program's overlays from the disc into the overlays' region.

#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup MM_OVERLAY Code overlays
/// @{

// A program declares its overlays in its CMakeLists.txt (saturn.cmake): saturn_add_overlay(<program> <NAME> SOURCES
// <files>...) for each, before saturn_add_disc, and OVERLAY_REGION HIGH|LOW <size> on saturn_add_disc. The program and
// its overlays are one link: every overlay is linked at the region's start, the resident code calls an overlay's
// functions and uses its data by their names, and an overlay calls the resident code and the libraries; an overlay
// that names another overlay's function or data doesn't link (ld's NOCROSSREFS), nor one bigger than the region.
// Each overlay is the file <NAME>.OVL in the disc's root: a 32-byte header (overlay_file.h) and the overlay's code
// and data.
//
// overlay_load("<NAME>") reads that file into the region, blocking, and the program may call into the overlay once it
// returns 0. Before that the region holds another overlay or nothing, and a call into it runs whatever is there: the
// program keeps track of which overlay its calls need, and overlay_loaded() says which one is in. An overlay's data
// starts as the file has it at every load (its .bss as zeros), so nothing an overlay writes in its own data outlives
// the next load of another one; what has to, lives in the resident part.
//
// An overlay has no constructors (C++'s static objects, __attribute__((constructor))): nothing would run them at the
// load, and the build stops a link that has them, as it stops thread-local variables and cache-through data in an
// overlay. Its sources are C or assembly: C++'s inline functions and templates are COMDAT groups, which ld may keep
// from the overlay's copy for the resident code's calls too, and nothing in the link would see it.
//
// The load purges the calling CPU's cache, since its lines may hold the region's previous overlay (SH7604 hardware
// manual, section 8: the cache doesn't see a write that didn't go through it). The other CPU's cache is its own: a
// program whose slave runs an overlay's code purges the slave's cache (cpu_cache_purge on the slave) after a load.

/// @brief overlay_load()'s name is no overlay of this program's.
#define OVERLAY_ERROR_UNKNOWN		(-0x300)
/// @brief The overlay's file on the disc isn't the size the program's link gave the overlay: another build's file.
#define OVERLAY_ERROR_SIZE		(-0x301)
/// @brief The file read has no overlay header, or one of another version, of another overlay or of another size.
#define OVERLAY_ERROR_HEADER		(-0x302)
/// @brief The file is another link's: its build id isn't the program's.
#define OVERLAY_ERROR_BUILD		(-0x303)
/// @brief The file read doesn't match its own CRC: it was damaged on the disc or on the way.
#define OVERLAY_ERROR_CRC		(-0x304)

/// @brief An overlay of the program's, as the build lists them (saturn.cmake writes the table, `<program>.overlays.c`).
typedef struct overlay_entry {
	/// @brief The overlay's name, as saturn_add_overlay gave it: 1 to 8 of A-Z, 0-9 and _.
	const char *name;
	/// @brief Its file in the disc's root, `<name>.OVL`.
	const char *file;
	/// @brief The link's symbol whose address is the overlay's size in bytes, its header included.
	const uint8_t *size;
} overlay_entry_t;

/// @brief Reads one of the program's overlays from the disc into the overlays' region, and checks it.
/// @chip CD block, reading the file's sectors through cd_block_sectors_read().
/// @details Finds `<name>.OVL` in the disc's root, refuses a file whose size isn't the overlay's, reads it whole into
/// the region, then checks its header (magic, version, index, size), the link's build id against the program's own
/// and the CRC-8 of the rest, and purges the calling CPU's cache. An overlay already in the region is not read again:
/// its data keeps what the program wrote in it. Any error leaves the region holding no overlay (overlay_loaded()
/// gives NULL), whatever was read into it. Starts the CD block when nothing has (as open() does).
/// @param name The overlay's name, as saturn_add_overlay gave it ("TITLE"), not its file's.
/// @return 0 when the overlay is in the region; OVERLAY_ERROR_UNKNOWN, OVERLAY_ERROR_SIZE, OVERLAY_ERROR_HEADER,
///  OVERLAY_ERROR_BUILD or OVERLAY_ERROR_CRC; a negative errno of cdfs_path_find() (-ENOENT when the file isn't
///  on the disc); or a negative CD block status from the start of the CD block or the read.
///
/// ### Example
/// @code{.c}
/// // TITLE's function, in the overlay saturn_add_overlay(game TITLE SOURCES title.c) declares.
/// extern void title_run(void);
///
/// if (overlay_load("TITLE") == 0) {
/// 	title_run();
/// }
/// @endcode
extern int overlay_load(const char *name);

/// @brief The overlay in the region.
/// @return The name of the overlay the last overlay_load() put in the region, or NULL when there is none: before the
///  first load, and after a load that failed.
///
/// ### Example
/// @code{.c}
/// const char *in = overlay_loaded();
/// if ((in == NULL) || (strcmp(in, "RACE") != 0)) {
/// 	overlay_load("RACE");
/// }
/// @endcode
extern const char *overlay_loaded(void);

/// @}

__END_DECLS

#endif /* _JANUS_KERNEL_MM_OVERLAY_H_ */
