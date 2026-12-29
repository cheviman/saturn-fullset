/**
 *    Name:         light_point.c
 *    Description:  Point lights (#958): lights with a place and a reach, added to the Gouraud tables of a mesh of the
 *                  program's. mic3d.h, beside light_mesh_init, says the light and what it costs; sdk/tests/mic3d/point.py
 *                  checks it.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.1.1: its calls stop while a list is posted, #1140)
 *    Author:       Sebastian Toyos
 *
 *    A light gives a corner a weight, cos a (1 - (d / reach)^2)^2, what satasset's lamps give (tools/asset/lamps.c), kept
 *    in 256ths, 8 bits: h K, with h the corner's normal by the way to the light, so h = d cos a, and
 *    K = (1 - s)^2 / d, s = (d / reach)^2, which is the point's alone. So the square root and the reach are worked out once
 *    a point, and a face's corner is a dot product and a multiplication. Everything is in the mesh's own axes: the light is
 *    turned into them once, as light.c's directions are.
 *
 *    Nothing of libmic3d's calls this file, so a program without point lights links none of it.
 */

#include <assert.h>
#include <string.h>

#include <cpu/divu.h>
#include <gamemath/fix16.h>

#include "internal.h"

// A Gouraud table: 8 bytes on an 8-byte boundary (ST-013-R3 3.3), entries of 5 bits a channel (light.c).
#define TABLE_SIZE		sizeof(vdp1_gouraud_table_t)
#define CORNERS			4
#define GREEN_SHIFT		COLOR_CHANNEL_BITS
#define BLUE_SHIFT		(2 * COLOR_CHANNEL_BITS)
// The entry that changes no channel (Table 5.3, p. 64): 10H.
#define ENTRY_NONE		0x10
#define TABLE_NONE		(COLOR_MSB | (ENTRY_NONE << BLUE_SHIFT) | (ENTRY_NONE << GREEN_SHIFT) | ENTRY_NONE)

// CMDPMOD's colour mode, bits 5 to 3 (ST-013-R3 6.3): the two whose dots are RGB words, which is all the VDP1 calculates
// colour on (6.4, p. 93).
#define PMOD_COLOR_MODE(raw)	(((raw) >> 3) & 7)

#define WEIGHT_BITS		8
#define WEIGHT_ONE		(1 << WEIGHT_BITS)
#define WEIGHT_MAX		(WEIGHT_ONE - 1)
#define WEIGHT_HALF		(WEIGHT_ONE / 2)

// A weight's K is h's fix16 to WEIGHT_ONE's units by the high word of the product: WEIGHT_ONE 2^32 / reach, reach in
// fix16 too, times (1 - s)^2 and the root, whose product has 31 bits of fraction: twice it, for the high word again.
#define INVERSE_REACH_HIGH	(2 * WEIGHT_ONE)

// The way to a light over its reach, a coordinate, in 15 bits of fraction, so that a square goes in 30 and their sum in 32:
// the high word of its fix16 by 2^47 / reach. All the bits but the last, so a reach of one unit fits the divider's 32.
#define UNIT_BITS		15
#define SCALE_HIGH		((1UL << (32 - 17)) - 1)
#define SCALE_LOW		0xFFFFFFFFUL
static_assert(LIGHT_POINT_REACH_MIN == (1 << 16));

// s, their sum, 1 at the reach.
#define SQUARE_BITS		(2 * UNIT_BITS)
#define SQUARE_ONE		(1UL << SQUARE_BITS)
// 1 - s in 16 bits.
#define ONE_16			65535

// 1 / sqrt(s) for s from 1/4 to 1 in 256ths, each at its middle, by 2^15: within 0.4 %, 0.13 of 31. A smaller s is
// brought there by fours, each a factor of 2, while K stays in 32 bits: nearer than a 128th of a unit it doesn't.
#define ROOT_FIRST		64
#define ROOT_SHIFT		(SQUARE_BITS - 8)
#define FACTOR_LAST		(1UL << 31)

