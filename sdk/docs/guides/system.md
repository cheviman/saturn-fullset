# Starting, frames, the pad and memory

libjanus is the library under all the others: it starts the console, gives the program its C library and its memory,
and drives each chip. A program can be written on it alone. For a 2D game, libgame2d does most of what follows in
fewer calls; for a 3D one, libmic3d draws and this page still holds.

## The program that starts and draws a text

`user_init` runs before `main`, with every chip already in a known state. It is the place for the display mode. `main`
then starts the debug text, writes and paces the frame. It never returns.

```c
void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 16));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_puts("\x1b[13;14HHello, world!");
	dbgio_flush();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
```

Three things to know about it:

- `\x1b[13;14H` puts the cursor at row 13, column 14, as a terminal does. `\x1b[H\x1b[2J` clears the text.
- A VDP2 register set now shows at the next sync. Janus keeps a copy of the registers and writes it in the vertical
  blank, so the picture never changes halfway down.
- `vdp2_sync_wait` is what paces the loop: 60 frames a second on NTSC, 50 on PAL.

## Reading a pad

`input_init` starts the input layer and `input_update` reads every pad once a frame. A device then has `held`, the
buttons that are down, and `pressed`, the ones that went down in this read. Move with `held`; jump, fire and choose in
a menu with `pressed`. Acting on `held` there does it again every frame the button stays down.

```c
extern void jump(void); // the game's
extern int player_x;

SMPC_PERIPHERAL_NO_MULTITAP();

void
game_loop(void)
{
	input_init();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
		input_update();

		const input_device_t * const pad = input_find(1, 0);

		if (pad == NULL) {
			continue; // nothing in port 1
		}
		if ((pad->held & INPUT_RIGHT) != 0) {
			player_x++;
		}
		if ((pad->pressed & INPUT_A) != 0) {
			jump();
		}
	}
}
```

`input_update` goes at the same point of every frame, here right after the wait. The pads' new data comes in just
after the blank: a read that is sometimes before it and sometimes after sees the same press a frame apart.

`SMPC_PERIPHERAL_NO_MULTITAP();` is written once, at file scope, by a program with no multitap. The driver then takes
0.55 KB of high work RAM instead of 11 KB, and a port with a multitap reads as empty.

## Typing with a keyboard

A SATURN keyboard reports a key's number, not its character. `input_text_update` gives the character, following both
Shift keys and Caps Lock. Its state is the program's. Call it once for each new reading, when `input_update` returned
true:

```c
static char name[9];
static uint32_t length;
static input_text_t text;

void
name_read(void)
{
	if (!input_update()) {
		return; // the same report as before: its key is already typed
	}

	const char character = input_text_update(&text, input_find(1, 0));

	if ((character >= ' ') && (length < (sizeof(name) - 1))) {
		name[length++] = character;
	} else if ((character == '\b') && (length > 0)) {
		name[--length] = '\0';
	}
}
```

Enter is `'\r'`, Backspace `'\b'` and Escape `0x1B`; a key with no character gives 0. A frame that lasts several fields
loses reports, a Shift's among them: read in `smpc_peripheral_intback_t`'s `complete` handler then. The keyboard is a
pad too (Z, X, C, A, S, D, Q, E, Escape and the arrows), so don't act on its `pressed` while the player writes.

The layout is the American one. What a Japanese keyboard prints on each key isn't known from any source read, and has no
layout here.

## Memory by zone

The console has two work RAMs of 1 MB. Ask each for memory by its own call, and place nothing by address: the program,
its stacks and the heap are in high work RAM too.

| zone | call | for what |
| --- | --- | --- |
| high work RAM | `malloc`, `free`, a `static` array | the program, and whatever a DMA reads or writes |
| low work RAM | `lwram_malloc`, `lwram_free` | tables, levels, decompressed data the CPU reads |
| VDP1 and VDP2 VRAM | liblayer2d's `vram_pool.h`, or libgame2d and libmic3d | pictures |

```c
#include <mm/lwram.h>

static uint16_t line_buffer[320]; // a DMA copies it to VRAM: high work RAM

uint8_t *
level_memory_get(size_t bytes)
{
	(void)line_buffer;
	uint8_t * const level = lwram_malloc(bytes);

	if (level == NULL) {
		log_error("no room for a level of %lu bytes", (unsigned long)bytes);
	}
	return level;
}
```

The SCU's DMA doesn't reach low work RAM: a transfer from or to it stops the machine. Copy from there with the CPU, or
load the data in high work RAM.

Big arrays are `static` or come from a heap. On the stack they run past its end, which Janus catches with its crash
screen.

## The log, and stopping on an error

`log_error`, `log_warn`, `log_info`, `log_debug` and `log_trace` take a `printf` format and the program goes on.
`assert` stops it with the file, the line and the call stack on the screen.

```c
#include <assert.h>

void
enemy_add(int count, int max)
{
	assert(count < max);
	log_info("enemy %d of %d", count + 1, max);
}
```

What is below the build's level isn't in the program, and its arguments aren't evaluated: keep the program's work out
of them. A Release build has errors and warnings, a Debug build has everything but `trace`. The lines go out by the
master's serial port. The headless emulator writes them to a file with `--sci-out`.

## Limits and costs

- High work RAM is 1 MB at `0x06000000`. The program starts at `0x06004000`.
- Low work RAM is 1 MB at `0x00200000`.
- The master's stack is 8,704 bytes and the slave's 4,096. `saturn_add_disc`'s `IP_MASTER_STACK_SIZE` and
  `IP_SLAVE_STACK_SIZE` change them.
- The debug text takes the last 16 KB of VDP2 VRAM's bank B1, 24 KB in a wide mode, and the last 16 colours of colour
  RAM.
- A log line is 160 characters with its end of line. A longer one is cut and ends in "...".
