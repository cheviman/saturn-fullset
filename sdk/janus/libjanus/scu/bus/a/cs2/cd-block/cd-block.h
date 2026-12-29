/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#ifndef _JANUS_CD_BLOCK_H_
#define _JANUS_CD_BLOCK_H_

/// @file
/// @brief CD block: disc reads, sector size, read and service hooks, and audio track playback.

#include <stdbool.h>
#include <stdint.h>

#include <cpu/dmac.h>

#include <cd-block/cmd.h>

/// @brief The logical block size of the CD file system: 2048 bytes.
#define CDFS_SECTOR_SIZE (2048U)

__BEGIN_DECLS

/**
 * Initialize the cd block subsystem.
 *
 * It resets the CD block: every partition is emptied, and the filters and the drive's connection are as at power on.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_init();
/// if (ret != 0) {
/// 	// handle failure: ret is a negative CD block status
/// }
/// @endcode
extern int cd_block_init(void);

/**
 * Whether cd_block_init() has returned 0 since the program started. open() (fopen()) calls cd_block_init() only when
 * it hasn't, so a program that set the CD block up, or keeps sectors in it, doesn't lose them to its first open()
 * (#394, Sebastian Toyos, 01-12-2026), and one that never calls cd_block_init() still reads files.
 */
/// @return true if cd_block_init() has returned 0, false otherwise.
///
/// ### Example
/// @code{.c}
/// if (!cd_block_initialized()) {
/// 	int ret = cd_block_init();
/// 	if (ret != 0) {
/// 		// handle failure
/// 	}
/// }
/// @endcode
extern bool cd_block_initialized(void);

/**
 * The CD block off and on (#902, Sebastian Toyos, 20-12-2026): the SMPC's CDOFF holds the block and CDON lets it come
 * up again from its power-on state (ST-169-R1, p. 27-28). Measured on the console's own block (#280, #651): held,
 * its registers read FFFF and it takes no command; after CDON they read 0 for about 25 fields, then the block shows
 * its signature ("CDBLOCK" in CR1-CR4) with its buffer, partitions and filters empty, and with a disc in the drive
 * the drive paused 184-190 fields after CDON. It has forgotten the disc's authentication too: a read gets no data
 * sector until Auth Device (E0H) runs again (#651).
 *
 * Janus uses them for a SAROO's switch to the console's own drive and back (saroo.h).
 */
/// @brief Returned by cd_block_on() when the block shows no signature, raises no CMOK, its drive doesn't settle or
/// Auth Device doesn't end, in its bound; and by cd_block_sector_read(), cd_block_sectors_read(),
/// cd_block_bytes_read() and cd_block_ahead_read() when a sector doesn't come in its bound (#911, #975).
#define CD_BLOCK_ERROR_TIMEOUT		(-0x110)

/// @brief Returned by a command that moves data or takes sectors while a posted sector's transfer is open
/// (cd_block_transfer_data_post()): it wasn't sent (#951).
#define CD_BLOCK_ERROR_POSTED		(-0x111)
/// @brief cd_block_status_last_get(): CR1 holds no status.
#define CD_BLOCK_STATUS_NONE		(-0x112)

/// @brief Holds the CD block: the SMPC's CDOFF.
/// @details The block's state goes, what cd_block_init() set up and any sector it kept included, and it takes no
/// command until cd_block_on(): reads, the file system's and fopen()'s too, fail meanwhile.
/// @chip SMPC (CDOFF, COMREG and SF), CD block
///
/// ### Example
/// @code{.c}
/// cd_block_off();
/// // ... the block is held: its registers read FFFF
/// int ret = cd_block_on();
/// @endcode
extern void cd_block_off(void);

/**
 * Brings the CD block up and waits until it can read: when its registers read FFFF (held by CDOFF), the SMPC's CDON
 * and a wait for its signature; then a wait for CMOK, bounded (cd_block_init() waits for it with none),
 * cd_block_init(), and Get Status until the drive is no longer busy, seeking or retrying; then, after a CDON, Auth
 * Device (E0H) and the drive's wait again, so data sectors reach the filters as after the BIOS's boot (#651). The
 * disc's type is cd_block_cmd_auth_check()'s after it (an audio CD's is 1). A block that already runs only gets the
 * wait for CMOK, cd_block_init() and the wait for its drive: CDON changes nothing on it (#280), and it kept its disc's
 * authentication.
 *
 * It takes about 8 s with an original disc on the console: the drive paused 184-190 fields after CDON and Auth
 * Device ended 268-283 fields after it was sent (#651). With a music CD it took 236-660 fields, 4-11 s, and left the
 * drive paused at FAD 150; with no disc it returned -CD_STATUS_NO_DISC in 216-217 fields (saroo_cd 0.1.1 to 0.1.3
 * through saroo_cd_block_console(), #903). Sometimes the console's drive never leaves BUSY after CDON, and it returns
 * CD_BLOCK_ERROR_TIMEOUT (#909). //? With the tray open, not measured on the console.
 */
