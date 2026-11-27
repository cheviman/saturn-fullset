/**
 *    Name:         main.c
 *    Description:  The sound disc for the console (#13): Janus's 68000 sound driver plays, part by part, PCM samples
 *                  (16-bit and 8-bit, their level and place changed, two slots at once), a sample longer than a slot
 *                  reaches through its ring, the disc's audio track through the SCSP's external input, and a song from
 *                  a .mid and its .sf2, while the screen says what the speakers should give. Made to be heard on a
 *                  console: the bench has no audio input, so the ear is the measurement, and the screen shows what the
 *                  SH-2 can see (the driver's acknowledgements, the CD block's status).
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The parts and their order are _parts[]: each one sends its commands at its first frame, holds for its frames,
 *    and is followed by a silence so a listener can tell them apart. What each part should sound like is the
 *    manual's (TL, DIPAN, EFSDL, EFPAN) and the sounds' own (the pcm sample's tones, the stream sample's melody, the
 *    test song, and the audio track sound_console.py writes: a low triangle on its left channel and a high one on
 *    its right). The CD parts answer two //? of scsp/sound.h by ear: which of slots 16 and 17 carries the CD's
 *    sound, and which of them its left channel.
 *
 *    The results go into VDP2 VRAM bank 2 (RESULTS), where sound_console.py reads them from the native emulator's
 *    dump: dbgio's screen is in bank 3 (kernel/dbgio/devices/vdp2.c), so they disturb nothing.
 */

#include <stdint.h>
#include <stdbool.h>

#include <janus.h>

#include "tone16.h"
#include "tone8.h"
#include "long8.h"
#include "song.h"

// --- The screen: the console's cursor escape, ESC [ row ; col H, as scsp_envelope has it. AT() takes numbers only.
#define STRINGIFY_(x)			#x
#define STRINGIFY(x)			STRINGIFY_(x)
#define AT(row, col)			"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR				"\x1b[2J"
#define CLEAR_LINE			"\x1b[2K"
#define VERSION				"sound_console 0.1.0 (#13)"

// Where things go on the 40 x 28 screen (320 x 224, 8 x 8 cells).
#define ROW_TITLE			1
#define ROW_SUBTITLE			2
#define ROW_LIST			4	// the parts that sound, one a row, from here down
#define ROW_NOW				20
#define ROW_HEAR			21
#define ROW_NEXT			23
#define ROW_DRIVER			25
#define ROW_CD				26
#define ROW_COMPLETE			27
#define COL_MARK			1	// '>' on the part playing
#define COL_NUMBER			2
#define COL_LABEL			5
#define COL_STATUS			34	// "ok", or what went wrong

// --- Time. The program counts frames (vdp2_sync() a frame); 60 a second is the NTSC field's rate rounded: the
// console's is 59.82 (docs/decisions.md, #197), so a part lasts 0.3% longer there, which nobody hears.
#define FRAMES_A_SECOND			60
#define COUNTDOWN_FRAMES		(5 * FRAMES_A_SECOND)
#define BLINK_FRAMES			30	// the back screen's colour blinks this often: the program is alive
#define CD_STATUS_FRAMES		30	// the CD block's status is asked this often while a CD part plays

// --- The sounds.
// The pcm sample's tones (sdk/samples/pcm/make_tones.py): a triangle of about 459 Hz in both, 16 bits at 22050 Hz
// and 8 bits at 11025 Hz, each a whole number of periods, so a loop over all of it has no seam.
#if TONE16_BITS != 16 || TONE8_BITS != 8
#error "tone16.wav must be 16-bit and tone8.wav 8-bit"
#endif
// The stream sample's melody: longer than a slot reaches, so it plays through a ring (#175), and its last sample is
// its first again, so it loops from 0 (sdk/samples/stream/make_long.py).
#if LONG8_BITS != 8 || LONG8_SAMPLES <= SCSP_SOUND_SAMPLES_MAX
#error "long8.wav must be 8-bit and longer than SCSP_SOUND_SAMPLES_MAX"
#endif

// The slots: the tones on 0 and 1, the long sample on 2, the song from 0 up (the PCM parts have stopped by then).
#define SLOT_TONE16			0
#define SLOT_TONE8			1
#define SLOT_LONG			2
#define SLOT_SONG			0