static const uint16_t _roots[256 - ROOT_FIRST] = {
	65281, 64781, 64292, 63814, 63347, 62889, 62442, 62004, 61575, 61154, 60742, 60339,
	59943, 59555, 59175, 58801, 58435, 58075, 57722, 57376, 57035, 56700, 56372, 56049,
	55731, 55419, 55112, 54810, 54513, 54221, 53933, 53650, 53371, 53097, 52826, 52560,
	52298, 52040, 51785, 51535, 51288, 51044, 50804, 50567, 50333, 50103, 49876, 49652,
	49430, 49212, 48997, 48784, 48574, 48367, 48163, 47961, 47761, 47564, 47370, 47178,
	46988, 46800, 46615, 46432, 46251, 46072, 45895, 45720, 45547, 45376, 45207, 45040,
	44875, 44711, 44550, 44390, 44232, 44075, 43920, 43767, 43615, 43465, 43316, 43169,
	43024, 42879, 42737, 42595, 42456, 42317, 42180, 42044, 41910, 41776, 41644, 41514,
	41384, 41256, 41129, 41003, 40878, 40754, 40631, 40510, 40390, 40270, 40152, 40035,
	39919, 39803, 39689, 39576, 39464, 39352, 39242, 39133, 39024, 38916, 38810, 38704,
	38599, 38494, 38391, 38289, 38187, 38086, 37986, 37887, 37788, 37690, 37593, 37497,
	37401, 37307, 37213, 37119, 37027, 36935, 36843, 36753, 36663, 36573, 36485, 36397,
	36309, 36222, 36136, 36051, 35966, 35882, 35798, 35715, 35632, 35550, 35469, 35388,
	35307, 35228, 35148, 35070, 34991, 34914, 34837, 34760, 34684, 34608, 34533, 34458,
	34384, 34310, 34237, 34164, 34092, 34020, 33949, 33878, 33807, 33737, 33668, 33599,
	33530, 33461, 33393, 33326, 33259, 33192, 33126, 33060, 32994, 32929, 32864, 32800,
};

// A light's sphere against the mesh's in quarters of a unit's fix16, whose differences don't pass 32 bits; and what the
// turning and the shift may have lost.
#define TOUCH_SHIFT		2
#define TOUCH_SLACK		8

// How far a world matrix' rows may be from one long: a point light's distances are the mesh's own.
#define RIGID_SLACK		FIX16(1.0 / 64.0)

// A light in the mesh's axes and what its points are worked out with.
typedef struct {
	fix16_vec3_t position;
	fix16_t reach;
	int32_t scale;
	uint32_t inverse;
} reaching_t;

static bool _local_get(const light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix, const light_point_t *point,
    light_point_t *local);
static void _reaching_set(reaching_t *reaching, const light_point_t *local);
static void _points_smooth(const light_mesh_t *light_mesh, const reaching_t *reaching, uint32_t *weights);
static void _points_flat(const light_mesh_t *light_mesh, const reaching_t *reaching, uint32_t *weights);
static uint32_t _weights_update(light_mesh_t *light_mesh, uint32_t light, const uint32_t *by_point, bool recolored);
static uint32_t _weights_clear(light_mesh_t *light_mesh, uint32_t light);
static void _face_put(light_mesh_t *light_mesh, uint32_t face);

#ifdef DEBUG
static bool _matrix_rigid(const fix16_mat33_t *rotation);
static bool _face_shaded(const polygon_t *polygon, const attribute_t *attribute);
#endif /* DEBUG */