/// @return 0 when the drive settled with a disc (PAUSE or STANDBY, or PLAY or SCAN on a block that was up and
///  playing), -CD_STATUS_NO_DISC or -CD_STATUS_OPEN when it has none, CD_BLOCK_ERROR_TIMEOUT when the signature,
///  CMOK, the drive or Auth Device didn't come in their bound, -1 when the block stayed busy to a command, or another
///  negative CD block status (-CD_STATUS_REJECT for a refused one).
/// @chip SMPC (CDON), CD block (CR1-CR4, HIRQ; Get Status, Auth Device), VDP2 (TVSTAT, the fields counted)
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_on();
/// if (ret == -CD_STATUS_NO_DISC) {
/// 	// the drive is empty
/// }
/// @endcode
extern int cd_block_on(void);

/**
 * Return if the cd block is busy for commands (HIRQ & CMOK) == false
 */
/// @return true when the CD block is busy for commands ((HIRQ & CMOK) == 0), false otherwise.
///
/// ### Example
/// @code{.c}
/// if (cd_block_busy()) {
/// 	// wait for the CD block to become ready before sending a command
/// }
/// @endcode
extern bool cd_block_busy(void);

/**
 * The drive's status as the CD block last said it, without sending a command (#1205, Sebastian Toyos, 29-12-2026):
 * one 16-bit read of CR1, so a game can look once a field, with a background read going on too (cd-block/read.h).
 * The CD block writes its periodic report there by itself, about once a sector's time, and only after the last
 * command's answer was read; a command's answer has the drive's status in the same place, and between the two the
 * status is the last the block gave. A report has CD_STATUS_PERI in its status byte, an answer doesn't, and answer
 * says which it was. While commands follow one another, as during a read, most looks find an answer: in
 * sdk/tests/cd_lid about 1 look in 8 found a report, with up to 32 fields between two.
 *
 * With the lid open or the disc out it gives CD_STATUS_OPEN or CD_STATUS_NO_DISC, within a second in the emulator
 * (sdk/tests/cd_lid). An answer not yet collected (cd_block_cmd_post()) stays in CR1, its status with it, until it is.
 *
 * //? The console's reports with the lid opened by hand aren't measured: the emulator's, and Mednafen's (cdb.c,
 * MakeReport), are what this follows. No manual in our set describes the CD block's replies.
 */
/// @param answer When not NULL, set to whether CR1 held a command's answer and not a periodic report.
/// @return The status code (CD_STATUS_BUSY to CD_STATUS_FATAL), or CD_BLOCK_STATUS_NONE when CR1 holds none: a
///  refused command's answer, or what a block held by cd_block_off() reads. A block that just came up reads busy, as
///  an answer.
///
/// ### Example
/// @code{.c}
/// const int status = cd_block_status_last_get(NULL);
/// if (status == CD_STATUS_OPEN || status == CD_STATUS_NO_DISC) {
/// 	// the lid was opened, or the disc taken out
/// }
/// @endcode
extern int cd_block_status_last_get(bool *answer);

