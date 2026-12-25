/**
 *    Name:         main.c
 *    Description:  When libsgl reads a model (#1043) and which SH-2 draws it (#1044), read back from the command tables
 *                  in VDP1 VRAM; the lines go out over the SCI and sdk/tests/sgl_model.py checks them
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    "read": #934's probe, as #1043 gives it. 12 quads, slPutPolygon for each, a wait of 0, 400 or 800 turns of an empty
 *    loop, every point's x moved by 20 units, slSynch, for 12 frames; then each command's corners are the points' before
 *    the move (old), after it (new) or neither (other). SGL's are the old ones in all 144 (sprite.md, "When SGL reads a
 *    model").
 *
 *    "hand": a frame of everything a list can hold, sprites, slPutPolygon's and slDispPolygon's cubes, the light and the
 *    depth limits set before each model, and a second window, 8 frames of it with the cubes turning; with the slave free,
 *    busy with a function of slSlaveFunc's from before the models to after slSynch has to draw them itself, and busy for
 *    a part of them. The tables' words have to be the same in the three, whichever SH-2 drew each model: SGL's documented
 *    result doesn't depend on it. drawn is how many of the frame's models the slave had drawn when the calls ended, after a
 *    wait: all, none and some, or the three frames wouldn't be three cases.
 *
 *    "asm": 400 models of random points, faces and matrices placed and drawn by libmic3d and by the same file compiled
 *    without its SH-2 assembly (reference.c): the points and the commands that differ.
 *
 *    SGL_MODEL_CONTROL moves the points before the calls, so the commands have the new ones, and gives the busy frames
 *    another light, and moves one of asm's points: the three must fail.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <mic3d/model_draw.h>

#include <sgl.h>

/* Only since #1044: without it (an older libsgl, the test's other control) no model is drawn before slSynch. */
#if __has_include("draw_list_work_slave.h")
#include "draw_list_work_slave.h"
#define DRAWN()			((uint32_t)_draw_list_work_shared.next)
#else
#define DRAWN()			UINT32_C(0)
#endif

/* slInitSystem's TV_320x224: 0 (spec/sgl/system.md's tv bits). */
#define TEST_TV_320X224		0x0000
#define TEST_FIXED_SHIFT	16
#define TEST_FIXED(units)	((FIXED)((int32_t)(units) * ((int32_t)1 << TEST_FIXED_SHIFT)))

/* A command table's words the VDP1 reads, and where the frame's commands start (ST-013-R3, chapter 6; system.md, "VDP1
 * VRAM": tables 0 to 2 the clips and the local coordinates). */
#define TABLE_WORDS		16
#define TABLE_READ_WORDS	15
#define TABLE_FIRST		3
#define TABLE_MAX		512
#define WORD_COLR		3
#define WORD_XA			6
#define WORD_CORNERS		8
#define CTRL_END		0x8000
#define CTRL_COMMAND		0x000F
#define CTRL_LOCAL		0x000A
#define WORD_RANDOM		8
#define VDP1_TABLES		((const volatile uint16_t *)VDP1_VRAM(0))
/* The turns of an empty loop after slSynch before the tables are read: the list goes in the V-blank-out slSynch waits
 * for, by the SCU, on its own. */
#define SENT_TURNS		20000

#define READ_QUADS		12
#define READ_FRAMES		12
#define READ_MOVE		20
#define READ_HALF		10
#define READ_Z			200
/* The quads' colours, each its own so that a command is found whatever its place: 8001H on. */
#define READ_COLOR		0x8001

#define CUBE_POINTS		8
#define CUBE_FACES		6
#define CUBE_HALF		20
#define HAND_FRAMES		8
#define HAND_MODELS		30
#define HAND_DISP_EACH		5	/* one in five is slDispPolygon's */
#define HAND_TURN		0x0300
#define HAND_WINDOW_AT		20	/* the model the second window opens before */
/* The turns of the slave's function: longer than the frame's calls and their wait, and about a half of them. */
#define BUSY_TURNS		400000
#define SOME_TURNS		6000
#define HAND_WAIT_TURNS		60000

static POINT _quad_points[READ_QUADS][4];
static POLYGON _quad_face[1] = { { { 0, 0, TEST_FIXED(-1) }, { 0, 1, 2, 3 } } };
static ATTR _quad_attributes[READ_QUADS];
static PDATA _quads[READ_QUADS];

