/**
 *    Name:         batch.c
 *    Description:  render_meshes_xform (#1125): a list of meshes, the slave SH-2 taking whole ones while the master
 *                  does others. Splitting each mesh (RENDER_CPUS_SPLIT, #871) costs the master more than it saves
 *                  on small ones, since each mesh pays its own hand-off; here a run of meshes is one job.
 *                  render_meshes_post and render_meshes_wait (#1140): the whole list to the slave, the master out of
 *                  libmic3d until it waits, and at the wait taking the list's last meshes while the slave draws the others
 *                  (#1158). An instance can be a frame of an animated model, or be drawn from fixed lists (#1156).
 *    Version:      0.6.0
 *    Created:      28-12-2026
 *    Modified:     29-12-2026 (0.6.0: sprites that stand in the scene in both lists, #1176);
 *                  29-12-2026 (0.5.0: that in memory the program gives, render_meshes_memory_set, #1158);
 *                  29-12-2026 (0.4.0: the master takes the list's last meshes at the wait, #1158);
 *                  29-12-2026 (0.3.0: animated models and fixed lists in both lists, #1156);
 *                  29-12-2026 (0.2.0: render_meshes_post and render_meshes_wait, #1140)
 *    Author:       Sebastian Toyos
 *
 *    The master culls the whole run first and deals what is seen, in order, keeping a balance of what each has: a
 *    mesh goes to the slave while the slave's weigh less than BATCH_SLAVE_HALVES halves of the master's, and to the
 *    master otherwise. The slave works a whole
 *    mesh of its own out, view matrix, points and faces, into the records of a slot, and the master joins them
 *    (render.c's __faces_records_join, as the split's) after its own mesh, in the list's order. So the sort lists,
 *    the command tables and the Gouraud tables come out as the master alone makes them. A mesh the slave can't do
 *    whole (a face it leaves to the master) is drawn by the master in its place.
 *
 *    The slave reads libmic3d's settings and the program's meshes, matrices and textures after purging its whole
 *    cache once a job (the SH-2's cache has no snoop function, SH7604 hardware manual 8.5.2 and 8.5.3, p.227): none of
 *    them changes while the call runs. What a mesh sets in libmic3d's state, which the master writes for its own
 *    meshes meanwhile, the slave keeps in variables of its own (faces_t).
 *
 *    A posted list (#1140) needs none of that: the master calls nothing of libmic3d until it waits (POSTED_CHECK), so
 *    the slave owns the library's whole state and runs the master's own path on it, the command tables, the sort and
 *    the pool's Gouraud tables written in place. It purges its whole cache at the job's start and the master its own
 *    at the wait: each reads what the other wrote, and the caches write through (8.4.2, p.219).
 *
 *    A master that gets to the wait first takes meshes from the list's end (#1158), one at a time, into records, as
 *    the slave does of a shared list: it reads none of what the slave's path writes and writes none of it (faces_t,
 *    #1125, the other way round), with the pools, the job, the pipeline and the inner guard's notes that path leaves
 *    free. It joins them once the slave has ended, in the list's order. Who draws what is one word, the next mesh the
 *    slave takes and the end of what is its own, changed by both with a compare and swap (libc/atomic, TAS.B), so a
 *    mesh is taken once whatever the order the two come in. An instance that isn't a plain mesh is the slave's, and
 *    so is what comes before it: the master's are the list's last, one after another.
 *
 *    All the master needs to take meshes is in memory the program gives (render_meshes_memory_set), since its records
 *    are many KB and a program may have them only for a while, or not at all: with none the wait takes nothing and a
 *    program links none of it.
 *
 *    An instance that isn't a mesh and its matrix alone (#1156) is drawn by the call that takes it (render_frame_xform,
 *    render_fixed_xform, render_frame_fixed_xform or, of sprites, render_sprites_xform, #1176), in its place in the list: by the slave in a posted list, on itself
 *    alone, and by the master in render_meshes_xform, once the run before it is drawn. So the instances of a list may
 *    share their vectors' memory: each is drawn whole before the next one's frame is worked out there.
 */