// OCT is a 4-bit two's complement (ST-077-R2 p. 73): 0x0 to 0x7 are 0 to 7, 0x8 to 0xF are -8 to -1.
#define OCT_FIELD_RANGE			16
#define OCT_FIELD_NEGATIVE		8
#define OCT_UP				1	// an octave above the sample's own rate

// TL (ST-077-R2 p. 72, Table 4.18): 0 the loudest; bit 4 is 6.0 dB, so 10H halves the amplitude.
#define TL_FULL				0x00
#define TL_HALF				0x10

// DIPAN (ST-077-R2 p. 86, Table 4.28): 0 the centre, 0FH the right alone, 1FH the left alone.
#define PAN_CENTRE			0x00
#define PAN_RIGHT_ONLY			0x0F
#define PAN_LEFT_ONLY			0x1F

// The CD: track 2 is the audio track (track 1 the program), played until the program stops it. EFSDL 7 is 0 dB,
// 0 nothing (ST-077-R2 p. 86, Table 4.29); EFPAN as DIPAN (p. 87, Table 4.30).
#define CD_TRACK			2
#define CD_LEVEL_OFF			0
#define CD_LEVEL_FULL			SCSP_SOUND_CDDA_LEVEL_MAX

// The song's tempo in the fast part: 8.8 fixed point, 1.5 times as fast (scsp/song.h).
#define TEMPO_FAST			0x0180

// --- The commands a part sends at its first frame, in order.
typedef enum {
	CMD_NONE = 0,
	CMD_PLAY16,			// tone16 on slot, looped from its first sample, at oct, level, pan
	CMD_PLAY8,			// tone8 the same
	CMD_PLAY_LONG,			// long8 on slot, looped from its first sample, at its own rate, level, pan
	CMD_LEVEL,			// scsp_sound_level_set(slot, level, pan)
	CMD_STOP,			// scsp_sound_stop(slot)
	CMD_CD_LEVEL,			// scsp_sound_cdda_level_set(slot as the channel, level, pan)
	CMD_CD_PLAY,			// cd_block_cdda_play(CD_TRACK, CD_TRACK, CD_BLOCK_CDDA_REPEAT_FOREVER)
	CMD_CD_STOP,			// cd_block_cdda_stop()
	CMD_SONG_PLAY,			// scsp_sound_song_play(&_song, SLOT_SONG, false)
	CMD_SONG_TEMPO,			// scsp_sound_song_tempo_set(tempo)
	CMD_SONG_STOP			// scsp_sound_song_stop()
} cmd_op_t;

typedef struct {
	uint8_t op;			// cmd_op_t
	uint8_t slot;			// the slot, or for CMD_CD_LEVEL the channel (SCSP_SOUND_CDDA_LEFT or _RIGHT)
	uint8_t level;
	uint8_t pan;
	int8_t oct;
	uint16_t tempo;
} cmd_t;

#define PART_CMDS			3

// What a part should sound like, which sound_console.py checks on the native emulator's audio. The numbers are
// written into the results, so the check reads each part's kind from the run and never keeps its own copy of the
// table.
typedef enum {
	KIND_SILENT = 0,		// nothing on either side (after the release of what stopped)
	KIND_CENTRE = 1,		// the same sound on both sides
	KIND_HALF = 2,			// as the part before, at half its amplitude on both sides
	KIND_LEFT = 3,			// the part before's sound on the left side alone
	KIND_RIGHT = 4,			// on the right side alone
	KIND_PCM_MIX = 5,		// tone16 (459 Hz) on the left alone, tone8 an octave up (919 Hz) on the right alone
	KIND_CD_SIDES = 6,		// the track's low tone on the left alone, its high tone on the right alone
	KIND_CD_LOW = 7,		// the track's low tone on both sides (its left channel)
	KIND_CD_HIGH = 8,		// the track's high tone on both sides (its right channel)
	KIND_SOUND = 9			// something on both sides (the melody, the song)
} kind_t;

typedef struct {
	uint16_t frames;		// how long the part holds, from the frame its commands are sent
	uint8_t kind;			// kind_t
	const char *label;		// what plays (at most 28 characters: it goes on the list); NULL for a silence
	const char *hear;		// what the speakers should give (at most 34 characters)
	cmd_t cmds[PART_CMDS];
} part_t;

#define SILENCE_FRAMES			90
#define SILENCE_SHORT_FRAMES		60

