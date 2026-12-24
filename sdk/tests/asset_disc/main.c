/**
 *    Name:         main.c
 *    Description:  sdk/tests/asset_disc's program (#913): reads each of its assets' files from the disc, two of them packed,
 *                  and compares every array in it, found by the file's own header, with the same source's array linked
 *                  into the program, whose bytes are the SH-2 compiler's. ASSET_DISC_CONTROL changes a byte of each
 *                  array after the read: every comparison must fail. Each one's line goes out through printf over the
 *                  master's SCI, and the back screen ends green or red for a console.
 *    Version:      0.3.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.3.0: a mesh with levels of detail, #1015)
 *                  24-12-2026 (0.2.0: a mesh with lookup tables and a colour bank, #704)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>
#include <mic3d.h>

#include <fs/cd/cdfs.h>
#include <fs_load.h>
#include <mm/lwram.h>

// The files' headers and the linked arrays'.
#include "big.h"
#include "cask.h"
#include "cells4.h"
#include "cells8.h"
#include "colors.h"
#include "glyphs.h"
#include "house.h"
#include "lit.h"
#include "lamps.h"
#include "model.h"
#include "picture.h"
#include "plane.h"
#include "sheet.h"
#include "sprite16.h"
#include "sprite8.h"
#include "tone16.h"
#include "tone8.h"
#include "tune.h"
#include "linked_big.h"
#include "linked_cask.h"
#include "linked_cells4.h"
#include "linked_cells8.h"
#include "linked_colors.h"
#include "linked_glyphs.h"
#include "linked_house.h"
#include "linked_lit.h"
#include "linked_lamps.h"
#include "linked_model.h"
#include "linked_picture.h"
#include "linked_plane.h"
#include "linked_sheet.h"
#include "linked_sprite16.h"
#include "linked_sprite8.h"
#include "linked_tone16.h"
#include "linked_tone8.h"
#include "linked_tune.h"

#define COLOR_PASSED	RGB1555(1, 0, 20, 0)
#define COLOR_FAILED	RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR	VDP2_VRAM_ADDR(3, 0x01FFFE)

typedef struct {
	const char *name;
	uint32_t offset;
	uint32_t size;
	const void *linked;
	uint32_t linked_size;
} array_t;

typedef struct {
	const char *file;
	bool packed;
	uint32_t size;
	const array_t *arrays;
	uint32_t count;
} asset_t;

#define ARRAY(UPPER, PART, linked)	{ #UPPER "_" #PART, UPPER##_##PART##_OFFSET, UPPER##_##PART##_SIZE, linked, sizeof(linked) }
#define ASSET(file, packed, UPPER, arrays)	{ file, packed, UPPER##_FILE_SIZE, arrays, sizeof(arrays) / sizeof((arrays)[0]) }

static const array_t _picture[] = { ARRAY(PICTURE, DATA, linked_picture) };
static const array_t _cells4[] = { ARRAY(CELLS4, DATA, linked_cells4), ARRAY(CELLS4, PALETTE, linked_cells4_palette) };
static const array_t _cells8[] = { ARRAY(CELLS8, DATA, linked_cells8), ARRAY(CELLS8, PALETTE, linked_cells8_palette) };
static const array_t _plane[] = { ARRAY(PLANE, DATA, linked_plane), ARRAY(PLANE, MAP, linked_plane_map),
	ARRAY(PLANE, PALETTE, linked_plane_palette) };
static const array_t _big[] = { ARRAY(BIG, DATA, linked_big), ARRAY(BIG, MAP, linked_big_map),
	ARRAY(BIG, PALETTE, linked_big_palette) };
static const array_t _sheet[] = { ARRAY(SHEET, DATA, linked_sheet), ARRAY(SHEET, PALETTE, linked_sheet_palette) };
static const array_t _sprite8[] = { ARRAY(SPRITE8, DATA, linked_sprite8),
	ARRAY(SPRITE8, PALETTE, linked_sprite8_palette) };
static const array_t _sprite16[] = { ARRAY(SPRITE16, DATA, linked_sprite16) };
static const array_t _glyphs[] = { ARRAY(GLYPHS, DATA, linked_glyphs), ARRAY(GLYPHS, PALETTE, linked_glyphs_palette),
	ARRAY(GLYPHS, CHARS, linked_glyphs_chars), ARRAY(GLYPHS, CHAR_GLYPHS, linked_glyphs_char_glyphs),
	ARRAY(GLYPHS, WIDTHS, linked_glyphs_widths) };
static const array_t _house[] = { ARRAY(HOUSE, POINTS, linked_house_points), ARRAY(HOUSE, NORMALS, linked_house_normals),
	ARRAY(HOUSE, POLYGONS, linked_house_polygons), ARRAY(HOUSE, POLYGON_NORMALS, linked_house_polygon_normals),
	ARRAY(HOUSE, ATTRIBUTES, linked_house_attributes) };
static const array_t _model[] = { ARRAY(MODEL, POINTS, linked_model_points), ARRAY(MODEL, NORMALS, linked_model_normals),
	ARRAY(MODEL, POLYGONS, linked_model_polygons), ARRAY(MODEL, POLYGON_NORMALS, linked_model_polygon_normals),
	ARRAY(MODEL, ATTRIBUTES, linked_model_attributes), ARRAY(MODEL, TEXTURES, linked_model_textures),
	ARRAY(MODEL, CHARACTERS, linked_model_characters) };
static const array_t _colors[] = { ARRAY(COLORS, POINTS, linked_colors_points),
	ARRAY(COLORS, POLYGONS, linked_colors_polygons), ARRAY(COLORS, POLYGON_NORMALS, linked_colors_polygon_normals),
	ARRAY(COLORS, ATTRIBUTES, linked_colors_attributes), ARRAY(COLORS, TEXTURES, linked_colors_textures),
	ARRAY(COLORS, CHARACTERS, linked_colors_characters), ARRAY(COLORS, PALETTE, linked_colors_palette) };
static const array_t _lit[] = { ARRAY(LIT, POINTS, linked_lit_points), ARRAY(LIT, POLYGONS, linked_lit_polygons),
	ARRAY(LIT, POLYGON_NORMALS, linked_lit_polygon_normals), ARRAY(LIT, ATTRIBUTES, linked_lit_attributes),
	ARRAY(LIT, GOURAUDS, linked_lit_gourauds), ARRAY(LIT, TEXTURES, linked_lit_textures),
	ARRAY(LIT, CHARACTERS, linked_lit_characters) };
static const array_t _lamps[] = { ARRAY(LAMPS, POINTS, linked_lamps_points),
	ARRAY(LAMPS, POLYGONS, linked_lamps_polygons), ARRAY(LAMPS, POLYGON_NORMALS, linked_lamps_polygon_normals),
	ARRAY(LAMPS, ATTRIBUTES, linked_lamps_attributes), ARRAY(LAMPS, GOURAUDS, linked_lamps_gourauds),
	ARRAY(LAMPS, LAMPS_TORCH, linked_lamps_lamps_torch), ARRAY(LAMPS, LAMPS_COLD, linked_lamps_lamps_cold),
	ARRAY(LAMPS, TEXTURES, linked_lamps_textures), ARRAY(LAMPS, CHARACTERS, linked_lamps_characters) };
static const array_t _cask[] = { ARRAY(CASK, POINTS, linked_cask_points), ARRAY(CASK, POLYGONS, linked_cask_polygons),
	ARRAY(CASK, POLYGON_NORMALS, linked_cask_polygon_normals), ARRAY(CASK, ATTRIBUTES, linked_cask_attributes),
	ARRAY(CASK, GOURAUDS, linked_cask_gourauds), ARRAY(CASK, TEXTURES, linked_cask_textures),
	ARRAY(CASK, CHARACTERS, linked_cask_characters) };
static const array_t _tone16[] = { ARRAY(TONE16, DATA, linked_tone16) };
static const array_t _tone8[] = { ARRAY(TONE8, DATA, linked_tone8) };
static const array_t _tune[] = { ARRAY(TUNE, DATA, linked_tune) };

static const asset_t _assets[] = {
	ASSET("PICTURE.RGB", false, PICTURE, _picture),
	ASSET("CELLS4.PAL", false, CELLS4, _cells4),
	ASSET("CELLS8.PAL", false, CELLS8, _cells8),
	ASSET("PLANE.TIL", true, PLANE, _plane),
	ASSET("BIG.TIL", false, BIG, _big),
	ASSET("SHEET.SPR", false, SHEET, _sheet),
	ASSET("SPRITE8.SPR", false, SPRITE8, _sprite8),
	ASSET("SPRITE16.SPR", false, SPRITE16, _sprite16),
	ASSET("GLYPHS.FNT", false, GLYPHS, _glyphs),
	ASSET("HOUSE.MSH", false, HOUSE, _house),
	ASSET("MODEL.MSH", true, MODEL, _model),
	ASSET("COLORS.MSH", false, COLORS, _colors),
	ASSET("LIT.MSH", false, LIT, _lit),
	ASSET("LAMPS.MSH", false, LAMPS, _lamps),
	ASSET("CASK.MSH", false, CASK, _cask),
	ASSET("TONE16.PCM", false, TONE16, _tone16),
	ASSET("TONE8.PCM", false, TONE8, _tone8),
	ASSET("TUNE.SNG", false, TUNE, _tune),
};

static bool _failed = false;

static void
_check(const char *name, bool ok, uint32_t value)
{
	printf("asset_disc: %s %s %lu\n", name, ok ? "PASS" : "FAIL", (unsigned long)value);
	_failed = _failed || !ok;
}

// The whole file into file, by the call each kind has; its bytes, 0 when it can't be read.
static uint32_t
_read(const asset_t *asset, uint8_t *file)
{
	if (asset->packed) {
		size_t size = 0;

		return (fs_load(asset->file, file, LWRAM_SIZE, &size) == FS_LOAD_OK) ? size : 0;
	}

	cdfs_path_entry_t entry;

	if (cdfs_path_find(asset->file, &entry) != 0 || entry.size > LWRAM_SIZE ||
	    cd_block_sectors_read(entry.starting_fad, file, entry.size) != 0) {
		return 0;
	}
	return entry.size;
}

// What a mesh's function builds over the file: each pointer at its array, and the counts.
static bool
_model_mesh(void *file)
{
	const mesh_t mesh = model(file);

	return mesh.points == model_points(file) && mesh.points_count == linked_model.points_count &&
	    mesh.normals == model_normals(file) && mesh.polygons == model_polygons(file) &&
	    mesh.polygon_normals == model_polygon_normals(file) && mesh.attributes == model_attributes(file) &&
	    mesh.polygons_count == linked_model.polygons_count &&
	    memcmp(&mesh.bound, &linked_model.bound, sizeof(mesh.bound)) == 0 &&
	    memcmp(model_textures(file), linked_model_textures, sizeof(linked_model_textures)) == 0;
}

// What a mesh's levels' function builds over the file: each level's faces, points, sphere and size are the linked one's.
static bool
_cask_levels(void *file)
{
	cask_levels_t room;
	const mesh_levels_t levels = cask_levels(file, &room);
	bool same = levels.levels == room.steps && levels.count == linked_cask_levels.count &&
	    levels.margin == linked_cask_levels.margin;

	for (uint32_t i = 0; same && i < levels.count; i++) {
		const mesh_t * const mesh = levels.levels[i].mesh;
		const mesh_t * const linked = linked_cask_levels.levels[i].mesh;

		same = levels.levels[i].dots == linked_cask_levels.levels[i].dots && mesh->points == cask_points(file) &&
		    mesh->normals == linked->normals && mesh->points_count == linked->points_count &&
		    mesh->polygons_count == linked->polygons_count &&
		    mesh->polygons - cask_polygons(file) == linked->polygons - linked_cask_polygons &&
		    mesh->polygon_normals - cask_polygon_normals(file) == linked->polygon_normals - linked_cask_polygon_normals &&
		    mesh->attributes - cask_attributes(file) == linked->attributes - linked_cask_attributes &&
		    memcmp(&mesh->bound, &linked->bound, sizeof(mesh->bound)) == 0;
	}
	return same;
}

int
main(void)
{
	uint8_t * const file = (uint8_t *)LWRAM(0);

	vdp2_sync();
	vdp2_sync_wait();
	cd_block_init();

	for (uint32_t i = 0; i < sizeof(_assets) / sizeof(_assets[0]); i++) {
		const asset_t *asset = &_assets[i];
		const uint32_t size = _read(asset, file);

		_check(asset->file, size == asset->size, size);
		if (size != asset->size) {
			continue;
		}
		for (uint32_t k = 0; k < asset->count; k++) {
			const array_t *a = &asset->arrays[k];

#ifdef ASSET_DISC_CONTROL
			file[a->offset + a->size / 2] ^= 0x01;
#endif
			_check(a->name, a->size == a->linked_size && memcmp(file + a->offset, a->linked, a->size) == 0, a->size);
		}
		if (asset->arrays == _model) {
			_check("MODEL_MESH", _model_mesh(file), linked_model.polygons_count);
		}
		if (asset->arrays == _cask) {
			_check("CASK_LEVELS", _cask_levels(file), CASK_LEVELS_POLYGONS);
		}
		if (asset->arrays == _house) {
			_check("HOUSE_MESH", house(file).normals == house_normals(file), HOUSE_POLYGONS);
		}
	}
	printf("asset_disc: end\n");

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, _failed ? COLOR_FAILED : COLOR_PASSED);
	vdp2_tvmd_display_set();
	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