static POINT _cube_points[CUBE_POINTS] = {
	{ TEST_FIXED(-CUBE_HALF), TEST_FIXED(-CUBE_HALF), TEST_FIXED(-CUBE_HALF) },
	{ TEST_FIXED(CUBE_HALF), TEST_FIXED(-CUBE_HALF), TEST_FIXED(-CUBE_HALF) },
	{ TEST_FIXED(CUBE_HALF), TEST_FIXED(CUBE_HALF), TEST_FIXED(-CUBE_HALF) },
	{ TEST_FIXED(-CUBE_HALF), TEST_FIXED(CUBE_HALF), TEST_FIXED(-CUBE_HALF) },
	{ TEST_FIXED(-CUBE_HALF), TEST_FIXED(-CUBE_HALF), TEST_FIXED(CUBE_HALF) },
	{ TEST_FIXED(CUBE_HALF), TEST_FIXED(-CUBE_HALF), TEST_FIXED(CUBE_HALF) },
	{ TEST_FIXED(CUBE_HALF), TEST_FIXED(CUBE_HALF), TEST_FIXED(CUBE_HALF) },
	{ TEST_FIXED(-CUBE_HALF), TEST_FIXED(CUBE_HALF), TEST_FIXED(CUBE_HALF) }
};
static POLYGON _cube_faces[CUBE_FACES] = {
	{ { TEST_FIXED(0), TEST_FIXED(0), TEST_FIXED(-1) }, { 0, 1, 2, 3 } },
	{ { TEST_FIXED(1), TEST_FIXED(0), TEST_FIXED(0) }, { 1, 5, 6, 2 } },
	{ { TEST_FIXED(0), TEST_FIXED(0), TEST_FIXED(1) }, { 5, 4, 7, 6 } },
	{ { TEST_FIXED(-1), TEST_FIXED(0), TEST_FIXED(0) }, { 4, 0, 3, 7 } },
	{ { TEST_FIXED(0), TEST_FIXED(-1), TEST_FIXED(0) }, { 4, 5, 1, 0 } },
	{ { TEST_FIXED(0), TEST_FIXED(1), TEST_FIXED(0) }, { 3, 2, 6, 7 } }
};
/* Lit from one side, lit from both, depth cued, each rule of the key. */
static ATTR _cube_attributes[CUBE_FACES] = {
	{ Single_Plane, SORT_CEN | UseLight, 0, CL32KRGB, 0xC210, 0, sprPolygon },
	{ Dual_Plane, SORT_MAX | UseLight, 0, CL32KRGB, 0xA108, 0, sprPolygon },
	{ Single_Plane, SORT_MIN | UseDepth, 0, CL32KRGB, 0x9084, 0, sprPolygon },
	{ Dual_Plane, SORT_BFR, 0, CL32KRGB, 0x8421, 0, sprPolygon },
	{ Single_Plane, SORT_CEN, 0, CL32KRGB, 0xFC00, 0, sprPolygon },
	{ Dual_Plane, SORT_CEN | UseNearClip, 0, CL32KRGB, 0x83E0, 0, sprPolygon }
};
static PDATA _cube = { _cube_points, CUBE_POINTS, _cube_faces, CUBE_FACES, _cube_attributes };

static void
_turns_wait(uint32_t turns)
{
	for (volatile uint32_t k = 0; k < turns; k++) {
	}
}

static void
_quads_make(void)
{
	static const int8_t signs[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };

	for (uint32_t q = 0; q < READ_QUADS; q++) {
		const int32_t x = ((int32_t)(q % 4) * 40) - 80;
		const int32_t y = ((int32_t)(q / 4) * 40) - 40;

		for (uint32_t c = 0; c < 4; c++) {
			_quad_points[q][c][0] = TEST_FIXED(x + (signs[c][0] * READ_HALF));
			_quad_points[q][c][1] = TEST_FIXED(y + (signs[c][1] * READ_HALF));
			_quad_points[q][c][2] = 0;
		}
		_quad_attributes[q] = (ATTR){ Dual_Plane, SORT_CEN, 0, CL32KRGB, (uint16_t)(READ_COLOR + q), 0, sprPolygon };
		_quads[q] = (PDATA){ _quad_points[q], 4, _quad_face, 1, &_quad_attributes[q] };
	}
}

static void
_quads_move(int32_t units)
{
	for (uint32_t q = 0; q < READ_QUADS; q++) {
		for (uint32_t c = 0; c < 4; c++) {
			_quad_points[q][c][0] += TEST_FIXED(units);
		}
	}
}