/**
 * Bypass copy protection (by using JHL and CyberWarriorX exploit).
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_security_bypass();
/// if (ret != 0) {
/// 	// handle failure: ret is a negative CD block status
/// }
/// @endcode
extern int cd_block_security_bypass(void);

/**
 * Transfer data from CD-block buffer to memory.
 *
 * One sector for each Get Then Delete Sector Data (0x63), however long the buffer: a SAROO may give old bytes
 * for a command of several (#392). The sectors must be in the buffer already.
 *
 * @param offset        Offset from current FAD.
 * @param buffer_number Number of buffer to start reading.
 * @param output_buffer Buffer where data will be recorded.
 * @param buffer_length Size of the buffer where data will be recorded.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// // after the sector was read into the CD block's buffer 0
/// static uint8_t sector[CDFS_SECTOR_SIZE];
/// if (cd_block_transfer_data(0, 0, sector, CDFS_SECTOR_SIZE) != 0) {
/// 	// the transfer failed
/// }
/// @endcode
extern int cd_block_transfer_data(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t buffer_length);

/**
 * Transfer data from CD-block buffer to memory using dmac.
 *
 * One sector for each Get Then Delete Sector Data (0x63), however long the buffer: a SAROO may give old bytes
 * for a command of several (#392). The sectors must be in the buffer already.
 *
 * @param offset        Offset from current FAD.
 * @param buffer_number Number of buffer to start reading.
 * @param output_buffer Buffer where data will be recorded.
 * @param buffer_length Size of the buffer where data will be recorded.
 * @param ch            DMA channel to be used on the transfer.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// @note The buffer's lines are purged from the calling CPU's cache, not from the other's.
///
/// ### Example
/// @code{.c}
/// uint8_t sector[CDFS_SECTOR_SIZE];
/// // the buffer's first sector, cd_block_sector_read's way, over CPU-DMAC channel 1
/// if (cd_block_transfer_data_dmac(0, 0, sector, sizeof sector, 1) != 0) {
/// 	// a negative CD block status
/// }
/// @endcode
extern int cd_block_transfer_data_dmac(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t buffer_length, cpu_dmac_channel_t ch);

/**
 * A sector's transfer in three calls (#951), so the program works while the CD block answers:
 * cd_block_transfer_data_post() sends Get Then Delete Sector Data for one sector, cd_block_transfer_data_take()
 * reads its answer, waits for DRDY, moves the words and sends End Data Transfer, and cd_block_transfer_data_end()
 * reads that one's. The wait for DRDY alone, as cd_block_transfer_data() (#821). Meanwhile other commands may be sent,
 * from an interrupt handler too (cd_block_cmd_sector_number_post()); those that move data or take sectors return
 * CD_BLOCK_ERROR_POSTED until the transfer is ended. One posted command at a time, and not for the slave SH-2.
 *
 * @param offset        Offset from current FAD.
 * @param buffer_number The partition whose sector is taken.
 */
/// @return 0 when sent, -1 when the block is busy or a posted command wasn't collected.
///
/// ### Example
/// @code{.c}
/// static uint8_t sector[CDFS_SECTOR_SIZE];
/// if (cd_block_transfer_data_post(0, 0) == 0) {
/// 	// ... work
/// 	if (cd_block_transfer_data_take(sector, CDFS_SECTOR_SIZE) == 0) {
/// 		// ... work
/// 		int ret = cd_block_transfer_data_end();	// 0: the sector is out of the partition
/// 	}
/// }
/// @endcode
extern int cd_block_transfer_data_post(uint16_t offset, uint16_t buffer_number);

/// @brief The posted sector's words into output_buffer, and End Data Transfer sent: the second call of a transfer in
/// three (cd_block_transfer_data_post()). On a failure the transfer is over.
/// @param output_buffer Where the sector's bytes go.
/// @param length Its bytes to move, 1 to CDFS_SECTOR_SIZE.
/// @return 0, or the posted command's failure as cd_block_transfer_data() returns it: -1, a status with WAIT or
/// REJECT, or 0xAA when DRDY never came.
///
/// ### Example
/// @code{.c}
/// static uint8_t sector[CDFS_SECTOR_SIZE];
/// int ret = cd_block_transfer_data_take(sector, CDFS_SECTOR_SIZE);
/// @endcode
extern int cd_block_transfer_data_take(uint8_t *output_buffer, uint32_t length);

/// @brief Reads End Data Transfer's answer and clears DRDY: the third call of a transfer in three
/// (cd_block_transfer_data_post()).
/// @return 0, or -1 or a status with WAIT or REJECT: the sector may still be in the partition.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_transfer_data_end();
/// @endcode
extern int cd_block_transfer_data_end(void);