static const part_t _parts[] = {
	{ 150, KIND_CENTRE, "tone 16-bit, centre", "a tone in both speakers",
	  { { .op = CMD_PLAY16, .slot = SLOT_TONE16, .level = TL_FULL, .pan = PAN_CENTRE, .oct = 0 } } },
	{ 150, KIND_HALF, "the same, TL 10H", "the same tone, half as loud",
	  { { .op = CMD_LEVEL, .slot = SLOT_TONE16, .level = TL_HALF, .pan = PAN_CENTRE } } },
	{ 150, KIND_LEFT, "the same, DIPAN 1FH", "the tone in the LEFT speaker only",
	  { { .op = CMD_LEVEL, .slot = SLOT_TONE16, .level = TL_FULL, .pan = PAN_LEFT_ONLY } } },
	{ 150, KIND_RIGHT, "the same, DIPAN 0FH", "the tone in the RIGHT speaker only",
	  { { .op = CMD_LEVEL, .slot = SLOT_TONE16, .level = TL_FULL, .pan = PAN_RIGHT_ONLY } } },
	{ SILENCE_FRAMES, KIND_SILENT, NULL, "silence",
	  { { .op = CMD_STOP, .slot = SLOT_TONE16 } } },
	{ 150, KIND_CENTRE, "tone 8-bit, centre", "the same tone, both speakers",
	  { { .op = CMD_PLAY8, .slot = SLOT_TONE8, .level = TL_FULL, .pan = PAN_CENTRE, .oct = 0 } } },
	{ SILENCE_FRAMES, KIND_SILENT, NULL, "silence",
	  { { .op = CMD_STOP, .slot = SLOT_TONE8 } } },
	{ 180, KIND_PCM_MIX, "16-bit left, 8-bit right", "the tone LEFT, an octave up RIGHT",
	  { { .op = CMD_PLAY16, .slot = SLOT_TONE16, .level = TL_FULL, .pan = PAN_LEFT_ONLY, .oct = 0 },
	    { .op = CMD_PLAY8, .slot = SLOT_TONE8, .level = TL_FULL, .pan = PAN_RIGHT_ONLY, .oct = OCT_UP } } },
	{ SILENCE_FRAMES, KIND_SILENT, NULL, "silence",
	  { { .op = CMD_STOP, .slot = SLOT_TONE16 }, { .op = CMD_STOP, .slot = SLOT_TONE8 } } },
	{ 600, KIND_SOUND, "long sample through a ring", "a melody; it starts over at 7.3 s",
	  { { .op = CMD_PLAY_LONG, .slot = SLOT_LONG, .level = TL_FULL, .pan = PAN_CENTRE } } },
	{ SILENCE_FRAMES, KIND_SILENT, NULL, "silence",
	  { { .op = CMD_STOP, .slot = SLOT_LONG } } },
	{ 240, KIND_CD_SIDES, "CD track, each side its own", "LOW tone left, HIGH tone right",
	  { { .op = CMD_CD_LEVEL, .slot = SCSP_SOUND_CDDA_LEFT, .level = CD_LEVEL_FULL, .pan = SCSP_SOUND_CDDA_PAN_LEFT },
	    { .op = CMD_CD_LEVEL, .slot = SCSP_SOUND_CDDA_RIGHT, .level = CD_LEVEL_FULL, .pan = SCSP_SOUND_CDDA_PAN_RIGHT },
	    { .op = CMD_CD_PLAY } } },
	{ 240, KIND_CD_LOW, "CD slot 16 alone, centre", "native: LOW tone, both speakers",
	  { { .op = CMD_CD_LEVEL, .slot = SCSP_SOUND_CDDA_RIGHT, .level = CD_LEVEL_OFF, .pan = PAN_CENTRE },
	    { .op = CMD_CD_LEVEL, .slot = SCSP_SOUND_CDDA_LEFT, .level = CD_LEVEL_FULL, .pan = PAN_CENTRE } } },
	{ 240, KIND_CD_HIGH, "CD slot 17 alone, centre", "native: HIGH tone, both speakers",
	  { { .op = CMD_CD_LEVEL, .slot = SCSP_SOUND_CDDA_LEFT, .level = CD_LEVEL_OFF, .pan = PAN_CENTRE },
	    { .op = CMD_CD_LEVEL, .slot = SCSP_SOUND_CDDA_RIGHT, .level = CD_LEVEL_FULL, .pan = PAN_CENTRE } } },
	{ SILENCE_FRAMES, KIND_SILENT, NULL, "silence",
	  { { .op = CMD_CD_STOP }, { .op = CMD_CD_LEVEL, .slot = SCSP_SOUND_CDDA_RIGHT, .level = CD_LEVEL_OFF, .pan = PAN_CENTRE } } },
	{ 660, KIND_SOUND, "song .mid + .sf2, as written", "the test song, 9.6 s",
	  { { .op = CMD_SONG_PLAY } } },
	{ SILENCE_SHORT_FRAMES, KIND_SILENT, NULL, "silence",
	  { { .op = CMD_NONE } } },
	{ 450, KIND_SOUND, "the song 1.5 times as fast", "the same song, faster: 6.4 s",
	  { { .op = CMD_SONG_PLAY }, { .op = CMD_SONG_TEMPO, .tempo = TEMPO_FAST } } },
	{ SILENCE_SHORT_FRAMES, KIND_SILENT, NULL, "silence",
	  { { .op = CMD_SONG_STOP } } }
};

