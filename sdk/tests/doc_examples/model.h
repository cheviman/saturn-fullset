/**
 *    Name:         model.h
 *    Description:  The model skill page's program (#1051), sdk/template/.claude/skills/janus/reference/models.md: an animated
 *                  model with a texture of 16 colours, Gouraud tables and its lists for one side.
 *                  The names satasset gives such an asset, for doc_examples.py (#41): never linked, so no data.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <mic3d.h>

#define MODEL_POINTS		96
#define MODEL_POLYGONS		72
#define MODEL_FRAMES		8
#define MODEL_VECTORS		168
#define MODEL_TEXTURES		1
#define MODEL_LOOKUP_TABLES	1
#define MODEL_CHARACTERS_SIZE	512
#define MODEL_GOURAUDS		2
extern const mesh_frames_t model;
extern const mesh_fixed_t model_fixed;
extern texture_t model_textures[MODEL_TEXTURES];
extern attribute_t model_attributes[MODEL_POLYGONS];
extern const uint16_t model_characters[MODEL_CHARACTERS_SIZE / 2];
extern const vdp1_gouraud_table_t model_gourauds[MODEL_GOURAUDS];

// satasset has these under SATASSET_VIEW, which the page defines before its #include; doc_examples.py puts every #include first.
#define MODEL_VIEW_FRAMES	8
#define MODEL_VIEW_FIXED	1
#define MODEL_VIEW_ANGLE	16384
#define MODEL_VIEW_FAR_LEVEL	0
#define MODEL_VIEW_LIGHTS	1
extern const int32_t model_view_lights[MODEL_VIEW_LIGHTS + 1][6];
extern const int32_t model_view_places[MODEL_VIEW_FRAMES][6];