void
light_mesh_init(light_mesh_t *light_mesh, const mesh_t *mesh, const vdp1_gouraud_table_t *gourauds,
    attribute_t *attributes, uint32_t *weights, uint32_t points_count, vdp1_vram_t vram_base)
{
	POSTED_CHECK();

	assert(light_mesh != NULL);
	assert(mesh != NULL);
	assert(attributes != NULL);
	assert(weights != NULL);
	assert((points_count != 0) && (points_count <= LIGHT_POINTS_MAX));
	// The sphere a light is tested against: satasset's, or mesh_bound_make's
	assert(mesh->bound.radius != MESH_BOUND_NONE);
	// A corner's normal: the point's, or the face's
	assert((mesh->normals != NULL) || (mesh->polygon_normals != NULL));
	assert((vram_base & (TABLE_SIZE - 1)) == 0);
	assert(vram_base >= VDP1_VRAM(0));
	assert((vram_base - VDP1_VRAM(0)) + (mesh->polygons_count * TABLE_SIZE) <= VDP1_VRAM_SIZE);

	(void)memset(light_mesh, 0, sizeof(*light_mesh));
	light_mesh->mesh = *mesh;
	light_mesh->mesh.attributes = attributes;
	light_mesh->source = mesh;
	light_mesh->gourauds = gourauds;
	light_mesh->attributes = attributes;
	light_mesh->weights = weights;
	light_mesh->points_count = points_count;
	light_mesh->vram_base = vram_base;

	(void)memset(weights, 0, LIGHT_MESH_WEIGHTS(mesh->polygons_count, points_count) * sizeof(*weights));

	for (uint32_t f = 0; f < mesh->polygons_count; f++) {
		// A face whose dots are palette numbers can't be shaded: it would stay dark beside the ones that light up
		assert(_face_shaded(&mesh->polygons[f], &mesh->attributes[f]));
		// A mesh that carries its light needs its tables: <symbol>_gourauds
		assert((gourauds != NULL) || ((mesh->attributes[f].draw_mode.raw & PMOD_GOURAUD) == 0));

		attributes[f] = mesh->attributes[f];
		attributes[f].shading_slot = f;
		_face_put(light_mesh, f);
	}
}

uint32_t
light_mesh_update(light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix, const light_point_t *points,
    uint32_t which)
{
	POSTED_CHECK();

	assert(light_mesh != NULL);
	assert(world_matrix != NULL);
	assert(points != NULL);
	assert(_matrix_rigid(&world_matrix->rotation));

	uint32_t written = 0;

	for (uint32_t l = 0; l < light_mesh->points_count; l++) {
		if ((which & (1UL << l)) == 0) {
			continue;
		}

		const uint32_t bit = 1UL << l;
		light_point_t * const last = &light_mesh->points[l];
		light_point_t local;

		if (!_local_get(light_mesh, world_matrix, &points[l], &local)) {
			if ((light_mesh->touched & bit) != 0) {
				light_mesh->touched &= ~bit;
				written += _weights_clear(light_mesh, l);
			}

			continue;
		}

		const bool was = ((light_mesh->touched & bit) != 0);
		const bool recolored = (local.color.raw != last->color.raw);
		const bool moved = !was || (local.reach != last->reach) || (local.position.x != last->position.x) ||
		    (local.position.y != last->position.y) || (local.position.z != last->position.z);

		if (!moved && !recolored) {
			continue;
		}

		*last = local;
		light_mesh->touched |= bit;

		// A weight or a K a point: the depths' pool holds a word a point of any mesh that can be drawn, and nothing
		// reads it between two meshes
		uint32_t * const by_point = moved ? (uint32_t *)__state.render->depth_values_pool : NULL;

		if (moved) {
			reaching_t reaching;

			_reaching_set(&reaching, &local);
			if (light_mesh->source->normals != NULL) {
				_points_smooth(light_mesh, &reaching, by_point);
			} else {
				_points_flat(light_mesh, &reaching, by_point);
			}
		}

		written += _weights_update(light_mesh, l, by_point, recolored);
	}

	return written;
}

void
light_mesh_base_lights_set(light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix,
    vdp1_gouraud_table_t *gourauds)
{
	POSTED_CHECK();

	assert(light_mesh != NULL);
	assert(world_matrix != NULL);
	assert(gourauds != NULL);
	// With none on there is no light to take, and RENDER_FLAGS_LIGHTING lights nothing either
	assert(__state.light->light_count != 0);

	const mesh_t * const mesh = light_mesh->source;
	const light_t * const light = __state.light;

	__state.render->world_matrix = world_matrix;
	__light_transform();

	light_mesh->gourauds = gourauds;
	light_mesh->own_tables = true;

	for (uint32_t f = 0; f < mesh->polygons_count; f++) {
		for (uint32_t k = 0; k < CORNERS; k++) {
			const fix16_vec3_t * const normal = (mesh->normals != NULL)
			    ? &mesh->normals[mesh->polygons[f].indices.p[k]] : &mesh->polygon_normals[f];

			gourauds[f].colors[k].raw = __light_vertex_color(light->world_light_matrix, light->color_matrix,
			    light->enabled_mask, normal);
		}
		_face_put(light_mesh, f);
	}
}