/**
 * Read a sector to a memory location. This function initialize and spins the
 * disk to retrieve data.
 *
 * @param fad           FAD to start reading from.
 * @param output_buffer Buffer where data will be recorded.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// fad_t fad = 0;
/// uint8_t sector[CDFS_SECTOR_SIZE];
/// if (cd_block_sector_read(fad, sector) != 0)
/// 	return;	// negative: a CD block status
/// @endcode
extern int cd_block_sector_read(fad_t fad, void *output_buffer);

/**
 * Read multiple sectors to a memory location. This function initialize and
 * spins the disk to retrieve data.
 *
 * One Play for all the sectors, one Get Then Delete Sector Data for each (#392). Since #911 (Sebastian Toyos,
 * 21-12-2026) a command the block answers with WAIT is asked again (#821), the wait for each sector is bounded (900
 * fields, CD_BLOCK_ERROR_TIMEOUT), and output_buffer may be at an odd address. Of a length that isn't whole sectors,
 * the last sector's first bytes only are written.
 *
 * @param output_buffer Buffer where data will be recorded.
 * @param length        Length of buffer in bytes.
 * @param fad           FAD to start reading from.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// fad_t fad = 0;
/// uint8_t buffer[4 * CDFS_SECTOR_SIZE];
/// if (cd_block_sectors_read(fad, buffer, sizeof(buffer)) != 0)
/// 	return;
/// @endcode
extern int cd_block_sectors_read(fad_t fad, void *output_buffer, uint32_t length);

/**
 * Bytes of the sectors from fad, from offset on, with one Play for all the sectors they touch: what read() (fread())
 * takes a file's bytes with (#911, Sebastian Toyos, 21-12-2026). Before it, read() played each sector alone, which is
 * a seek a sector: 1,385 sectors read in one fread() took about 94 s on the native and over a minute on a console with
 * a SAROO.
 *
 * The sectors whose bytes are all asked for go straight to buffer; the first, when the bytes start inside it, and the
 * last go through sector, which ends holding the last one whole, so the next read of that sector needs no command.
 * buffer may be at any address (cd_block_transfer_data() takes an odd one a byte at a time); sector at an even one.
 * Every Get Then Delete Sector Data asks for one sector (#392); one the block answers with WAIT is asked again (#821);
 * the wait for each sector is bounded (900 fields).
 *
 * While a read hook is set (cd_block_read_hook_set()) the hook reads instead, in at most three calls: the first
 * sector into sector when the bytes start inside it, those between into buffer, the last into sector.
 *
 * @param fad    FAD of the file's first sector, or of any sector before the bytes.
 * @param offset Where the bytes start, in bytes from fad's sector's start: may be past it.
 * @param buffer Where the bytes go, length of them.
 * @param length How many bytes, more than 0.
 * @param sector A sector's room (CDFS_SECTOR_SIZE bytes, at an even address): on return 0, the last sector whole.
 */
/// @return 0 on success; CD_BLOCK_ERROR_TIMEOUT when a sector didn't come in its bound; else a CD block status, or
///  the hook's error. After an error what buffer and sector hold is undefined.
/// @chip CD block (Set Sector Length, Reset Selector, Set CD Device Connection, Play Disc, Get Sector Number, Get Then
///  Delete Sector Data, End Data Transfer), VDP2 (TVSTAT or the V counter, the fields counted)
///
/// ### Example
/// @code{.c}
/// extern fad_t fad; // the program's own, the file's first sector
/// _Alignas(4) static uint8_t sector[CDFS_SECTOR_SIZE];
/// uint8_t record[5000];
/// // 5,000 bytes 1,234,567 bytes into the file whose first sector is fad
/// if (cd_block_bytes_read(fad, 1234567, record, sizeof(record), sector) != 0)
/// 	return;
/// @endcode
extern int cd_block_bytes_read(fad_t fad, uint32_t offset, void *buffer, uint32_t length, void *sector);

/**
 * A piece of a file that is read in pieces, in order, with the drive left reading on for the next ones (#1023, Sebastian
 * Toyos, 24-12-2026). The reads above end their Play with the piece, and the drive pauses: on the console's drive the
 * next piece then waits some 131 ms for it to read again, as long as 19 sectors take, so a file of 304 sectors read 5 at
 * a time took 11 s where in one go it takes 2. This one's Play goes on for ahead sectors more, which wait in the CD block,
 * and the next call that begins where this one ended takes them from there: the file is read in one trip.
 *
 * What was read ahead is the reader's alone. Whatever else uses the CD block ends the trip first, by itself: another
 * read, the file system's and fopen()'s, a read in the background (cd-block/read.h), a sound or a movie from the disc
 * (libcodec's), and any command of the program's but the ones that only ask (a status, the TOC, a filter's settings) and
 * the ones on a partition other than 0. The drive is stopped and the sectors are freed, so the other finds the CD block as
 * the reads above leave it, and the next piece starts a trip again. A disc that was changed gives nothing of the one
 * before (HIRQ's DCHG). A program that writes the CD block's registers itself calls cd_block_ahead_end() first.
 *
 * It holds the CD block's partition 0, as those reads, and as many of its 200 sectors as have come and weren't asked for
 * yet: a file longer than that is read on as they are taken. read() and fread() read a file so by themselves
 * (libc/sys/file.c). With a read hook set (cd_block_read_hook_set()) nothing is read ahead: the hook reads the piece.
 *
 * @param fad    FAD of the file's first sector, or of any sector before the bytes.
 * @param offset Where the bytes start, in bytes from fad's sector's start: may be past it.
 * @param buffer Where the bytes go, length of them.
 * @param length How many bytes, more than 0. The next piece begins at the sector after the last one these touch.
 * @param sector A sector's room as cd_block_bytes_read()'s, for bytes that start or end inside a sector, or NULL: then
 *               offset is whole sectors, and of the last sector only its first bytes are written.
 * @param ahead  How many sectors after this piece's last one will be read next: the rest of the file's. 0 for none.
 */