#include <assert.h>
#include <stddef.h>

#include <cpu/cache.h>
#include <cpu/job.h>
#include <cpu/perf.h>

#include "internal.h"

// The meshes of one job: a list longer than this is several jobs.
#define BATCH_MESHES		64
// The records of the slave's faces in slots, one mesh's in each, which the slave fills and the master joins: the
// slave goes at most this many meshes ahead. Each slot takes a face's quads and a cut's (#1014, #1124).
#define BATCH_SLOTS		4
#define SLOT_RECORDS		(CONFIG_MIC3D_SPLIT_RECORDS_COUNT / BATCH_SLOTS)
// What a mesh given to the slave may have: faces that leave room in its slot for the quads a cut adds, and points
// that fit the slave's own pools.
#define BATCH_FACES_MAX		(SLOT_RECORDS - 16)
#define BATCH_POINTS_MAX	128

static_assert(SLOT_RECORDS >= 32);

// A mesh's work, for the deal: a face's costs about one and a half times a point's (measured on the native: 140
// cycles a face against 90 a point, a textured unlit mesh).
#define BATCH_WEIGHT(mesh)	((3 * (mesh)->polygons_count) + (2 * (mesh)->points_count))
// The slave's share of the weight, in halves of the master's: the master also joins the slave's meshes, so the slave
// has more to work out in the same time. 2, 3, 4 and 5 were timed on the native over sdk/tests/mic3d_many, 3 about the
// best (#1125). //? not timed on the console
#define BATCH_SLAVE_HALVES	3

// A posted list's meshes the master may take: its last ones, those seen (#1158).
#define POSTED_TAIL		64
// The records a taken mesh is given past one a face, for the quads a cut adds (#1124): a face that finds no room is
// left to the master's own path, and the mesh is drawn whole by it.
#define POSTED_SLACK		8
// _claim: the slave's next mesh in the low half, the end of the slave's in the high one.
#define CLAIM_END_SHIFT		16
#define CLAIM_NEXT_MASK		0xFFFFUL

// A cache-through address (SH7604 hardware manual 8.3, table 8.2, p.216).
#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

typedef struct batch_entry {
	const mesh_t *mesh;
	const fix16_mat43_t *world_matrix;
} batch_entry_t;

typedef struct batch_result {
	uint32_t count;
	uint32_t redo;
} batch_result_t;

// What the master gives the slave's job: the run of seen meshes and which are the slave's. Read by the slave after
// its whole purge.
static struct {
	batch_entry_t entries[BATCH_MESHES];
	// The entries of the slave's meshes, by the slave's order.
	uint8_t slave[BATCH_MESHES];
	uint32_t slave_count;
} __aligned(16) _run;

// The entries gathered and not drawn yet.
static uint32_t _run_count;
// Whether each entry of the run is the slave's.
static bool _slaves[BATCH_MESHES];

// Written by the slave, read through the cache by the master; consumed the other way.
static batch_result_t _results[BATCH_SLOTS];
static uint32_t _done;
static uint32_t _consumed;

// The list posted (render_meshes_post), for the slave's job, which reads it after its whole purge.
static struct {
	const render_mesh_instance_t *instances;
	uint32_t count;
} __aligned(16) _list;
// Whether the posted list is the slave's job: not on one CPU, where the post draws it. The master's only.
static bool _list_on_slave;

// What the master and the slave share of the posted list's last meshes.
static uint32_t _claim;
static uint32_t _published;
// A mesh the master took: its records, and whether it has to draw it with its own path.
typedef struct batch_taken {
	uint16_t first;
	uint16_t count;
	bool redo;
} batch_taken_t;

// One of the posted list's last instances, a plain mesh only if seen, written by the slave before it sets _published.
typedef struct batch_tail {
	const mesh_t *mesh;
	const fix16_mat43_t *world_matrix;
	// The instance, when it isn't a plain mesh (#1156): the slave's always, and culled by its own call. Or NULL.
	const render_mesh_instance_t *call;
} batch_tail_t;