void
light_mesh_xform(const light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix)
{
	POSTED_CHECK();

	assert(light_mesh != NULL);
	// Each gives the faces tables of its own in place of these: the mesh would be drawn without its point lights
	assert(!RENDER_FLAG_TEST(DEPTH_CUE));
	assert(!RENDER_FLAG_TEST(LIGHTING));

	// No light on it: the program's own mesh, as if there were none
	if ((light_mesh->touched == 0) && !light_mesh->own_tables) {
		render_mesh_xform(light_mesh->source, world_matrix);

		return;
	}

	const vdp1_vram_t gst_base = __state.gst->vram_base;

	gst_set(light_mesh->vram_base);
	render_mesh_xform(&light_mesh->mesh, world_matrix);
	gst_set(gst_base);
}

// The light in the mesh's axes, or false when it is off, black, or its sphere doesn't meet the mesh's. A light far away
// costs this much.
static bool
_local_get(const light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix, const light_point_t *point,
    light_point_t *local)
{
	const mesh_bound_t * const bound = &light_mesh->source->bound;
	const fix16_vec3_t * const from = &world_matrix->translation;

	if ((point->color.raw & ~COLOR_MSB) == 0) {
		return false;
	}

	assert(point->reach >= LIGHT_POINT_REACH_MIN);

	fix16_vec3_t way;
	fix16_vec3_t turned;

	// The rotation's inverse is its transpose: a row vector by the matrix, as __light_transform's
	way.x = (point->position.x >> TOUCH_SHIFT) - (from->x >> TOUCH_SHIFT);
	way.y = (point->position.y >> TOUCH_SHIFT) - (from->y >> TOUCH_SHIFT);
	way.z = (point->position.z >> TOUCH_SHIFT) - (from->z >> TOUCH_SHIFT);
	fix16_vec3_mat33_mul(&way, &world_matrix->rotation, &turned);

	const int32_t x = turned.x - (bound->center.x >> TOUCH_SHIFT);
	const int32_t y = turned.y - (bound->center.y >> TOUCH_SHIFT);
	const int32_t z = turned.z - (bound->center.z >> TOUCH_SHIFT);
	const int32_t both = (point->reach >> TOUCH_SHIFT) + (bound->radius >> TOUCH_SHIFT) + TOUCH_SLACK;

	if (((int64_t)x * x) + ((int64_t)y * y) + ((int64_t)z * z) >= ((int64_t)both * both)) {
		return false;
	}

	// No way from a point to the light passes fix16 then
	assert((uint32_t)both + (uint32_t)(bound->radius >> TOUCH_SHIFT) < ((uint32_t)INT32_MAX >> TOUCH_SHIFT));

	way.x = point->position.x - from->x;
	way.y = point->position.y - from->y;
	way.z = point->position.z - from->z;
	fix16_vec3_mat33_mul(&way, &world_matrix->rotation, &local->position);
	local->reach = point->reach;
	local->color = point->color;

	return true;
}

static void
_reaching_set(reaching_t *reaching, const light_point_t *local)
{
	reaching->position = local->position;
	reaching->reach = local->reach;

	cpu_divu_64_32_set(SCALE_HIGH, SCALE_LOW, local->reach);
	reaching->scale = cpu_divu_quotient_get();
	cpu_divu_64_32_set(INVERSE_REACH_HIGH, 0, local->reach);
	reaching->inverse = cpu_divu_quotient_get();
}

static inline int32_t __always_inline
_high(int32_t a, int32_t b)
{
	return (int32_t)(((int64_t)a * b) >> 32);
}