#define PART_COUNT			(sizeof(_parts) / sizeof(_parts[0]))

// --- The back screen's colour: the kind of part playing, blinking every BLINK_FRAMES, so a run that stops says by its
// colour where and by its blinking whether the frames still come (a lesson of scsp_envelope 0.4.0, docs/decisions.md).
#define BACK_SCREEN_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define BACK_COLOR			(*(volatile uint16_t *)BACK_SCREEN_ADDR)
// A colour word as rgb1555_t lays it out (gamemath/color/rgb1555.h): bit 15 the MSB, blue 14-10, green 9-5, red 4-0.
#define COLOR_WORD(r, g, b)		((uint16_t)(0x8000 | ((b) << 10) | ((g) << 5) | (r)))
#define COLOR_COUNTDOWN			COLOR_WORD(0, 0, 0)	// black
#define COLOR_SILENT			COLOR_WORD(0, 0, 12)	// blue
#define COLOR_PCM			COLOR_WORD(0, 12, 0)	// green: the tones
#define COLOR_LONG			COLOR_WORD(0, 12, 12)	// cyan: the long sample
#define COLOR_CD			COLOR_WORD(12, 6, 0)	// brown: the CD
#define COLOR_SONG			COLOR_WORD(12, 0, 12)	// purple: the song
#define COLOR_DONE			COLOR_WORD(0, 6, 0)	// dark green: complete
#define COLOR_DIM			COLOR_WORD(6, 6, 6)	// added every other blink
#define COLOR_ERROR			COLOR_WORD(24, 0, 0)	// red: a load failed, nothing plays

// --- The driver's REFUSED word, which scsp.h has no call for: the mailbox in sound RAM, cache-through at 0x25A00000
// from the SH-2 (SCU User's Manual Figure 1.5, as scsp_sound.c reaches it).
#define SOUND_RAM(x)			(0x25A00000UL + (x))
#define DRIVER_REFUSED			(*(volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_REFUSED))

// --- The results: big-endian longs in VDP2 VRAM bank 2, as sound_console.py reads them.
#define RESULTS_ADDR			VDP2_VRAM_ADDR(2, 0)
#define RESULTS				((volatile uint32_t *)RESULTS_ADDR)
#define MAGIC				0x53434E31	// "SCN1"
#define PHASE_RUNNING			0x00000001
#define PHASE_DONE			0x00D0D0D0
#define NONE				0xFFFFFFFF

#define RES_MAGIC			0
#define RES_PART_COUNT			1
#define RES_PHASE			2
#define RES_CD_INIT			3	// cd_block_init()'s return
#define RES_ERR_TONE16			4	// the loads' returns
#define RES_ERR_TONE8			5
#define RES_ERR_LONG			6
#define RES_ERR_SONG			7
#define RES_ADDR_TONE16			8	// the samples' and the song's byte addresses in sound RAM
#define RES_ADDR_TONE8			9
#define RES_ADDR_LONG			10
#define RES_RING_LONG			11	// the long sample's ring: what its slot plays (SA)
#define RES_SONG_ADDR			12
#define RES_SONG_SIZE			13
#define RES_SONG_VOICES			14
#define RES_SENT			15	// the driver's commands sent that the API took (returned 0)
#define RES_DONE			16	// scsp_sound_done_get(), every frame
#define RES_REFUSED			17	// DRIVER_REFUSED, every frame
#define RES_FRAME			18	// the frame the program is at, counted from the first after the loads
#define RES_PARTS			32	// then PART_WORDS a part
#define PART_WORDS			8