// The program's memory for the meshes the master takes (render_meshes_memory_set), from a 16-byte boundary in it: the
// master's own points and job, the list's last instances, what the master took of them, and the records.
typedef struct posted_memory {
	screen_point_t screen_points[BATCH_POINTS_MAX] __aligned(16);
	depth_value_t depth_values[BATCH_POINTS_MAX] __aligned(16);
	rgb1555_t colors[BATCH_POINTS_MAX] __aligned(16);
	slave_job_t job __aligned(16);
	batch_tail_t tail[POSTED_TAIL];
	batch_taken_t taken[POSTED_TAIL];
	split_face_t records[];
} posted_memory_t;

static_assert(sizeof(split_face_t) == RENDER_MESHES_RECORD_SIZE);
// The 15 bytes are what getting to a boundary may cost
static_assert((offsetof(posted_memory_t, records) + 15) <= RENDER_MESHES_MEMORY_FIXED);

// NULL when the program gives no memory.
static posted_memory_t *_memory;
static uint32_t _records_count;

// The slave's own points and job, and its copies of the matrices.
static screen_point_t _screen_points[BATCH_POINTS_MAX] __aligned(16);
static depth_value_t _depth_values[BATCH_POINTS_MAX] __aligned(16);
static rgb1555_t _colors[BATCH_POINTS_MAX] __aligned(16);
static slave_job_t _mesh_job __aligned(16);

static void _instance_call(const render_mesh_instance_t *instance);
static void _instances_check(const render_mesh_instance_t *instances, uint32_t count);
static void _run_draw(void);
static void _slave_run(void *arg);
static void _list_draw(const render_mesh_instance_t *instances, uint32_t count);
static void _list_run(void *arg);
static bool _slave_take(uint32_t *index);
static uint32_t _tail_take(uint32_t *total);

// Whether the slave can do a mesh whole.
static inline bool __always_inline
_mesh_batched(const mesh_t *mesh)
{
	return ((mesh->polygons_count <= BATCH_FACES_MAX) && (mesh->points_count <= BATCH_POINTS_MAX));
}

// Whether an instance is a mesh and its matrix alone: no frames, no fixed lists and no sprites, told in one test
// (#1156, #1176).
static inline bool __always_inline
_instance_plain(const render_mesh_instance_t *instance)
{
	return ((((uintptr_t)instance->frames) | ((uintptr_t)instance->fixed) | ((uintptr_t)instance->sprites)) == 0);
}

void
render_meshes_xform(const render_mesh_instance_t *instances, uint32_t count)
{
	POSTED_CHECK();

	assert((instances != NULL) || (count == 0));

	// One CPU, one mesh or a setting the slave has no way with: the list is its meshes one by one
	if ((__state.render->cpus != RENDER_CPUS_SPLIT) || (count < 2) || !__render_batch_modes_ok()) {
		for (uint32_t i = 0; i < count; i++) {
			if (_instance_plain(&instances[i])) {
				render_mesh_xform(instances[i].mesh, instances[i].world_matrix);
			} else {
				_instance_call(&instances[i]);
			}
		}

		return;
	}

	for (uint32_t i = 0; i < count; i++) {
		if (!_instance_plain(&instances[i])) {
			// In the list's order: what was gathered goes first, and the slave is then free to split this one
			_run_draw();
			_instance_call(&instances[i]);

			continue;
		}

		const mesh_t * const mesh = instances[i].mesh;
		const fix16_mat43_t * const world_matrix = instances[i].world_matrix;

		assert(mesh != NULL);
		assert(world_matrix != NULL);

		if (!__cull_mesh_seen(mesh, world_matrix)) {
			continue;
		}

		if (!_mesh_batched(mesh)) {
			// In the list's order: what was gathered goes first. This one splits as render_mesh_xform's
			_run_draw();
			__render_mesh_draw(mesh, world_matrix);

			continue;
		}

		_run.entries[_run_count].mesh = mesh;
		_run.entries[_run_count].world_matrix = world_matrix;
		_run_count++;

		if (_run_count == BATCH_MESHES) {
			_run_draw();
		}
	}

	_run_draw();
}

