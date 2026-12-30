<!--
	Name:         hardware.md
	Description:  Each piece of the Saturn's hardware: its manual, the libjanus header that drives it and the facts a
	              program trips on, each with its manual and page as Janus's headers cite them (#52)
	Version:      0.1.7
	Created:      17-12-2026
	Modified:     27-12-2026 (0.1.7: notice_save_ask, #1095); 26-12-2026 (0.1.6: the SAROO's 8 MB, #1062); 22-12-2026 (0.1.5: a sample's rate, #974; 0.1.4: the DSP program the BIOS leaves running, #973); 21-12-2026 (0.1.3: the variable mode's erase and the covering polygon, #924); 21-12-2026 (0.1.2: fs_load reads packed files only, game-structure.md, #910; 0.1.1:
	              texture_cache in VDP1 VRAM's row, #904); 17-12-2026
	Author:       Sebastian Toyos
-->

# The hardware, and how Janus drives it

Each chip has a hardware manual, and Janus's headers name the manual, section and page for every value they set.
That is where a fact comes from: **read the header's comment, and when a fact isn't there, don't make it up** —
write `//?` with what is known, or ask the user, who may have the manual. The manuals' codes: SH7604 Hardware
Manual (the SH-2s), SCU User's Manual, VDP1 User's Manual ST-013-R3, VDP2 User's Manual ST-058-R2, SMPC User's
Manual ST-169-R1, SCSP User's Manual ST-077-R2.

Headers are `<Janus>/sh2eb-elf/include/janus/...`; `#include <janus.h>` takes them all.

## The two SH-2s (`cpu.h`, `cpu/*.h`)

Master and slave, the same CPU, sharing the bus. The program runs on the master; the slave takes work through
`cpu/job.h` (`cpu_jobs_post`, `cpu_jobs_wait`), which also lets the SCU DSP take a job. `cpu/dual.h` is the raw
master/slave entry pair, which the job system takes for itself.

- **Work the slave does while the master runs the game** is posted with `.where = CPU_JOB_SLAVE`: the slave has every
  such job at its post and runs them in order. A job the master may run too (`CPU_JOB_CPUS`) is handed to the slave
  only while it holds fewer than two; the third waits for the master's next `cpu_jobs_*` call.
- **Neither cache sees the other CPU's writes** (SH7604 Hardware Manual p. 219). A CPU reading what the other
  wrote reads it through the cache-through partition (`CPU_CACHE_THROUGH`, p. 216) or purges first
  (`cpu_cache_line_purge`, `cpu_cache_area_purge`, `cpu_cache_purge`, `cpu/cache.h`). The job system purges at
  its hand-off; anything else a job reads that the other CPU wrote, the job purges itself.
- **The divider** (`cpu/divu.h`): one per CPU, 64/32 and 32/32 (`cpu_divu_64_32_set`, `cpu_divu_32_32_set`), a
  division 39 cycles (SH7604 10.3.1, p. 292); a read of the result waits until the division ends (10.4.1, p. 293).
  gamemath's `fix16_div`, normalizations and projections use it, and libmic3d's transforms. **An interrupt handler
  must not use it** (nor those functions): a write to its registers starts a division, so a handler's division
  takes the program's half-done one. A handler divides with C's `/` (libgcc, not the DIVU).
- **Time**: `cpu/perf.h` counts on each CPU's own free-running timer (`cpu/frt.h`): `cpu_perf_init`,
  `cpu_perf_start`, `cpu_perf_stop`, `cpu_perf_us_get`.
- **Interrupts**: `cpu/intc.h` (the SH-2's own, levels by IPRA/IPRB, SH7604 5.3, pp. 88-94); the SCU's are
  `scu/ic.h`. A handler set with `scu_ic_ihr_set` is called with MACH and MACL kept.
- The stacks: the master's 8,704 bytes down from `0x06004000`, the slave's 4,096 down from `0x06001E00`
  (`saturn_add_disc`'s defaults; `IP_MASTER_STACK_SIZE` and the others change them). Past its end a stack trips the
  guard onto the crash screen.

## The SCU (`scu.h`, `scu/*.h`)

The bus controller between the SH-2s and the A and B buses: DMA (`scu/dma.h`), the DSP (`scu/dsp.h`;
its programs are assembled by `satdsp`, `saturn_add_dsp_program`), its interrupt controller (`scu/ic.h`) and
timers (`scu/timer.h`). DMA has three levels (`SCU_DMA_LEVEL_COUNT`), each with its own registers (SCU
User's Manual: DxEN, p. 45; DSTA, the status, p. 49).

## The VDP1: sprites and polygons (`vdp1.h`, `vdp1/*.h`)

Draws into a frame buffer from a list of command tables in its VRAM, 32 bytes a table (ST-013-R3 5.4, p. 66). Its
commands draw normal, scaled and distorted sprites, polygons, polylines and lines (7.x, pp. 124-128), plus the
system clipping, user clipping and local coordinate commands (7.10, p. 132). A distorted sprite or a polygon has four
corners, A to D (7.6, p. 124). liblayer2d's `draw_list.h` builds the list; libmic3d's models become those commands.

- Its frame buffer's 8-bit mode replaces only (no colour calculation, ST-013-R3 p. 93); the blend of sprites with
  planes is the VDP2's colour calculation.
- EWLR and EWRR, the erase window, are write-only (ST-013-R3 p. 47): Janus keeps a copy (`vdp1_env_regs_get`).
- **The variable mode's erase reaches only the top rows.** `vdp1_sync_interval_set(-1)` (or any negative interval)
  changes the frame buffers in the V blank and erases the next one there (VBE), and the blank has time for 58,812
  dots at 320 x 224 on NTSC (ST-013-R3 4.4, Table 4.5, p. 50): 179 rows. Rows below keep what was drawn two frames
  before, so a moving sprite leaves a trail at the bottom of the screen (the OutRunners port, about the bottom 15%,
  on a US Model 2). The emulators erase the whole area at once and don't show it. A program that builds its own list
  for `vdp1_sync` opens it, after its system clip and local coordinates and before anything drawn, with
  `vdp1_sync_erase_cover_set(&cmdt, origin)` (`vdp1.h`): a polygon in the erase's colour over the rows
  `vdp1_sync_erase_rows_get()` says the erase doesn't reach, written again if the display mode changes. libgame2d
  and libmic3d already do it. The automatic and fixed modes erase in the display and need none (#924). The change
  `vdp1_sync_interval_set(-1)` makes itself has this erase too, so the first list needs nothing more (#1063).

## The VDP2: planes, colours and the picture (`vdp2.h`, `vdp2/*.h`)

Composes the picture: four normal scroll screens NBG0-NBG3, two rotation screens RBG0-RBG1, the VDP1's sprites, the
back screen and line screen, with priorities, colour calculation, windows and colour offsets. VRAM is 512 KB in four
banks (A0, A1, B0, B1), colour RAM 4 KB.

- **The display mode** is TVMD (ST-058-R2 p. 17): 320/352/640/704 dots, 224/240/256 lines, interlace;
  `vdp2_tvmd_display_res_set`, then `vdp2_tvmd_display_set` to turn it on.
- **Cycle patterns** (CYCA0-CYCB1, ST-058-R2 3.3, p. 39): each bank serves a fixed number of reads a dot, and each
  plane's pattern name and character reads must be placed in them. liblayer2d's `plane_banks.h` works them out;
  setting planes by hand without them shows garbage, not an error.
- **Colour RAM modes** (RAMCTL's CRMD, ST-058-R2 3.4, pp. 43-45): the mode decides how many colours colour RAM
  holds and their width; liblayer2d's sprite formats and planes follow the mode in force.
- **The shadow**: Janus keeps a copy of the VDP2's registers and writes it at V-blank (`vdp2_sync`,
  `vdp2_sync_wait`); a register set now shows at the next sync, not at once.
- **Other values from a line down** (water, a status bar): `vdp2_split_begin(line)` and `vdp2_split_end()`, below in
  [layers.md](layers.md#water-and-a-status-bar). Not by hand with timer 0: the next picture's line would cut the one before.
- `dbgio`, the debug text, lives in VDP2: the top 16 KB of bank B1 and the last 16 colours.
- **The external screen** (EXTEN's EXBGEN, ST-058-R2 2.5, pp. 19-21): 24 bits of colour a card in the cartridge slot
  drives, shown in NBG1's place. `vdp2_scrn_external_set` (`vdp2/scrn_shared.h`); not tried on a console yet (#1061).

## The frame

`vdp_frame.h` paces the program: a frame is the VDP1's drawing and the VDP2's sync at V-blank. libgame2d's
`endFrame` and liblayer2d's list end do it for a program of theirs. NTSC gives 60 fields a second. A program on
`vdp1_sync` alone in the variable mode covers the rows the blank's erase doesn't reach in every list (the VDP1,
above).

## The SMPC: pads, the clock, resets (`smpc.h`, `smpc/*.h`)

The system manager: the peripherals (`smpc/peripheral.h`; `input.h` reads them a frame at a time), the real-time
clock (`smpc/rtc.h`), the console's language and settings (`smpc/smem.h`), the slave's and the 68000's on and off,
the dot clock change (352/320, ST-169-R1 pp. 30-31) and NMIREQ (table 2.5, p. 20).

- **A pad's `held` is a level**: the buttons down in this read and the one before. A program that acts once a
  press reads the edge, `pad.pressed.button.a && !pad.previous.pressed.button.a` (libgame2d's `isButtonPressed`
  does it).
- **A program with no multitap writes `SMPC_PERIPHERAL_NO_MULTITAP();`** once, at file scope (`smpc/peripheral.h`):
  the pads' driver takes 0.55 KB of high work RAM instead of 11 KB. A port with a multitap then reads as nothing
  connected.
- The console's backup memory is 256 Kbit of battery-backed RAM (ST-169-R1 p. 29): save through `save.h`.

## The SCSP and the 68000: sound (`scsp.h`, `scsp/*.h`)

32 slots (ST-077-R2 p. 25), a DSP, 512 KB of sound RAM, run by the 68000. Janus's own driver is a 68000 program the
SH-2 loads (`saturn_add_sound_driver(<name>)` in `CMakeLists.txt`, then `scsp_sound_init`) and commands through a
mailbox; the SH-2 writes no slot register. Samples are 8- or 16-bit PCM (`saturn_add_asset(... FORMAT pcm)`), up to
65,536 samples a play; longer ones stream through a ring. libgame2d's `loadSound`/`playSound` sit on it.
Each `scsp_sound_play` starts some samples after the one before: the parts of one sound, a slot each, go in one
`scsp_sound_play_together`, which starts up to 14 slots at the same sample.

Say what a sound is for and the build picks its format: `saturn_add_asset(<name> <file> USE menu|game|voice|effect)`,
from a WAV or, with ffmpeg, an MP3, Ogg, FLAC or MP4. `menu` is QOA 44.1 kHz stereo (20.9% of an SH-2), `game` QOA
39.6 kHz stereo (18.8%), `voice` QOA 32 kHz mono (7.6%), `effect` 16-bit PCM mono for a slot (no SH-2 time, sound
RAM). QOA is decoded by libcodec (`LIBRARIES codec`); `RATE` and `CHANNELS` override.

- **The BIOS leaves its effects program running in the SCSP's DSP**, and stopping the 68000 (SNDOFF) doesn't stop it. At
  every sample it writes its ring buffer, 64 KB at `0x30000` of sound RAM (`0x25A30000` from the SH-2), over whatever is
  there. `scsp_sound_init` stops it, and so does `scsp_init`, the start for a program with a 68000 program of its own
  (`saturn_add_m68k_program`) or that writes the SCSP's registers itself (`scsp/slot.h`, `scsp/control.h`): call one of
  them before anything goes into sound RAM. `scsp_dsp_stop` does only that, for a program that loads a DSP program of its
  own (`scsp_dsp_program_load`, below) and takes it out again. A program that sends SNDOFF by itself and calls none of the three has the BIOS's still
  running. How it shows: [debugging.md](debugging.md).

**The CD's sound reaches neither CPU**: an audio track goes from the CD block straight to the SCSP. For its level
(bars, lights, a game that follows its music) `scsp_cd_level_start` (`scsp/cd_level.h`) has the DSP measure it, each
channel whole and up to 10 bands, and `scsp_cd_level_get` reads it: no sound RAM and no 68000 time, but the DSP runs no
other program meanwhile.

**An effect on the slots' sound** (an echo, a reverberation) is a DSP program of the program's own (`scsp/dsp.h`):
`scsp_sound_dsp_ring_take` gives its ring buffer sound RAM (before the samples), `scsp_dsp_program_load` loads its words, and
`scsp_sound_dsp_send_set` and `scsp_sound_dsp_return_set` say how much of each slot goes in and how loud it comes out: without
both nothing is heard. The DSP runs one program, and the last one started has it: the CD's level or the effect.
Write the program in text and let `saturn_add_scsp_program(<program> echo.scsp)` assemble it (`satscsp`, #1240): what
the DSP would do otherwise than the source reads stops the build with its line. A program that keeps floats in its
ring says `SCSP_DSP_RING_SILENCE_FLOAT` in `ring_silence`; the assembler puts it by itself.

**Sounds with a place** (`scsp/place.h`, #1242): `scsp_place_source_play` plays a sound on a slot from where it is,
and `scsp_place_sources_update`, once a frame, gives every source its level, pan, pitch (Doppler) and send from the
listener's place and right axis. Never work the pan and the distance out by hand.

A slot plays a sample at any rate from 44100 / 256 Hz to its own 44,100 Hz (OCT and FNS, ST-077-R2 p. 73), so a sample
needs only the rate its content uses: half the rate is half the sound RAM. `RATE auto` finds it at build time
([porting.md](porting.md), Sound; #974). A loop's length is its pitch, and the sample at its end is its first one again
(p. 38): a looped sample is never cut or resampled apart from its loop.

## The CD block and files (`cd-block.h`, `fs/cd/cdfs.h`, `bcl/`)

Reads the disc. Files go on the disc with `saturn_add_disc(... FILES ...)`; `cdfs` finds them by name and
`cd_block_sectors_read` reads one with one command; `fs_load` (libbcl) loads one packed with `COMPRESSED` (a file
that isn't packed it refuses). When and how a game reads them: [game-structure.md](game-structure.md). The CD's audio tracks play through the SCSP. Run from a SAROO, a
program can hand the CD block to the console's own drive and back (`saroo.h`: `saroo_cd_block_console`,
`saroo_cd_block_saroo`), to play an audio CD from its track 1; meanwhile nothing reads the SD (sdk/README.md, #902).

## Memory (`mm/*.h`, `malloc.h`)

| zone | where | allocator |
|---|---|---|
| high work RAM, 1 MB | `0x06000000`; the program from `0x06004000` | `malloc` and its family |
| low work RAM, 1 MB | `0x00200000` | `lwram_malloc` (`mm/lwram.h`) |
| VDP1 VRAM, 512 KB | command tables, then sprites | liblayer2d's `sprite_vram`, `vram_pool`, `texture_cache` (textures loaded as they are drawn) |
| VDP2 VRAM, 512 KB in four banks | planes | liblayer2d's planes with `plane_banks` |
| colour RAM, 4 KB | colours | the planes and sprite formats |
| sound RAM, 512 KB | the driver, then samples | `scsp_sound_sample_load`; by pieces, `scsp_sound_sample_take` and `_write` |
| a RAM cartridge, 1 or 4 MB | after `dram_cart_init` | `dram_cart_malloc` |
| a SAROO's 8 MB more | `0x22800000`, after `saroo_ram_init` (`saroo.h`) finds the SAROO | `saroo_ram_area_get`, or in the cartridge's heap with `dram_cart_heap_saroo_add` (`mm/dram_cart_heap.h`) before its first call |

A program asks for memory in the zone it needs; it never places things by address.

## Saving (`save.h`)

Over the BIOS's backup library: `save_init` (its 24 KB work area), `save_connected`, `save_space`, `save_write`,
`save_read`, `save_delete`. It never formats on its own: `SAVE_UNFORMATTED`, and `save_format` after asking the
player. The status of each `save_read` and `save_write` goes through `notice_save_ask` (liblayer2d's `notice.h`), which
tells the player what is wrong and says nothing when nothing is.