#define P_KIND				0
#define P_START				1	// the frame its commands were sent at
#define P_FRAMES			2
#define P_ERR				3	// the first command's return that wasn't 0, or 0
#define P_SENT				4	// RES_SENT after its commands
#define P_DONE				5	// scsp_sound_done_get() at its last frame
#define P_REFUSED			6	// DRIVER_REFUSED at its last frame
#define P_CD				7	// the CD block's status at its middle frame: cd_status << 24 | FAD, NONE when it isn't a
					// CD part or the status couldn't be read

// scsp_sound_done_get() is the mailbox's DONE word: the commands executed modulo 65536 (scsp/sound.h).
#define DONE_MASK			0xFFFF

#define CD_STATUS_SHIFT			24
#define CD_FAD_MASK			0xFFFFFF
#define CD_STATUS_CODE_MASK		0x0F	// cd_status's low bits; the high ones are flags (cd-block/cmd.h)

static scsp_sound_sample_t _tone16;
static scsp_sound_sample_t _tone8;
static scsp_sound_sample_t _long;
static scsp_sound_song_t _song;

// The tones are whole periods, and a loop's last sample is its first again (scsp.h; ST-077-R2 p. 38, the data at LSA
// and at LEA the same): each tone is loaded with its first sample once more at its end, so a lap is the whole tone
// and none of its samples is dropped.
#define TONE16_LOOP_SAMPLES		(TONE16_SAMPLES + 1)
#define TONE8_LOOP_SAMPLES		(TONE8_SAMPLES + 1)
static uint16_t _tone16_loop[TONE16_LOOP_SAMPLES] __attribute__((aligned(4)));
static uint8_t _tone8_loop[TONE8_LOOP_SAMPLES];

static int8_t
_oct_signed(uint8_t field)
{
	return field >= OCT_FIELD_NEGATIVE ? (int8_t)(field - OCT_FIELD_RANGE) : (int8_t)field;
}

static uint16_t
_back_color(uint8_t kind, uint8_t op0)
{
	if (kind == KIND_SILENT) {
		return COLOR_SILENT;
	}
	if (kind == KIND_CD_SIDES || kind == KIND_CD_LOW || kind == KIND_CD_HIGH) {
		return COLOR_CD;
	}
	if (kind == KIND_SOUND) {
		return op0 == CMD_PLAY_LONG ? COLOR_LONG : COLOR_SONG;
	}
	return COLOR_PCM;
}

static int32_t
_send(const cmd_t *cmd)
{
	switch (cmd->op) {
	case CMD_PLAY16: {
		scsp_sound_play_t play;
		play.oct = _oct_signed(TONE16_OCT) + cmd->oct;
		play.fns = TONE16_FNS;
		play.level = cmd->level;
		play.pan = cmd->pan;
		play.loop = true;
		play.loop_start = 0;
		return scsp_sound_play(cmd->slot, &_tone16, &play);
	}
	case CMD_PLAY8: {
		scsp_sound_play_t play;
		play.oct = _oct_signed(TONE8_OCT) + cmd->oct;
		play.fns = TONE8_FNS;
		play.level = cmd->level;
		play.pan = cmd->pan;
		play.loop = true;
		play.loop_start = 0;
		return scsp_sound_play(cmd->slot, &_tone8, &play);
	}
	case CMD_PLAY_LONG: {
		scsp_sound_play_t play;
		play.oct = _oct_signed(LONG8_OCT) + cmd->oct;
		play.fns = LONG8_FNS;
		play.level = cmd->level;
		play.pan = cmd->pan;
		play.loop = true;
		play.loop_start = 0;
		return scsp_sound_play(cmd->slot, &_long, &play);
	}
	case CMD_LEVEL:
		return scsp_sound_level_set(cmd->slot, cmd->level, cmd->pan);
	case CMD_STOP:
		return scsp_sound_stop(cmd->slot);
	case CMD_CD_LEVEL:
		return scsp_sound_cdda_level_set(cmd->slot, cmd->level, cmd->pan);
	case CMD_CD_PLAY:
		return cd_block_cdda_play(CD_TRACK, CD_TRACK, CD_BLOCK_CDDA_REPEAT_FOREVER);
	case CMD_CD_STOP:
		return cd_block_cdda_stop();
	case CMD_SONG_PLAY:
		return scsp_sound_song_play(&_song, SLOT_SONG, false);
	case CMD_SONG_TEMPO:
		return scsp_sound_song_tempo_set(cmd->tempo);
	case CMD_SONG_STOP:
		return scsp_sound_song_stop();
	default:
		return 0;
	}
}