void
render_meshes_memory_set(void *memory, uint32_t size)
{
	POSTED_CHECK();

	_memory = NULL;
	_records_count = 0;

	if ((memory == NULL) || (size < RENDER_MESHES_MEMORY_SIZE(1))) {
		return;
	}

	posted_memory_t * const posted = (posted_memory_t *)(((uintptr_t)memory + 15) & ~(uintptr_t)15);
	const uint32_t count = (size - RENDER_MESHES_MEMORY_FIXED) / sizeof(split_face_t);

	_memory = posted;
	// A mesh's records are found by 16-bit numbers
	_records_count = (count < UINT16_MAX) ? count : UINT16_MAX;
}

void
render_meshes_post(const render_mesh_instance_t *instances, uint32_t count)
{
	POSTED_CHECK();

	assert((instances != NULL) || (count == 0));
	assert(__state.sort->sort_lists_pool != NULL);

	// What is wrong with an instance stops here, on the master, which owns the screen the assert is written on
	_instances_check(instances, count);

	// A display mode set since the last call is worked out here, not in the slave's job
	__render_display_check();

	// With two lists (#1142) the pool may still be on its way to VRAM, and the slave can't wait for that transfer
	__render_list_pool_wait();

	_list_on_slave = ((__state.render->cpus == RENDER_CPUS_SPLIT) && (count != 0));

	if (_list_on_slave) {
		_list.instances = instances;
		_list.count = count;

		*THROUGH(&_claim) = 0;
		*THROUGH(&_published) = 0;

		__slave_run_post(_list_run, &_list, sizeof(_list));
	} else {
		_list_draw(instances, count);
	}

	__meshes_posted = 1;
}

void
render_meshes_wait(void)
{
	assert((__meshes_posted != 0) && "render_meshes_wait without a render_meshes_post");

	// From here the master is in libmic3d, and what it calls of it isn't the program's
	__meshes_posted = 0;

	if (!_list_on_slave) {
		return;
	}

	uint32_t total = 0;
	uint32_t first = 0;

	// Without the program's memory nothing is taken. What draws a face in pieces is the master's own path's, which
	// the slave has
	if ((_memory != NULL) && __render_batch_modes_ok()) {
		first = _tail_take(&total);
	}

	__slave_job_wait();

	// The slave wrote libmic3d's state, its pools and the program's sort lists and tables, and this CPU's
	// cache can hold lines of any of them (the SH-2's has no snoop function, 8.5.2 and 8.5.3, p.227)
	cpu_cache_purge();

	// The master's meshes after the slave's, in the list's order
	for (uint32_t i = first; i < total; i++) {
		const batch_taken_t * const taken = &_memory->taken[i];

		if (taken->redo) {
			__render_batch_mesh_draw(_memory->tail[i].mesh, _memory->tail[i].world_matrix);
		} else {
			__faces_records_join(NULL, NULL, &_memory->records[taken->first], taken->count);
		}
	}
}

