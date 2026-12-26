/**
 *    Name:         overlay.h
 *    Description:  Code overlays (#905): a program's code split into a resident part and overlays that take turns in
 *                  one region of memory, each a file of the disc that overlay_load() reads into the region, or
 *                  overlay_load_start() while the program goes on (#908).
 *    Version:      0.3.1
 *    Created:      21-12-2026
 *    Modified:     26-12-2026 (0.3.1: overlays in C++, #1058); 26-12-2026 (0.3.0: overlay_unload(), #1059); 21-12-2026 (0.2.0: overlay_load_start(), overlay_load_poll() and overlay_files_find(), #908);
 *                  21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_KERNEL_MM_OVERLAY_H_
#define _JANUS_KERNEL_MM_OVERLAY_H_

/// @file
/// @brief Code overlays: overlay_load() reads one of the program's overlays from the disc into the overlays' region, and
/// overlay_load_start() does it in the background.

#include <stdint.h>

#include <sys/cdefs.h>

#include <cd-block/read.h>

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
// A load of the overlay that is in the region reads nothing, so its data stays as the program left it. To have it as
// the file has it (a level started over), overlay_unload() first: the region then holds no overlay, and the next load,
// by either call, reads the file whatever overlay it is of (#1059).
//
// The program may go on while an overlay is read (#908): overlay_load_start("<NAME>", priority) queues its read with
// cd_read (cd-block/read.h), and overlay_load_poll(), called once a frame beside the program's cd_read_update() and
// cd_read_idle(), says whether it has ended, and how. The region is the overlays' one region, so from the start on it
// holds none: overlay_loaded() gives NULL and no overlay's code may be called or be running, on either CPU, until the
// poll gives 0. A load begun meanwhile, by either call, drops the one under way. The poll also takes the file's CRC, a
// few KB a call, behind the read. What isn't in the background is finding the file: the first load of each overlay
// looks for it on the disc, some sectors read one at a time with the program waiting, so a program that can't stop
// calls overlay_files_find() once, at its start or on a loading screen. The files' places are kept from then on: a
// program that has the disc changed for another finds its overlays refused by their build id, not read.
//
// overlay_load() may be called while the program's own reads are queued (cd_read_start()) or a sound plays from the disc
// (codec/stream.h): it reads with cd_block_sectors_read(), which they give the drive up to and then go on
// (cd_block_read_hook_set(), cd-block.h).
//
// An overlay has no constructors (C++'s static objects, __attribute__((constructor))): nothing would run them at the
// load, and the build stops a link that has them, as it stops thread-local variables and cache-through data in an
// overlay.
//
// An overlay's sources are C, C++ or assembly. In C++ (#1058) the resident code and each overlay have their own copy of
// every inline function, template, inline variable and virtual table they use, where a program without overlays has
// one: the build makes an overlay's local to it (saturn_overlay_cxx.cmake), so no call goes to a copy in an overlay
// that isn't in. An overlay's files share one copy. What an overlay in C++ can't have, or has its own way:
//
// - A static object with a constructor to run or with a destructor: the link stops. One made at compile time
//   (constexpr, constinit) is data like any other. A static variable inside a function is made at its first use after
//   each load; if its type has a destructor the build stops, since atexit() would call it in the region when the
//   program ends.
// - Exceptions: an overlay is compiled with -fno-exceptions, whatever the program has, as the unwinder reads its tables
//   where the program's link put them. A try or a throw in one doesn't compile, and one thrown by the resident code
//   can't go through an overlay's function: it ends in std::terminate().
// - An entry that is inline or a template: the resident code calls an overlay's plain functions, extern in a header,
//   and any other is undefined at the link. The same goes for one with __attribute__((weak)).
// - A variable that is one for the whole program: an inline one, or a static one in an inline function or a template,
//   is one for each side. One the whole program shares is an extern one, defined in a file of the resident code's.
// - Objects that outlive it: the virtual table of a class that only has inline functions is in the overlay that made
//   the object, as the code of a function pointer or a lambda taken there is. The resident code uses them only while
//   that overlay is in the region.
//
// The load purges the calling CPU's cache, since its lines may hold the region's previous overlay (SH7604 hardware
// manual, section 8: the cache doesn't see a write that didn't go through it). The other CPU's cache is its own: a
// program whose slave runs an overlay's code purges the slave's cache (cpu_cache_purge on the slave) after a load, that
// of the same overlay after overlay_unload() too: its data is the file's again, and the slave's lines may hold the old.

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
/// @brief overlay_load_start()'s: a sound plays from the disc (codec/stream.h), whose drive no background read takes.
#define OVERLAY_ERROR_STREAM		(-0x305)
/// @brief overlay_load_start()'s: the FRT, which the background reads go by, doesn't count the CPU's clock.
#define OVERLAY_ERROR_STATE		(-0x306)
/// @brief overlay_load_poll()'s: overlay_unload() came after the last load, and dropped it or the overlay it put in.
#define OVERLAY_ERROR_UNLOADED		(-0x307)

/// @brief The load in the background is under way: what overlay_load_start() gives for one it has begun, and
/// overlay_load_poll() until it ends. The one value above 0.
#define OVERLAY_BUSY			1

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
/// @chip CD block, reading the file's sectors through cd_block_sectors_read(), which the program's background reads
/// (cd-block/read.h) and a sound from the disc stop for.
/// @details Finds `<name>.OVL` in the disc's root (the first time only: overlay_files_find()), refuses a file whose
/// size isn't the overlay's, reads it whole into the region, then checks its header (magic, version, index, size), the
/// link's build id against the program's own and the CRC-8 of the rest, and purges the calling CPU's cache. A load in
/// the background (overlay_load_start()) is dropped for it, one of the same overlay too. An overlay already in the
/// region is not read again: its data keeps what the program wrote in it, and overlay_unload() before the load has it
/// read. Any error but OVERLAY_ERROR_UNKNOWN, which
/// changes nothing, leaves the region holding no overlay (overlay_loaded() gives NULL), whatever was read into it.
/// Starts the CD block when nothing has (as open() does).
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

/// @brief Finds every overlay's file on the disc, so no load looks for one afterwards.
/// @chip CD block: some sectors for each file (the volume's descriptors and the root's records), read one at a time by
/// cdfs_path_find(), with the program waiting.
/// @details For a program that will load an overlay in the background while it draws: called once before, at its start
/// or on a loading screen, it leaves overlay_load_start() nothing to wait for. A program that doesn't call it has each
/// overlay's file found by its first load. Starts the CD block when nothing has, as overlay_load() does.
/// @return 0 when every file is on the disc with its overlay's size; else the first one's error: OVERLAY_ERROR_SIZE, a
///  negative errno of cdfs_path_find(), or a negative CD block status.
///
/// ### Example
/// @code{.c}
/// // Before the first screen moves.
/// if (overlay_files_find() != 0) {
/// 	// The disc isn't this program's, or can't be read.
/// }
/// @endcode
extern int overlay_files_find(void);

/// @brief Starts reading one of the program's overlays into the overlays' region while the program goes on.
/// @chip CD block and the master's FRT and DMAC, as cd_read_start() (cd-block/read.h) uses them.
/// @details Queues the read of `<name>.OVL` with cd_read and returns; overlay_load_poll() ends the load. The region
/// holds no overlay from here on. The program calls cd_read_update() once a frame, and cd_read_idle() if it has an
/// idle, as for any read of its own. A load of the same overlay already under way goes on; one of another is dropped
/// for this one. The master's, as cd_read's calls.
/// @param name The overlay's name, as saturn_add_overlay gave it.
/// @param priority The read's place among the program's others: CD_READ_PRIORITY_NORMAL, or another (cd_read_t).
/// @return OVERLAY_BUSY when the load is under way; 0 when the overlay is in the region already, which is then not read
///  (overlay_unload());
///  or an error: OVERLAY_ERROR_UNKNOWN, which changes nothing, OVERLAY_ERROR_STREAM, OVERLAY_ERROR_STATE, or one of
///  overlay_files_find()'s if the file hadn't been found before.
///
/// ### Example
/// @code{.c}
/// extern void race_run(void), loading_draw(void); // the overlay's and the program's own
///
/// // The race's code read behind a loading screen that moves.
/// int race = overlay_load_start("RACE", CD_READ_PRIORITY_NORMAL);
///
/// while (race == OVERLAY_BUSY) {
/// 	cd_read_update();
/// 	loading_draw();
/// 	race = overlay_load_poll();
/// 	vdp1_sync();
/// 	cd_read_idle();
/// 	vdp1_sync_wait();
/// }
/// if (race == 0) {
/// 	race_run();
/// }
/// @endcode
extern int overlay_load_start(const char *name, int8_t priority);

/// @brief Whether the load overlay_load_start() began has ended, and how.
/// @chip none: it takes the CRC-8 of the bytes that have come, 6 KB of them a call at most, and once they are all in
/// checks the header and purges the calling CPU's cache.
/// @details Called once a frame until it gives something else than OVERLAY_BUSY. The checks are overlay_load()'s, and so
/// is what an error leaves: no overlay in the region.
/// @return OVERLAY_BUSY while the load is under way; 0 once the overlay is in the region; OVERLAY_ERROR_HEADER,
///  OVERLAY_ERROR_BUILD or OVERLAY_ERROR_CRC; or a negative CD block status, CD_BLOCK_ERROR_TIMEOUT among them. With no
///  load under way, how the last one ended, overlay_load()'s too, and 0 before the first; OVERLAY_ERROR_UNLOADED if
///  overlay_unload() came after it.
///
/// ### Example
/// @code{.c}
/// const int ended = overlay_load_poll();
/// if (ended < 0) {
/// 	// OVERLAY_ERROR_CRC: the file was damaged on the way. Once more, or a screen that says so.
/// 	(void)overlay_load_start("RACE", CD_READ_PRIORITY_NORMAL);
/// }
/// @endcode
extern int overlay_load_poll(void);

/// @brief Takes the overlay out of the region, so the next load reads its file, whatever overlay it is of.
/// @chip none: nothing is read or written in the region; a load in the background is taken back (cd_read_cancel()).
/// @details For a program that starts a level over and needs its overlay's data as the disc has it: a load of the
/// overlay that is in the region reads nothing. From here until a load gives 0 the region holds no overlay,
/// overlay_loaded() gives NULL and no overlay's code may be called or be running, on either CPU; a load that fails
/// leaves it so. The file's place on the disc is kept, so the load doesn't look for it. A load in the background is
/// dropped, and overlay_load_poll() gives OVERLAY_ERROR_UNLOADED until the next one. The master's, as the loads.
///
/// ### Example
/// @code{.c}
/// extern void zone_run(void); // the overlay's
///
/// // The zone over again: its overlay's variables as the disc has them.
/// overlay_unload();
/// if (overlay_load("ZONE") == 0) {
/// 	zone_run();
/// }
/// @endcode
extern void overlay_unload(void);

/// @brief The overlay in the region.
/// @return The name of the overlay the last load put in the region, or NULL when there is none: before the first load,
///  while one is under way in the background, after one that failed and after overlay_unload().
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