/* The frame's quads: called, the wait, the points moved by units, slSynch, and the corners of each one's command. */
static void
_quads_frame(uint32_t turns, int32_t units, int16_t corners[READ_QUADS][WORD_CORNERS])
{
	slPushMatrix();
	slTranslate(TEST_FIXED(0), TEST_FIXED(0), TEST_FIXED(READ_Z));
	for (uint32_t q = 0; q < READ_QUADS; q++) {
		slPutPolygon(&_quads[q]);
	}
	slPopMatrix();
	_turns_wait(turns);
	_quads_move(units);
	slSynch();
	_turns_wait(SENT_TURNS);

	for (uint32_t q = 0; q < READ_QUADS; q++) {
		for (uint32_t w = 0; w < WORD_CORNERS; w++) {
			corners[q][w] = 0;
		}
	}
	for (uint32_t t = TABLE_FIRST; t < TABLE_MAX; t++) {
		const volatile uint16_t * const table = &VDP1_TABLES[t * TABLE_WORDS];

		if ((table[0] & CTRL_END) != 0) {
			break;
		}
		const uint32_t q = (uint32_t)table[WORD_COLR] - READ_COLOR;

		for (uint32_t w = 0; (q < READ_QUADS) && (w < WORD_CORNERS); w++) {
			corners[q][w] = (int16_t)table[WORD_XA + w];
		}
	}
}

static bool
_corners_same(const int16_t *a, const int16_t *b)
{
	for (uint32_t w = 0; w < WORD_CORNERS; w++) {
		if (a[w] != b[w]) {
			return false;
		}
	}

	return true;
}

static void
_read(void)
{
	static const uint32_t waits[] = { 0, 400, 800 };
	static int16_t old[READ_QUADS][WORD_CORNERS];
	static int16_t moved[READ_QUADS][WORD_CORNERS];
	static int16_t now[READ_QUADS][WORD_CORNERS];

	_quads_make();
	_quads_frame(0, 0, old);
	_quads_move(READ_MOVE);
	_quads_frame(0, 0, moved);
	_quads_move(-READ_MOVE);

	for (uint32_t k = 0; k < (sizeof(waits) / sizeof(waits[0])); k++) {
		uint32_t counts[3] = { 0, 0, 0 };

		for (uint32_t f = 0; f < READ_FRAMES; f++) {
#ifdef SGL_MODEL_CONTROL
			_quads_move(READ_MOVE);
			_quads_frame(waits[k], 0, now);
#else
			_quads_frame(waits[k], READ_MOVE, now);
#endif
			_quads_move(-READ_MOVE);
			for (uint32_t q = 0; q < READ_QUADS; q++) {
				counts[_corners_same(now[q], old[q]) ? 0 : (_corners_same(now[q], moved[q]) ? 1 : 2)]++;
			}
		}
		printf("read wait=%lu frames=%d old=%lu new=%lu other=%lu\n", (unsigned long)waits[k], READ_FRAMES,
		    (unsigned long)counts[0], (unsigned long)counts[1], (unsigned long)counts[2]);
	}
}

#define ASM_MODELS		400
#define ASM_POINTS		61
#define ASM_FACES		64
#define ASM_COMMAND_WORDS	18

bool reference_points_place(const model_t *model, const model_view_t *view);
void reference_faces_draw(const model_t *model, const model_view_t *view, const model_list_t *list);

static uint32_t _random_state = 1;

/* From -limit to limit - 1, for a limit that is a power of 2. */
static int32_t
_random(uint32_t limit)
{
	_random_state = (_random_state * 1664525) + 1013904223;

	return (int32_t)((_random_state >> 7) & ((2 * limit) - 1)) - (int32_t)limit;
}

typedef struct {
	uint16_t words[ASM_FACES][ASM_COMMAND_WORDS] __attribute__((aligned(4)));
	uint32_t count;
} asm_list_t;

static uint16_t *
_asm_take(void *list, uint16_t key)
{
	asm_list_t * const to = list;
	uint16_t * const words = to->words[to->count++];

	words[ASM_COMMAND_WORDS - 1] = key;

	return words;
}

