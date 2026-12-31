/**
 *    Name:         texture_set.c
 *    Description:  A texture list whose textures are in VDP1 VRAM only while they are drawn (#700): what each frame
 *                  needs put in order of the dots it covers, what is missing loaded over what nothing uses, and the
 *                  small versions that stand for the rest. The places are liblayer2d's texture_cache (#904). It asks
 *                  nothing of libmic3d's state, so the PC builds it too (sdk/tests/texture_set); what a mesh needs is
 *                  texture_need.c's.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     31-12-2026 (0.1.1: a load in the DMA queue is drawn small until it has been sent, #1264)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include "mic3d/texture_set.h"
#include "texture_set_queue.h"

// The end of a list of textures.
#define NONE 0xFFFF

// What a texture is in this frame.
enum {
	STATE_IDLE,	// not needed
	STATE_NEEDED,	// needed, and not in VRAM
	STATE_RESIDENT,	// needed, and in VRAM
	STATE_YIELDING	// needed, and drawn small so that a larger one takes its place
};

// The small version's dots across, the least a character has (ST-013-R3 §6.6, p. 104), and a character's address in
// CMDSRCA's units (§6.5, p. 103).
#define SMALL_WIDTH 8
#define SMALL_INDEX_STRIDE (TEXTURE_SET_SMALL_BYTES / 8)

// The dots of a class before the classes of a doubling start: 0 to 3 have one each.
#define CLASS_EXACT 4
#define CLASSES_A_DOUBLING_LOG2 2

static_assert(TEXTURE_SET_SMALL_BYTES == TEXTURE_CACHE_UNIT, "a small version is a unit of the cache's places");

// texture_t's size, as TEXTURE_SIZE packs it: the width in 8 dots, then the height.
static inline uint32_t
_width_get(uint16_t size)
{
	return (uint32_t)((size >> 8) & 0x3F) * 8;
}

static inline uint32_t
_height_get(uint16_t size)
{
	return size & 0xFF;
}

static inline uint32_t
_units_bytes(uint32_t size)
{
	return (size + (TEXTURE_CACHE_UNIT - 1)) & ~(uint32_t)(TEXTURE_CACHE_UNIT - 1);
}

// The bits of a dot, by a source's bytes: 4, 8 or 16.
static uint32_t
_bits_get(uint16_t size, uint32_t bytes)
{
	const uint32_t dots = _width_get(size) * _height_get(size);

	assert((dots > 0) && "texture_set_init: a texture has no size");

	const uint32_t bits = (bytes * 8) / dots;

	assert(((bits == 4) || (bits == 8) || (bits == 16)) && "texture_set_init: a source's size isn't its texture's");

	return bits;
}

// The class of so many dots: the two bits under the highest one, and where that one is.
static uint32_t
_class_get(uint32_t dots)
{
	if (dots < CLASS_EXACT) {
		return dots;
	}

	uint32_t class_index = CLASS_EXACT;

	while (dots >= (2 * CLASS_EXACT)) {
		dots >>= 1;
		class_index += 1 << CLASSES_A_DOUBLING_LOG2;
	}

	return class_index + (dots - CLASS_EXACT);
}

// The texture's dots 8 across, each the one in the middle of what it stands for, in the texture's own colour mode: what
// the bytes say of the bits a dot has. Written by halfwords, which VDP1 VRAM takes.
static void
_small_make(const texture_set_t *set, uint32_t texture, uint32_t bits)
{
	const uint8_t * const data = (const uint8_t *)set->sources[texture].data;
	const uint32_t width = _width_get(set->entries[texture].size);
	const uint32_t height = _height_get(set->entries[texture].size);
	const uint32_t rows = (TEXTURE_SET_SMALL_BYTES * 8) / (SMALL_WIDTH * bits);
	const uint32_t pitch = (width * bits) / 8;

	union {
		uint8_t bytes[TEXTURE_SET_SMALL_BYTES];
		uint16_t words[TEXTURE_SET_SMALL_BYTES / sizeof(uint16_t)];
	} small = { .bytes = { 0 } };

	for (uint32_t y = 0; y < rows; y++) {
		const uint8_t * const row = &data[((((2 * y) + 1) * height) / (2 * rows)) * pitch];
		uint8_t * const small_row = &small.bytes[y * ((SMALL_WIDTH * bits) / 8)];

		for (uint32_t x = 0; x < SMALL_WIDTH; x++) {
			const uint32_t dot = (((2 * x) + 1) * width) / (2 * SMALL_WIDTH);

			switch (bits) {
			case 4: {
				const uint32_t code = (row[dot / 2] >> (((dot & 1) != 0) ? 0 : 4)) & 0xF;

				small_row[x / 2] |= (uint8_t)(code << (((x & 1) != 0) ? 0 : 4));
				break;
			}
			case 8:
				small_row[x] = row[dot];
				break;
			default:
				small_row[2 * x] = row[2 * dot];
				small_row[(2 * x) + 1] = row[(2 * dot) + 1];
				break;
			}
		}
	}

	volatile uint16_t * const dst =
	    (volatile uint16_t *)((uint8_t *)set->cache.base - ((set->count - texture) * TEXTURE_SET_SMALL_BYTES));

	for (uint32_t w = 0; w < (TEXTURE_SET_SMALL_BYTES / sizeof(uint16_t)); w++) {
		dst[w] = small.words[w];
	}
}

// The texture list says the small version.
static inline void
_small_use(const texture_set_t *set, uint32_t texture)
{
	texture_t * const entry = &set->textures[texture];

	entry->vram_index = (uint16_t)(set->small_index + (texture * SMALL_INDEX_STRIDE));
	entry->size = set->entries[texture].small_size;
}

// And the whole one, where the cache has it.
static inline void
_whole_use(const texture_set_t *set, uint32_t texture, const texture_cache_entry_t *held)
{
	texture_t * const entry = &set->textures[texture];

	entry->vram_index = (uint16_t)((uintptr_t)held->vram >> 3);
	entry->size = set->entries[texture].size;
}

int
texture_set_init(texture_set_t *set, const texture_set_config_t *config)
{
	assert((set != NULL) && (config != NULL));
	assert((config->textures != NULL) && (config->sources != NULL));
	assert((config->entries != NULL) && (config->records != NULL));

	const uint32_t small_bytes = config->count * TEXTURE_SET_SMALL_BYTES;
	const uint32_t kept_frames =
	    (config->kept_frames != 0) ? config->kept_frames : TEXTURE_CACHE_KEPT_FRAMES_DEFAULT;

	if ((config->vram_size <= small_bytes) ||
	    (texture_cache_init(&set->cache, (uint8_t *)config->vram + small_bytes, config->vram_size - small_bytes,
	    config->records, config->count, kept_frames) != 0)) {
		return -1;
	}

	set->textures = config->textures;
	set->sources = config->sources;
	set->entries = config->entries;
	set->load = (config->load != NULL) ? config->load : texture_set_load;
	set->upload_max = (config->upload_max != 0) ? config->upload_max : UINT32_MAX;
	set->evictions = 0;
	set->small_index = (uint16_t)((uintptr_t)config->vram >> 3);
	set->count = config->count;
	set->needed = NONE;
	set->kept_frames = (uint8_t)kept_frames;
	set->stats = (texture_set_stats_t){ .needed = 0 };

	for (uint32_t t = 0; t < config->count; t++) {
		set->entries[t] = (texture_set_entry_t){ .state = STATE_IDLE };

		if (config->sources[t].data == NULL) {
			continue;
		}

		const uint32_t bits = _bits_get(config->textures[t].size, config->sources[t].size);

		set->entries[t].size = config->textures[t].size;
		set->entries[t].small_size =
		    (uint16_t)(((SMALL_WIDTH / 8) << 8) | ((TEXTURE_SET_SMALL_BYTES * 8) / (SMALL_WIDTH * bits)));
		_small_make(set, t, bits);
		_small_use(set, t);
	}

	return 0;
}

void
texture_set_frame_begin(texture_set_t *set)
{
	uint16_t t = set->needed;

	while (t != NONE) {
		texture_set_entry_t * const entry = &set->entries[t];

		_small_use(set, t);
		entry->state = STATE_IDLE;
		t = entry->needed_next;
	}

	set->needed = NONE;
	texture_cache_frame_next(&set->cache);
}

void
texture_set_need(texture_set_t *set, texture_slot_t texture, uint32_t dots)
{
	assert(texture < set->count);

	texture_set_entry_t * const entry = &set->entries[texture];

	// Both under 2^18, so the sum never wraps
	dots = (dots < TEXTURE_SET_DOTS_MAX) ? dots : TEXTURE_SET_DOTS_MAX;

	if (entry->state != STATE_IDLE) {
		dots += entry->dots;
		entry->dots = (dots < TEXTURE_SET_DOTS_MAX) ? dots : TEXTURE_SET_DOTS_MAX;

		return;
	}

	if (set->sources[texture].data == NULL) {
		return;
	}

	entry->state = STATE_NEEDED;
	entry->dots = dots;
	entry->needed_next = set->needed;
	set->needed = texture;
}

// More than any texture's dots. A run is as long as a texture and one more: the largest, 504 by 255 dots in 16-bit
// colour, is 8033 units, and that many of these fit 32 bits.
#define COST_TAKEN (TEXTURE_SET_DOTS_MAX + 1)

// What it costs to have a texture out of VRAM: the dots it covers in this frame, if it is drawn whole. One that is
// leaving its place to another already isn't to be taken twice.
static inline uint32_t
_cost_get(const texture_set_t *set, const texture_cache_entry_t *held)
{
	const texture_set_entry_t * const entry = &set->entries[held->key[0]];

	if ((entry->state == STATE_YIELDING) || (entry->yields != 0)) {
		return COST_TAKEN;
	}

	return (entry->state == STATE_RESIDENT) ? entry->dots : 0;
}

// No room for a texture: the run of textures one beside another in VRAM that with the gaps between them holds it and
// covers least is drawn small from the next frame on, and once no list in flight uses it, the texture goes there. In
// one piece, since the cache moves nothing: as many bytes spread over the region would leave no room, and they would
// go and come back for ever. None goes for a texture that doesn't cover clearly more than all of them together: false.
static bool
_places_ask(texture_set_t *set, uint32_t texture)
{
	const texture_cache_t * const cache = &set->cache;
	const uint32_t bytes = _units_bytes(set->sources[texture].size);

	// The run from first to the texture under last, and the best so far
	texture_cache_entry_t *first = texture_cache_above(cache, NULL);
	texture_cache_entry_t *best = NULL;
	const texture_cache_entry_t *best_last = NULL;
	const uint8_t *bottom = cache->base;
	uint32_t best_cost = UINT32_MAX;
	uint32_t cost = 0;

	for (texture_cache_entry_t *last = first; last != NULL; last = texture_cache_above(cache, last)) {
		const texture_cache_entry_t * const above = texture_cache_above(cache, last);
		const uint8_t * const top = (above != NULL) ? (const uint8_t *)above->vram : (cache->base + cache->size);

		cost += _cost_get(set, last);

		// Every run that ends here and still holds it, shorter and shorter: the last one covers least
		while (((uint32_t)(top - bottom) >= bytes) && (first != above)) {
			if (cost < best_cost) {
				best = first;
				best_last = last;
				best_cost = cost;
			}

			cost -= _cost_get(set, first);
			bottom = (const uint8_t *)first->vram + first->size;
			first = texture_cache_above(cache, first);
		}
	}

	if ((best == NULL) || ((best_cost + (best_cost >> TEXTURE_SET_TAKE_SHIFT)) >= set->entries[texture].dots)) {
		return false;
	}

	for (const texture_cache_entry_t *held = best; ; held = texture_cache_above(cache, held)) {
		texture_set_entry_t * const entry = &set->entries[held->key[0]];

		if (entry->state == STATE_RESIDENT) {
			entry->yields = set->kept_frames;
		}

		if (held == best_last) {
			break;
		}
	}

	return true;
}

void
texture_set_frame_load(texture_set_t *set)
{
	texture_set_entry_t * const entries = set->entries;
	texture_set_stats_t * const stats = &set->stats;

	uint16_t classes[TEXTURE_SET_CLASSES];
	uint32_t uploaded = 0;
	// The loads of this frame that wait in the queue
	uint32_t unsent = 0;
	bool queue_full = false;
	// The classes there are, from first to under end
	uint32_t first = TEXTURE_SET_CLASSES;
	uint32_t end = 0;
	// The bytes of the smallest texture for which no other would go in this frame. They are asked from the most dots
	// down, so for the next ones no smaller either none will.
	uint32_t refused = UINT32_MAX;

	*stats = (texture_set_stats_t){ .needed = 0 };

	for (uint32_t c = 0; c < TEXTURE_SET_CLASSES; c++) {
		classes[c] = NONE;
	}

	for (uint16_t t = set->needed; t != NONE; t = entries[t].needed_next) {
		const uint32_t c = _class_get(entries[t].dots);

		entries[t].class_index = (uint8_t)c;
		entries[t].class_next = classes[c];
		classes[c] = t;
		first = (c < first) ? c : first;
		end = (c >= end) ? (c + 1) : end;
		stats->needed++;
	}

	// The ones in VRAM, from the least dots up: the cache takes the last one asked for as its newest, so when it evicts
	// by age, the ones of a frame go in the order of their dots. Before any is loaded: what this frame uses is kept.
	for (uint32_t c = first; c < end; c++) {
		for (uint16_t t = classes[c]; t != NONE; t = entries[t].class_next) {
			if (entries[t].yields != 0) {
				entries[t].yields--;
				entries[t].state = STATE_YIELDING;
				continue;
			}

			texture_cache_entry_t * const held = texture_cache_find(&set->cache, t, 0, 0);

			if (held != NULL) {
				entries[t].state = STATE_RESIDENT;
				entries[t].record = (uint16_t)(held - set->cache.records);

				// Its place is another's dots still while its load waits in the queue: drawn small meanwhile (#1264).
				// The cache's word of the program's holds the ticket, 0 once it is there
				if ((held->user != 0) && !__texture_set_queue_sent(held->user)) {
					continue;
				}

				held->user = 0;
				_whole_use(set, t, held);
				stats->resident++;
			}
		}
	}

	// The missing ones, from the most dots down.
	for (uint32_t c = end; c > first; c--) {
		for (uint16_t t = classes[c - 1]; t != NONE; t = entries[t].class_next) {
			const uint32_t size = set->sources[t].size;

			if (entries[t].state == STATE_RESIDENT) {
				entries[t].waits = 0;
				continue;
			}

			// One that leaves its place is in the cache still, and is no miss
			if (entries[t].state == STATE_YIELDING) {
				continue;
			}

			if (queue_full || ((uploaded != 0) && (size > (set->upload_max - uploaded)))) {
				stats->delayed++;
				continue;
			}

			texture_cache_entry_t * const held = texture_cache_add(&set->cache, t, 0, 0, size);

			if (held == NULL) {
				stats->no_room++;

				if (entries[t].waits != 0) {
					entries[t].waits--;
				} else if (size < refused) {
					if (_places_ask(set, t)) {
						entries[t].waits = (uint8_t)(set->kept_frames - 1);
					} else {
						refused = size;
					}
				}

				continue;
			}

			const texture_set_queue_mark_t mark = __texture_set_queue_mark();

			if (!set->load(held->vram, set->sources[t].data, size)) {
				texture_cache_remove(&set->cache, held);
				queue_full = true;
				stats->delayed++;
				continue;
			}

			entries[t].waits = 0;
			entries[t].state = STATE_RESIDENT;
			entries[t].record = (uint16_t)(held - set->cache.records);

			// One in the queue goes to VRAM at the next VBLANK-IN, and the VDP1 may start on this list before it: the
			// list keeps the small version, and the next frame that needs it looks again (#1264)
			held->user = __texture_set_queue_ticket(mark);

			if (held->user == 0) {
				_whole_use(set, t, held);
			} else {
				unsent++;
			}

			uploaded = (size < (set->upload_max - uploaded)) ? (uploaded + size) : set->upload_max;
			stats->loaded++;
			stats->loaded_bytes += size;
		}
	}

	// Those went in from the most dots down, after the ones that were there: the frame's order again.
	for (uint32_t c = first; (stats->loaded != 0) && (c < end); c++) {
		for (uint16_t t = classes[c]; t != NONE; t = entries[t].class_next) {
			if (entries[t].state == STATE_RESIDENT) {
				texture_cache_use(&set->cache, &set->cache.records[entries[t].record]);
			}
		}
	}

	stats->small = stats->needed - stats->resident - stats->loaded + unsent;
	stats->evicted = set->cache.evictions - set->evictions;
	stats->bytes_used = set->cache.bytes_used;
	set->evictions = set->cache.evictions;
}

const texture_set_stats_t *
texture_set_stats_get(const texture_set_t *set)
{
	return &set->stats;
}