/// @return 0 on success; CD_BLOCK_ERROR_TIMEOUT when a sector didn't come in its bound; else a CD block status, or
///  the hook's error. After an error what buffer and sector hold is undefined.
/// @chip CD block (cd_block_bytes_read()'s commands, Seek Disc and Get Status), VDP2 (TVSTAT, the fields counted)
///
/// ### Example
/// @code{.c}
/// extern fad_t fad;        // the program's own, the file's first sector
/// extern uint32_t sectors; // and how many it has
/// extern void work(const uint8_t *piece);
/// static uint8_t piece[4 * CDFS_SECTOR_SIZE];
/// for (uint32_t at = 0; at + 4 <= sectors; at += 4) {
/// 	if (cd_block_ahead_read(fad + at, 0, piece, sizeof(piece), NULL, sectors - (at + 4)) != 0)
/// 		return;
/// 	work(piece); // the drive reads on meanwhile
/// }
/// @endcode
extern int cd_block_ahead_read(fad_t fad, uint32_t offset, void *buffer, uint32_t length, void *sector, uint32_t ahead);

/// @brief Ends what cd_block_ahead_read() left the drive reading, if anything: the drive is stopped and partition 0
/// emptied (#1023).
/// @details Every function of the library does it when it must; a program calls it before it writes the CD block's
/// registers itself.
/// @chip CD block (Get Sector Number, Seek Disc, Get Status, Reset Selector)
///
/// ### Example
/// @code{.c}
/// cd_block_ahead_end();
/// // ... the drive is the program's
/// @endcode
extern void cd_block_ahead_end(void);

/**
 * What reads the disc all the time, such as a sound that plays from it (codec/stream.h), shares the drive's one
 * pickup with the reads above, and with those that go through them (the file system's, fopen's, fs_load()'s), by
 * taking their place (#17, Sebastian Toyos, 30-11-2026). While a hook is set, cd_block_sector_read() and
 * cd_block_sectors_read() call it and return what it does, 0 or an error, and do nothing else.
 *
 * They couldn't be left to run while the drive reads for something else: they connect the drive to their filter
 * before they give it their own range, so a sector of the other range that comes between the two goes to them as
 * their file's first. With no hook (NULL, as at the program's start) they read as they always have.
 */
typedef int (*cd_block_read_hook_t)(fad_t fad, void *output_buffer, uint32_t length);

/// @brief Sets the hook that replaces cd_block_sector_read() and cd_block_sectors_read().
/// @param hook The hook function, or NULL to restore normal reads.
///
/// ### Example
/// @code{.c}
/// cd_block_read_hook_set(NULL);
/// @endcode
extern void cd_block_read_hook_set(cd_block_read_hook_t hook);

/**
 * The hook set, or NULL: whose the drive is. The background reads (cd-block/read.h) don't start while another's hook
 * is set (#682, Sebastian Toyos, 10-12-2026).
 *
 * @returns The hook cd_block_read_hook_set() set last, or NULL when the reads are the CD block's own.
 *
 * ### Example
 * @code{.c}
 * extern int my_hook(fad_t fad, void *output_buffer, uint32_t length); // the program's own
 * if (cd_block_read_hook_get() == NULL) {
 * 	cd_block_read_hook_set(my_hook);
 * }
 * @endcode
 */
extern cd_block_read_hook_t cd_block_read_hook_get(void);

/**
 * What a program does for a long time with what it read, such as fs_load()'s check and unpacking of a packed file,
 * may leave what reads the disc all the time without its turn for longer than it can wait: a sound that plays from
 * the disc runs out after the time of its feed, 464 ms by default (codec/stream.h). Such work calls
 * cd_block_service() every so often, and that calls the hook that reader set, which takes its turn and returns
 * (#394, Sebastian Toyos, 01-12-2026). With no hook (NULL, as at the program's start) it does nothing.
 *
 * cd_block_service_wanted() says whether a hook is set, so the work can go its faster way when none is.
 * Not from an interrupt handler, nor from the read hook: the hook is the reader's own code.
 */
typedef void (*cd_block_service_hook_t)(void);

/// @brief Sets the hook that cd_block_service() calls to give the reader its turn.
/// @param hook The hook function, or NULL to disable servicing.
///
/// ### Example
/// @code{.c}
/// cd_block_service_hook_set(NULL);
/// @endcode
extern void cd_block_service_hook_set(cd_block_service_hook_t hook);
/// @brief Whether a service hook is set.
/// @return true when a service hook is set, false otherwise.
///
/// ### Example
/// @code{.c}
/// bool wanted = cd_block_service_wanted();
/// @endcode
extern bool cd_block_service_wanted(void);
/// @brief Calls the service hook so a long read gives the disc reader its turn.
///
/// ### Example
/// @code{.c}
/// cd_block_service();
/// @endcode
extern void cd_block_service(void);