static bool
_is_driver_cmd(uint8_t op)
{
	switch (op) {
	case CMD_PLAY16:
	case CMD_PLAY8:
	case CMD_PLAY_LONG:
	case CMD_LEVEL:
	case CMD_STOP:
	case CMD_CD_LEVEL:
	case CMD_SONG_PLAY:
	case CMD_SONG_TEMPO:
	case CMD_SONG_STOP:
		return true;
	default:
		return false;
	}
}

static uint32_t
_cd_status_word(void)
{
	cd_block_status_t status;
	if (cd_block_cmd_status_get(&status) != 0) {
		return NONE;
	}
	return ((uint32_t)(status.cd_status & CD_STATUS_CODE_MASK) << CD_STATUS_SHIFT) | (status.fad & CD_FAD_MASK);
}

static bool
_is_cd_part(uint8_t kind)
{
	return kind == KIND_CD_SIDES || kind == KIND_CD_LOW || kind == KIND_CD_HIGH;
}

static const char *
_cd_status_name(uint32_t word)
{
	if (word == NONE) {
		return "none";
	}
	switch (word >> CD_STATUS_SHIFT) {
	case CD_STATUS_BUSY:
		return "BUSY";
	case CD_STATUS_PAUSE:
		return "PAUSE";
	case CD_STATUS_STANDBY:
		return "STANDBY";
	case CD_STATUS_PLAY:
		return "PLAY";
	case CD_STATUS_SEEK:
		return "SEEK";
	default:
		return "OTHER";
	}
}

static bool
_part_ok(uint32_t i)
{
	volatile uint32_t *const results = RESULTS;
	uint32_t base = RES_PARTS + i * PART_WORDS;
	return results[base + P_ERR] == 0
	    && results[base + P_DONE] == (results[base + P_SENT] & DONE_MASK)
	    && results[base + P_REFUSED] == 0;
}

#define LIST_NOTHING_YET		(-2)
#define LIST_ALL_DONE			(-1)

static void
_list_draw(int32_t current)
{
	uint32_t number = 0;
	for (uint32_t i = 0; i < PART_COUNT; i++) {
		if (_parts[i].label == NULL) {
			continue;
		}
		number++;

		const char *mark = " ";
		if (current == (int32_t)i) {
			mark = "> ";
		}

		const char *status = "   ";
		if (current != LIST_NOTHING_YET) {
			const bool finished = (current == LIST_ALL_DONE) || (i < (uint32_t)current);
			if (finished) {
				status = _part_ok(i) ? "ok " : "ERR";
			}
		}

		dbgio_printf("\x1b[%lu;%luH%s", (unsigned long)(ROW_LIST + (number - 1)),
		    (unsigned long)COL_MARK, mark);
		dbgio_printf("\x1b[%lu;%luH%2lu", (unsigned long)(ROW_LIST + (number - 1)),
		    (unsigned long)COL_NUMBER, (unsigned long)number);
		dbgio_printf("\x1b[%lu;%luH%s", (unsigned long)(ROW_LIST + (number - 1)),
		    (unsigned long)COL_LABEL, _parts[i].label);
		dbgio_printf("\x1b[%lu;%luH%s", (unsigned long)(ROW_LIST + (number - 1)),
		    (unsigned long)COL_STATUS, status);
	}
}