// K of a point, and the way from it to the light; 0 out of its reach. The box first, which most points of a room are out
// of, and which keeps the squares in 32 bits.
static inline uint32_t __always_inline
_point_factor(const reaching_t *reaching, const fix16_vec3_t *point, fix16_vec3_t *way)
{
	const fix16_t reach = reaching->reach;

	way->x = reaching->position.x - point->x;
	if ((uint32_t)(way->x + reach) > (2 * (uint32_t)reach)) {
		return 0;
	}
	way->y = reaching->position.y - point->y;
	if ((uint32_t)(way->y + reach) > (2 * (uint32_t)reach)) {
		return 0;
	}
	way->z = reaching->position.z - point->z;
	if ((uint32_t)(way->z + reach) > (2 * (uint32_t)reach)) {
		return 0;
	}

	const int32_t x = _high(way->x, reaching->scale);
	const int32_t y = _high(way->y, reaching->scale);
	const int32_t z = _high(way->z, reaching->scale);
	uint32_t part = (uint32_t)(x * x) + (uint32_t)(y * y) + (uint32_t)(z * z);

	if (part >= SQUARE_ONE) {
		return 0;
	}

	const uint32_t left = ONE_16 - (part >> (SQUARE_BITS - 16));
	uint32_t inverse = reaching->inverse;

	while ((part < (SQUARE_ONE / 4)) && (inverse < FACTOR_LAST)) {
		part <<= 2;
		inverse <<= 1;
	}

	const uint32_t index = max(part >> ROOT_SHIFT, (uint32_t)ROOT_FIRST) - ROOT_FIRST;
	// (1 - s)^2 by 2^16 and the root by 2^15, under 2^32
	const uint32_t falloff = ((left * left) >> 16) * _roots[index];

	return (uint32_t)(((uint64_t)falloff * inverse) >> 32);
}

static inline uint32_t __always_inline
_weight_get(fix16_t height, uint32_t factor)
{
	if (height <= 0) {
		return 0;
	}

	const uint32_t weight = ((uint64_t)(uint32_t)height * factor) >> 32;

	return min(weight, (uint32_t)WEIGHT_MAX);
}

// Each point's weight, by its own normal.
static void
_points_smooth(const light_mesh_t *light_mesh, const reaching_t *reaching, uint32_t *weights)
{
	const mesh_t * const mesh = light_mesh->source;
	const fix16_vec3_t *point = mesh->points;
	const fix16_vec3_t *normal = mesh->normals;

	for (uint32_t left = mesh->points_count; left != 0; left--, point++, normal++) {
		fix16_vec3_t way;
		const uint32_t factor = _point_factor(reaching, point, &way);

		*weights++ = (factor == 0) ? 0 : _weight_get(fix16_vec3_dot(normal, &way), factor);
	}
}

// Each point's K: the normal is each face's.
static void
_points_flat(const light_mesh_t *light_mesh, const reaching_t *reaching, uint32_t *weights)
{
	const mesh_t * const mesh = light_mesh->source;
	const fix16_vec3_t *point = mesh->points;

	for (uint32_t left = mesh->points_count; left != 0; left--, point++) {
		fix16_vec3_t way;

		*weights++ = _point_factor(reaching, point, &way);
	}
}