/**
 * The CD's audio (#108): Sebastian Toyos, 23-11-2026.
 *
 * The CD block plays the disc's audio tracks by itself: their samples go straight to the SCSP's external
 * input, with no CPU work and no sound RAM. They are silent until the SCSP lets them through:
 * scsp_sound_cdda_level_set() (scsp.h), with Janus's sound driver running (scsp_sound_init()).
 *
 * There is one pickup: while a track plays the drive reads no data. A data read meanwhile
 * (cd_block_sector_read(), cd_block_sectors_read(), the file system) takes the pickup: the track stops, the
 * data is read, and the drive pauses after it; the track does not come back by itself, the program plays it
 * again, from its start (cd_block_cdda_play()) or from where it was (cd_block_cdda_place_play()). Measured in the emulator (sdk/tests/cdda); the console waits on #1-#3.
 *
 * What these return: 0, a negative CD block status (as cd_block_cmd_*), or one of these.
 */
#define CD_BLOCK_CDDA_ERROR_ARGUMENT	(-0x100)	/* a track out of 1-99, last before first, or a repeat over 15 */
/// @brief Returned when the CD block refused the command (status 0xFF).
#define CD_BLOCK_CDDA_ERROR_REJECTED	(-0x101)	/* the CD block refused the command (status 0xFF) */

/* The tracks an audio range may span. On a program's own disc track 1 is its data and the music starts at 2; on an
 * audio CD, such as a music CD in the console's own drive behind a SAROO (saroo.h, #902), it starts at 1. */
/// @brief The first audio track of a program's own disc: 2 (track 1 is the data).
#define CD_BLOCK_CDDA_TRACK_FIRST	2
/// @brief The first track of an audio CD: 1 (Red Book). cd_block_cdda_play() starts a range there only when the
/// disc's TOC says track 1 is audio (CD_BLOCK_TOC_DATA clear).
#define CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST	1
/// @brief The last playable audio track: 99.
#define CD_BLOCK_CDDA_TRACK_LAST	99

/* repeat: 0 plays the range once, 1 to 14 that many times more, CD_BLOCK_CDDA_REPEAT_FOREVER until the program
 * stops it. //? The emulator's rule (its CD block counts repeats up to 14 and never reaches 15); not measured
 * on the console. */
/// @brief Repeat value that plays the range until the program stops it: 15.
#define CD_BLOCK_CDDA_REPEAT_FOREVER	15

/// @brief Returned by cd_block_cdda_track_cue(), by cd_block_cdda_play() for a range from track 1, and by the
/// cd_block_cdda_place_*() functions, when the disc has no audio track of that number.
#define CD_BLOCK_CDDA_ERROR_ABSENT	(-0x102)

/// @brief The first track a TOC has, and so the lowest cd_block_cdda_track_cue() may name: 1 (Red Book).
#define CD_BLOCK_TOC_TRACK_FIRST	1
/// @brief The last track a TOC has, and so the highest cd_block_cdda_track_cue() may name: 99 (Red Book).
#define CD_BLOCK_TOC_TRACK_LAST		99

/* The disc's table of contents as Get TOC (02H) gives it through the data transfer register: a longword for
 * each of tracks 1 to 99, then the first track's, the last track's and the lead-out's (the emulator's Get TOC,
 * emu/src/system_bus/system_bus.cpp, _cdTranslateToc). A track's longword is its Q subchannel's CONTROL and ADR in
 * the high byte and its start's FAD in the low 24 bits, or FFFFFFFFH when the disc has no such track. //? No manual
 * in our set describes the CD block's commands (cd-block_cdda.c). */
/// @brief The longwords of the TOC: 99 tracks, the first and last track's, the lead-out's.
#define CD_BLOCK_TOC_ENTRIES		102
/// @brief A track's TOC longword when the disc has no track of that number.
#define CD_BLOCK_TOC_ABSENT		0xFFFFFFFFUL
/// @brief The data track bit of a TOC longword: CONTROL's 0100B (IEC 60908, the Q subchannel), in the high byte's
/// bits 7-4.
#define CD_BLOCK_TOC_DATA		0x40000000UL

/// @brief The disc's TOC (CD_BLOCK_TOC_ENTRIES longwords).
typedef struct cd_block_toc {
        /// @brief Tracks 1 to 99 at 0 to 98, then the first track's, the last track's and the lead-out's.
        uint32_t entries[CD_BLOCK_TOC_ENTRIES];
} cd_block_toc_t;