// Takes the posted list's last meshes, one at a time, and works each out into records while the slave hasn't reached
// it. Returns the first it took, total being their end: the same when it took none.
static uint32_t
_tail_take(uint32_t *total)
{
	// The slave says which of the last meshes are seen before it draws any
	if (*THROUGH(&_published) == 0) {
		cpu_jobs_wait_begin();

		while (*THROUGH(&_published) == 0) {
		}

		cpu_jobs_wait_end();
	}

	uint32_t claim = *THROUGH(&_claim);
	uint32_t first = claim >> CLAIM_END_SHIFT;
	uint32_t used = 0;
	bool begun = false;

	*total = first;

	// Nothing left to take: a master that comes this late pays no more
	if ((claim & CLAIM_NEXT_MASK) >= first) {
		return first;
	}

	// The list's entries, the records, the job and the pipeline: the slave wrote some of them last
	cpu_cache_purge();

	posted_memory_t * const memory = _memory;
	slave_job_t * const job = &memory->job;

	while ((claim & CLAIM_NEXT_MASK) < (claim >> CLAIM_END_SHIFT)) {
		const uint32_t i = (claim >> CLAIM_END_SHIFT) - 1;

		if (memory->tail[i].call != NULL) {
			break;
		}

		const mesh_t * const mesh = memory->tail[i].mesh;
		const uint32_t room = mesh->polygons_count + POSTED_SLACK;

		// One that doesn't fit is the slave's, and so are those before it: the master's are the list's last
		if ((mesh->points_count > BATCH_POINTS_MAX) || (room > (_records_count - used))) {
			break;
		}

		// Fails when the slave took a mesh meanwhile, and reads the word again
		if (!__atomic_compare_exchange_n(THROUGH(&_claim), &claim,
			(i << CLAIM_END_SHIFT) | (claim & CLAIM_NEXT_MASK), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
			continue;
		}

		if (!begun) {
			job->points.screen_points = memory->screen_points;
			job->points.depth_values = memory->depth_values;
			job->points.colors = memory->colors;
			__render_batch_slave_begin(job);
			begun = true;
		}

		job->faces_first = 0;
		job->faces_count = mesh->polygons_count;

		__render_batch_slave_setup(mesh, memory->tail[i].world_matrix, job);

		__points_xform(&job->points);

		split_face_t * const records = &memory->records[used];
		const uint32_t count = __faces_split_xform(job, __slave_pipeline_get(), records, room);

		uint32_t redo = 0;

		for (uint32_t r = 0; r < count; r++) {
			redo |= records[r].flags & SPLIT_FACE_DEFER;
		}

		memory->taken[i].first = (uint16_t)used;
		memory->taken[i].count = (uint16_t)count;
		memory->taken[i].redo = (redo != 0);

		used += count;
		first = i;

		claim = *THROUGH(&_claim);
	}

	return first;
}

// The slave's next mesh of the posted list's last ones, unless the master has taken what was left.
static bool
_slave_take(uint32_t *index)
{
	uint32_t claim = *THROUGH(&_claim);

	do {
		if ((claim & CLAIM_NEXT_MASK) >= (claim >> CLAIM_END_SHIFT)) {
			return false;
		}

		*index = claim & CLAIM_NEXT_MASK;
	} while (!__atomic_compare_exchange_n(THROUGH(&_claim), &claim, claim + 1, false, __ATOMIC_SEQ_CST,
		__ATOMIC_SEQ_CST));

	return true;
}

// An instance with a frame of an animated model or with fixed lists (#1156): the call that takes it, which asserts what
// it is given, culls it and, with two CPUs, splits its points. Or with sprites (#1176).
static void
_instance_call(const render_mesh_instance_t *instance)
{
	if (instance->sprites != NULL) {
		render_sprites_xform(instance->sprites, instance->sprites_count, instance->world_matrix);

		return;
	}

	if (instance->frames == NULL) {
		render_fixed_xform(instance->mesh, instance->fixed, instance->frame, instance->world_matrix);

		return;
	}

	assert(instance->mesh == NULL);

	if (instance->fixed == NULL) {
		render_frame_xform(instance->frames, instance->frame, instance->vectors, instance->world_matrix);
	} else {
		render_frame_fixed_xform(instance->frames, instance->fixed, instance->frame, instance->vectors,
			instance->world_matrix);
	}
}

// What the calls assert of the instances that aren't plain meshes, asked before the list is posted (#1156). Without
// asserts it is nothing.
static void
_instances_check(const render_mesh_instance_t *instances, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		const render_mesh_instance_t * const instance = &instances[i];

		if (_instance_plain(instance)) {
			continue;
		}

		assert(instance->world_matrix != NULL);

		if (instance->sprites != NULL) {
			assert((instance->mesh == NULL) && (instance->frames == NULL) && (instance->fixed == NULL));

			continue;
		}

		assert((instance->frames == NULL) != (instance->mesh == NULL));

		if (instance->frames != NULL) {
			assert(instance->vectors != NULL);
			assert(instance->frame < instance->frames->count);
		}

		if (instance->fixed != NULL) {
			assert(instance->frame < instance->fixed->count);
			assert(mesh_fixed_camera_test(instance->fixed, instance->world_matrix));
		}
	}
}

