/**
 *    Name:         reference.c
 *    Description:  libmic3d's model_draw.c compiled without its SH-2 assembly, under other names: what main.c's "asm" line
 *                  compares the library's with. mic3d_model.py checks this C on the PC against the header's arithmetic
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 */

/* model_draw.c's headers as the SH-2 builds them, before the code is told it isn't one. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/divu.h>
#include <cpu/map.h>

#include <gamemath/fix16/fix16_mat43.h>

#include <mic3d/model_draw.h>
#include <mic3d/shade_rules.h>

#undef __sh__
#define model_points_place	reference_points_place
#define model_faces_draw	reference_faces_draw
#define model_draw		reference_draw

bool reference_points_place(const model_t *model, const model_view_t *view);
void reference_faces_draw(const model_t *model, const model_view_t *view, const model_list_t *list);
void reference_draw(const model_t *model, const model_view_t *view, const model_list_t *list);

#include "model_draw.c"