/**
 * Reads the disc's TOC: Get TOC (02H), its CD_BLOCK_TOC_ENTRIES longwords from the data transfer register, then
 * End Data Transfer (06H).
 */
/// @param toc Filled with the TOC.
/// @return 0, or a negative CD block status.
///
/// ### Example
/// @code{.c}
/// cd_block_toc_t toc;
/// if (cd_block_toc_get(&toc) == 0) {
/// 	uint32_t entry = toc.entries[CD_BLOCK_CDDA_TRACK_FIRST - 1]; // track 2's
/// 	bool audio = (entry != CD_BLOCK_TOC_ABSENT) && ((entry & CD_BLOCK_TOC_DATA) == 0);
/// }
/// @endcode
extern int cd_block_toc_get(cd_block_toc_t *toc);

/**
 * Puts the pickup at an audio track: ends any file transfer and data transfer the CD block has going (Abort File,
 * 75H, and End Data Transfer, 06H), reads the TOC (cd_block_toc_get()), and when the disc has track as an audio
 * track, seeks to its index 0 (Seek Disc, 11H, by track and index). A data track doesn't count.
 */
/// @param track The track, 1 to 99.
/// @return 0 when the pickup went to the track, CD_BLOCK_CDDA_ERROR_ABSENT when the disc has no audio track of
///  that number, CD_BLOCK_CDDA_ERROR_ARGUMENT for a track out of 1-99, or a negative CD block status.
///
/// ### Example
/// @code{.c}
/// if (cd_block_cdda_track_cue(CD_BLOCK_CDDA_TRACK_FIRST) == 0) {
/// 	// the head waits at track 2: cd_block_cdda_play starts it at once
/// }
/// @endcode
extern int cd_block_cdda_track_cue(uint8_t track);

/**
 * Leaves the program for the boot ROM's CD player and doesn't return: HIRQ written with 0BE1H, then Get Status
 * (00H), Initialize CD System (04H) with its parameters at 0, Abort File (75H), the slave SH-2 stopped and its
 * notification to the master cleared, and the boot ROM's CD player (bios_cd_player_execute()). The writes to the CD
 * block are what SGL's SYS_Exit makes (spec/sgl/system.md).
 *
 * A running program calls it as it is: with the slave SH-2 at work, a DMA waiting, a read under way, or from the
 * V-blank-in interrupt (spec/sgl/system.md, "The state the BIOS's CD player is entered in", #1205). What the player needs
 * is work RAM the boot ROM's own code uses, as it was left at the start: 060002D0H to 060002FFH and 06000D00H to
 * 06000D7FH. Janus puts nothing there, and a program that writes there by address gets no player.
 *
 * The slave's stop and the clear are for an emulator with no standby mode, as saturn-chevoz f3ef7547 and before (its
 * issue 387): there a notification still up (cpu_dual_master_notify()) leaves the screen black, while the console's
 * SH-2 clears it by itself as the clock changes. bios_cd_player_execute() alone doesn't make them.
 * //? Not run on the console
 *
 * ### Example
 * @code{.c}
 * cd_block_cd_player_exit();
 * @endcode
 */
__noreturn extern void cd_block_cd_player_exit(void);

/**
 * Plays tracks first to last (both included) from the first's start to the last's end, then again repeat
 * times. When it ends the drive pauses and the CD block raises PEND in HIRQ (cleared here first).
 *
 * A range from track 1 reads the disc's TOC first (cd_block_toc_get()) and plays only when track 1 is audio: an
 * audio CD's first song, where a program's own disc has its data (#902).
 */
/// @param first First audio track to play, 1 to 99: 1 on an audio CD, CD_BLOCK_CDDA_TRACK_FIRST (2) on a
///  program's own disc.
/// @param last Last audio track to play, 1 to 99, not before first.
/// @param repeat 0 plays the range once, 1 to 14 that many times more, 15 until stopped.
/// @return 0, a negative CD block status, CD_BLOCK_CDDA_ERROR_ARGUMENT when an argument is
///  out of range, CD_BLOCK_CDDA_ERROR_ABSENT when first is 1 and the disc's track 1 is data or missing, or
///  CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// int status = cd_block_cdda_play(CD_BLOCK_CDDA_TRACK_FIRST, CD_BLOCK_CDDA_TRACK_LAST, 0);
/// if (status != 0)
/// 	return;
/// // an audio CD in the drive: its first song to its last
/// status = cd_block_cdda_play(CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST, CD_BLOCK_CDDA_TRACK_LAST, 0);
/// @endcode
extern int cd_block_cdda_play(uint8_t first, uint8_t last, uint8_t repeat);

/// @brief Returned by cd_block_cdda_place_repeat() while the drive still goes to the place: call it again later.
#define CD_BLOCK_CDDA_WAIT	1

