/**
 *    Name:         scene.h
 *    Description:  What the benchmark's main.c (#698) asks of its scenes: scenes.c's four drawn ones, and load.c's files.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef BENCH_SCENE_H
#define BENCH_SCENE_H

#include <stdint.h>

// What a frame's drawing gave libmic3d and copied to VDP1 VRAM.
typedef struct bench_drawn {
	uint32_t faces;
	uint32_t uploaded;
} bench_drawn_t;

// A drawn scene. start sets libmic3d and VDP1 VRAM for it, with the VDP1 at rest; place puts the camera and the models
// where the frame of the path has them; draw is the part measured, all of the scene's drawing but render_end; vram is
// the bytes of textures it has in VDP1 VRAM.
typedef struct bench_scene {
	void (*start)(void);
	void (*place)(uint32_t frame);
	void (*draw)(bench_drawn_t *drawn);
	uint32_t (*vram)(void);
} bench_scene_t;

// BENCH_SCENE_CPU to BENCH_SCENE_TEXTURE, by number.
extern const bench_scene_t bench_scenes[];

// The screen's mode, before main (demo3d's); then the VDP1 and the VDP2, libmic3d and the scenes' pictures, once.
void bench_scenes_mode_set(void);
void bench_scenes_init(void);
void bench_text_init(void);

// Janus's hash of longwords for the files and the program (bench.h).
uint32_t bench_hash(const void *data, uint32_t bytes);

// The slowed control's empty loop (main.c's BENCH_SLOW), inside what is timed; nothing otherwise.
void bench_slow(void);

// The load scene's files: how many failed to start the disc (0 or 1), and one file, its row filled. Its name for the
// screen.
uint32_t bench_load_init(void);
void bench_load_file(uint32_t file, volatile uint32_t *row);
const char *bench_load_name(uint32_t file);

#endif /* !BENCH_SCENE_H */