// The list's instances that are seen, each as its call draws it on one CPU.
static void
_list_draw(const render_mesh_instance_t *instances, uint32_t count)
{
	render_t * const render = __state.render;

	for (uint32_t i = 0; i < count; i++) {
		if (!_instance_plain(&instances[i])) {
			// Nothing of it is split: on the slave the split would post a job to itself
			const render_cpus_t cpus = render->cpus;

			render->cpus = RENDER_CPUS_MASTER;
			_instance_call(&instances[i]);
			render->cpus = cpus;

			continue;
		}

		const mesh_t * const mesh = instances[i].mesh;
		const fix16_mat43_t * const world_matrix = instances[i].world_matrix;

		assert(mesh != NULL);
		assert(world_matrix != NULL);

		if (__cull_mesh_seen(mesh, world_matrix)) {
			__render_batch_mesh_draw(mesh, world_matrix);
		}
	}
}

// The slave's job for a posted list: the master's path, whole, but for what the master takes of the list's end.
static void
_list_run(void *arg)
{
	(void)arg;

	__slave_job_start();

	cpu_perf_t * const perf = __slave_perf_get();

	cpu_perf_start(perf);

	// Everything read here the master, or a DMA, may have changed since this CPU last read it
	cpu_cache_purge();

	const render_mesh_instance_t * const instances = _list.instances;
	const uint32_t count = _list.count;
	// With no memory for the master there is no tail: the slave draws the whole list
	posted_memory_t * const memory = _memory;
	const uint32_t head = (memory == NULL) ? count : ((count > POSTED_TAIL) ? (count - POSTED_TAIL) : 0);
	uint32_t tail = 0;

	// The last meshes are culled first, so the master has them to take from the start
	for (uint32_t i = head; i < count; i++) {
		if (!_instance_plain(&instances[i])) {
			memory->tail[tail].call = &instances[i];
			tail++;

			continue;
		}

		assert(instances[i].mesh != NULL);
		assert(instances[i].world_matrix != NULL);

		if (__cull_mesh_seen(instances[i].mesh, instances[i].world_matrix)) {
			memory->tail[tail].mesh = instances[i].mesh;
			memory->tail[tail].world_matrix = instances[i].world_matrix;
			memory->tail[tail].call = NULL;
			tail++;
		}
	}

	// The entries are in memory before the master is told of them
	__asm__ volatile ("" : : : "memory");
	*THROUGH(&_claim) = tail << CLAIM_END_SHIFT;
	*THROUGH(&_published) = 1;

	_list_draw(instances, head);

	uint32_t i;

	while (_slave_take(&i)) {
		if (memory->tail[i].call != NULL) {
			_list_draw(memory->tail[i].call, 1);
		} else {
			__render_batch_mesh_draw(memory->tail[i].mesh, memory->tail[i].world_matrix);
		}
	}

	cpu_perf_stop(perf);
}

// Who does each mesh of the run, in order: the slave while what it has weighs less than BATCH_SLAVE_HALVES halves of
// what the master has, and no more than BATCH_SLOTS - 1 meshes in a row, the slots it can be ahead by.
static void
_run_deal(void)
{
	uint32_t master = 0;
	uint32_t slave = 0;
	uint32_t row = 0;

	_run.slave_count = 0;

	for (uint32_t i = 0; i < _run_count; i++) {
		const uint32_t weight = BATCH_WEIGHT(_run.entries[i].mesh);

		_slaves[i] = (((2 * slave) < (BATCH_SLAVE_HALVES * master)) && (row < (BATCH_SLOTS - 1)));

		if (_slaves[i]) {
			_run.slave[_run.slave_count] = (uint8_t)i;
			_run.slave_count++;
			slave += weight;
			row++;
		} else {
			master += weight;
			row = 0;
		}
	}
}