static void
_status_draw(uint32_t i, uint32_t left_frames, uint32_t sent, uint16_t done, uint16_t refused, uint32_t cd_word)
{
	const part_t *part = &_parts[i];

	dbgio_printf("\x1b[%lu;1H" CLEAR_LINE "now: %s", (unsigned long)ROW_NOW,
	    part->label ? part->label : "silence");

	dbgio_printf("\x1b[%lu;1H" CLEAR_LINE "hear: %s", (unsigned long)ROW_HEAR, part->hear);

	const uint32_t seconds = (left_frames + FRAMES_A_SECOND - 1) / FRAMES_A_SECOND;
	dbgio_printf("\x1b[%lu;1H" CLEAR_LINE "next in %lu s", (unsigned long)ROW_NEXT, (unsigned long)seconds);

	dbgio_printf("\x1b[%lu;1H" CLEAR_LINE "driver: sent %lu done %u refused %u", (unsigned long)ROW_DRIVER,
	    (unsigned long)sent, (unsigned int)done, (unsigned int)refused);

	if (_is_cd_part(part->kind)) {
		const uint32_t fad = (cd_word == NONE) ? 0 : (cd_word & CD_FAD_MASK);
		dbgio_printf("\x1b[%lu;1H" CLEAR_LINE "cd: %s fad %06lX", (unsigned long)ROW_CD,
		    _cd_status_name(cd_word), (unsigned long)fad);
	} else {
		dbgio_printf("\x1b[%lu;1H" CLEAR_LINE, (unsigned long)ROW_CD);
	}
}

static void
_frame_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_results_clear(void)
{
	volatile uint32_t *const results = RESULTS;
	for (uint32_t i = 0; i < RES_PARTS + PART_COUNT * PART_WORDS; i++) {
		results[i] = 0;
	}
	results[RES_MAGIC] = MAGIC;
	results[RES_PART_COUNT] = PART_COUNT;
	results[RES_PHASE] = PHASE_RUNNING;
	for (uint32_t i = 0; i < PART_COUNT; i++) {
		uint32_t base = RES_PARTS + i * PART_WORDS;
		results[base + P_KIND] = _parts[i].kind;
		results[base + P_FRAMES] = _parts[i].frames;
		results[base + P_START] = NONE;
		results[base + P_CD] = NONE;
	}
}

static int32_t
_loads(void)
{
	volatile uint32_t *const results = RESULTS;

	for (uint32_t i = 0; i < TONE16_SAMPLES; i++) {
		_tone16_loop[i] = tone16[i];
	}
	_tone16_loop[TONE16_SAMPLES] = tone16[0];

	for (uint32_t i = 0; i < TONE8_SAMPLES; i++) {
		_tone8_loop[i] = tone8[i];
	}
	_tone8_loop[TONE8_SAMPLES] = tone8[0];

	int32_t err16 = scsp_sound_sample_load(&_tone16, _tone16_loop, TONE16_LOOP_SAMPLES, false);
	results[RES_ERR_TONE16] = (uint32_t)err16;

	int32_t err8 = scsp_sound_sample_load(&_tone8, _tone8_loop, TONE8_LOOP_SAMPLES, true);
	results[RES_ERR_TONE8] = (uint32_t)err8;

	int32_t errlong = scsp_sound_sample_load(&_long, long8, LONG8_SAMPLES, true);
	results[RES_ERR_LONG] = (uint32_t)errlong;

	int32_t errs = scsp_sound_song_load(&_song, song, SONG_SIZE);
	results[RES_ERR_SONG] = (uint32_t)errs;

	results[RES_ADDR_TONE16] = (uint32_t)_tone16.address;
	results[RES_ADDR_TONE8] = (uint32_t)_tone8.address;
	results[RES_ADDR_LONG] = (uint32_t)_long.address;
	results[RES_RING_LONG] = (uint32_t)_long.ring;
	results[RES_SONG_ADDR] = (uint32_t)_song.address;
	results[RES_SONG_SIZE] = (uint32_t)_song.size;
	results[RES_SONG_VOICES] = (uint32_t)_song.voices;

	if (err16 != SCSP_SOUND_OK) {
		return err16;
	}
	if (err8 != SCSP_SOUND_OK) {
		return err8;
	}
	if (errlong != SCSP_SOUND_OK) {
		return errlong;
	}
	if (errs != SCSP_SOUND_OK) {
		return errs;
	}
	return SCSP_SOUND_OK;
}

