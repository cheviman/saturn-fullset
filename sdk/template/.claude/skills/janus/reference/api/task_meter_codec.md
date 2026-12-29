<!--
	Name:         task_meter_codec.md
	Description:  libtask, libmeter and libcodec's calls, one line each, to find the one a task needs (#52); drafted from the headers by the
	              local worker and read against them
	Version:      0.5.0
	Created:      17-12-2026
	Modified:     29-12-2026 (0.5.0: codec_qoa_pool_samples_t and config's copy_bytes, #1169);
	              29-12-2026 (0.4.0: codec_qoa_pool_config_t's pcm8b, #1160);
	              28-12-2026 (0.3.0: codec_stream_config_t's update_sectors and one_share, #1122); 22-12-2026
	Author:       Sebastian Toyos
-->

# libtask, libmeter and libcodec: the calls

From `task/task_list.h`, `meter/perf_meter.h`, `codec/qoa.h`, `codec/qoa_pool.h`, `codec/stream.h`, `codec/video.h`, `codec/video_play.h` under `<Janus>/sh2eb-elf/include/`. This page finds the call; **the header is the reference** for
using it (its limits, its cost, which chip it touches, and what it asserts on).

## Task List — Storage & Setup

- `TASK_LIST_ALIGN` — alignment for task memory and blocks; the compiler's largest (`__BIGGEST_ALIGNMENT__`).
- `TASK_LIST_ROUND(n)` — rounds byte count up to the next multiple of `TASK_LIST_ALIGN`.
- `TASK_LIST_TASK_SIZE(memory_size)` — bytes one task entry takes: `task_t` + memory, both rounded.
- `TASK_LIST_BLOCK_SIZE(block_size)` — bytes one block takes: block size + a pointer-sized chain link, both rounded.
- `TASK_LIST_STORAGE(name, task_count, memory_size, block_count, block_size)` — declares static pools and a `task_list_storage_t` named `name`.
- `task_list_storage_t` — describes the pools and sizes a list draws from.
- `task_list_init(list, storage)` — empties the list, frees every entry and block, zeroes the storage's pools; not while running.

## Task List — Tasks

- `task_t` — a task: its links, function, list, and blocks held.
- `task_func_t` — `void (*)(task_t *)`: called once a run with its own task.
- `task_list_add(list, func)` — adds a task at the end; returns `NULL` when no entry is free.
- `task_list_add_after(list, after, func)` — inserts a task right after `after`; returns `NULL` when no entry is free.
- `task_close(task)` — removes the task, gives back its blocks (last taken first), then its entry.
- `task_list_run(list)` — calls every task's function in list order; a task added at the end during the run runs in that run; asserts if called from a task function.
- `task_list_count(list)` — number of tasks currently in the list.
- `task_list_free_count(list)` — number of entries not taken (0 to `task_count`).
- `task_list_first(list)` — first task, or `NULL` when empty.
- `task_list_running(list)` — the task whose function is running, or `NULL` outside a run.
- `task_next(task)` — the task after this one, or `NULL` after the last.
- `task_memory(task)` — the task's own memory, `memory_size` bytes at `TASK_LIST_ALIGN`.
- `task_block_count(task)` — number of blocks the task holds.

## Task List — Work Blocks

- `task_block_take(task)` — takes a block from the pool; returns `NULL` when none is free.
- `task_block_give(task, block)` — gives a block back; returns `false` and changes nothing when it isn't the task's.
- `task_list_block_free_count(list)` — number of blocks not taken (0 to `block_count`).

## Task List — Caller's Memory

- `task_stack_t` — a free stack: `slots[]`, `count`, `capacity`, all in the caller's memory.
- `task_list_layout_t` — byte offsets from an entry's start to `next`, `prev`, `func`, `blocks`, and from a block's start to its chain link.
- `TASK_LIST_FUNC_NO_ARGUMENT` — option: function is called with no argument.
- `TASK_LIST_LINK_WRITES_ALONE` — option: a neighbour's link write is one instruction, never in a delay slot, followed by `TASK_LIST_LINK_GUARD` nops.
- `TASK_LIST_LINK_GUARD` — number of nop instructions after a guarded link write (4).
- `task_entry_func_t` — `void (*)(void)`: the function type stored at `func_at`.
- `task_list_memory_t` — describes entries, blocks, heads, free stacks, layout and options for a list over the caller's memory.
- `task_stack_take(stack)` — takes from the free stack; returns `NULL` when count is 0 or above capacity.
- `task_stack_give(stack, item)` — gives to the free stack; returns `false` when count is at or above capacity.
- `task_stack_fill(stack, items, item_size, count)` — fills the stack with `count` items, capped at capacity.
- `task_list_memory_start(memory, entry_count, block_count)` — empties the list (first/last `NULL`), fills each free stack; writes nothing else.
- `task_list_memory_entry_take(memory)` — takes an unlinked entry from the free stack; `NULL` when none is free.
- `task_list_memory_entry_give(memory, entry)` — gives an entry back; `false` when the stack is full.
- `task_list_memory_link(memory, entry, func)` — links a caller-held entry at the end with `func`.
- `task_list_memory_add(memory, func)` — takes an entry and links it at the end; `NULL` when none is free.
- `task_list_memory_link_after(memory, after, entry, func)` — links a caller-held entry right after `after`.
- `task_list_memory_add_after(memory, after, func)` — takes an entry and links it right after `after`; `NULL` when none is free.
- `task_list_memory_unlink(memory, entry)` — removes entry through its own links; entry's links are kept, not given back.
- `task_list_memory_next(memory, entry)` — reads the entry's next link.
- `task_list_memory_run(memory)` — calls every entry's function in order; an entry added at the end or after the running one runs in this run.
- `task_list_memory_block_take(memory)` — takes a block with chain link `NULL`; `NULL` when none is free.
- `task_list_memory_block_give(memory, block)` — gives one block back; `false` when the stack is full.
- `task_list_memory_block_chain_give(memory, block)` — gives back a chain of blocks; returns the first one the stack refused, or `NULL`.

## Performance Meter — Configuration & Lifecycle

- `perf_meter_config_t` — buttons, `shown`, `output` and `row` for `perf_meter_init`.
- `PERF_METER_OUTPUT_DBGIO` — library draws text with dbgio on VDP2, NBG3 at priority 7.
- `PERF_METER_OUTPUT_PROGRAM` — library writes nothing; program draws rows itself.
- `perf_meter_init(config)` — starts measuring; `NULL` means hidden, no button, on dbgio. ~490,000 cycles with dbgio.
- With `PERF_METER_OUTPUT_PROGRAM` in a `const` config dbgio isn't linked. For the VDP1's time alone, without libmeter: `vdp1_sync_time_init()` and `vdp1_sync_time_get(&time)` (`janus/vdp1.h`).
- `perf_meter_update()` — ends the frame and starts the next; hidden 900–1,200 cycles, shown 1,200–16,000.
- `perf_meter_shown_set(shown)` — shows or hides the text from the next VBLANK-IN; 100 cycles.
- `perf_meter_shown()` — whether the text is shown.

## Performance Meter — Timing

- `perf_meter_wait_begin()` / `perf_meter_wait_end()` — marks a section as wait; 230 cycles the two.
- `perf_meter_slave_begin()` / `perf_meter_slave_end()` — marks the slave's timed section; 940 cycles the two; no-ops on the master.
- `perf_meter_frame_get(frame)` — copies the last frame's figures; 75 cycles.
- `perf_meter_us_get(time)` — converts ticks to microseconds at the clock in force; 390 cycles; 0 when there is none.
- `perf_meter_memory_get(zone, memory)` — queries a memory zone; 250 cycles for VDP1 VRAM, 1,260 for work RAM.
- `perf_meter_row_get(row)` — returns a text row for `PERF_METER_OUTPUT_PROGRAM`; `PERF_METER_COLUMNS` characters.

## Performance Meter — Types & Constants

- `perf_meter_mark_t` — how a time is known: `PERF_METER_UNKNOWN`, `PERF_METER_NONE`, `PERF_METER_EXACT`, `PERF_METER_AT_MOST`, `PERF_METER_AT_LEAST`.
- `perf_meter_time_t` — ticks, clock divisor, and mark.
- `perf_meter_frame_t` — total, work, sync, wait, meter, slave, VDP1 times and field count.
- `perf_meter_zone_t` — memory zone: `PERF_METER_ZONE_HWRAM`, `PERF_METER_ZONE_LWRAM`, `PERF_METER_ZONE_VDP1_VRAM`, `PERF_METER_ZONE_VDP2_VRAM`, `PERF_METER_ZONE_CRAM`, `PERF_METER_ZONE_SOUND_RAM`, `PERF_METER_ZONE_CART`, `PERF_METER_ZONE_COUNT`.
- `perf_meter_memory_t` — zone size, used, free, present, known.
- `PERF_METER_ROW_FRAME` (0), `PERF_METER_ROW_WORK` (1), `PERF_METER_ROW_WAIT` (2), `PERF_METER_ROW_SLAVE` (3), `PERF_METER_ROW_VDP1` (4), `PERF_METER_ROW_HEADING` (5), `PERF_METER_ROW_ZONES` (6) — text row indices.
- `PERF_METER_ROWS` — total text rows.
- `PERF_METER_COLUMNS` — 34 characters per row.
- `PERF_METER_PERIOD` — 20 updates between figure sets.

## QOA Decoder — Constants

- `CODEC_QOA_SLICE_SAMPLES` — 20 samples per slice.
- `CODEC_QOA_FRAME_SLICES` — 256 slices per channel per frame.
- `CODEC_QOA_FRAME_SAMPLES` — samples per frame per channel (5,120).
- `CODEC_QOA_FILE_HEADER_SIZE` — 8 bytes.
- `CODEC_QOA_FRAME_HEADER_SIZE` — 8 bytes.
- `CODEC_QOA_PREDICTOR_SIZE` — 16 bytes per channel.
- `CODEC_QOA_SLICE_SIZE` — 8 bytes.
- `CODEC_QOA_ALIGN` — 4; frame address alignment.
- `CODEC_QOA_FRAME_SIZE(channels)` — total bytes of one frame.
- `CODEC_QOA_PREDICTOR_LENGTH` — 4 (history and weights).
- `CODEC_QOA_ERROR` — `(-1)`, returned on invalid input.

## QOA Decoder — Types & Functions

- `codec_qoa_info_t` — samples, rate, channels from the file header.
- `codec_qoa_channel_t` — a channel's decoder state: history, weights, slice pointer, stride, remaining samples.
- `codec_qoa_info_get(file, size, info)` — reads file header and first frame; returns offset to first frame or `CODEC_QOA_ERROR`.
- `codec_qoa_frame_begin(qoa, frame, size, channel)` — starts decoding a channel of a frame; returns frame bytes or `CODEC_QOA_ERROR`.
- `codec_qoa_slices_decode(qoa, out, slices)` — decodes up to `slices` slices of 20 samples each; returns samples written (0 when frame is done).

## Sound Effects Kept as QOA

Effects in work RAM or a cartridge, a fifth of their samples, decoded into a pool of sound RAM as they play. For what
doesn't fit in sound RAM as PCM: a play of a new sound takes some 6 ms of the call, and one still in the pool 0.2 ms.

- `CODEC_QOA_POOL_DEFINE(name, pool_samples, sounds, update_slices, cpus)` — at file scope: a static pool with its memory. `cpus` is `CPU_JOB_MASTER` or `CPU_JOB_SLAVE`; `update_slices` × 20 samples is the most a frame decodes.
- `CODEC_QOA_POOL_OK` (0), `CODEC_QOA_POOL_ERROR_ARGUMENT` (-1), `CODEC_QOA_POOL_ERROR_FORMAT` (-2), `CODEC_QOA_POOL_ERROR_NO_ROOM` (-3), `CODEC_QOA_POOL_ERROR_SOUND` (-4).
- `CODEC_QOA_POOL_START_MS` (50), `CODEC_QOA_POOL_HOLD_MS` (200) — the defaults of `pool.config.start_ms` (decoded by the play) and `hold_ms` (silence kept ahead of the slot). At 60 frames a second 34 and 100 do.
- `pool.config.pcm8b` — true before `codec_qoa_pool_init()` keeps the sounds in 8 bits (PCM8B), half the sound RAM: `samples` then takes a byte each. Each sample is cut to its high byte.
- `codec_qoa_pool_samples_t`, made with `CODEC_QOA_POOL_SAMPLES(data, right, samples, pcm8b)` — a sound that is samples, of the pool's width, `right` NULL for one channel. Every call takes its address as the file and its `sizeof` as the size; it is copied by the CPU that plays and updates, with no job, `pool.config.copy_bytes` an update (0: `CODEC_QOA_POOL_COPY_BYTES`, 4096).
- `CODEC_QOA_POOL_PARTS` — 8: the sounds one update decodes at most.
- `codec_qoa_pool_t` — `config` (`codec_qoa_pool_config_t`) is the program's; `stats` (`codec_qoa_pool_stats_t`) has plays, again, decoded, cleared, late, no_room. The rest (`codec_qoa_pool_sound_t`, `codec_qoa_pool_voice_t`, `codec_qoa_pool_part_t`, `codec_qoa_pool_work_t`) is the pool's own.
- `codec_qoa_pool_play_t` — slot, file, size, play (`scsp_sound_play_t`): one sound of a group.
- `codec_qoa_pool_init(pool)` — takes its sound RAM; after each `scsp_sound_init()`.
- `codec_qoa_pool_pitch_get(rate, play)` — the `oct` and `fns` of a rate in Hz.
- `codec_qoa_pool_play(pool, slot, file, size, play)` — plays a file from memory, 4-byte aligned; two channels take the next slot too.
- `codec_qoa_pool_play_from(pool, slot, file, size, play, from)` — from a sample of the file, as after a pause; `config.begins` leaves a sound's beginning to the slave.
- `codec_qoa_pool_play_together(pool, plays, count)` — several at the same sample, all or none.
- `codec_qoa_pool_update(pool)` — once a frame: decodes the rest of what plays.
- `codec_qoa_pool_stop(pool, slot)`, `codec_qoa_pool_playing(pool, slot)`.
- `codec_qoa_pool_pitch_set(pool, slot, oct, fns)` — not `scsp_sound_pitch_set()`: the pool works out where the slot is from its pitch.
- `codec_qoa_pool_forget(pool, file)` — before a file's memory is used for something else; NULL forgets all.

```c
CODEC_QOA_POOL_DEFINE(effects, 64 * 1024, 16, 80, CPU_JOB_SLAVE);
extern const uint32_t blast[]; // saturn_add_asset(mygame blast.wav FORMAT qoa CHANNELS 1 RATE 22050)

scsp_sound_play_t play = { .level = 8 };
codec_qoa_pool_init(&effects); // after scsp_sound_init()
codec_qoa_pool_pitch_get(22050, &play);
codec_qoa_pool_play(&effects, 17, blast, BLAST_SIZE, &play);
codec_qoa_pool_update(&effects); // once a frame
```

## Streamed Sound — Constants

- `CODEC_STREAM_SOUNDS` — 2: the sounds that play at once, indices 0 and 1.
- `CODEC_STREAM_PARTITION` / `CODEC_STREAM_PARTITION_SECOND` — CD block filter/partition 23 (sound 0) and 21 (sound 1).
- `CODEC_STREAM_SECTORS_AHEAD` — 64 sectors read ahead.
- `CODEC_STREAM_SECTORS_LOW` — 32 sectors left before reading again (~1.8 s).
- `CODEC_STREAM_WINDOW_SECTORS` — 8 sectors in the decode window.
- `CODEC_STREAM_READ_SECTORS` — 32 sectors another read takes.
- `CODEC_STREAM_UPDATES_MIN` / `CODEC_STREAM_UPDATES_MAX` — 20 to 60 updates per second.
- `CODEC_STREAM_CONFIG_DEFAULT` — brace initializer: slot 30, 2 channels, 8 blocks, 50 updates, master.
- `CODEC_STREAM_OK` (0), `CODEC_STREAM_ERROR_ARGUMENT` (-1), `CODEC_STREAM_ERROR_NOT_FOUND` (-2), `CODEC_STREAM_ERROR_READ` (-3), `CODEC_STREAM_ERROR_FORMAT` (-4), `CODEC_STREAM_ERROR_SOUND` (-5).

- `CODEC_STREAM_BUFFERS(sound, channels, sectors, updates)` — once, at file scope in the program: that sound's work RAM for its most channels, a window of 4, 8 or 16 sectors and its fewest updates per second (each at or over what `codec_stream_config_t` asks). Without it a sound has room for any configuration, 33 KB.

## Streamed Sound — Types

- `codec_stream_config_t` — slot, channels, blocks, updates, workers, dma (the samples to sound RAM by the SCU's DMA, level 0; off by default), update_sectors (sectors an update takes, 1 or 2; 0 is 2) and one_share (a job decodes one update's share and twice as much only when behind; off by default).
- `codec_stream_file_t` — FAD and QOA info of an opened sound.
- `codec_stream_play_t` — level, pan, loop, loop_start, start (the first sample played; 0, the file's first).
- `codec_stream_state_t` — `CODEC_STREAM_STOPPED`, `CODEC_STREAM_STARTING`, `CODEC_STREAM_PLAYING`, `CODEC_STREAM_FAILED`, `CODEC_STREAM_PAUSED`.
- `codec_stream_stats_t` — underruns, silent blocks, samples/sectors ahead (and min), loops, read-again counts, error diagnostics.

## Streamed Sound — Functions

- `codec_stream_init(config)` — takes the feed's sound RAM and sets how sounds play; stops what plays. Returns `CODEC_STREAM_OK`, `CODEC_STREAM_ERROR_ARGUMENT` or `CODEC_STREAM_ERROR_SOUND`.
- `codec_stream_file_open(path, file)` — finds a sound on the disc and reads its first sector; waits for the drive. Returns `CODEC_STREAM_OK`, `CODEC_STREAM_ERROR_NOT_FOUND`, `CODEC_STREAM_ERROR_READ` or `CODEC_STREAM_ERROR_FORMAT`.
- `codec_stream_play(file, play)` — starts a sound after stopping the current one; doesn't wait for the drive. Returns `CODEC_STREAM_OK`, `CODEC_STREAM_ERROR_ARGUMENT` or `CODEC_STREAM_ERROR_SOUND`.
- `codec_stream_change(file, play)` — goes on into another file with no silence: same channels and rate, and only `loop`, `loop_start` and `start` are read. The new one is heard when what the feed holds ends (`samples_ahead` right after the call, some 0.6 s). Open the file beforehand. `codec_stream_sound_change(sound, file, play)` for either sound.
- `codec_stream_position_get()` — the file's sample being heard, up to a block (4,096 samples) early and never late: the `start` of a later play that goes on from here. `codec_stream_sound_position_get(sound)` for either sound.
- `codec_stream_next_get()` — the file's sample after the last one in the feed: what `codec_stream_change()` puts the new sound in the place of, for a change that keeps the place (the same music at another tempo). `codec_stream_sound_next_get(sound)`.
- `codec_stream_pause(pause)` — `true` stops the sound with its place kept, `false` plays it on from there; heard as late as a play. When it doesn't return `CODEC_STREAM_OK` it is still paused: ask again. `codec_stream_sound_pause(sound, pause)`.
- `codec_stream_stop()` — stops the sound; waits for the decode job and the drive.
- `codec_stream_update()` — keeps the sounds going; call once per game loop turn, never from an interrupt handler. One 44.1 kHz stereo sound: 5.1 ms typical, 8.2 ms max on master; 1.7 / 6.0 ms on slave. With a 32 kHz mono voice over it, master: 6.9 ms, 11.2 ms max.
- `codec_stream_state_get()` — returns the current state.
- `codec_stream_stats_get(stats)` — copies the play's figures (136 bytes).
- `codec_stream_feed_get()` — returns the feed for read-only access to samples in sound RAM.

## Streamed Sound — Two at once

The calls above are sound 0's; sound 1 (a voice over the music) has the same ones with its index. Each sound has its own slots, partition and read ahead; the drive reads one file at a time, so it goes back and forth, with a seek each time. Open both files before playing (`codec_stream_file_open` waits for the drive).

- `codec_stream_sound_init(sound, config)` — sets how one sound plays; its slots must not overlap the other's.
- `codec_stream_sound_play(sound, file, play)` — starts a sound at that index, without stopping the other.
- `codec_stream_sound_stop(sound)` — stops it.
- `codec_stream_sound_state_get(sound)`, `codec_stream_sound_stats_get(sound, stats)`, `codec_stream_sound_feed_get(sound)`.

```c
codec_stream_config_t voice = CODEC_STREAM_CONFIG_DEFAULT;

voice.slot = 28;       // music on 30 and 31
voice.channels = 1;
voice.blocks = 6;
codec_stream_sound_init(1, &voice);
codec_stream_file_open("VOICE.QOA", &line);
// later, at any moment
codec_stream_sound_play(1, &line, &(codec_stream_play_t){ .level = 0 });
```

The update posts its CD block commands before decoding and reads the answers after. A program's own `cd_block_*` command from an interrupt handler meanwhile is safe; one that moves data while the update's sector transfer is open is refused with `CD_BLOCK_ERROR_POSTED`.

## CD block — posted sector transfer

- `cd_block_transfer_data_post(offset, buffer_number)` — sends Get Then Delete Sector Data and returns without waiting.
- `cd_block_transfer_data_take(output, length)` — waits for its data, moves it and posts End Data Transfer.
- `cd_block_transfer_data_end()` — reads that answer. Until then, commands that move data return `CD_BLOCK_ERROR_POSTED`.

## Video — the Saturn's own codec (`codec/video.h`, #50)

A file `satvideo` makes (`saturn_video_file` in the build): chunks of frames and their QOA sound, each on a sector.

- `codec_video_info_t`, `codec_video_chunk_t`, `codec_video_decoder_t` (12 KB), `codec_video_frame_t`.
- `codec_video_info_get(header, size, info)` — reads the file's first sector; 0 or `CODEC_VIDEO_ERROR`.
- `codec_video_chunk_get(data, size, chunk)` — a chunk's frames, sound and the next chunk's sectors.
- `codec_video_decoder_init(decoder, info)` — once, before the first frame, a key frame.
- `codec_video_frame_begin(decoder, data, size, frame)` — a frame's codebooks and palette; returns its bytes.
- `codec_video_half_decode(decoder, frame, half, current, previous)` — a half of the frame: one for each SH-2.
- `CODEC_VIDEO_BUFFER_SIZE(width, height, format)`, `CODEC_VIDEO_PIXEL_SIZE(format)` — the two frames' room.
- `CODEC_VIDEO_PALETTE_256`, `CODEC_VIDEO_RGB555`, `CODEC_VIDEO_FLAG_KEY`, `CODEC_VIDEO_FLAG_PALETTE`.
- `CODEC_VIDEO_SECTOR`, `CODEC_VIDEO_ALIGN`, `CODEC_VIDEO_BLOCK`, `CODEC_VIDEO_ENTRIES`, `CODEC_VIDEO_HALVES`,
  `CODEC_VIDEO_WIDTH_MAX`, `CODEC_VIDEO_HEIGHT_MAX`, `CODEC_VIDEO_VERSION`, `CODEC_VIDEO_HEADER_SIZE`,
  `CODEC_VIDEO_CHUNK_SIZE`, `CODEC_VIDEO_FRAME_SIZE`, `CODEC_VIDEO_ERROR`.

## Video from the disc (`codec/video_play.h`, #400)

Plays a `satvideo` file with its sound, for cutscenes: the sound is the clock, every frame is decoded, and only its
copy to the screen is skipped when late. NBG0 as a 512x256 bitmap (VRAM-A0/A1; every bank in RGB555), one bank of
color RAM, SCU DMA level 0, a feed, the first stream partition. A stream and a video don't play at once.

- `codec_video_play_init(config)` — `CODEC_VIDEO_PLAY_CONFIG_DEFAULT`: slot, channels, feed blocks, workers
  (`CPU_JOB_MASTER`, `CPU_JOB_CPUS` for both SH-2, `CPU_JOB_SLAVE`), level, pan, NBG0's priority, color bank.
- `codec_video_play_file_open(path, file)` — finds a video and reads its header; waits for the drive.
- `codec_video_play_memory_get(info)` — the work RAM a video needs (two frames, the ring, a frame across its end).
- `codec_video_play_start(file, memory, size)` — takes the screen and starts; doesn't wait for the drive.
- `codec_video_play_update()` — once each field, with `vdp2_sync()` and `vdp2_sync_wait()`.
- `codec_video_play_stop()` — stops and takes NBG0 off the screen; also after it ends.
- `codec_video_play_state_get()` — `STOPPED`, `STARTING`, `PLAYING`, `ENDED`, `FAILED` (`CODEC_VIDEO_PLAY_*`).
- `codec_video_play_stats_get(stats)` — frames shown, late, skipped, underruns, silent blocks, waits, least read ahead.
- Errors: `CODEC_VIDEO_PLAY_ERROR_ARGUMENT`, `_NOT_FOUND`, `_READ`, `_FORMAT`, `_SOUND`, `_BUSY`, `_MEMORY`.