/// @brief A place inside an audio track (#1092): where cd_block_cdda_place_get() found the drive.
typedef struct cd_block_cdda_place {
	/// @brief The place's frame address, as the CD block's status report gives it.
	fad_t fad;
	/// @brief The track it is in, 1 to 99.
	uint8_t track;
} cd_block_cdda_place_t;

/**
 * Takes where the drive is in an audio track: Get Status (00H), its report's track and FAD. Called right before a
 * data read, which takes the pickup from the music, or while it plays or is paused.
 */
/// @param place Filled with the place; left as it was when the drive isn't in an audio track.
/// @return 0, CD_BLOCK_CDDA_ERROR_ABSENT when the drive is in no audio track (stopped, or in data: a read has already
///  taken it), or a negative CD block status.
///
/// ### Example
/// @code{.c}
/// cd_block_cdda_place_t place;
/// if (cd_block_cdda_place_get(&place) == 0) {
/// 	// the music was at place.fad of track place.track: read the file, then cd_block_cdda_place_play(&place)
/// }
/// @endcode
extern int cd_block_cdda_place_get(cd_block_cdda_place_t *place);

/**
 * Plays from a place inside an audio track to the track's end, once: Play Disc (10H) from the place's FAD, for the
 * sectors up to the next track's start or the lead-out's in the disc's TOC (cd_block_toc_get()). It returns once the
 * command is answered, while the drive seeks. cd_block_cdda_place_repeat() then has the whole track repeated.
 */
/// @param place The place, from cd_block_cdda_place_get() or the program's own.
/// @return 0, a negative CD block status, CD_BLOCK_CDDA_ERROR_ARGUMENT for a track out of 1-99 or a place past its
///  end, CD_BLOCK_CDDA_ERROR_ABSENT when the disc has no audio track of that number, or CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// cd_block_cdda_place_t place;
/// const bool music = (cd_block_cdda_place_get(&place) == 0);
/// static uint8_t buffer[CDFS_SECTOR_SIZE] __aligned(4);
/// cd_block_sector_read(LBA2FAD(16), buffer);
/// if (music && (cd_block_cdda_place_play(&place) == 0)) {
/// 	// the track goes on from where it was
/// }
/// @endcode
extern int cd_block_cdda_place_play(const cd_block_cdda_place_t *place);

/**
 * After cd_block_cdda_place_play(), has the whole track played again when its rest ends, repeat times. It takes a
 * second Play Disc (10H), by track, that doesn't move the pickup, and the CD block keeps the place only once the drive
 * plays: until then this returns CD_BLOCK_CDDA_WAIT and sends nothing, so a program calls it every frame until it
 * returns something else. When the rest has already ended (PEND), it plays the track from its start.
 */
/// @param place The place given to cd_block_cdda_place_play().
/// @param repeat How many times the whole track plays after its rest: 0 to 14, or CD_BLOCK_CDDA_REPEAT_FOREVER.
/// @return 0 when it is done, CD_BLOCK_CDDA_WAIT (1) to be called again, a negative CD block status,
///  CD_BLOCK_CDDA_ERROR_ARGUMENT for a repeat over 15, or CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// static cd_block_cdda_place_t place; // given to cd_block_cdda_place_play()
/// static bool going_on;               // true once it returned 0
/// // every frame:
/// if (going_on && (cd_block_cdda_place_repeat(&place, CD_BLOCK_CDDA_REPEAT_FOREVER) != CD_BLOCK_CDDA_WAIT)) {
/// 	going_on = false;
/// }
/// @endcode
extern int cd_block_cdda_place_repeat(const cd_block_cdda_place_t *place, uint8_t repeat);

/**
 * Holds the pickup where it is: the audio stops at once and the drive keeps spinning (status PAUSE). The next
 * cd_block_cdda_play() starts from its first track's start; cd_block_cdda_place_get() before or after the pause, and
 * cd_block_cdda_place_play(), go on from here.
 */
/// @return 0, a negative CD block status, or CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// int status = cd_block_cdda_pause();
/// if (status != 0) {
/// 	// status: a negative CD block status or CD_BLOCK_CDDA_ERROR_REJECTED
/// }
/// @endcode
extern int cd_block_cdda_pause(void);

/**
 * Stops the drive's motor: the audio stops (status STANDBY). The next play or read spins it up first.
 */
/// @return 0, a negative CD block status, or CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// int status = cd_block_cdda_stop();
/// if (status != 0) {
/// 	// status: a negative CD block status or CD_BLOCK_CDDA_ERROR_REJECTED
/// }
/// @endcode
extern int cd_block_cdda_stop(void);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_H_ */