#define PAGE_FRAMES			(8 * FRAMES_A_SECOND)

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	_frame_show();

	const int cd_init = cd_block_init();
	scsp_sound_init();
	_results_clear();
	volatile uint32_t *const results = RESULTS;
	results[RES_CD_INIT] = (uint32_t)cd_init;
	const int32_t load = _loads();

	if (load != SCSP_SOUND_OK) {
		BACK_COLOR = COLOR_ERROR;
		dbgio_printf(CLEAR AT(ROW_TITLE, 1) VERSION AT(ROW_NOW, 1) "a load failed: %ld"
		    AT(ROW_HEAR, 1) "nothing will play", (long)load);
		_frame_show();
		for (;;) {
			_frame_show();
		}
	}

	dbgio_printf(CLEAR AT(ROW_TITLE, 1) VERSION AT(ROW_SUBTITLE, 1) "Janus's sound driver, part by part");
	_list_draw(LIST_NOTHING_YET);

	for (uint32_t left = COUNTDOWN_FRAMES; left > 0; left--) {
		BACK_COLOR = COLOR_COUNTDOWN;
		const uint32_t seconds = (left + FRAMES_A_SECOND - 1) / FRAMES_A_SECOND;
		dbgio_printf(AT(ROW_NOW, 1) "starting in %lu s"
		    AT(ROW_HEAR, 1) "turn the volume up; stereo if you can", (unsigned long)seconds);
		_frame_show();
	}

	uint32_t frame = 0;
	uint32_t sent = 0;

	for (uint32_t i = 0; i < PART_COUNT; i++) {
		const part_t *part = &_parts[i];
		const uint32_t frames = part->frames;
		results[RES_PARTS + i * PART_WORDS + P_START] = frame;

		for (uint32_t c = 0; c < (uint32_t)PART_CMDS; c++) {
			const cmd_t *cmd = &part->cmds[c];
			if (cmd->op == CMD_NONE) {
				break;
			}
			int32_t r = _send(cmd);
			if (r != 0 && results[RES_PARTS + i * PART_WORDS + P_ERR] == 0) {
				results[RES_PARTS + i * PART_WORDS + P_ERR] = (uint32_t)r;
			}
			if (r == 0 && _is_driver_cmd(cmd->op)) {
				sent++;
			}
		}
		results[RES_PARTS + i * PART_WORDS + P_SENT] = sent;
		results[RES_SENT] = sent;

		_list_draw((int32_t)i);

		uint32_t cd_word = NONE;
		for (uint32_t f = 0; f < frames; f++) {
			uint16_t done = scsp_sound_done_get();
			uint16_t refused = DRIVER_REFUSED;
			results[RES_DONE] = done;
			results[RES_REFUSED] = refused;

			if (_is_cd_part(part->kind)) {
				if ((f % CD_STATUS_FRAMES) == 0) {
					cd_word = _cd_status_word();
				}
				if (f == frames / 2) {
					if ((f % CD_STATUS_FRAMES) != 0) {
						cd_word = _cd_status_word();
					}
					results[RES_PARTS + i * PART_WORDS + P_CD] = cd_word;
				}
			}

			uint16_t color = _back_color(part->kind, part->cmds[0].op);
			if ((frame / BLINK_FRAMES) & 1) {
				color |= COLOR_DIM;
			}
			BACK_COLOR = color;

			_status_draw(i, frames - f, sent, done, refused, cd_word);
			_frame_show();

			frame++;
			results[RES_FRAME] = frame;

			if (f == frames - 1) {
				results[RES_PARTS + i * PART_WORDS + P_DONE] = done;
				results[RES_PARTS + i * PART_WORDS + P_REFUSED] = refused;
			}
		}
	}

	results[RES_PHASE] = PHASE_DONE;
	BACK_COLOR = COLOR_DONE;

	for (;;) {
		dbgio_printf(CLEAR AT(ROW_TITLE, 1) VERSION AT(ROW_SUBTITLE, 1) "what the SH-2 saw");
		_list_draw(LIST_ALL_DONE);
		dbgio_printf(AT(ROW_DRIVER, 1) "driver: sent %lu done %u refused %u",
		    (unsigned long)sent, (unsigned int)scsp_sound_done_get(), (unsigned int)DRIVER_REFUSED);
		dbgio_printf(AT(ROW_CD, 1) "cd_block_init: %d", cd_init);
		dbgio_printf(AT(ROW_COMPLETE, 1) "complete! page 1 of 1");
		_frame_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FRAMES);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
