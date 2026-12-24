/**
 *    Name:         hide.h
 *    Description:  What hide.c and hide.py share (#702): the steps of the test of libmic3d's occluders and portals, each
 *                  drawn with the tests off and on, and the record the disc leaves in VDP2 VRAM.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: nothing outside the portals' rectangles, #1016)
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_HIDE_TEST_H
#define MIC3D_HIDE_TEST_H

// The scene of a step: HIDE_MESHES small meshes of HIDE_POINTS points at random over the view, HIDE_FACES faces each, of
// a colour of their own, and what the step's kind (step % HIDE_KINDS) puts between them and the eye:
//	0	two occluders square to the view, painted by the sort where they are, so what is before them shows
//	1	one occluder at a random slant, painted over everything; and then the meshes with a point on the eye's side
//		of it alone, of which none may be left out
//	2	a portal at a random slant; what is compared is what shows through it
//	3	two portals, one seen through the other
// One step in HIDE_NEAR_EVERY of the last two has the portal across the near plane or the eye's own plane, and compares
// the whole screen, with the perspective camera alone. One step in four has the orthographic one.
#define HIDE_KINDS		4
#define HIDE_NEAR_EVERY		5
#define HIDE_MESHES		40
#define HIDE_POINTS		8
#define HIDE_FACES		6
#define HIDE_STEPS		200
#define HIDE_SORT_LISTS		1024
#define HIDE_SEED		0x702C0DE5UL

// The record, in VDP2 VRAM bank B0 (dual.h's place: dbgio's text is in bank B1): longwords, big-endian. The four of a
// kind go by the step's kind.
//	HIDE_W_STEPS		the steps drawn
//	HIDE_W_DIFFERENT	the steps whose picture with the test isn't the one without it
//	HIDE_W_FIRST		the first of them, HIDE_STEPS when none
//	HIDE_W_OFF_COUNTED	the meshes occluders or portals left out with their test off: must be 0
//	HIDE_W_FRONT		kind 1's meshes with a point before the occluder
//	HIDE_W_FRONT_LEFT	of them, the ones left out: must be 0
//	HIDE_W_REFUSED		the occluders render_occluder_add didn't take
//	HIDE_W_CLOSED		the portals render_portal_enter saw nothing through
//	HIDE_W_POINTS		the points transformed with the tests
//	HIDE_W_POINTS_OFF	and without them
//	HIDE_W_KIND_LEFT	the meshes left out, by kind: HIDE_KINDS words
//	HIDE_W_KIND_DOTS	the dots of a mesh or an occluder in the pictures compared, by kind: HIDE_KINDS words
//	HIDE_W_KIND_DIFFERENT	the steps whose pictures differ, by kind: HIDE_KINDS words
//	HIDE_W_OUTSIDE		the dots drawn outside the rectangle the opening takes on the screen, or both openings
//				do, in the steps whose portals are in front of the near plane (#1016): must be 0
//	HIDE_W_OUTSIDE_OFF	the same dots with the portals' tests off
//	HIDE_W_DONE		HIDE_DONE, written last
#define HIDE_RECORD_OFFSET	0x5F000
#define HIDE_W_STEPS		0
#define HIDE_W_DIFFERENT	1
#define HIDE_W_FIRST		2
#define HIDE_W_OFF_COUNTED	3
#define HIDE_W_FRONT		4
#define HIDE_W_FRONT_LEFT	5
#define HIDE_W_REFUSED		6
#define HIDE_W_CLOSED		7
#define HIDE_W_POINTS		8
#define HIDE_W_POINTS_OFF	9
#define HIDE_W_KIND_LEFT	10
#define HIDE_W_KIND_DOTS	14
#define HIDE_W_KIND_DIFFERENT	18
#define HIDE_W_OUTSIDE		22
#define HIDE_W_OUTSIDE_OFF	23
#define HIDE_W_DONE		24
#define HIDE_RECORD_WORDS	25
#define HIDE_DONE		0x48494445UL	/* "HIDE" */

// mic3d_hide_control gives libmic3d the occluders a quarter larger than they are drawn, and the portals a quarter
// smaller than what is compared, with RENDER_CULL_PORTAL_FACES off, so that the faces past their sides show.
#define HIDE_CONTROL_OCCLUDER	1.25f
#define HIDE_CONTROL_PORTAL	0.75f

#endif /* !MIC3D_HIDE_TEST_H */