static void
_asm(void)
{
	static fix16_vec3_t points[ASM_POINTS];
	static model_face_t faces[ASM_FACES];
	static ATTR attributes[ASM_FACES];
	static model_point_t placed[2][ASM_POINTS];
	static asm_list_t lists[2];
	static const model_attribute_layout_t layout = {
		.plane_at = offsetof(ATTR, flag), .plane_double = Dual_Plane, .options_at = offsetof(ATTR, sort), .depth_mask = 3,
		.light = UseLight, .near_clip = UseNearClip, .ctrl_at = offsetof(ATTR, dir), .pmod_at = offsetof(ATTR, atrb),
		.colr_at = offsetof(ATTR, colno), .grda_at = offsetof(ATTR, gstb)
	};
	const model_t model = {
		.points = points, .points_count = ASM_POINTS, .faces = faces, .faces_count = ASM_FACES,
		.face_bytes = sizeof(model_face_t), .attributes = attributes, .attribute_bytes = sizeof(ATTR), .layout = &layout
	};
	uint32_t points_differ = 0;
	uint32_t far = 0;
	uint32_t far_missed = 0;
	uint32_t commands = 0;
	uint32_t commands_differ = 0;

	for (uint32_t m = 0; m < ASM_MODELS; m++) {
		fix16_mat43_t matrix;
		const fix16_vec3_t light = { _random(0x10000), _random(0x10000), _random(0x10000) };

		for (uint32_t r = 0; r < 3; r++) {
			matrix.rotation.row[r] = (fix16_vec3_t){ _random(0x10000), _random(0x10000), _random(0x10000) };
		}
		/* From behind the eye to 1000 units before it, and in some models points of the whole range. */
		matrix.translation = (fix16_vec3_t){ _random(0x800000), _random(0x800000), _random(0x2000000) + 0x1800000 };
		for (uint32_t k = 0; k < ASM_POINTS; k++) {
			const uint32_t reach = ((m % 16) == 0) ? 0x40000000 : 0x400000;

			points[k] = (fix16_vec3_t){ _random(reach), _random(reach), _random(reach) };
		}
		for (uint32_t k = 0; k < ASM_FACES; k++) {
			faces[k].normal = (fix16_vec3_t){ _random(0x10000), _random(0x10000), _random(0x10000) };
			for (uint32_t c = 0; c < MODEL_CORNERS; c++) {
				faces[k].corners[c] = (uint16_t)((uint32_t)_random(0x8000) % ASM_POINTS);
			}
			attributes[k] = (ATTR){ (uint8_t)(_random(4) & 1), (uint8_t)((_random(4) & 3) | ((m & 1) ? UseLight : 0)), 0,
				CL32KRGB, (uint16_t)_random(0x8000), 0, sprPolygon };
		}

		model_view_t view = {
			.matrix = &matrix, .projection = MODEL_PROJECTION_PERSPECTIVE, .distance = _random(0x800000) + 0x1000000,
			.distance_whole = ((m & 2) != 0), .cull = MODEL_CULL_NORMAL_POINT, .near = 0x100000, .far = 0x20000000,
			.light = &light, .least_z = ((m & 4) != 0) ? 0x50000 : 0, .placed = placed[0]
		};
		model_list_t list = { .take = _asm_take, .list = &lists[0] };

		for (uint32_t which = 0; which < 2; which++) {
			for (uint32_t k = 0; k < ASM_FACES; k++) {
				for (uint32_t w = 0; w < ASM_COMMAND_WORDS; w++) {
					lists[which].words[k][w] = 0;
				}
			}
			lists[which].count = 0;
		}

		const bool out = model_points_place(&model, &view);

		model_faces_draw(&model, &view, &list);
		view.placed = placed[1];
		list.list = &lists[1];

		const bool reference_out = reference_points_place(&model, &view);

#ifdef SGL_MODEL_CONTROL
		placed[1][m % ASM_POINTS].x++;
#endif
		reference_faces_draw(&model, &view, &list);
		far += reference_out ? 1 : 0;
		far_missed += (reference_out && !out) ? 1 : 0;
		for (uint32_t k = 0; k < ASM_POINTS; k++) {
			const model_point_t * const a = &placed[0][k];
			const model_point_t * const b = &placed[1][k];

			points_differ += ((a->view.x != b->view.x) || (a->view.y != b->view.y) || (a->view.z != b->view.z) ||
			    (a->x != b->x) || (a->y != b->y)) ? 1 : 0;
		}
		commands += lists[1].count;
		commands_differ += (lists[0].count != lists[1].count) ? 1 : 0;
		for (uint32_t k = 0; k < lists[1].count; k++) {
			for (uint32_t w = 0; w < ASM_COMMAND_WORDS; w++) {
				if (lists[0].words[k][w] != lists[1].words[k][w]) {
					commands_differ++;
					break;
				}
			}
		}
	}
	printf("asm models=%d points=%d differ=%lu far=%lu missed=%lu commands=%lu differ=%lu\n", ASM_MODELS,
	    ASM_MODELS * ASM_POINTS, (unsigned long)points_differ, (unsigned long)far, (unsigned long)far_missed,
	    (unsigned long)commands, (unsigned long)commands_differ);
}

