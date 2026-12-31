/**
 *    Name:         overlay.h
 *    Description:  Code overlays (#905): a program's code split into a resident part and overlays that take turns in
 *                  one region of memory, or in several (#1119), each a file of the disc that overlay_load() reads into
 *                  its region, or overlay_load_start() while the program goes on (#908).
 *    Version:      0.8.0
 *    Created:      21-12-2026
 *    Modified:     31-12-2026 (0.8.0: an overlay whose bytes the program brings, #1267); 29-12-2026 (0.7.0: C++'s operator new and delete, #1219); 29-12-2026 (0.6.0: what an overlay can't define, #1218); 29-12-2026 (0.5.0: the load purges the slave's cache too when asked, #1201); 29-12-2026 (0.4.1: an overlay's libraries, #1155); 28-12-2026 (0.4.0: several regions, the room after an overlay and an overlay's size, #1119); 26-12-2026 (0.3.1: overlays in C++, #1058); 26-12-2026 (0.3.0: overlay_unload(), #1059); 21-12-2026 (0.2.0: overlay_load_start(), overlay_load_poll() and overlay_files_find(), #908);
 *                  21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_KERNEL_MM_OVERLAY_H_
#define _JANUS_KERNEL_MM_OVERLAY_H_

/// @file
/// @brief Code overlays: overlay_load() reads one of the program's overlays from the disc into the overlays' region,
/// overlay_load_start() does it in the background, and overlay_load_begin() takes the bytes the program brings.

#include <stdbool.h>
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
// The program may bring an overlay's bytes itself (#1267), from a file of its own where it keeps what a load reads
// together, packed or not: overlay_load_begin("<NAME>", &size) empties the region and says where its size bytes go, the
// program writes the file <NAME>.OVL's bytes there by whatever means, and overlay_load_end("<NAME>", size) checks them as
// overlay_load() does its own, and purges the caches. Until that returns 0 the region holds no overlay. A begin and an
// end around the program's writes, and not a function of the program's that the load calls for the bytes: the writes may
// then take as many frames as they need, a read in the background (cd-block/read.h) or an unpacking cut in pieces, with
// nothing calling back into the program to ask for more. Such a program ends with overlay_load_end_start() instead,
// which leaves the CRC to overlay_load_poll().
//
// The build gives that file: saturn_overlay_file(<program> <NAME> <variable>) is its path, for an add_custom_command of
// the program's own that DEPENDS on it and whose output goes in saturn_add_disc's FILES. It is written after the
// program's link, so nothing the program links or includes may be made from it, its own file's table of places included:
// the build would stop on the cycle. So the program reads that table from the disc, and its file is outside what the
// build id is made of. saturn.cmake has the example.
//
// The bytes packed: the program unpacks into the region, with libbcl (saturn_add_disc's LIBRARIES bcl).
// bcl_lz4_decompress() and bcl_lzsa2_decompress() take the output's size and write nothing past it, which the region
// needs: the CRC is looked at after the bytes are written. bcl_lz_decompress() (LZ77), bcl_rle_decompress(),
// bcl_huffman_decompress() and bcl_prs_decompress() take no such size, and a damaged stream would write past the
// overlay, past the region's end too. `satpack lz4 <NAME>.OVL <out>` packs one (tools/README.md).
//
// What unpacking costs, measured on the native for 204,832 bytes of a program's code and data, the packed bytes in high
// work RAM and in low (31-12-2026): LZ4, 117,799 bytes packed, 70 and 84 ms; LZ77, 126,486, 90 and 104 ms; LZSA2,
// 105,483, 115 and 127 ms. A 2x drive reads the bytes LZ4 saves in 290 ms. //? None of it on the console.
//
// A program may have several regions (#1119), in either work RAM, each with its size and its own overlays, as a game whose
// levels' code goes in high work RAM and a stage's in low: OVERLAY_REGION ZONES HIGH 0x18000 STAGE LOW 0x18000 on
// saturn_add_disc, and REGION ZONES or REGION STAGE on each saturn_add_overlay. What is said above of the region holds
// for each: one of its overlays is in at a time, and a load, by either call, or an unload leaves what is in the others
// as it was, code and data, a load of theirs in the background too. The loads take the overlay's name alone, which
// says its region; overlay_region_load_poll(), overlay_region_unload() and overlay_region_loaded() take the region's, and
// overlay_load_poll(), overlay_unload() and overlay_loaded(), with no name, are the first region's, the only one of a
// program with one. The link refuses a reference between two overlays of one region, and not one between overlays of two:
// both may be in, and it is the program that answers for the other one being in when it is called, as the resident
// code does. An overlay may load one of another region, never of its own.
//
// What a region has after its overlay is the program's to use as memory: overlay_region_rest_get() says from where and
// how much, all of the region with no overlay in it, and overlay_size_get() what an overlay will take. A load writes its
// overlay's bytes and nothing after them. The next load writes from the region's start again, so the program has what it
// keeps there out of the way of the overlay it is about to load, and has unloaded the overlay before it writes over it.
//
// overlay_load() may be called while the program's own reads are queued (cd_read_start()) or a sound plays from the disc
// (codec/stream.h): it reads with cd_block_sectors_read(), which they give the drive up to and then go on
// (cd_block_read_hook_set(), cd-block.h).
//
// An overlay may have libraries of Janus's linked in it (#1155): saturn_add_overlay(<program> <NAME> SOURCES <files>...
// LIBRARIES mic3d). It has its own copy of each, which shares no state with the program's or with another overlay's, and
// which starts again each time the overlay is read. Before another overlay is loaded over one, the program undoes what
// the library left pointing into the region, or what would call it later: for libmic3d, cpu_divu_ovfi_clear() on the
// master, and on the slave too if a mesh was drawn split (where the program raised its level, mic3d_init() and the
// slave's job set the DIVU's overflow handler), and vdp1_sync_wait() for its command tables; for libcodec, what plays closed and its hooks off; for
// libgame2d, its VDP1 and V blank callbacks; for libnet, its link closed. saturn.cmake says each.
//
// An overlay doesn't define what runs before it is loaded, or whatever overlay is in (#1218): main, user_init(),
// user_early_init() and sys_start (sys/init.h), which Janus's start uses before any overlay can be, so they go in the
// program; nor what replaces Janus's for the whole program, malloc, free, realloc, calloc, memalign, posix_memalign,
// aligned_alloc, read, write, close, stdin, stdout, stderr and watch.h's watch_wait_begin(), watch_wait_end() and
// watch_progress(). The build stops and names the overlay. A static function of one of those names is the overlay's own,
// and a call to any of them from an overlay is as from anywhere. Nor does it define one of C++'s global operator new or
// delete (#1219), in any of their forms, which are the whole program's too: an overlay uses them, and a class's own
// operator new and delete are the overlay's.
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
// program whose slave runs an overlay's code or reads its data has the slave's cache purged after a load too, that of the
// same overlay after overlay_unload() as well: its data is the file's again, and the slave's lines may hold the old.
// overlay_slave_purge_set(true) makes every load do it (#1201); without it, it is the program's to do
// (cpu_cache_purge() in a job of its own). Off, as it starts, a load posts no job and a program that never calls it
// links none of the job system for it.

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
/// @brief The program has no region of that name (overlay_region_load_poll(), overlay_region_unload()).
#define OVERLAY_ERROR_REGION		(-0x308)
/// @brief overlay_load_end()'s and overlay_load_end_start()'s: no overlay_load_begin() of that overlay is waiting for
/// its end, or a later load or unload of its region dropped it.
#define OVERLAY_ERROR_BEGIN		(-0x309)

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
	/// @brief Its region's index among the program's, 0 in a program with one (#1119).
	uint32_t region;
} overlay_entry_t;

/// @brief A region of the program's, as the build lists them in the same file: the build gives the first three members,
/// and the rest are the loads' own, which no program writes. The calls below say what is in it.
typedef struct overlay_region {
	/// @brief The region's name, as OVERLAY_REGION gave it, or NULL when it gave none.
	const char *name;
	/// @brief Its first byte, 16-aligned, where every overlay of its is linked.
	uint8_t *start;
	/// @brief The byte after its last.
	uint8_t *end;
	/// @brief The overlay in it, or NULL.
	const overlay_entry_t *loaded;
	/// @brief The overlay of the load under way, in the background or between overlay_load_begin() and its end, or
	/// NULL with none.
	const overlay_entry_t *loading;
	/// @brief That load's bytes whose CRC is taken, from the region's start.
	uint32_t checked;
	/// @brief How the last load ended, or OVERLAY_ERROR_UNLOADED: what the poll gives with none under way.
	int result;
	/// @brief The CRC-8 so far of the bytes after the header.
	uint8_t crc;
	/// @brief That load's read.
	cd_read_t read;
	/// @brief Where that load is with the slave's purge (overlay_slave_purge_set()): not at it, or its job to post, or
	/// posted.
	uint8_t purge;
	/// @brief The purge's job, once posted (cpu_job_id_t).
	int32_t purge_job;
	/// @brief Who writes the region in the load under way: cd_read, the program, or nobody any more.
	uint8_t source;
} overlay_region_t;

/// @brief Reads one of the program's overlays from the disc into its region, and checks it.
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

/// @brief Has every load purge the slave SH-2's cache too, or stops it. Off until asked for.
/// @chip the slave SH-2, through the job system (cpu/job.h): a job of its own that calls cpu_cache_purge().
/// @details For a program whose slave runs an overlay's code or reads its data: the SH-2's cache has no snoop function
/// (SH7604 hardware manual 8.5.2 and 8.5.3, p.227), so the slave's lines may still hold what was in the region before.
/// With this on, the load's bytes all in and checked, and the master's cache purged, the slave is given a job that
/// purges its own, and the overlay is loaded only once that job is done: overlay_load() returns 0 after it, and
/// overlay_load_poll() gives OVERLAY_BUSY until then. It is the whole cache that is purged, what the slave had there of
/// the program's too. A load of the overlay already in the region reads nothing and posts nothing, one that fails posts
/// nothing, and overlay_unload() posts nothing: the next load that reads does.
///
/// The job goes behind what the slave already has, so:
/// - With the slave busy in a job, overlay_load() waits for that job and every other handed to it. A job that waits
///   for something the master does only after the load returns never ends, and the load with it: the program waits
///   for such a job before it loads. overlay_load_poll() doesn't wait: it gives OVERLAY_BUSY while the slave is busy,
///   and the program goes on.
/// - With the slave out of the job system's workers (cpu_jobs_workers_set()), the purge is handed to it all the same,
///   and the workers stay as the program set them.
/// - With the job system not started, this starts it (cpu_jobs_init()), which takes cpu_dual's entries: a program that
///   gives the slave work by an entry of its own (cpu_dual_slave_set()) keeps this off, and purges in its entry.
/// - A slave that has never had work from the program is given this job as any other: Janus starts it before main.
///   A program that has turned it off (SMPC's SSHOFF), or put it in ICI mode, keeps this off: the job would never run,
///   and the load never end.
///
/// With this on, the loads are the master's, outside interrupt handlers and outside a job, as the job system's calls.
/// The program may call cpu_jobs_init() itself, before this or after, but not while a load is under way.
/// @param enabled true to purge the slave's cache at every load from now on, false to leave it alone.
///
/// ### Example
/// @code{.c}
/// extern void race_slave_part(void *arg); // the overlay's, run on the slave
///
/// overlay_slave_purge_set(true);
/// if (overlay_load("RACE") == 0) {
/// 	const cpu_job_t job = { .run = race_slave_part, .where = CPU_JOB_SLAVE };
/// 	cpu_jobs_post(&job);
/// }
/// @endcode
extern void overlay_slave_purge_set(bool enabled);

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

/// @brief Starts reading one of the program's overlays into its region while the program goes on.
/// @chip CD block and the master's FRT and DMAC, as cd_read_start() (cd-block/read.h) uses them.
/// @details Queues the read of `<name>.OVL` with cd_read and returns; overlay_load_poll() ends the load. The region
/// holds no overlay from here on. The program calls cd_read_update() once a frame, and cd_read_idle() if it has an
/// idle, as for any read of its own. A load of the same overlay already under way goes on; one of another is dropped
/// for this one, if it is of the same region: those of other regions go on (#1119). The master's, as cd_read's calls.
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

/// @brief Empties an overlay's region for the program to write the overlay's bytes in it itself (#1267).
/// @chip none: nothing is read or written; a load in the background of the same region is taken back (cd_read_cancel()).
/// @details The bytes are those of `<name>.OVL` as the build made it, header and all: size of them, at the pointer
/// returned, 16-aligned, by the CPU, a DMAC, a background read (cd-block/read.h) or the slave. From here until
/// overlay_load_end(), or the poll after overlay_load_end_start(), gives 0, the region holds no overlay: overlay_loaded()
/// gives NULL, no overlay's code may be called or be running, on either CPU, and overlay_load_poll() gives OVERLAY_BUSY.
/// An overlay already in the region is emptied out of it all the same. The program writes size bytes and no more: what
/// follows the overlay in the region may be its own memory, and past the region's end is the heap or what comes after.
/// A later load or unload of the region, by any call, drops this one, and the program's writes there are the program's
/// to stop before it: a read of its own into the region is cancelled (cd_read_cancel()) first. The master's, as the
/// loads.
/// @param name The overlay's name, as saturn_add_overlay gave it.
/// @param size Where the overlay's bytes, its header included, are written: overlay_size_get()'s, 0 when there is none.
/// @return Where the bytes go, the region's start; NULL when the program has no overlay of that name, which changes
///  nothing.
///
/// ### Example
/// @code{.c}
/// // LIBRARIES bcl
/// #include <bcl.h>
///
/// extern const uint8_t level_packed[]; // the program's own file's part with ZONE1.OVL packed by `satpack lz4`
/// extern uint32_t level_packed_size;
/// extern void zone_run(void);          // the overlay's
///
/// uint32_t size;
/// void *const region = overlay_load_begin("ZONE1", &size);
///
/// if (region != NULL) {
/// 	const int32_t written = bcl_lz4_decompress(level_packed, region, level_packed_size, size);
///
/// 	if (overlay_load_end("ZONE1", (uint32_t)written) == 0) {
/// 		zone_run();
/// 	}
/// }
/// @endcode
extern void *overlay_load_begin(const char *name, uint32_t *size);

/// @brief Checks the bytes the program wrote for overlay_load_begin() and, if they are the overlay, loads it.
/// @chip none; the slave SH-2 too with overlay_slave_purge_set().
/// @details overlay_load()'s checks, by the same code: the header (magic, version, index, size), the link's build id and
/// the CRC-8 of the rest; then the calling CPU's cache purged, and the slave's if asked, waiting for it. The cache is
/// purged before the bytes are looked at too, so they may have been written past it. An error leaves the region holding
/// no overlay. The checks are with the program waiting, 65 ms for an overlay of 200 KB on the native, nearly all
/// the CRC (overlay_load_end_start() takes it in pieces). //? On the console.
/// @param name The overlay's name, the one given to overlay_load_begin().
/// @param bytes The bytes the program wrote: any count but the overlay's size is OVERLAY_ERROR_SIZE, so what a
///  decompressor returns can be passed as it is, its -1 too.
/// @return 0 when the overlay is in the region; OVERLAY_ERROR_UNKNOWN or OVERLAY_ERROR_BEGIN, which change nothing;
///  OVERLAY_ERROR_SIZE, OVERLAY_ERROR_HEADER, OVERLAY_ERROR_BUILD or OVERLAY_ERROR_CRC.
///
/// ### Example
/// @code{.c}
/// extern const uint8_t level_beta[];   // the program's own file's part with BETA.OVL as it is
///
/// uint32_t size;
/// void *const region = overlay_load_begin("BETA", &size);
///
/// memcpy(region, level_beta, size);
/// if (overlay_load_end("BETA", size) != 0) {
/// 	// The program's file is not of this build, or was damaged: the overlay's own file.
/// 	(void)overlay_load("BETA");
/// }
/// @endcode
extern int overlay_load_end(const char *name, uint32_t bytes);

/// @brief overlay_load_end() in the background: overlay_load_poll() takes the CRC in pieces and ends the load.
/// @chip none, as overlay_load_poll().
/// @details For a program that drew frames while it wrote the bytes: it then polls as after overlay_load_start(), once a
/// frame or more often, 6 KB of CRC a call, and overlay_region_load_poll() for a region that isn't the first. The bytes
/// are all in when this is called: the program writes no more in the region.
/// @param name The overlay's name, the one given to overlay_load_begin().
/// @param bytes The bytes the program wrote, as overlay_load_end()'s.
/// An overlay_load_start() of the same overlay meanwhile lets the check go on; one the program hasn't ended yet, between
/// overlay_load_begin() and here, it drops for its own read.
/// @return OVERLAY_BUSY when the check is under way; or overlay_load_end()'s OVERLAY_ERROR_UNKNOWN,
///  OVERLAY_ERROR_BEGIN or OVERLAY_ERROR_SIZE.
///
/// ### Example
/// @code{.c}
/// // The overlay from the program's own file, read in the background into the region.
/// extern fad_t level_fad;
/// extern uint32_t level_overlay_offset;
///
/// static cd_read_t read;
/// uint32_t size;
///
/// read.fad = level_fad;
/// read.offset = level_overlay_offset;
/// read.buffer = overlay_load_begin("ZONE2", &size);
/// read.length = size;
/// read.priority = CD_READ_PRIORITY_NORMAL;
/// cd_read_start(&read);
///
/// // Each frame: cd_read_update() and cd_read_idle() as for any read, until read.state is CD_READ_STATE_DONE.
/// int zone = overlay_load_end_start("ZONE2", read.bytes);
///
/// // Each frame from here on, until it isn't OVERLAY_BUSY.
/// zone = overlay_load_poll();
/// @endcode
extern int overlay_load_end_start(const char *name, uint32_t bytes);

/// @brief Whether the load overlay_load_start() or overlay_load_end_start() began has ended, and how.
/// @chip none: it takes the CRC-8 of the bytes that have come, 6 KB of them a call at most, and once they are all in
/// checks the header and purges the calling CPU's cache; the slave SH-2 too with overlay_slave_purge_set(), whose job
/// it posts and asks after without waiting for it.
/// @details Called once a frame until it gives something else than OVERLAY_BUSY. The checks are overlay_load()'s, and so
/// is what an error leaves: no overlay in the region. Between overlay_load_begin() and its end there is nothing to do
/// here, and it gives OVERLAY_BUSY.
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

/// @brief overlay_load_poll() for one of the program's regions: whether its load in the background has ended, and how.
/// @chip none, as overlay_load_poll().
/// @details Loads may be under way in several regions at once, each with its own poll, once a frame.
/// @param region The region's name, as OVERLAY_REGION gave it, or NULL for the program's first.
/// @return overlay_load_poll()'s, for that region's loads; OVERLAY_ERROR_REGION when the program has none of that name.
///
/// ### Example
/// @code{.c}
/// // The next zone's code comes in while the stage's, in the other region, runs.
/// extern void stage_frame(void); // the stage's overlay's
/// int zone = overlay_load_start("ZONE2", CD_READ_PRIORITY_NORMAL);
///
/// while (zone == OVERLAY_BUSY) {
/// 	cd_read_update();
/// 	stage_frame();
/// 	zone = overlay_region_load_poll("ZONES");
/// 	vdp1_sync();
/// 	cd_read_idle();
/// 	vdp1_sync_wait();
/// }
/// @endcode
extern int overlay_region_load_poll(const char *region);

/// @brief overlay_unload() for one of the program's regions: the overlay out of it, and its load dropped.
/// @chip none, as overlay_unload().
/// @details What is in the other regions stays, and their loads go on. With no overlay in it the whole region is the
/// program's to use as memory until the next load of one of its overlays (overlay_region_rest_get()).
/// @param region The region's name, as OVERLAY_REGION gave it, or NULL for the program's first.
/// @return 0, or OVERLAY_ERROR_REGION when the program has none of that name.
///
/// ### Example
/// @code{.c}
/// // The stage's models go where the zone's code was.
/// uint32_t size;
///
/// (void)overlay_region_unload("ZONES");
/// void *const models = overlay_region_rest_get("ZONES", &size);
/// @endcode
extern int overlay_region_unload(const char *region);

/// @brief The overlay in one of the program's regions.
/// @param region The region's name, as OVERLAY_REGION gave it, or NULL for the program's first.
/// @return overlay_loaded()'s, for that region; NULL too when the program has none of that name.
///
/// ### Example
/// @code{.c}
/// if (overlay_region_loaded("STAGE") == NULL) {
/// 	overlay_load("STAGE3D");
/// }
/// @endcode
extern const char *overlay_region_loaded(const char *region);

/// @brief The room a region has after its overlay, for the program to use as memory.
/// @chip none.
/// @details From the first cache line (16 bytes) after the overlay in the region, or after the one a load in the
/// background is reading, to the region's end; the whole region when it holds none, after a load that failed too. The
/// room is good until the next load of another of the region's overlays, which writes from the region's start: what
/// the program keeps past that one's size (overlay_size_get()) stays as it was.
/// @param region The region's name, as OVERLAY_REGION gave it, or NULL for the program's first.
/// @param size Where the room's bytes are written, 0 when there is none.
/// @return The room's first byte, or NULL when the program has no region of that name.
///
/// ### Example
/// @code{.c}
/// // A small zone's code leaves room for its own tables.
/// uint32_t size = 0;
/// uint8_t *room = NULL;
///
/// if (overlay_load("ZONE1") == 0) {
/// 	room = overlay_region_rest_get("ZONES", &size);
/// }
/// @endcode
extern void *overlay_region_rest_get(const char *region, uint32_t *size);

/// @brief What an overlay takes of its region, without loading it.
/// @chip none: the link's own number, nothing is read.
/// @param name The overlay's name, as saturn_add_overlay gave it.
/// @return Its size in bytes, its file's header included, or 0 when the program has no overlay of that name.
///
/// ### Example
/// @code{.c}
/// // Whether what the program keeps in the region's last 32 KB survives ZONE2's load.
/// const bool fits = overlay_size_get("ZONE2") <= 0x18000 - 0x8000;
/// @endcode
extern uint32_t overlay_size_get(const char *name);

/// @}

__END_DECLS

#endif /* _JANUS_KERNEL_MM_OVERLAY_H_ */