// The run gathered, drawn: the master's meshes and the slave's joined, in order.
static void
_run_draw(void)
{
	if (_run_count == 0) {
		return;
	}

	_run_deal();

	if (_run.slave_count == 0) {
		for (uint32_t i = 0; i < _run_count; i++) {
			__render_batch_mesh_draw(_run.entries[i].mesh, _run.entries[i].world_matrix);
		}

		_run_count = 0;

		return;
	}

	*THROUGH(&_done) = 0;
	*THROUGH(&_consumed) = 0;

	__slave_run_post(_slave_run, &_run, sizeof(_run));

	uint32_t next = 0;

	for (uint32_t i = 0; i < _run_count; i++) {
		if (!_slaves[i]) {
			__render_batch_mesh_draw(_run.entries[i].mesh, _run.entries[i].world_matrix);

			continue;
		}

		if (*THROUGH(&_done) <= next) {
			cpu_jobs_wait_begin();

			while (*THROUGH(&_done) <= next) {
			}

			cpu_jobs_wait_end();
		}

		const uint32_t slot = next % BATCH_SLOTS;
		const volatile batch_result_t * const result = (const volatile batch_result_t *)THROUGH(&_results[slot]);
		split_face_t * const records = &__slave_records_get()[slot * SLOT_RECORDS];

		if (result->redo != 0) {
			__render_batch_mesh_draw(_run.entries[i].mesh, _run.entries[i].world_matrix);
		} else {
			const uint32_t count = result->count;

			// This CPU's cache can hold lines of the slot's records from an earlier mesh
			cpu_cache_area_purge(records, count * sizeof(split_face_t));

			__faces_records_join(NULL, NULL, records, count);
		}

		next++;
		*THROUGH(&_consumed) = next;
	}

	__slave_job_wait();

	_run_count = 0;
}

// The slave's job: its meshes of the run, each into a slot's records.
static void
_slave_run(void *arg)
{
	(void)arg;

	__slave_job_start();

	cpu_perf_t * const perf = __slave_perf_get();

	cpu_perf_start(perf);

	// Everything read here the master, or a DMA, may have changed since this CPU last read it, and it is spread
	// over libmic3d's memory and the program's: all of the cache
	cpu_cache_purge();

	_mesh_job.points.screen_points = _screen_points;
	_mesh_job.points.depth_values = _depth_values;
	_mesh_job.points.colors = _colors;
	__render_batch_slave_begin(&_mesh_job);

	for (uint32_t next = 0; next < _run.slave_count; next++) {
		while ((next - *THROUGH(&_consumed)) >= BATCH_SLOTS) {
		}

		const batch_entry_t * const entry = &_run.entries[_run.slave[next]];
		const uint32_t slot = next % BATCH_SLOTS;
		split_face_t * const records = &__slave_records_get()[slot * SLOT_RECORDS];

		_mesh_job.faces_first = 0;
		_mesh_job.faces_count = entry->mesh->polygons_count;

		__render_batch_slave_setup(entry->mesh, entry->world_matrix, &_mesh_job);

		__points_xform(&_mesh_job.points);

		const uint32_t count = __faces_split_xform(&_mesh_job, __slave_pipeline_get(), records, SLOT_RECORDS);

		// A face left to the master would need the master's points of this mesh: the master draws it whole
		uint32_t redo = 0;

		for (uint32_t r = 0; r < count; r++) {
			redo |= records[r].flags & SPLIT_FACE_DEFER;
		}

		volatile batch_result_t * const result = (volatile batch_result_t *)THROUGH(&_results[slot]);

		result->count = count;
		result->redo = redo;

		*THROUGH(&_done) = next + 1;
	}

	cpu_perf_stop(perf);
}