// The four weights of each face, from its points' (by_point NULL: the ones it has), and its table when any changed, or the
// light's colour did and it has some of it. Returns how many tables were written.
static uint32_t
_weights_update(light_mesh_t *light_mesh, uint32_t light, const uint32_t *by_point, bool recolored)
{
	const mesh_t * const mesh = light_mesh->source;
	const uint32_t stride = light_mesh->points_count;
	const polygon_t *polygon = mesh->polygons;
	const bool smooth = (mesh->normals != NULL);
	uint32_t *word = &light_mesh->weights[light];
	uint32_t written = 0;

	for (uint32_t f = 0; f < mesh->polygons_count; f++, polygon++, word += stride) {
		const uint32_t before = *word;
		uint32_t after = before;

		if (by_point != NULL) {
			const uint32_t a = by_point[polygon->indices.p0];
			const uint32_t b = by_point[polygon->indices.p1];
			const uint32_t c = by_point[polygon->indices.p2];
			const uint32_t d = by_point[polygon->indices.p3];

			after = 0;
			if ((a | b | c | d) == 0) {
				// Nothing of it is in reach
			} else if (smooth) {
				after = (a << 24) | (b << 16) | (c << 8) | d;
			} else {
				const fix16_vec3_t * const normal = &mesh->polygon_normals[f];
				const fix16_t height = fix16_vec3_dot(normal, &light_mesh->points[light].position);

				after = _weight_get(height - fix16_vec3_dot(normal, &mesh->points[polygon->indices.p0]), a);
				after = (after << WEIGHT_BITS) |
				    _weight_get(height - fix16_vec3_dot(normal, &mesh->points[polygon->indices.p1]), b);
				after = (after << WEIGHT_BITS) |
				    _weight_get(height - fix16_vec3_dot(normal, &mesh->points[polygon->indices.p2]), c);
				after = (after << WEIGHT_BITS) |
				    _weight_get(height - fix16_vec3_dot(normal, &mesh->points[polygon->indices.p3]), d);
			}
		}

		if ((after != before) || (recolored && (after != 0))) {
			*word = after;
			_face_put(light_mesh, f);
			written++;
		}
	}

	return written;
}

static uint32_t
_weights_clear(light_mesh_t *light_mesh, uint32_t light)
{
	uint32_t *word = &light_mesh->weights[light];
	uint32_t written = 0;

	for (uint32_t f = 0; f < light_mesh->source->polygons_count; f++, word += light_mesh->points_count) {
		if (*word != 0) {
			*word = 0;
			_face_put(light_mesh, f);
			written++;
		}
	}

	return written;
}

// An entry and the lights on it, each channel's sum over WEIGHT_ONE to the nearest, and kept to 5 bits.
static inline uint32_t __always_inline
_entry_get(uint32_t entry, uint32_t red_blue, uint32_t green)
{
	red_blue += (WEIGHT_HALF << 16) | WEIGHT_HALF;
	green += WEIGHT_HALF;

	const uint32_t red = (entry & COLOR_CHANNEL_MASK) + ((red_blue >> WEIGHT_BITS) & 0xFF);
	const uint32_t greens = ((entry >> GREEN_SHIFT) & COLOR_CHANNEL_MASK) + (green >> WEIGHT_BITS);
	const uint32_t blue = ((entry >> BLUE_SHIFT) & COLOR_CHANNEL_MASK) + (red_blue >> (16 + WEIGHT_BITS));

	return (COLOR_MSB | (min(blue, (uint32_t)COLOR_CHANNEL_MAX) << BLUE_SHIFT) |
	    (min(greens, (uint32_t)COLOR_CHANNEL_MAX) << GREEN_SHIFT) | min(red, (uint32_t)COLOR_CHANNEL_MAX));
}

// A light's red and blue in a word's halves, and its green.
static inline void __always_inline
_color_split(rgb1555_t color, uint32_t *red_blue, uint32_t *green)
{
	const uint32_t raw = color.raw;

	*red_blue = (((raw >> BLUE_SHIFT) & COLOR_CHANNEL_MASK) << 16) | (raw & COLOR_CHANNEL_MASK);
	*green = (raw >> GREEN_SHIFT) & COLOR_CHANNEL_MASK;
}

