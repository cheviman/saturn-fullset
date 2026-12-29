/**
 *    Name:         host.c
 *    Description:  mic3d/bones.h on the PC (#1162): figure.c's models as text, and what each run draws, for
 *                  mic3d_bones.py to compare with its own arithmetic
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include "figure.h"

static figure_drawn_t _drawn;

static void
_numbers_put(const char *name, const int16_t *numbers, uint32_t count)
{
	printf("%s", name);

	for (uint32_t i = 0; i < count; i++) {
		printf(" %d", numbers[i]);
	}

	printf("\n");
}

static void
_mesh_put(const char *name, const bones_mesh_t *mesh, uint32_t frames)
{
	printf("mesh %s\n", name);
	_numbers_put("points", mesh->points, mesh->points_count * 3);
	printf("spans");

	for (uint32_t i = 0; i < mesh->bones_count; i++) {
		printf(" %u", mesh->spans[i]);
	}

	printf("\n");
	_numbers_put("bones", mesh->bones, frames * mesh->bones_count * BONES_BONE_WORDS);

	for (uint32_t i = 0; i < mesh->faces_count; i++) {
		const bones_face_t * const f = &mesh->faces[i];
		const int8_t * const n = &mesh->normals[i * 4];
		const bones_texture_t none = { 0 };
		const bones_texture_t * const t = (f->texture != 0) ? &mesh->textures[f->texture - 1] : &none;

		printf("face %u %u %u %u %u %u %u %u %d %d %d %u %u\n", f->points[0], f->points[1], f->points[2], f->points[3], f->color,
			f->bone, f->flags, f->texture, n[0], n[1], n[2], t->place, t->size);
	}
}

static void
_pose_put(const char *name, uint32_t number, const bones_pose_t *p)
{
	printf("pose %s %u %s %d %d %d", name, number, (p->mesh == &ground_mesh) ? "ground" : (p->mesh == &figure_mesh) ? "figure" : "wide", p->x,
		p->y, p->z);

	for (uint32_t k = 0; k < 9; k++) {
		printf(" %d", p->turn.m[k / 3][k % 3]);
	}

	printf(" %d %d %d %u %u %d %u %u %u %u %u %u %u %d %u %u\n", p->scale[0], p->scale[1], p->scale[2], p->frame, p->from, p->ratio,
		p->shapes, p->mirror_light, p->code, p->bank, p->darkest, p->character, p->mode, p->split, p->wide, p->mirrored);
	_numbers_put("light", p->light, 4);
}

int
main(void)
{
	figure_make();
	_mesh_put("figure", &figure_mesh, FIGURE_FRAMES);
	_mesh_put("wide", &figure_mesh_wide, FIGURE_FRAMES);
	_mesh_put("ground", &ground_mesh, 1);
	printf("camera %d %d %d %d %d %d\n", figure_camera.centre_x, figure_camera.centre_y, figure_camera.focal, figure_camera.near,
		figure_camera.half_width, figure_camera.half_height);
	printf("loose %u %u %u\n", LOOSE_COLOR, scene_loose_far[0], scene_loose_far[1]);

	for (uint32_t i = 0; i < ALL_POSES; i++) {
		_pose_put("scene", i, &scene_poses[i]);
	}

	for (uint32_t run = 0; run < RUNS; run++) {
		if (run < RUN_SCENE) {
			figure_alone(run);
		} else {
			figure_scene_begin(run);
			figure_scene_work_begin(0);
			figure_scene_work_begin(1);

			// The workers in turns, as if both took as long
			for (uint32_t worker = 0; figure_scene_work_one(worker); worker ^= 1) {
			}

			(void)figure_scene_link();
		}

		figure_drawn_get(run, &_drawn);
		_pose_put("run", run, &figure_poses[run]);
		printf("drawn %u %u %u %08X\n", run, _drawn.count, _drawn.behind, figure_hash(&_drawn));

		for (uint32_t i = 0; i < _drawn.count; i++) {
			const vdp1_cmdt_t * const c = _drawn.cmdts[i];

			printf("%u %u %u %u %u %d %d %d %d %d %d %d %d\n", c->cmd_ctrl, c->cmd_pmod, c->cmd_colr, c->cmd_srca, c->cmd_size, c->cmd_xa,
				c->cmd_ya, c->cmd_xb, c->cmd_yb, c->cmd_xc, c->cmd_yc, c->cmd_xd, c->cmd_yd);
		}
	}

	return 0;
}
