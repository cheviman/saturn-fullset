/**
 *    Name:         cd_read_test.h
 *    Description:  The background read test's numbers (#682): what each disc does, the files it reads, and the record
 *                  it leaves in VDP2 VRAM for sdk/tests/cd_read.py. Only numbers: the script reads it too.
 *    Version:      0.6.0
 *    Created:      10-12-2026
 *    Modified:     28-12-2026 (0.6.0: the disc VIDEO, #1120);
 *                  23-12-2026 (0.5.1: the stats' blank, 24 words, #982);
 *                  21-12-2026 (0.5.0: the disc ORDER; the stats' before, aside, held and behind, 23 words, #943);
 *                  21-12-2026 (0.4.0: the disc ALT and its parts; the stats' starved, 19 words, #940);
 *                  21-12-2026 (0.3.0: the sectors copied by the DMAC: the discs CPU, its control, and WORK; the read
 *                  frames' work and draw; the stats' dma, cpu, transfer and master, 18 words; DRIVE's reads into each
 *                  memory with their lines kept in the cache, #925);
 *                  21-12-2026 (0.2.0: the stats' late, 14 words, #715);
 *                  20-12-2026 (0.2.0: the reads in the frame's idle, cd_read_idle(); the calibration timed over a whole
 *                  empty frame; the base frames' work and draw times; DRIVE's A-Bus probe, #715);
 *                  10-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CD_READ_TEST_H
#define CD_READ_TEST_H

// The discs (CDR_DISC):
//  - BG: a fixed workload draws at 60 frames a second (variable interval, #604), first CDR_BASE_FRAMES frames with no
//    read, then with the three files read in the background (cd_read_start(), queued in one frame), in the window
//    each frame's cd_read_idle() opens once its list is handed to the VDP1, with no cap but the window's time
//    (CD_READ_SECTORS_PER_UPDATE_MAX); the record has the fields each frame took, the master's free time each frame,
//    the time and the hashes. The SH-2's DMAC copies the sectors, Janus's default.
//  - CPU, BG's control for the copy (#925): the same, with the CPU copying the sectors (CD_READ_COPY_CPU).
//  - WORK: BG with no cd_read_idle() and Janus's default sectors an update, for a game with no idle to give: the
//    window is the whole frame, so the DMAC's transfers go beside the frame's work.
//  - ALT (#940): frames timed by the FRT, so they have the same shape on the native and on a console, in three parts
//    (CDR_PART_*). ALTERNATE: frames of one field and of two in turn, the first with less idle than a sector takes and
//    the second with most of a field; F300.BIN in CDR_ALTERNATE_FRAMES_MAX. HELD: every frame waits for its second
//    V blank and hands its work over just before the first, as a game held at 30 frames a second; F64.BIN in
//    CDR_HELD_FRAMES_MAX. FULL: every frame is one field with less idle than a sector takes; F64.BIN comes by
//    CD_READ_STARVED_US alone, a sector every fourth frame. Before #940 the window of a frame of two fields after one
//    of one had ended before its idle: ALTERNATE and FULL stood still after a sector at most.
//  - ORDER (#943): two readers of the drive. CUT and PASS: F1M.BIN's CDR_LOW_LENGTH bytes go straight into sound RAM at
//    a low priority, as a game's samples, with the 68000's driver running, and once CDR_HIGH_AT of them are in F64.BIN
//    is started before them, with cut in the first and without it in the second. F64.BIN must begin after a sector more
//    of the low read at most in CUT, a range at most in PASS, and the low read stand still, still READING, until it has
//    ended; then go on to its end. QUEUE: four reads of 8 KB started one after another, a low one, a normal, a high
//    and a normal, which must end as the third, the second, the fourth and the first. Before #943 each read waited for
//    all of those started before it.
//  - SYNC, BG's control: the same frames, the same files read in the same frame with cd_block_sectors_read(); it must
//    miss frames.
//  - DRIVE: a byte range of a file, a read taken back halfway, a cd_block_sectors_read() in the middle of a read, a
//    sound that plays from the disc against a read (each refuses the other), and a packed file read in the background
//    and unpacked with fs_unpack() against fs_load(); F64.BIN read into high work RAM, low work RAM and the cartridge
//    if there is one, while the master loads the lines the sectors go to again and again (#925); then the A-Bus's cost
//    to the master (cheviman/saturn-chevoz#268).
//  - VIDEO (#1120): the VDP2's and the VDP1's memory as a read's buffer, under BG's workload. The same two reads of
//    F64.BIN (all of it, at an even address; CDR_VODD_LENGTH bytes from CDR_VODD_OFFSET, at an odd one) into work RAM,
//    the control, into a VDP2 bank NBG0 shows as a bitmap (A0, whose cycle pattern leaves the CPU timings), into one no
//    screen uses and whose pattern has none (A1), and into the VDP1's texture region; and a small odd one
//    (CDR_VSMALL_LENGTH) into work RAM and into colour RAM. Each in the background (CDR_MODE_BG) and blocking, with
//    cd_read_wait() (CDR_MODE_WAIT). The program writes words of its own beside them each frame. Then the frame buffer's
//    buffers, which cd_read_start() must refuse.
#define CDR_BG			1
#define CDR_SYNC		2
#define CDR_DRIVE		3
#define CDR_CPU			4
#define CDR_WORK		5
#define CDR_ALT			6
#define CDR_ORDER		7
#define CDR_VIDEO		8

// The files cd_read.py writes: bytes nothing compresses (audio_stream.py's Lcg). 64 KB, an odd size whose last
// sector is part of one, and 999,999 bytes, the largest odd size under a MB that low work RAM's heap holds (lwram.h).
#define CDR_FILES		3
#define CDR_F64_SIZE		65536
#define CDR_F300_SIZE		300001
#define CDR_F1M_SIZE		999999
#define CDR_F64_SEED		0x0682A064UL
#define CDR_F300_SEED		0x0682A300UL
#define CDR_F1M_SEED		0x0682A1F1UL

// DRIVE's range: from this byte of F1M.BIN, this many bytes (neither a sector's multiple).
#define CDR_RANGE_OFFSET	12345
#define CDR_RANGE_LENGTH	100000
// DRIVE's read taken back once it has this many bytes, and the read in the middle of another once that one has these.
#define CDR_CANCEL_AT		200000
#define CDR_MIDDLE_AT		100000
// DRIVE's packed file (COMPRESSED): bytes of a small alphabet with short repeats, as cd_load's BIG.BIN.
#define CDR_PACKED_SIZE		131072
#define CDR_PACKED_SEED		0x0682B16BUL

// LONG.QOA, audio_stream.py's: DRIVE plays it from the disc to see a read refused, and a play refused.
#define CDR_LONG_SAMPLES	250007
#define CDR_LOOP_START		41237

// The workload, each frame of BG and SYNC: the master turns CDR_WORK_LOOPS times in a loop of its own, and the VDP1
// draws CDR_POLYGONS polygons of CDR_POLYGON_SIZE dots a side. The two go one after the other in a field: the master
// submits the list, the VDP1 draws it, and the frame buffers change at the first V blank after its end (libgame2d's
// frame.c), so both must end before VBLANK-IN for a frame a field. The native's first run (10-12-2026) had 40,000
// turns and squares of 48: two fields a frame with no read. The console's run of 12-12-2026 drew the base frames a
// field each too, with about 6.9 ms of the field free (from its turns, the screen had no turn's time) against the
// native's 7.7 (#715): the record's base frames now say, the work's and the draw's times splitting the difference.
#define CDR_WORK_LOOPS		24000
#define CDR_POLYGONS		48
#define CDR_POLYGON_SIZE	32

// The frames: BG's and SYNC's with no read first, and the most a disc waits for its reads.
#define CDR_BASE_FRAMES		60
#define CDR_READ_FRAMES_MAX	1200
#define CDR_DRIVE_FRAMES_MAX	900
// What BG must reach of a 2x drive's 150 sectors a second, in percent, from its first read's start to its last read's
// end: three files, so three seeks among the sectors. //? Set from the native's first run (docs/decisions.md, #682).
#define CDR_DRIVE_SECTORS_PER_SECOND	150
#define CDR_THROUGHPUT_MIN_PERCENT	80

// ALT's parts. A field's microseconds (263 lines of 1708 cycles at 26.8741 MHz, 313 at 26.6875); what the short work
// leaves of its field, less than the answer to one command takes on the native (333 us) and than a transfer does on
// the console; and how far past the field the long work goes.
#define CDR_PART_ALTERNATE	0
#define CDR_PART_HELD		1
#define CDR_PART_FULL		2
#define CDR_PARTS		3
#define CDR_FIELD_US_NTSC	16715
#define CDR_FIELD_US_PAL	20032
#define CDR_SHORT_LEFT_US	300
#define CDR_LONG_OVER_US	1000
// The frames each part may take. ALTERNATE's 147 sectors take a 2x drive about 40 of its frames and its seek; the
// starved reads' one sector every 60 ms would give 45 in 120. HELD's 32 take 7 and the seek; starved, 20 in 40.
// FULL's 32 take 129 at a sector every fourth frame (60 Hz); in fewer than the least here some came before their time.
#define CDR_ALTERNATE_FRAMES_MAX	120
#define CDR_HELD_FRAMES_MAX	40
#define CDR_FULL_FRAMES_MAX	160
#define CDR_FULL_FRAMES_MIN	124

// ORDER's parts that have two readers. CUT is the first, so that the stats' held is its wait before it is PASS's.
#define CDR_ORDER_CUT		0
#define CDR_ORDER_PASS		1
#define CDR_ORDERS		2
// The low read: from this byte of F1M.BIN, this many, 128 sectors of which the first and the last are only partly its
// own. Its offset is even and no multiple of four, so the sectors land on words and not on longwords, and its length is
// odd, so its last word is half its own. It goes to sound RAM from this byte, the upper half, away from the driver.
#define CDR_LOW_OFFSET		1002
#define CDR_LOW_LENGTH		259999
#define CDR_LOW_AT		0x40000
// What the words around it hold before it, and must hold after.
#define CDR_LOW_GUARD		0xA55A
// The low read's bytes when the high one is started, and the most sectors it may take from then to the high one's
// first: the one under way in CUT, CD_READ_RANGE_SECTORS in PASS (main.c checks it is Janus's).
#define CDR_HIGH_AT		16384
#define CDR_CUT_SECTORS		1
#define CDR_PASS_SECTORS	64
// QUEUE's reads, their bytes, and the order they must end in, a digit a read.
#define CDR_QUEUE_READS		4
#define CDR_QUEUE_LENGTH	8192
#define CDR_QUEUE_ORDER		0x3241
// The most frames a part may take. The 160 sectors of CUT and of PASS take a 2x drive 64 and four seeks.
#define CDR_ORDER_FRAMES_MAX	400
// What the stats must count: a read that went first in CUT and in PASS and three in QUEUE; and one set aside in CUT and
// in PASS (QUEUE's four are queued before the first has begun).
#define CDR_ORDER_BEFORE	5
#define CDR_ORDER_ASIDE		2

// The record, where tests/audio_stream and cd_load have theirs: VDP2 VRAM from this offset, 32-bit words.
#define CDR_RECORD_OFFSET	0x5E000
#define CDR_MAGIC		0x43445244UL
#define CDR_DONE		0x444F4E45UL
#define CDR_W_MAGIC		0
#define CDR_W_DISC		1
#define CDR_W_DONE		2
// The first result that wasn't what it should, as the line in main.c, or 0.
#define CDR_W_FAILED		3
// cd_read_stats_t, in its order, at the disc's end.
#define CDR_W_STATS		4
#define CDR_STATS_WORDS		24
// BG's and SYNC's frames: before the reads, the frames, the master's free time each frame (CDR_W_*_IDLE_*: turns of
// the wait for the sync, min and sum), and the fields.
#define CDR_W_BASE_FRAMES	(CDR_W_STATS + CDR_STATS_WORDS)
#define CDR_W_BASE_IDLE_MIN	(CDR_W_BASE_FRAMES + 1)
#define CDR_W_BASE_IDLE_SUM	(CDR_W_BASE_FRAMES + 2)
#define CDR_W_BASE_FIELDS	(CDR_W_BASE_FRAMES + 3)
// From the frame the reads start to the frame they have all ended.
#define CDR_W_FRAMES		(CDR_W_BASE_FRAMES + 4)
#define CDR_W_FIELDS		(CDR_W_FRAMES + 1)
#define CDR_W_MISSED		(CDR_W_FRAMES + 2)
#define CDR_W_FIELDS_MAX	(CDR_W_FRAMES + 3)
#define CDR_W_IDLE_MIN		(CDR_W_FRAMES + 4)
#define CDR_W_IDLE_SUM		(CDR_W_FRAMES + 5)
// The reads' time, from the first's start to the last's end, in microseconds (cpu_perf), and their sectors.
#define CDR_W_READ_US		(CDR_W_FRAMES + 6)
#define CDR_W_READ_SECTORS	(CDR_W_FRAMES + 7)
// A turn of the wait, timed over an empty frame's whole wait, from the change before it to its own: its turns and
// their microseconds (cpu_perf), interrupts included as in every frame's wait. Their ratio makes the free time's turns
// microseconds. No count is asked of it (#715: a fixed 8,000 turns didn't fit the wait on the console).
#define CDR_W_CALIBRATE_US	(CDR_W_FRAMES + 8)
#define CDR_W_CALIBRATE_TURNS	(CDR_W_FRAMES + 9)
// The most the calibration's wait may take: a field (16.7 ms in NTSC, 20 in PAL) and its handlers, short of two.
#define CDR_CALIBRATE_US_MAX	25000
// The base frames' work, summed: the master's loop (_work), and the list built, sent and synced (_draw, vdp1_sync).
#define CDR_W_BASE_WORK_US	(CDR_W_FRAMES + 10)
#define CDR_W_BASE_DRAW_US	(CDR_W_FRAMES + 11)
// The same of the frames the reads went on in (BG, CPU and WORK; 0 in SYNC): what they took of the work beside them.
#define CDR_W_READ_WORK_US	(CDR_W_FRAMES + 12)
#define CDR_W_READ_DRAW_US	(CDR_W_FRAMES + 13)
// Each file's hash, bytes, state and the frame of the window it ended in (CDR_FILE_WORDS each).
#define CDR_W_FILES		(CDR_W_FRAMES + 14)
#define CDR_FILE_HASH		0
#define CDR_FILE_BYTES		1
#define CDR_FILE_STATE		2
#define CDR_FILE_FRAME		3
#define CDR_FILE_WORDS		4
// The FRT's counts a millisecond (cpu_frt_count_1ms_get()): the stats' frt in time.
#define CDR_W_FRT_1MS		(CDR_W_FILES + CDR_FILES * CDR_FILE_WORDS)
// DRIVE's results.
#define CDR_W_DRIVE		(CDR_W_FRT_1MS + 1)
#define CDR_D_RANGE_HASH	0
#define CDR_D_RANGE_STATE	1
#define CDR_D_CANCEL_STATE	2
#define CDR_D_CANCEL_BYTES	3
#define CDR_D_AFTER_HASH	4
#define CDR_D_AFTER_STATE	5
#define CDR_D_MIDDLE_RET	6
#define CDR_D_MIDDLE_HASH	7
#define CDR_D_BIG_HASH		8
#define CDR_D_BIG_STATE		9
#define CDR_D_YIELDED		10
#define CDR_D_STREAM_PLAY	11
#define CDR_D_START_STREAM	12
#define CDR_D_START_AFTER	13
#define CDR_D_PLAY_BUSY		14
#define CDR_D_PACKED_STATUS	15
#define CDR_D_PACKED_HASH	16
#define CDR_D_LOAD_STATUS	17
#define CDR_D_LOAD_HASH		18
#define CDR_D_DONE_CALLS	19
// The A-Bus probe (cheviman/saturn-chevoz#268): the FRT's counts CDR_PROBE_READS word reads take, with every
// interrupt masked, of a word in the cache (the loop's own cost), of high work RAM through the cache-through
// partition (the control: the native's figure for it is the console's), and of the CD block's HIRQ on the A-Bus.
#define CDR_D_PROBE_CACHED	20
#define CDR_D_PROBE_WRAM	21
#define CDR_D_PROBE_HIRQ	22
// F64.BIN read into each memory (CDR_MEMORY_*) with its lines kept in the cache (#925): the words that, once the read
// said they were in, the cache gave otherwise than the memory (0 is right), and the file's hash through the cache. Then
// the cartridge's bytes of DRAM, 0 with none: its two words stay 0 and its read isn't made.
#define CDR_D_MEMORIES		23
#define CDR_MEMORY_HWRAM	0
#define CDR_MEMORY_LWRAM	1
#define CDR_MEMORY_CART		2
#define CDR_MEMORIES		3
#define CDR_MEMORY_STALE	0
#define CDR_MEMORY_HASH		1
#define CDR_MEMORY_WORDS	2
#define CDR_D_CART_SIZE		(CDR_D_MEMORIES + CDR_MEMORIES * CDR_MEMORY_WORDS)
#define CDR_DRIVE_WORDS		(CDR_D_CART_SIZE + 1)
// The reads DRIVE makes with a done, without the cartridge's: the range, the read taken back, the one after it, the one
// with the read in its middle, the small one, the packed one, and the two work RAMs'.
#define CDR_DRIVE_DONE_CALLS	8
// ALT's parts, CDR_PART_WORDS each: the frames until its read ended (or the most), their fields, the read's bytes and
// state then, the buffer's hash, and the sectors taken with no window (stats.starved).
#define CDR_W_PARTS		(CDR_W_DRIVE + CDR_DRIVE_WORDS)
#define CDR_PART_FRAMES		0
#define CDR_PART_FIELDS		1
#define CDR_PART_BYTES		2
#define CDR_PART_STATE		3
#define CDR_PART_HASH		4
#define CDR_PART_STARVED	5
#define CDR_PART_WORDS		6
// ORDER's CUT and PASS, CDR_OPART_WORDS each: the low read's bytes when the high one was started, when it had its first
// bytes and when it ended; the low one's state then; the frames from the high one's start to its end; the stats' held
// after the part; the high read's hash, the low one's, its state at its end, whether the words around it are as they
// were, and the DMAC's time for one of the low read's last sectors, into sound RAM, in the FRT's counts (the stats'
// transfer). Then QUEUE's order, and whether its bytes are the ones a blocking read gives.
#define CDR_W_ORDER		(CDR_W_PARTS + CDR_PARTS * CDR_PART_WORDS)
#define CDR_OPART_FROM		0
#define CDR_OPART_BEGAN		1
#define CDR_OPART_ENDED		2
#define CDR_OPART_STATE_THEN	3
#define CDR_OPART_FRAMES	4
#define CDR_OPART_HELD		5
#define CDR_OPART_HIGH_HASH	6
#define CDR_OPART_LOW_HASH	7
#define CDR_OPART_LOW_STATE	8
#define CDR_OPART_GUARD		9
#define CDR_OPART_TRANSFER	10
#define CDR_OPART_WORDS		11
#define CDR_W_QUEUE_ORDER	(CDR_W_ORDER + CDR_ORDERS * CDR_OPART_WORDS)
#define CDR_W_QUEUE_SAME	(CDR_W_QUEUE_ORDER + 1)
// VIDEO's parts, CDR_VPART_WORDS each for each of its CDR_VMODES: the frames the reads took, their fields, the frames of
// more than one field (only the background's), the time in microseconds (cpu_perf), the hashes of the two reads' bytes as
// the SH-2 reads them back in words (the second 0 where a part has one), whether the bytes around them held, whether the
// program's words are its last ones, the reads' states (both DONE: 3) and the stats' cost after them, in the FRT's
// counts. Then the VDP1's texture region's address, and what cd_read_start() gave for each of CDR_REFUSALS buffers.
#define CDR_VPART_WRAM		0
#define CDR_VPART_SHOWN		1
#define CDR_VPART_HIDDEN	2
#define CDR_VPART_VDP1		3
#define CDR_VPART_WRAM_SMALL	4
#define CDR_VPART_CRAM		5
#define CDR_VPARTS		6
#define CDR_MODE_BG		0
#define CDR_MODE_WAIT		1
#define CDR_VMODES		2
#define CDR_VPART_FRAMES	0
#define CDR_VPART_FIELDS	1
#define CDR_VPART_MISSED	2
#define CDR_VPART_US		3
#define CDR_VPART_HASH		4
#define CDR_VPART_HASH_ODD	5
#define CDR_VPART_GUARD		6
#define CDR_VPART_OWN		7
#define CDR_VPART_STATE		8
#define CDR_VPART_COST		9
#define CDR_VPART_WORDS		10
#define CDR_W_VIDEO		(CDR_W_QUEUE_SAME + 1)
#define CDR_W_VIDEO_TEXTURE	(CDR_W_VIDEO + CDR_VPARTS * CDR_VMODES * CDR_VPART_WORDS)
#define CDR_W_VIDEO_REFUSALS	(CDR_W_VIDEO_TEXTURE + 1)
// The buffers of the refusals: the frame buffer's first byte; VRAM's last 16 bytes and 16 past them; the frame buffer by
// the cached address; and the one that ends where the frame buffer begins, which is taken (and released at once).
#define CDR_REFUSALS		4
// The odd read's first byte in F64.BIN and its length, and the small one's: neither a sector's nor a word's multiple.
#define CDR_VODD_OFFSET		1001
#define CDR_VODD_LENGTH		8191
#define CDR_VSMALL_LENGTH	999
// Where each read goes from its part's buffer: the whole file at 0 and the odd one here (an odd address), the small one
// from byte 1; and where the program writes its CDR_VOWN_WORDS words of its own.
#define CDR_VODD_AT		0x10001
#define CDR_VSMALL_AT		1
#define CDR_VOWN_AT		0x13000
#define CDR_VOWN_SMALL_AT	0x600
#define CDR_VOWN_WORDS		16
// What a buffer holds before its reads, and must hold around them after.
#define CDR_VFILL		0xA5A5
#define CDR_VGUARD_BYTES	16
#define CDR_RECORD_WORDS	(CDR_W_VIDEO_REFUSALS + CDR_REFUSALS)
#define CDR_PROBE_READS		4096

// The values of Janus's enums and statuses the record holds, for cd_read.py (main.c checks they are Janus's):
// cd_read_state_t's, codec_stream_state_t's PLAYING, cd_read_start()'s and codec_stream_play()'s refusals.
#define CDR_STATE_QUEUED	1
#define CDR_STATE_READING	2
#define CDR_STATE_DONE		3
#define CDR_STATE_CANCELLED	4
#define CDR_STATE_FAILED	5
#define CDR_STREAM_PLAYING	2
#define CDR_ERROR_STREAM	(-2)
#define CDR_ERROR_BUSY		(-6)

// FNV-1a over 32-bit words, for the files; a file's last word has zeros after its last byte (audio_stream's).
#define CDR_FNV_OFFSET		0x811C9DC5UL
#define CDR_FNV_PRIME		0x01000193UL

#endif /* CD_READ_TEST_H */
