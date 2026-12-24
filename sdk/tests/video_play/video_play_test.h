/**
 *    Name:         video_play_test.h
 *    Description:  The video player test's numbers (#400): what each disc does, and the record it leaves in VDP2 VRAM
 *                  for sdk/tests/video_play.py. Only numbers: the script reads it too.
 *    Version:      0.4.0
 *    Created:      22-12-2026
 *    Modified:     24-12-2026 (0.4.0: FILM, #1024);
 *                  24-12-2026 (0.3.0: TRIPS, #1022); 24-12-2026 (0.2.0: OTHER, BUSY, FREE and PAL, #984); 22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VIDEO_PLAY_TEST_H
#define VIDEO_PLAY_TEST_H

// The discs (AVT_DISC): a video played to its end by the master, split between the two SH-2s, and by the slave; one
// stopped half way and played again; one whose reads come late (the drive is held, a control when checked as one that
// isn't); and damaged files, which must end in FAILED and not hang. AVT_CONSOLE is for a console: a video at the
// rate the player recommends, played by the master and then by both, with the figures on the screen. AVT_RGB plays
// a video of 32,768 colours, whose bitmaps take all of VRAM. AVT_OTHER reads another file, a short piece and a long
// one, while the video plays; AVT_BUSY starts a stream while the video plays, and the video while a stream does: both
// must be refused; AVT_FREE, AVT_BUSY's control, asks for the stream with the video ended. AVT_PAL is AVT_PLAY for a
// PAL console. AVT_TRIPS reads more of another file than the video can have ahead, with the least ring the player asks
// for: the drive has to go back for the video, more than once. The slave decodes in it. AVT_FILM plays a FILM movie
// (codec/film.h, #1024) and reads a short piece and a long one of a file next to it, and a long one of a file far away.
#define AVT_PLAY		1
#define AVT_CPUS		2
#define AVT_SLAVE		3
#define AVT_STOP		4
#define AVT_LATE		5
#define AVT_BROKEN		6
#define AVT_CONSOLE		7
#define AVT_RGB			8
#define AVT_OTHER		9
#define AVT_BUSY		10
#define AVT_FREE		11
#define AVT_PAL			12
#define AVT_TRIPS		13
#define AVT_FILM		14

// The video the script makes: 320x224 at 15 frames a second in 256 colours, its sound stereo noise at 44.1 kHz.
#define AVT_WIDTH		320
#define AVT_HEIGHT		224
#define AVT_FPS			15
#define AVT_FRAMES		90
#define AVT_LONG_FRAMES		150
// AVT_CONSOLE's: 20 s, with noise in the picture so that it takes all of its rate.
#define AVT_CONSOLE_FRAMES	300
// AVT_TRIPS's: 20 s, longer than its read takes.
#define AVT_TRIPS_FRAMES	300

// AVT_FILM's: 20 s, its sound of one channel at half the SCSP's rate, so each sample is two outputs.
#define AVT_FILM_WIDTH		192
#define AVT_FILM_HEIGHT		128
#define AVT_FILM_FRAMES		300
#define AVT_FILM_STEP		2
#define AVT_FILM_STRIPS		2

// The work RAM the player is given.
#define AVT_MEMORY		0xA0000
// AVT_FILM's ring: 200 KB, SaturnRingLib's player's.
#define AVT_FILM_RING		0x32000

// AVT_STOP: the fields the first play runs before it is stopped, and the fields stopped.
#define AVT_STOP_AFTER		170
#define AVT_STOPPED_FIELDS	30
// AVT_LATE: the fields playing before the drive is held, and the fields it is held: enough to run out of what was
// read ahead (in the CD block and work RAM, some 2.5 s) and of the sound in the feed.
// From field 90 the player of 0.1.1 showed a frame 3 s before its sound; from 120 it didn't (#1022).
#define AVT_LATE_BEFORE		90
#define AVT_LATE_HOLD		240
// AVT_OTHER: the fields playing before each read of OTHER.BIN, and its sectors: a short one, and one longer than a frame's
// time many times over, during both of which the sound must go on. The file's long words, from its first:
// n * STEP + FIRST, 32 bits.
#define AVT_OTHER_SHORT_AT	180
#define AVT_OTHER_SHORT		4
#define AVT_OTHER_LONG_AT	300
#define AVT_OTHER_LONG		128
#define AVT_OTHER_STEP		0x9E3779B1UL
#define AVT_OTHER_FIRST		0x53454741UL
// AVT_TRIPS: the fields playing before its read of OTHER.BIN, and its sectors: 3 s of a 2x drive alone, where the CD
// block and the ring have some 2 s of the video.
#define AVT_TRIPS_AT		180
#define AVT_TRIPS_SECTORS	384
// AVT_FILM: its reads are AVT_OTHER's, and then as long a one of FAR.BIN, whose first word is one more than
// OTHER.BIN's, with MID.BIN's sectors between the two: the console's own drive takes twice as long to get there
// (#1022).
#define AVT_FILM_FAR_AT		600
#define AVT_FILM_MID		15000
// AVT_BUSY: the fields playing before the stream is asked for, and the fields a stream plays before the video is.
#define AVT_BUSY_AT		120
#define AVT_BUSY_STREAM		30
// The fields after a video ends, and the most a play may take before the disc gives up.
#define AVT_AFTER		30
#define AVT_FIELDS_MAX		1500
#define AVT_CONSOLE_FIELDS	2400

// The record, in VDP2 VRAM-B1, where an RGB video's second bitmap has its rows under the display: the words, the state
// and figures of each play after W_PLAY, W_PLAY_WORDS each.
#define AVT_RECORD_BANK		3
#define AVT_RECORD_OFFSET	0x18000
#define AVT_RECORD_WORDS	76
#define AVT_MAGIC		0x56504C59UL
#define AVT_DONE		0x444F4E45UL
#define AVT_W_MAGIC		0
#define AVT_W_DONE		1
#define AVT_W_DISC		2
#define AVT_W_FAILED		3
#define AVT_W_PLAYS		4
// 1 on a PAL field, by TVSTAT.
#define AVT_W_PAL		5
#define AVT_W_PLAY		8
#define AVT_W_PLAY_WORDS	18
// In a play's words: the state at its end, the fields it took, then codec_video_play_stats_t's fields in order, and
// the microseconds of codec_video_play_update(): their sum over the fields, and the longest. AVT_FILM's are of
// codec_film_update(), its state in codec/video_play.h's numbers, and of the figures only those the program counts: the
// pictures, those shown, those shown past their end, the ones it wasn't given, and the latest.
#define AVT_P_STATE		0
#define AVT_P_FIELDS		1
#define AVT_P_STATS		2
#define AVT_P_US_SUM		15
#define AVT_P_US_MAX		16
// After three plays' words. AVT_OTHER's, AVT_TRIPS's and AVT_FILM's: for each read, its answer, its wrong words, its
// microseconds and the player's state after it.
#define AVT_W_OTHER		62
#define AVT_W_OTHER_WORDS	4
// AVT_BUSY's and AVT_FREE's: codec_stream_play()'s answer with the video there, whether the video went on, the stream's
// answer with nothing playing, codec_video_play_start()'s with the stream there, and whether the stream went on.
#define AVT_W_BUSY		62
#define AVT_BUSY_STREAM_ANSWER	0
#define AVT_BUSY_VIDEO_ON	1
#define AVT_BUSY_STREAM_ALONE	2
#define AVT_BUSY_VIDEO_ANSWER	3
#define AVT_BUSY_STREAM_ON	4

#endif