// A face's table in VDP1 VRAM: its own entries, or the ones that change nothing, and each light's colour by its weight,
// kept to 5 bits. A face with neither goes out as the mesh has it, unshaded.
static void
_face_put(light_mesh_t *light_mesh, uint32_t face)
{
	const attribute_t * const attribute = &light_mesh->source->attributes[face];
	const uint32_t count = light_mesh->points_count;
	const uint32_t * const words = &light_mesh->weights[face * count];
	const bool shaded = light_mesh->own_tables || ((attribute->draw_mode.raw & PMOD_GOURAUD) != 0);

	const uint16_t *base;
	base = NULL;

	if (shaded) {
		base = &light_mesh->gourauds[light_mesh->own_tables ? face : attribute->shading_slot].colors[0].raw;
	}

	// The last light with some of it here, and how many have
	uint32_t weights = 0;
	uint32_t light = 0;
	uint32_t lights = 0;

	for (uint32_t l = 0; l < count; l++) {
		if (words[l] != 0) {
			weights = words[l];
			light = l;
			lights++;
		}
	}

	if (!shaded && (lights == 0)) {
		light_mesh->attributes[face].draw_mode.raw = attribute->draw_mode.raw;

		return;
	}

	light_mesh->attributes[face].draw_mode.raw = attribute->draw_mode.raw | PMOD_GOURAUD;

	volatile uint32_t * const table = (volatile uint32_t *)(light_mesh->vram_base + (face * TABLE_SIZE));
	const uint16_t entries[CORNERS] = { TABLE_NONE, TABLE_NONE, TABLE_NONE, TABLE_NONE };

	if (base == NULL) {
		base = entries;
	}

	if (lights == 0) {
		table[0] = ((uint32_t)base[0] << 16) | base[1];
		table[1] = ((uint32_t)base[2] << 16) | base[3];

		return;
	}

	uint32_t red_blue;
	uint32_t green;

	_color_split(light_mesh->points[light].color, &red_blue, &green);

	// One light, as on most faces: nothing to add up
	if (lights == 1) {
		uint32_t pair;

		pair = _entry_get(base[0], red_blue * (weights >> 24), green * (weights >> 24)) << 16;
		pair |= _entry_get(base[1], red_blue * ((weights >> 16) & WEIGHT_MAX), green * ((weights >> 16) & WEIGHT_MAX));
		table[0] = pair;
		pair = _entry_get(base[2], red_blue * ((weights >> 8) & WEIGHT_MAX), green * ((weights >> 8) & WEIGHT_MAX)) << 16;
		pair |= _entry_get(base[3], red_blue * (weights & WEIGHT_MAX), green * (weights & WEIGHT_MAX));
		table[1] = pair;

		return;
	}

	// Red and blue in a word's halves: LIGHT_POINTS_MAX lights of 31 by WEIGHT_MAX are 63240
	uint32_t red_blues[CORNERS] = { 0, 0, 0, 0 };
	uint32_t greens[CORNERS] = { 0, 0, 0, 0 };

	for (uint32_t l = 0; l <= light; l++) {
		weights = words[l];
		if (weights == 0) {
			continue;
		}

		_color_split(light_mesh->points[l].color, &red_blue, &green);
		for (uint32_t k = CORNERS; k != 0; k--) {
			const uint32_t weight = weights & WEIGHT_MAX;

			weights >>= WEIGHT_BITS;
			red_blues[k - 1] += red_blue * weight;
			greens[k - 1] += green * weight;
		}
	}

	for (uint32_t k = 0; k < CORNERS; k += 2) {
		table[k / 2] = (_entry_get(base[k], red_blues[k], greens[k]) << 16) |
		    _entry_get(base[k + 1], red_blues[k + 1], greens[k + 1]);
	}
}

static_assert((LIGHT_POINTS_MAX * COLOR_CHANNEL_MAX * WEIGHT_MAX) + WEIGHT_HALF <= 0xFFFF);

#ifdef DEBUG
static bool
_matrix_rigid(const fix16_mat33_t *rotation)
{
	for (uint32_t r = 0; r < 3; r++) {
		const fix16_t square = fix16_vec3_dot(&rotation->row[r], &rotation->row[r]);

		if ((square < (FIX16(1.0) - RIGID_SLACK)) || (square > (FIX16(1.0) + RIGID_SLACK))) {
			return false;
		}
	}

	return true;
}

static bool
_face_shaded(const polygon_t *polygon, const attribute_t *attribute)
{
	if (!polygon->flags.use_texture) {
		return ((attribute->palette_data.raw & COLOR_MSB) != 0);
	}

	const uint32_t mode = PMOD_COLOR_MODE(attribute->draw_mode.raw);

	return ((mode == VDP1_CMDT_CM_CLUT_16) || (mode == VDP1_CMDT_CM_RGB_32768));
}
#endif /* DEBUG */