static void
_busy(void *turns)
{
	_turns_wait((uint32_t)(uintptr_t)turns);
}

typedef struct {
	uint32_t commands;
	uint32_t hash;
	uint32_t drawn;
} hand_t;

/* One frame, the slave busy for turns turns from before the first call. */
static hand_t
_hand_frame(uint32_t frame, uint32_t turns)
{
	hand_t hand;

	if (turns != 0) {
		slSlaveFunc(_busy, (void *)(uintptr_t)turns);
	}
	slWindow(0, 0, 319, 223, 1000, 160, 112);
	for (uint32_t m = 0; m < HAND_MODELS; m++) {
		FIXED light[3] = { TEST_FIXED(1) / (int32_t)(m + 1), 0, TEST_FIXED(1) / 2 };
		SPR_ATTR sprite = { 0, 0, CL32KRGB, (uint16_t)(0x8000 + m), 0, sprPolygon };
		FIXED at[8] = { TEST_FIXED(-10), TEST_FIXED(-10), TEST_FIXED(10), TEST_FIXED(-10), TEST_FIXED(10),
			TEST_FIXED(10), TEST_FIXED(-10), TEST_FIXED(10) };

#ifdef SGL_MODEL_CONTROL
		light[1] = (turns != 0) ? TEST_FIXED(1) : 0;
#endif
		if (m == HAND_WINDOW_AT) {
			slWindow(40, 20, 279, 203, 1000, 160, 112);
		}
		slLight(light);
		slSetDepthLimit(150 + m, 8, 5);
		slPushMatrix();
		slTranslate(TEST_FIXED(((int32_t)(m % 6) * 60) - 150), TEST_FIXED(((int32_t)(m / 6) * 50) - 100),
		    TEST_FIXED(((m % HAND_DISP_EACH) == 0) ? 170 : (110 + (int32_t)(m * 7))));
		slRotY((ANGLE)((frame + m) * HAND_TURN));
		slRotX((ANGLE)(frame * HAND_TURN));
		if ((m % HAND_DISP_EACH) == 0) {
			slDispPolygon(&_cube, 1);
		} else {
			slPutPolygon(&_cube);
		}
		slPopMatrix();
		slDispSprite4P(at, TEST_FIXED(100 + (int32_t)(m * 5)), &sprite);
	}
	_turns_wait((turns == SOME_TURNS) ? 0 : HAND_WAIT_TURNS);
	hand.drawn = DRAWN();
	slSynch();
	_turns_wait(SENT_TURNS);

	hand.commands = 0;
	hand.hash = 0x811C9DC5;	/* FNV-1a's, over words */
	for (uint32_t t = TABLE_FIRST; t < TABLE_MAX; t++) {
		const volatile uint16_t * const table = &VDP1_TABLES[t * TABLE_WORDS];

		if ((table[0] & CTRL_END) != 0) {
			break;
		}
		for (uint32_t w = 0; w < TABLE_READ_WORDS; w++) {
			/* The generator's state, another in each frame (sprite.md, "A second window's two commands"). */
			if (((table[0] & CTRL_COMMAND) == CTRL_LOCAL) && ((w == WORD_RANDOM) || (w == (WORD_RANDOM + 1)))) {
				continue;
			}
			hand.hash = (hand.hash ^ table[w]) * 0x01000193;
		}
		hand.commands++;
	}

	return hand;
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);

	_asm();
	_read();

	static const uint32_t turns[] = { 0, BUSY_TURNS, SOME_TURNS };
	static const char * const names[] = { "free", "busy", "some" };

	for (uint32_t k = 0; k < (sizeof(turns) / sizeof(turns[0])); k++) {
		for (uint32_t f = 0; f < HAND_FRAMES; f++) {
			/* The words a command doesn't write are the entry's of two frames before (sprite.md, "Where a command is
			 * built"): two frames first, so each case starts from its own. */
			if (f == 0) {
				(void)_hand_frame(HAND_FRAMES - 2, turns[k]);
				(void)_hand_frame(HAND_FRAMES - 1, turns[k]);
			}
			const hand_t hand = _hand_frame(f, turns[k]);

			printf("hand %s frame=%lu commands=%lu hash=%08lx drawn=%lu\n", names[k], (unsigned long)f,
			    (unsigned long)hand.commands, (unsigned long)hand.hash, (unsigned long)hand.drawn);
		}
	}
	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
