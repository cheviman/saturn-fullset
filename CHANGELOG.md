# Changelog

What changes from one release of the SDK to the next. The 0.x releases are developer previews: a library's interface
may still change between them, and each change is listed here. A stable interface and semantic versioning start at
1.0 (#40): from then on, what a program would have to change comes only with a new major version. Until then a removed
or changed name is always under Changed or Removed, by its name: `sdk/tests/api_changes.py` compares the public headers
with the last release's and fails on one that isn't.

A name that only changed name says so in its entry, as "Renamed: `old` to `new`.": `janus migrate` writes those in a
project by itself, and only lists the other entries of Changed and Removed.

## Unreleased

### Added

- **A keyboard's key as a character** (`input_text_update`, `input.h`, #1260): what a SATURN keyboard typed, following both
  Shifts, Caps Lock and Num Lock, for the American layout, with the program's own state. Enter, Backspace, Tab and Escape are
  their ASCII codes; a key with none gives 0.
- **A stream of samples with nothing to decode** (`codec/stream.h`'s `pcm`, `codec_stream_pcm8` and `_pcm16`, #1265):
  8- or 16-bit files from `satasset pcmfile` or `saturn_pcm_file()`, with the QOA stream's loops, changes, pauses and
  shared drive, for a program whose SH-2s have no time left. `scsp_sound_feed_pcm8_alloc()` and `_pcm8_write()`
  (`scsp.h`) feed 8-bit samples.
- **An overlay from bytes the program brings** (`overlay_load_begin`, `overlay_load_end`, `overlay_load_end_start`,
  `<mm/overlay.h>`, `saturn_overlay_file`, #1267): a program that keeps what a load reads together in a file of its own
  puts the overlay there, packed or not, writes it into the region and has it checked as `overlay_load()` checks its
  own. The build gives the overlay's file for a command of the program's to take.
- **A fine sine and cosine from the small table** (`fix16_sin_fine`, `fix16_cos_fine`, `fix16_sincos_fine`, gamemath,
  #1268, #1272): at most 1.96 steps of 1/65536 from the true value where `fix16_sin` is up to 396, with the same 4 KB
  table, for a turn that moves slowly. Inline, and on the emulator faster than `fix16_sincos_trunc`, which needs 32 KB.
- **A fix16 division by a constant** (`fix16_div_const`, `<gamemath/fix16.h>`, #1269): `fix16_div`'s word for every
  dividend whose quotient fits, by one or two products, without the division unit or libgcc, in C and C++, so an interrupt
  handler may use it too. A divisor that isn't a constant doesn't build. Where the quotient doesn't fit (a divisor nearer 0
  than 1.0) it wraps and doesn't saturate.
- **A matrix's inverse by elimination** (`fix16_mat43_elimination_invert`, gamemath, #1254), beside the one by cofactors: it
  works out no determinant, so it takes scaled matrices whose determinant doesn't fit fix16. 36 divisions for 9.
- **How many times the DMA queue has been sent** (`vdp_dma_sent_count_get`, `vdp.h`, #1264): what tells a program that a
  load it queued has reached VDP1 VRAM.
- **Sound priorities** (`playSoundPriority`, `GAME_SOUND_PRIORITY`, `<game2d.h>`, #1243): with every slot taken the
  sound of least priority gives way, among equals the quietest and then the oldest, a looped one only to a greater
  priority. It is keyed off first and the new one starts once it has released, so there is no click.
- **Sounds with a place** (`scsp_place_*`, `<janus/scsp/place.h>`, #1242): from where the listener and each source are
  and how they move, each slot's level (a near and a far distance, inverse or linear between them), pan, pitch
  (Doppler, off unless a speed of sound is given) and, if wanted, its send to the DSP by distance.
  `scsp_place_sources_update()` once a frame queues what changed in one `scsp_sound_changes_set()`. Sample
  `samples/sound_place`.
- **An assembler for the SCSP's DSP** (`satscsp`, `saturn_add_scsp_program`, #1240): a program written by operations
  or by the names of a step's fields, with macros, into the parts of `scsp_dsp_program_t`. What the hardware would do
  otherwise than the source reads is refused with its line (`tools/scsp_dsp/README.md`). The bits of a step and the
  order within it are the native emulator's: the manual gives neither.
- **The word a DSP program's ring is silent with** (`scsp_dsp_program_t`'s `ring_silence`,
  `SCSP_DSP_RING_SILENCE_FLOAT` and `scsp_dsp_program_ring_silence_get()`, `scsp/dsp.h`, #1238): 0 when left out, as
  before; a program that stores floats needs 6000H.
- **Ambient light darkened where the model stands round a corner** (`satasset mesh --occlusion <distance>`,
  `saturn_add_asset`'s `OCCLUSION`, #1247), baked with `--lamps`'s ambient: the corners of a room and the foot of a
  column. Nothing on the console for a mesh that already has baked light. Off by default.
- **Baked light multiplied into the lookup tables** of textures of 16 colours (`satasset mesh --light-tables <count>`,
  `saturn_add_asset`'s `LIGHT_TABLES`, #1245): a shaded face keeps its picture's contrast. 32 bytes of VDP1 VRAM a
  table, at most `<count>` for the faces (a group of lamps adds its own). Faces of other tables meet with a slight
  step. Off by default.
- **Music from the disc while files are read** (`codec_stream_config_t`'s `shared`, `shared_sectors` and `shared_mark`,
  `codec/stream.h`, #1224): a sound given a buffer of the program's reads ahead into it by `cd-block/read.h`'s queue, before
  the program's reads, which have the drive the rest of the time. The blocking reads go on too. Two new figures, `refills`
  and `refill_wait_max`. Without the buffer a sound and the reads refuse each other as before. `codec_stream_stats_t` grows
  to 144 bytes, so a program built against the old header must be rebuilt.
- **A store of a file's chunks** (`cd_store_*`, `<janus/cd-block/store.h>`, #1222): a file cut in chunks of one size, the
  ones in use kept in the memories the program gives (low work RAM, a RAM cartridge) and the others read with `cd_read`
  while the program runs. The chunk asked for longest ago makes room, never one given in the last pictures; ranges are read
  ahead into empty places; a wait for loading screens.
- **The cells of a map too big for VRAM** (`layer2d/cell_cache.h`, #1223): the ones in sight kept in VDP2 VRAM over
  `page_plane`, N x N characters with a palette each, in places shared by up to four planes and given away by age, never one
  that is in this picture or in the one still shown. A cell the program doesn't have yet shows a stand-in until it comes.
- **Saved games packed on the console** (`janus/save_pack.h`, #1226), record by record, with no memory for the whole: an
  adaptive range coder that tells each byte against the last record of its size, 53,248 bytes of work that may be video
  memory, and a check that reports a damaged save.
- **A feed's ring can be small** (`scsp_sound_feed_short_alloc()`, `scsp.h`, #1221): blocks of 256 samples up in place of
  4,096, so four voices decoded as they play take 7,180 bytes of sound RAM each instead of 32 KB. The driver follows them by
  the SCSP's timer A. A block lasts at least 512 output samples.
- **satasset draws a character for a face whose texture has another shape** (`satasset mesh --bake`, `BAKE` in
  `saturn_add_asset`, #699): a triangle's mapping, a turned or a slanted one, which were refused. `--bake-density` says the
  most dots a unit of the model has and `--bake-bend` how much two triangles may bend and still be one face. Off by default.
- **A saved game packed on the console** (`state_pack.h`, libbcl, #1259): the program describes its state once, as grids of
  bytes and tables of records, and the same function packs it and puts it back. Over 74 real states of 168 KB it gives 22 KB
  on average, where LZ4 gives 50. 128 KB of grids take 4.2 s to pack and 4.0 to unpack on the emulator, on either SH-2, in
  216 KB of memory that the program gives. A damaged one is refused before anything is written. For maps: `save_pack.h`
  above takes a quarter of the memory, and gives 46 % more bytes on those states.
- **A quick LZ4 packer for the console** (`bcl_lz4_compress()`, `bcl/bcl.h`, #1259), whose blocks `bcl_lz4_decompress()`
  reads: 128 KB in 0.19 s on the emulator, with 8 KB of memory.
- **A list that ends just after V-blank-in can be shown in that blank** (`vdp1_sync_late_set()`, #1211): in the variable
  mode its frame buffer change goes in the same V blank without the erase, and the next list's covering polygon grows to the
  whole screen, instead of waiting a field. `vdp1_sync_change_blank_get()` counts them. Off by default.
- **`FUNCTION_ORDER` reaches the slave and the overlays** (#703): `function_order.py` traces both SH-2s and takes a pad's
  input file, and `saturn_add_overlay` has a `FUNCTION_ORDER` of its own.
- **A stop from anywhere** (`notice_halt()`, `layer2d/notice.h`, #1204): takes the machine as it is, from an interrupt's
  handler too: the slave SH-2 and the sound off, the SCU's DMA ended, and the text written by this CPU alone, over the
  notices' background or over the program's last picture, darker.
- **A watch for waits that never end** (`watch_start()`, `watch_alive()`, `<janus/watch.h>`, #1203): after so many fields
  with no sign of life, a screen or the program's function says what each SH-2 was waiting for and the state of the VDP1,
  the DMAs and the CD block. A program names its own waits with `WATCH_SCOPE()`. One that doesn't start it has nothing of it.
- **`malloc` over several memories** (`mm_malloc_rule_set()`, `<janus/mm/malloc_rule.h>`, #1202): `malloc`, `calloc`,
  `realloc` and `free` over high work RAM, low work RAM and the RAM cartridge, by a rule of the program's: from what size on
  a block goes to which memory, and in what order they are tried.
- **An overlay's load can purge the slave's cache too** (`overlay_slave_purge_set()`, #1201), for a program whose slave runs
  an overlay's code or reads its data. Off by default.
- **The drive's status without a command** (`cd_block_status_last_get()`, #1205): a game sees the lid opened or the disc
  taken out within a second, with background reads going on too.
- **The CD player's exit works on an emulator with no standby mode** (`cd_block_cd_player_exit()`, #1205): it stops the
  slave and clears its notification before the jump. On saturn-chevoz f3ef7547 and before, one still up left the screen black.
- **The PC link receives by the SH-2's DMAC** (`PC_LINK_RECEIVE_DMA`, #1081), which keeps up with 209,953 bit/s in a program
  that draws each frame. Off by default.
- **libmic3d: the perspective projection by its view distance** (`render_view_distance_set()`, #1210), in dots.
- **satasset reads a COLLADA model animated by its bones** (#1088): its skin and the channels of its nodes, for
  `satasset mesh --animation` and `satasset bones`.
- **satasset: a model moved by its bones** (`satasset bones`, #1173): a glTF with a skin and its animations as the
  `bones_mesh_t` of `mic3d/bones.h`, the points once, each on the joint that weighs most on it, and 12 numbers a bone and
  frame. The janus skill's `models.md` says when to use it and when `satasset mesh`'s frames.
- **libcodec: a sound in the place of another** (`codec_qoa_pool_replace()`, `codec/qoa_pool.h`, #1175): plays a sound that
  only fits in the room of the one its slot plays, in the same call: it stops that one and waits for its release, some
  6 ms. With room elsewhere it waits for nothing. Stopping and playing with two calls is still refused for 100 ms.
- **liblayer2d: a third place for what goes with the list** (#1189): with `draw_list_frames_set()` in the automatic interval
  the registers go one V blank after `vdp2_sync_wait()` returns, and two places aren't enough. `page_plane` takes three
  copies and three column tables (`layout.copies`, `layout.column_tables`, beside `line_tables`), and `rotation_plane` three
  sets of tables (`config.tables_thrice`, `ROTATION_TABLES_THRICE_END_BYTES`).
- **An overlay with libjanus's math of its own** (`saturn_add_overlay(... LIBRARIES gamemath)`, #1172): its functions and
  tables go in the overlay where the resident program doesn't need them, and the build says what moved.
- **libjanus: how long the VDP1 took with the last list** (`vdp1_sync_time_init()`, `vdp1_sync_time_get()`,
  `vdp1_sync_time_t`, `<janus/vdp1.h>`, #1178): from the draw start to the sprite draw end interrupt, in counts of
  `cpu/perf.h`, exact, at least or at most, in every interval and with every `vdp1_sync_change_set()`. A program that
  only wanted that figure from libmeter no longer links libmeter. One that doesn't call it has not a byte of it.
- **liblayer2d: command tables of the program's own at a depth of the draw list** (#1180, `layer2d/draw_list.h`): a few
  copied into the list (`draw_list_cmdts_add()`, `draw_list_cmdts_linked_add()` for an array linked by CMDLINK), or many
  sent by DMA to VDP1 VRAM of the program's own and called by one table of the list (`draw_list_run_t`,
  `draw_list_run_init()`, `draw_list_run_add()`, `draw_list_run_put()`, `draw_list_run_linked_put()`,
  `draw_list_run_place_get()`), which may be sent after the list is closed, until its submit. On the emulator, two
  models of 440 polygons take that frame's list 17,624 SH-2 cycles called and 261,544 copied.
- **liblayer2d: a called run of several arrays, and in parts at depths of their own** (#1181): another array after what
  the run has (`draw_list_run_append()`), the arrays of one chain as `bones_scene_link()` leaves a scene's two
  (`draw_list_run_chain_put()`), and a run cut in parts, each at its own depth, for what goes through a model
  (`draw_list_run_parts_init()`, `draw_list_run_part_add()`, `draw_list_run_part_append()`,
  `draw_list_run_cut_put()`, `DRAW_LIST_RUN_PARTS_SIZE()`, `DRAW_LIST_RUN_PARTS_MAX`). A run of one part sends the
  words it sent before.
- **liblayer2d: the frame's list made while the one before is drawn** (#1182): with a region of VDP1 VRAM of the
  program's (`draw_list_frames_set()`), `draw_list_submit()` sends the list beside the one the VDP1 has and waits for
  nothing, and `draw_list_show()` makes it the drawn one by writing one word, in the variable, fixed and automatic
  intervals. In the automatic one `draw_list_show()` returns at once: the next V-blank-in writes the word, and a
  `vdp2_sync()` made with it, under an interrupt mask, has its registers sent one V blank later, with the list's
  sprites; a region of three frames then never waits. On the emulator, a list that takes the VDP1 most of a field, with half a field of the CPU's work, is shown
  60 times a second and 30 at table 0. A program that doesn't ask for it sends what it sent.
- **liblayer2d: called runs that share the frames' region, each frame with what it takes** (#1183): a run made with
  `draw_list_run_region_init()` takes each frame the tables it is going to have (`draw_list_run_room_take()`), from the
  same region of VDP1 VRAM as the list, up to `DRAW_LIST_RUN_REGION_MAX` runs in a list. Two frames fit whenever they are
  no longer than the region, whatever the split; one that doesn't fit beside the one shown waits for it.
- **The Saturn's buttons as pictures** (`saturn_add_button_art()`, `sdk/art/buttons`, #1191), for a game's prompts and its page of
  controls: A, B, C, X, Y, Z, START, L, R, the arrows, the cross, the 3D Control Pad's stick and triggers and the mouse, white
  or in outline, at 16, 24 and 32 dots, and a pad of 280x184 with each button lit. `button_art.h` has each one's number, the
  bits of `input.h` it shows and its place on the pad. CC0, from Kenney's Input Prompts. The `buttons` sample shows them.
- **The Saturn's pad and the 3D Control Pad as miniatures** (#1216), in the same sheets and drawings: `BUTTON_ART_PAD` and
  `BUTTON_ART_PAD_3D`, and `button_art_device_get()`, the picture of what is plugged in.
- **A disc with an IP.BIN of our own** (`saturn_add_disc`'s `IP_CODE OWN`, or `-DSATURN_IP_CODE=OWN` for a whole project,
  cheviman/saturn-bios#3): none of the security code, area codes and start-up code that come from libyaul. It starts on
  saturn-bios; a console's own BIOS refuses it. Without the option a disc's IP.BIN is the same as before.
- **libcodec: a sound of `codec/qoa_pool.h` from a sample on, and its beginning left to the slave** (#1148):
  `codec_qoa_pool_play_t`'s `from` and `codec_qoa_pool_play_from()`, as after a pause, loops included. With `config.begins` a
  new sound costs the master 0.6 ms in the play where it took 6.3, on the emulator, and is heard at the first or second update
  after it. A pool can be in low work RAM.
- **liblayer2d: a line table's fields by frame** (`page_plane_lines_fields_get()`, #1157): a frame of `page_plane` asks for x
  alone, or any of the layout's fields, and writes only those; the registers go with the same `vdp2_sync()`.
- **liblayer2d: a fade that mixes towards a colour** (`fade_mix_t`, `fade_mix_start()`, `fade_mix_begin()`,
  `fade_mix_put()`, `fade_mix_end()`, `fade_mix_amount_get()`, `layer2d/fade.h`, #1161): the screens go to white, black or
  any colour as a whole, `colour * (32 - amount) + target * amount` in 32nds, with the line colour screen under each one,
  where the colour offset adds and changes hues on the way. The back screen and the sprites fade with the planes to the
  bit, and two groups of screens by their own amounts. `fade_step()` and `fade_stop()` take it; `fade_t` gains `mix`,
  NULL for a fade by offset.
  The back screen's word takes three places of VRAM in turn (`back_vram`, `FADE_MIX_BACK_PLACES`, #1186): with
  `draw_list_frames_set()` in the automatic interval two earlier steps are still to be seen when one is written.
- **libmic3d: models of bones** (`mic3d/bones.h`, #1162): a mesh whose points are kept once, each on a bone, with 12 numbers a
  bone and frame, turned as it is drawn, blended between two kept frames and lit in the shades of its palettes. Alone, as a
  run of commands in the program's memory or linked by depth, on either SH-2; or many of them with a ground and loose
  commands in one order of depth, `bones_scene_t`, whose faces both SH-2s make and which cuts what crosses the near side.
  `mic3d/mac_row.h` has the row by point product it turns them with. `satasset bones` writes such a mesh (#1173).
- **liblayer2d: the screens a program writes** (`page_plane_set()`, `layer2d/page_plane.h`, #1146): NBG0 and NBG1 whose
  characters, pattern names and line tables the program writes, in one copy or in two that change with the next
  `vdp2_sync()`, with two line tables a screen and two column tables that alternate.
- **A library that goes in the overlay that uses it** (`saturn_add_overlay(... LIBRARIES mic3d)`, #1155): the members of the
  library that the overlay needs are linked in it, with their `.data` and `.bss`, and stay out of the resident program. Its
  copy is its own: the program and other overlays may have the same library and share no state with it. What the program
  undoes before loading another overlay over a library, `<mm/overlay.h>` and `sdk/README.md` say.
- **liblayer2d: `page_plane` with 16 x 16 characters, four screens and three line tables** (#1163), each off unless the
  layout asks: characters of 16 x 16 dots (`char_size`), whose pages are 32 x 32 names; NBG2 and NBG3, which scroll whole,
  over the same characters or a set of their own (`own_char_bytes`), shown and hidden with their cycle patterns
  (`page_plane_screen_show()`); a screen's line table off for a frame (`page_plane_lines_off()`); three line tables a
  screen (`line_tables`), so a frame's tables are written while the frame before waits for its commit (`VDP1_SYNC_CHANGE_TOGETHER`); the special priority by character (`special_priority`,
  `PAGE_PLANE_NAME_PRIORITY`); and `page_plane_planes_exchange()`, which gives NBG0 and NBG1 each other's map and line
  tables. `PAGE_PLANE_SCREENS` is now 4 and `PAGE_PLANE_PAGES_MAX` 32.
- **liblayer2d: the draw list in the program's memory** (`draw_list_memory_init()`, `draw_list_memory_split_init()`,
  `layer2d/draw_list.h`, #1152): the list in a `static` array of `DRAW_LIST_MEMORY_SIZE(tables)` bytes, which the link counts,
  with no `malloc()` linked for it. The sort's 6 bytes a table may be in low work RAM.
- **liblayer2d: the draw list given back** (`draw_list_deinit()`, `layer2d/draw_list.h`, #1153), whichever way it was got: the
  heap's blocks are freed or the program's memory is its own again, once the last list sent has been read.
- **liblayer2d: how wide a string is** (`text_width()`, `layer2d/text.h`, #1150): the dots of its widest line in a font and a
  spacing, as `text_vdp1_draw()` moves the pen, for text in the middle or against the right.
- **libmic3d compiles in C++** (#1151), from C++14 on, with and without `<math.h>` or `<cmath>`. A C++ program writes the
  constants of the C examples: `FIX16()`, `FIX16_VEC3_INITIALIZER()`, `FIX16_VEC3()`, `DEG2ANGLE()` and `RAD2ANGLE()` are
  in C++ too. `fix16_raw_to()` and `fix16_raw_from()` (`gamemath/fix16.h`) read and make a `fix16_t`'s 16.16 bits in either
  language. `sdk/tests/headers_cxx` compiles every public header alone in C++14 and C++17.
- **A program can be linked without the words of the libraries' asserts, or without the asserts** (`saturn_add_disc`'s
  `ASSERTS WORDS|QUIET|NONE`, #1149), with the same installed Janus. `QUIET` checks what `WORDS` does and stops with an
  address and no words; `NONE` takes the checks out. What checks a file of the disc stays in all three.
- **libmenu: a menu drawn by the program** (`menu_rows_set()`, `menu_rows_update()`, `scroll_menu_rows_set()`,
  `scroll_menu_rows_update()`, #1166): a callback gets each row that changed, its entry and whether it is lit, and a
  program that uses it links no dbgio for the menu. Options, off unless set: the list goes around its ends
  (`MENU_WRAP`, `SCROLL_MENU_WRAP`), the lit entry stays in the middle of the view (`SCROLL_MENU_CENTER`), entries
  whose text is the program's (`menu_entry_t.text`, `MENU_TEXT_ENTRY`, `MENU_TEXT`), and the entry the back button
  goes to (`menu_back_set()`). `menu_entry_t` grows from 64 to 68 bytes.
- **Held buttons that repeat** (`input_repeat_update()`, `janus/input.h`, #1166): a button acts on its press, again
  after some fields held and then every so many.

- **liblayer2d: a see-through sprite over sprites** (`draw_list_see_through_sprite_add()` and
  `draw_list_see_through_shape_add()`, `layer2d/draw_list.h`, #1164): the VDP2 blends a see-through sprite with the
  screens and not with the sprites under it, which the VDP1 has written over. These add it and then draw again, inside
  its box and the window's clip, the tables under it that it covers, so a player is seen inside a shield.
  `draw_list_sprite_add()` and the other adds take what they took.
- **liblayer2d: the erase's cover as a call** (`draw_list_erase_cover_add()`, `layer2d/draw_list.h`, #1164): the
  polygon over the rows the variable mode's V-blank erase doesn't reach, first in the list and never drawn again inside a
  see-through sprite. libgame2d uses it, its polygon now with pre-clipping off, as `vdp1_sync_erase_cover_set()` writes it.
- **liblayer2d: a kept run of command tables** (`draw_list_kept_t`, `layer2d/draw_list.h`, #1144): sprites and shapes written
  into the program's VDP1 VRAM once, when they change, and drawn by each frame's list at a depth at the cost of one table
  (`draw_list_kept_add()`), for a window shown a line at a time or a HUD. With two places it is rewritten while the VDP1
  draws it.
- **A VDP2 commit that waits for the frame's VDP1 list** (`vdp1_sync_change_set(VDP1_SYNC_CHANGE_TOGETHER)`, #1147): a
  `vdp2_sync()` asked for while the list still draws is applied at the first V blank after the list ends, together with the
  change of frame buffers, and the program goes on with its next frame meanwhile. `vdp2_sync_committed()` tells the
  V-blank-in-after callback that this V blank applied it.
- **Several programs on a disc** (`program_exec()`, `<sys/program.h>`, #1138): one call reads another program and starts it
  in the place of the running one, with a message of up to 256 bytes that `program_message_get()` gives it, and with the VDP2's
  picture kept until it draws. `saturn_add_disc(... PROGRAMS LEVEL level)` puts `saturn_add_program`'s programs in the disc's
  root, through the new `satsym program`. Sample: `samples/programs`.
- **`saturn_add_program` gives the stacks' four symbols itself** (#1138), with `saturn_add_disc`'s `IP_*_STACK_*` keywords and
  defaults: a program needs no `--defsym` of its own, and one that has them keeps its values.
- **Which dots of a screen the VDP2 blends** (`vdp2_scrn_sf_cc_mode_set()`, `vdp2/scrn_funcs.h`, #1139): every dot, some
  characters', some colour codes' or those of the colours with their most significant bit at 1, the special colour calculation
  modes of SFCCMD. What the manual forbids (a mode by dot on a screen in RGB) stops with an assert.
- **libmic3d: a run of a program's commands at one depth** (`render_cmdts_take()` and `render_cmdts_insert()`, #1145).
  `render_cmdts_take()` gives the program that many tables of the frame's pool to write, drawn from the first to the last
  in that depth's sort list, and `render_cmdts_insert()` copies them from an array: a figure of many polygons, or a HUD,
  with one depth worked out and no inserting from the last one to the first. Within a sort list what is inserted later is
  drawn first, so a HUD is a run at the near depth given before the meshes and a background one at the farthest depth
  given after them.
- **liblayer2d: a streamed cell plane at 640 and 704 dots** (`scroll_plane.h`, #1143). Where the screen is wider than one
  page's window and the map doesn't fill its page, the plane takes two pages across (PLSZ 2 H pages x 1 V page), and
  `plane_scroll_set` and `plane_map_update` work on it as on any other. Its names take 4000H bytes in one word and
  8000H in two, for 8x8 tiles; a plane that fits in a page is placed as before. `plane_state_t` has new fields,
  `pages`, `window_map_x` and `window_map_y`. `plane_map_update` no longer divides, and writes a box with a writer of
  its own.
- **A long sample plays on several slots at once** (`scsp_sound_sample_ring_take()`, #1130): one more ring for each more slot,
  with the data shared, so three cars run the same engine loop at three pitches. The driver copies a long sample into its ring
  some five times faster (#1136): on the native three such streams arrive in time at 88.2 kHz each, and not at 176.4. The
  driver is 350 bytes longer, so a program's samples start that much higher in sound RAM.
- **A console's frame as a picture** (#1090): over the PC link, `janus run --mcp --port`'s `screenshot` gives a PNG composed on
  the PC, the program standing in `pc_link_poll()` meanwhile. The back screen and NBG3 in cells of 16 colors, as
  `samples/pc_link` and dbgio's text; any other mode, sprites among them, is refused by name.
- **A game's compressed files and music can be the player's** (#1101). `PLAYER_FILES` takes names of `COMPRESSED` files, and
  the new `PLAYER_TRACKS` names the `AUDIO_TRACKS` made of the player's data: neither goes in the kit. In the disc maker's
  list, `packed` or `track` before a line's options says so, and `saturn_player_files` gives the build's paths in `PACKED`
  and `TRACKS`. The maker packs with the source `satpack` uses (`share/janus/pack`), and a track left out for a missing
  optional input is silence, so the others keep their numbers. Kits built with #1103's list still open.
- **libcodec: how much one `codec_stream_update()` does** (#1122), two options of `codec_stream_config_t`, both off by default:
  `update_sectors`, 1 or 2 sectors from the CD block for each sound, and `one_share`, with which a job decodes, and so
  copies to sound RAM, one update's share instead of two every other time. `stream.h` says when each is for.
- **The model editor gives a face its rectangle of a picture** (#1083): the decision `picture <a> <b> <c> <d> [material
  "<name>"] at <x> <y> <w> <h> [mirrored]`, which `satasset mesh` reads as the others, and **Picture** in the window's Edit
  tab, where a drag on the material's picture chooses it. What the VDP1 can't draw is refused by name.
- **A floor and a ceiling from a camera's matrix** (`rotation_camera_set()`, `liblayer2d/rotation_plane.h`, #1108). One RBG0
  draws both, from libmic3d's camera and its position: it turns at any heading and looks up or down (no roll). Planes of 2
  and 4 pages (`plane_pages`) take a map past 2,048 dots, and with `tables_twice` and `rotation_tables_put()` the planes are
  the same frame as the VDP1's picture.
- **libjanus: `vdp1_sync_cmdt_unread_put()`** (#1106), a put into VDP1 VRAM the VDP1 isn't reading: a second list is written
  while the first is drawn. It waits for the last transfer only, not for the drawing or the change.
- **libjanus: `vdp2_sync_busy()`** (#1106): whether `vdp2_sync()`'s commit is still pending, without waiting.
- **A file read straight into video memory** (#1120): a `cd_read_t`'s buffer may be in the VDP2's VRAM or colour RAM, or in
  the VDP1's VRAM. `cd-block/read.h` has the rules.
- The disc maker: a game's `prepare` can run the program again, several at a time, with `disc_maker_run()`: progress in the
  window, the runs' lines in the log, and the failed run's last line as the message (#1102).
- `satdisc kit <kit-directory> <lines.txt>` writes a disc kit's `image.txt` with its files, and `satdisc_kit_check()` says
  whether a kit is whole (#1103).
- **libmic3d: how far off the screen a face may go is the program's** (`render_guard_set()`, #1124). The VDP1 goes over a
  command's lines off the screen too, so a road's long faces beside the camera cost it far more than what is seen of them.
  With a nearer limit they go out cut to it, down to the screen's own sides (`RENDER_GUARD_SCREEN`), on both cameras and
  both CPUs, with the same faces drawn and the same ones on top; the texture of a cut face slides. A mesh's faces past the
  limit are cut together when its faces are done, so the cut's code is in the SH-2's cache once for all of them. With no
  call every list is as it was. `sdk/tests/mic3d_guard` is the disc that measures it.
- **libmic3d: sprites that stand in the scene** (`render_sprites_xform()` and the `.sprites` of a `render_mesh_instance_t`,
  #1176). Each one is a point, its four sides in the scene's units and a command with its picture: it is drawn at its size
  there and sorted at its depth among the faces, by the slave in a posted list. For a program that places its own,
  `render_points_xform()` works each point out as a mesh's is, and `render_cmdts_depths_take()` gives several tables at once,
  each at a depth of its own. An instance filled field by field must start zeroed. `sdk/tests/mic3d_sprites` checks them.
- **libmic3d: a program whose faces cover the lower part of the screen says from which row** (`render_clear_end_set()`,
  #1177), and the polygon over the rows that the V blank's erase doesn't reach ends there. With no call every list is as
  it was. `sdk/tests/mic3d_clear` checks it.
- **libmic3d: two places in VDP1 VRAM for the frame's list** (`render_two_lists_set()`, #1142). `render_end()` sends the
  list while the VDP1 draws the one before, and the drawing then starts at the change of buffers with no list to copy:
  with 1,006 commands and 16 lit faces, on the emulator, at line 2 of the field where with one place it starts after the
  copy, at line 24. The command region is cut in two halves, so a list holds half of what it held. It takes a variable or a
  fixed interval. `vdp1_sync_interval_get()` is new with it. `render_list_send()` and `render_list_call()` split `render_end()` in two,
  so that the program doesn't wait for the drawing before: the call goes in the VBLANK-OUT callback.
- **libmic3d: the depth cue from a table of colours** (`render_depth_cue_colors_set()` and
  `render_depth_cue_colors_shift_set()`, #1141), for a fog with a colour of its own: each face with no texture takes its
  CMDCOLR from the program's table, a row for each of its colours (the face's `texture_slot`) and an entry for each level,
  with no Gouraud shading, and an entry of 0000H leaves the face out. 72 cycles a face over no cue on the emulator, where
  the Gouraud cue costs 88; it isn't timed on the console. With no call every list is as it was.
- **libmic3d: animated models and fixed lists in a list of meshes** (#1156). A `render_mesh_instance_t` of
  `render_meshes_post()` or `render_meshes_xform()` can be a frame of a model animated by its points (`.frames`, `.vectors`,
  `.frame`), the same drawn from its fixed lists (`.fixed`), or a still model with its lists (`.mesh`, `.fixed`), with the
  commands `render_frame_xform()`, `render_frame_fixed_xform()` and `render_fixed_xform()` give. In a posted list the slave
  draws them. The new fields are zero in an instance written as before; one filled field by field must start zeroed.
- **libmic3d: whole meshes to the slave SH-2** (`render_meshes_xform()`, #1125). It draws a list of meshes, and with
  `RENDER_CPUS_SPLIT` the slave takes whole ones while the master does others, for scenes of many small meshes, where splitting
  each one costs the master more than it saves. On 100 meshes of 4 to 35 points the master takes 26 to 31 % less time than
  alone, on the emulator; it isn't timed on the console. The lists come out as the master alone makes them.
- **libmic3d: a list of meshes made by the slave alone** (`render_meshes_post()` and `render_meshes_wait()`, #1140). The post
  returns at once and the slave draws the list while the program runs its own logic; the wait ends it, and
  `render_cmdt_insert()` and `render_end()` follow as always. The same commands come out as with one CPU. Between the two
  libmic3d isn't called, and a call stops on an assert that names it. On a frame of 100 meshes the post takes 37 us and the
  wait 17, and the master has the 21.6 ms the slave takes, on the emulator; it isn't timed on the console.
- **libmic3d: the wait shares what is left of a posted list** (#1158). A master that reaches `render_meshes_wait()` before
  the slave has ended takes the list's last meshes and works them out itself, so it isn't left standing while the slave
  does them. The frame is the one the slave alone makes. In memory the program gives (`render_meshes_memory_set`):
  with none, the wait waits and the program pays no memory.
- **A program with several overlay regions** (#1119), in high and low work RAM. `OVERLAY_REGION ZONES HIGH 0x18000 STAGE LOW
  0x18000` names them and `saturn_add_overlay()` takes `REGION <name>`; a load in one leaves the others' overlays, their
  data and their loads as they were. `overlay_region_load_poll()`, `overlay_region_unload()` and `overlay_region_loaded()`
  (`mm/overlay.h`) take the region's name, and the calls that were there are the first region's, so a program with one
  changes nothing. `overlay_region_rest_get()` gives the memory an overlay leaves free in its region and
  `overlay_size_get()` what an overlay takes. `satsym size` counts each region by its name.
- **A folder's files found from memory** (`cdfs_index_make()`, #1115). The folder is read once into the program's memory, 12
  bytes a file, and every later look-up in it (`cdfs_path_find()`, `fopen()`, the overlays, libcodec's streams) reads no
  sector. While a stream plays from the disc, a file opened without it is a trip of the drive to the folder and back.
- **A screen split at a line** (`vdp2/split.h`, #1097). The VDP2 calls between `vdp2_split_begin(line)` and
  `vdp2_split_end()` are for that line and the ones under it: other palettes, scroll, colour offset or screens shown, for
  water or a status bar. The split is part of the frame: it shows with its picture, stays in every field of it, and is gone
  in a frame that asks for none. Up to four in a frame. `samples/split` shows it, and the 2D layer's guide has its limits.
- **`janus run --backup-keep`** (cheviman/saturn-chevoz#358): the emulator's backup memory images are loaded and never
  written, so the next run starts from the same memories.
- **libjanus: `mm/mm_layout.h`, the heaps' layout as a versioned contract** (cheviman/saturn-chevoz#263), for the
  native emulator to show a program's heaps at no cost to the program: where each heap's handle is, how its blocks lie,
  and which functions allocate. `sdk/tests/mm_layout` checks it against `tlsf.c`; `sdk/tests/heaps_probe` is the disc
  the emulator's figures are checked on.
- **libcodec: sound effects kept as QOA** (`codec/qoa_pool.h`, #1096). Effects stay in work RAM or in a cartridge, a fifth of
  their samples, and `codec_qoa_pool_play()` decodes them into a pool of sound RAM as they play; one that is still there
  plays again with nothing to decode. Several start at the same sample, a slot that gets ahead finds silence and never an
  old sound, and the slave can decode. The sound guide says when to use it and when PCM, and `samples/effects` shows it.
- **libcodec: the QOA pool in 8 bits** (`codec_qoa_pool_config_t`'s `pcm8b`, #1160): the decoded sounds are kept as the
  SCSP's PCM8B, in half the sound RAM. Whoever decodes makes the bytes, in the memory it had. Each sample is cut to its
  high byte, noise 50 dB under a full-scale sine. 16 bits stays the default.
- **libcodec: the QOA pool plays sounds kept as samples** (`codec_qoa_pool_samples_t`, `CODEC_QOA_POOL_SAMPLES()`,
  `codec_qoa_pool_config_t`'s `copy_bytes`, #1169): 8 or 16 bits of the pool's width, one or two channels, for a program
  with no time to decode. They are given where a QOA file is, copied by the CPU that plays and updates, with no job. A
  program that makes none links none of their code.
- **The disc maker: a game made of a ROM is given without the ROM** (#1099). `disc_maker_add`, in
  `find_package(Janus COMPONENTS disc)`, builds the program a player runs on Windows, macOS or Linux: its window looks for
  their ROM, says what is missing or wrong, writes the disc's files from it several at a time and makes the image, the one
  the Saturn's build makes. A game gives a declaration (`disc_maker.h`) and the function that writes its files.
  `saturn_player_files` reads the same list of files in the Saturn's build, and `pack_disc_maker.py` makes the .zip to give.
  `samples/player_disc` is a whole one. Its page is `tools/maker/README.md`.
- `satdisc_kit_image_without()`: a kit's image without some of the player's files, for one a game does without (#1099).
- `share/janus/disc/check_disc.py` reads a disc back and compares its files with the folder it was made from (#1099).
- **`janus release`: a project's release disc in one command** (#440). It builds the project, checks the disc against what a console
  asks of one (`--list` has the ten requirements and where each comes from), runs it to the project's expected frame, and writes
  the image, the folder for a SAROO's card and each file's sum. `--disc <cue>` checks any disc and writes nothing. Its page is
  `sdk/docs/guides/release.md`.
- **The manual** (#23): `sdk/docs/MANUAL.md` lists every library with its guide, its header, its sample and its test. New guides, in
  `sdk/docs/guides`: the start and memory, both CPUs, files and saves, sound, the video chips, gamemath, libgame2d, liblayer2d,
  libmic3d, libtask, libbcl, porting from SGL, the release disc and a glossary.
- **The documentation site has an index for programs, `llms.txt`**, a line for each page (#440), and the SDK's build makes the site
  with its `janus_docs` target where Python 3 and Doxygen are installed.
- **libjanus: a wheel that pushes back** (`smpc/wheel_force.h`, #1071). `smpc_wheel_force_spring()`, `_constant()`,
  `_shake()` and `_stop()` on a port, and `smpc_wheel_force_available()`, for a wheel whose adapter speaks the protocol of
  `docs/wheel-force.md`; it reads as an Arcade Racer in every other way. A force is said once: Janus sends it after the
  field's INTBACK and again while it lasts. Only a wheel directly on a port is ever asked. The sample is
  `samples/wheel_force`. No adapter exists yet, so none of it has run on a console.
- **libjanus: a server for a PC on the serial line** (`pc_link.h`, #1076). The PC reads and writes memory and runs a program
  over the master's SCI, with ssshell or anything else over libssusb's `serial` driver. Every address and size from the
  line is checked before a byte is written, and a program that comes damaged leaves the running one as it was.
  `samples/pc_link` is a disc that only waits for a PC; `docs/pc-link.md` is the protocol, the rates and their error. While it is open the log and stdout wait for the PC to ask for them (#1080). Not run on a console yet.
- **An asset changes on a program that is running** (#28): `saturn_add_asset(... RELOAD)`, `pc_link_assets_set()` and
  `pc_link_asset_changed()` in the program, and `janus reload` on the PC, which watches the assets' files, converts what
  changed and sends it. An asset of another size, of another build or that the program doesn't register is refused, with the
  reason. `samples/reload` shows it.
- `satasset --reload`, and `<SYMBOL>_LAYOUT` in the headers of `--reload` and `--disc`.
- **The program's log over the PC link** (#1080): with `pc_link_open()`, the log's lines and stdout wait in memory
  (`pc_link_config_t`'s `log`, 1 KB by default) and the PC asks for them with a command of the protocol (43H), so they travel
  between transfers. `janus reload` prints them while it watches, and `janus log` does only that. With no server open, or after
  `pc_link_close()`, the log goes out as text, as before.
- `janus reload` sends again, up to four times, what the console says came damaged (#1080).
- **gdb over the PC link** (#91): `pc_link_gdb_start()` places cheviman/libyaul-gdbstub's binary, which the program brings, and gdb
  attaches to the same serial line as the link: breakpoints, steps, registers and memory of the master, with the server still
  answering while the program is stopped. `pc_link_gdb_break()` stops for it.
- **An agent's tools on a real console** (#900): `janus run --mcp --port <port>` is an MCP server with the emulator's tool names over the
  PC link: status, load, memory, the log, the frame buffer, and breakpoints, steps and registers with gdb's stub. Registers and
  other addresses a read would disturb are refused by name.
- The PC link reads the frame buffer and color RAM (#900), by words.
- The files that server is asked to read or write are inside the project's folder, or the one `--files` names (#900).
- **libnet: POSIX sockets** (`LIBRARIES net`, #47): `socket`, `bind`, `listen`, `accept`, `connect`, `send`, `recv`, `poll`,
  `select`, `getaddrinfo` and the rest, with their headers and `errno`, over lwIP 2.2.1. A small program for Linux
  builds here unchanged: `samples/net_echo`'s `echo.c`. `net_poll()` once a frame is the network's turn. What it costs and
  what isn't POSIX is in `janus/libnet/README.md`.
- **libnet: two consoles joined by the link cable** (`net_sci_open()`, `net_link_open()`, #47): a network of two addresses at
  111,861 bit/s, with TCP and UDP. Both consoles must have the same screen width. Not run on a console yet.
- **libnet: rollback** (`net/rollback.h`, #47): each console plays every frame at once with the other player's buttons
  guessed, and plays it again when the guess was wrong. The sample is `samples/net_pong`.
- **libnet: PPP** (`net_ppp_open()`, #47) over a line whose modem has already called. The password goes with CHAP;
  PAP, which sends it in clear, only with `allow_pap`. Not run on a console yet.
- **libnet: the NetLink's modem** (`net_modem_open()`, `net_modem_dial()`, `net_modem_answer()`, `net_modem_hangup()`,
  cheviman/saturn-chevoz#355): the line of `net_ppp_open()`, from public third-party sources. A `net_serial_t` can say its
  other end has gone (`gone`), and PPP then ends at once. Run on the native emulator only, no console.
- **satasset: several pictures into one tile set** (#1077): `satasset tile4|tile8 ... --map <name> <picture>`, and `MAPS <name> <picture>...`
  (with `MAP_LAYERS` and `MAP_LEVELS` for an editor's file) in `saturn_add_asset` and `saturn_asset_file`. Each picture gets its map,
  `<symbol>_<name>_map`, and the tiles they have in common are kept once. libgame2d takes them with `TILE_MAP_ASSET_NAMED`.
- **A page for each sample** (#1075): what is on the screen, how to build and run it, which calls to read, and whether a console has shown it.
  They are the samples' `README.md` files, listed in `sdk/docs/MANUAL.md` and on the site. `sdk/docs/build.py --check` fails for a sample without its page.
- **satasset, libmic3d: a model animated by its points** (#1047). `saturn_add_asset()`'s `FRAMES` takes a file a frame, COLLADA's
  `.dae` too, and `ANIMATION` a glTF's own animation; `render_frame_xform()` draws a frame and `render_between_xform()` one
  between two. The sample is `samples/walker`.
- **satasset: a glTF animated by its bones** (#1084), by the same `ANIMATION`, with up to 16 joints a vertex. A skin whose weights
  don't add up to 1, or that names a joint it doesn't have, is refused by the vertex's number.
- **satasset, libmic3d: a model seen from a fixed side** (#1048): `VIEW` and `FIXED` work out its faces, their order and their light
  in the build, for `render_fixed_xform()`, `render_frame_fixed_xform()` and `mesh_fixed_camera_test()`. It takes less of the
  master and more of the VDP1, so it is for a camera that hardly turns.
- **satasset: what a model costs** (#1050): its memory and, with `VIEW`, each frame's commands, dots and milliseconds of the VDP1 and of
  the master SH-2, estimated from measured figures and kept in `<symbol>.costs.json`. `MAX_FACES` and `MAX_MS` are a budget
  that stops the build, and `saturn_add_model_cost()` makes a disc that measures the model.
- **`satmodel`, a model editor for Windows, Linux and macOS** (#1049): a model beside what the Saturn draws of it, still or animated,
  with the faces that cost the most or draw badly marked, what it costs as it changes, and the tools to change it: join, split,
  turn, delete, colour, move, weld, new faces, extrude and mirror. It is built from the repository with
  `-DSATURN_MODEL_EDITOR=ON` (`tools/model/README.md`) and isn't in the package.
- **satasset: a model's decisions** (#1049). What a person decides of a model goes in a text file beside it, `<model>.decisions`,
  which `satasset mesh` and the build apply each time (`--decisions`, `--no-decisions`).
- **The `janus` skill of a new project brings a 3D model in** (#1051): the steps, a program that draws it, its costs, the choices to offer
  and its decisions file. `satasset mesh --sheet` writes a picture of the model as its file has it beside converted.
- **The sound's samples written by the SCU's DMA** (#1070): `scsp_sound_feed_dma_set()`, and `codec_stream_config_t`'s `dma` for a
  streamed sound, on level 0, in place of the CPU. `scsp_sound_feed_dma_busy_get()` and `scsp_sound_feed_dma_wait()` say when
  the samples can be changed. Off by default: what it saves on a console isn't measured.
- **libgame2d: tile maps whose assets name the same `tiles` array have them in VDP2 VRAM once** (#1074), each with its own map and
  palettes. Nothing to say in the game; the map with the most tiles is loaded first.
- **libjanus: `smpc_peripheral_steady_set()`** (`smpc/peripheral.h`, #998). With true, `input_update()` and
  `smpc_peripheral_process()` give the pads as the last VBLANK-IN had them, wherever in the frame they are called: a
  60 fps loop that reads after `vdp1_sync_wait()` sees every press with the same delay, where it saw some a frame later
  than others. The default is as it was. libgame2d asks for it.
- **libcodec: a video with its sound played from the disc** (`codec/video_play.h`, #400). `codec_video_play_init()`,
  `codec_video_play_file_open()`, `codec_video_play_start()` and one `codec_video_play_update()` a field; the sound is
  the clock, and a frame that comes late isn't shown. The sample is `samples/video`. On a console's own
  drive its 20 seconds at 170 KB/s came with no frame late and 96 sectors to spare.
- **libcodec and `satvideo`: a video codec of our own** (`codec/video.h`, #50), for cutscenes, in 256 colours or
  RGB555, decoded by one SH-2 or both. `saturn_video_file()` makes the file from any video ffmpeg
  reads. `satvideo` asks for 200 KB a second of picture unless told; with 44.1 kHz stereo sound a 2x drive has a margin
  at 170 (`RATE 170`).
- **libcodec: two sounds from the disc at once** (`codec_stream_sound_init()`, `codec_stream_sound_play()` and the
  others that take a sound's index, #487), as music and a voice over it. The names without an index are the first
  sound's, as before. `samples/music`'s disc `music_voice` plays both.
- **`saturn_add_asset()` and `saturn_qoa_file()`: a sound's format by its use** (#50): `USE menu`, `game`, `voice` or
  `effect` in place of `FORMAT`, `RATE` and `CHANNELS`, from a WAV, or from what ffmpeg reads (MP3, Ogg, FLAC, a
  video's sound).
- **libjanus: a sector's transfer in three calls** (#951): `cd_block_transfer_data_post()`,
  `cd_block_transfer_data_take()` and `cd_block_transfer_data_end()`, with the program's work between them instead of a
  wait for the CD block. libcodec's streams use them.
- **libsgl: `sl_def.h` names `slInitSystem`'s TV modes** (#937): `TV_320x224`, `TV_320x240`, `TV_320x256`,
  `TV_320x448`, `TV_352x224`, `TV_352x240`, `TV_640x224`, `TV_640x480`, `TV_704x224`, `TV_704x240`, `TV_704x480` and
  `TV_704x512`. A program started on SGL that says `slInitSystem(TV_320x224, ...)` compiles with these headers alone.
- **libmic3d: `model_draw` takes a matrix given with its rotation transposed** (#670): `model_view_t`'s
  `rotation_transposed`, for a program that keeps row-vector matrices, as SGL does. libsgl's `slPutPolygon` no longer
  turns its matrix to SGL's layout and back: a cube's call went from 665 to 552 cycles on the native.
- **libjanus: `SMPC_PERIPHERAL_NO_MULTITAP()`** (`smpc/peripheral.h`, #919). Written once at file scope by a program
  that needs one controller a port, it makes the pads' driver and `input.h` take 0.55 KB of high work RAM instead of
  11 KB; a port with a multitap then reads as nothing connected.
- **`janus new --2d`** (#20). A project that starts with a sprite on the screen, moved with the pad: `main.c` on
  libgame2d and its picture, `player.png`, to draw over.
- **CMake and Ninja in the package** (#20). `bin/` has both, so a project builds with nothing else installed. A new
  project's VS Code tasks use them even when `bin/` is not on the PATH.
- **`janus run --input <file.json>`** (#20). The run with the pad's buttons pressed at the frames the file gives.
- **satasset: a mesh's face normals** (#618, #869). The mesh format writes `<symbol>_polygon_normals`, one a face, and
  the `mesh_t` points at them, so a converted model can be drawn with `RENDER_FLAGS_FLAT_LIGHTING` as it is. They take
  12 bytes a face; a program that worked them out itself can drop that.
- **A game's logic built and run on the PC** (#27). `find_package(Janus COMPONENTS host)` and `saturn_add_host()`
  compile a 2D game's own sources with the PC's GCC or clang, on gamemath's and libgame2d's code, and play it with the
  buttons of a text file and no window, a line of trace for each call (`sdk/host/README.md`). It iterates on the logic;
  it doesn't judge how the console draws, sounds or paces. gamemath's headers compile outside the SH-2 for it.
- **Code overlays** (#905). `saturn_add_overlay()` and `saturn_add_disc`'s `OVERLAY_REGION HIGH|LOW <size>` link a
  program's overlays at one region of work RAM, in one link with the program, and write each as a file of the disc;
  `overlay_load()` (`mm/overlay.h`) reads one into the region and checks it, and `overlay_loaded()` says which is in.
- **libjanus: files read from the disc in the background** (#682, #715). `cd_read_start()` (`cd-block/read.h`) returns
  at once, `cd_read_update()` goes at a frame's start, and `cd_read_idle()` gives the reads what is left of the frame.
  `fs_unpack()` (libbcl) unpacks a packed file read this way, with `fs_load()`'s checks. While a read is queued,
  starting a sound's stream gives `CODEC_STREAM_ERROR_BUSY`.
- **libjanus: a SAROO's switch to the console's own drive** (#902, #903). `saroo_detect()`, `saroo_cd_block_console()`
  and `saroo_cd_block_saroo()` (`saroo.h`) hand the CD block to the console's drive and back; `cd_block_off()` and
  `cd_block_on()` hold and start the block, and `cd_block_cdda_play()` takes an audio CD's track 1.
- **liblayer2d: a cache of VDP1 textures of any size** (#904). `texture_cache.h` keeps the textures a game streams in
  a region of VDP1 VRAM, by the program's own key, and evicts the oldest that no frame in flight uses.
  `texture_cache_add_end()` (#988) places a texture from the end of the region the program says: the long-lived ones
  from one and the short-lived from the other, so the room between them stays in one piece.
- **libgame2d: `drawTriangle()` and `drawQuad()`** (#872). A filled triangle or quadrangle for one VDP1 command, in
  the camera and cut by the screen as `drawLine()`.
- **libjanus: the VDP1's frame buffer change held for the VDP2 commit** (#906).
  `vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)` makes the variable mode (`vdp1_sync_interval_set(-1)`) show a
  synced list from the V-blank-in that applies the program's next `vdp2_sync()`, so below 60 frames a second a
  frame's sprites show with its own layers, not a frame ahead of them. A list still drawing at that V-blank-in is
  shown at the first one after it ends, counted by `vdp1_sync_change_late_get()`. The default,
  `VDP1_SYNC_CHANGE_DRAWN`, is the variable mode as it was. With the option set, VDP1's sprite draw end interrupt is
  Janus's, and it calls the handler the program had set before (#977).
- **libjanus: an order for the background reads** (`cd-block/read.h`, #943). `cd_read_t` has `priority`
  (`CD_READ_PRIORITY_LOW`, `_NORMAL`, `_HIGH`): the highest goes first, and those of one priority in the order they were
  started, as before. A read under way is set aside for one of a higher priority at the end of its range, or after the
  sector being taken if the other has `cut` set, and goes on later from where it was. A program that sets neither has
  its reads as they were. `cd_read_t` and `cd_read_stats_t` are longer (`before`, `aside`, `held`, `behind`).
- **libjanus: an overlay loaded while the program goes on** (`mm/overlay.h`, #908). `overlay_load_start(name,
  priority)` queues the overlay's file with `cd_read`, and `overlay_load_poll()`, once a frame, gives `OVERLAY_BUSY`
  until it ends, then 0 or `overlay_load()`'s errors, with the file's CRC taken a few KB a call. `overlay_files_find()`
  finds every overlay's file once, so no load reads the disc's folders afterwards. `overlay_load()` gives every CD
  error as a negative value, as its header said: a refused command and a sector that never came were above 0. A program
  with overlays is linked again with this release's `saturn.cmake`, which writes the array the files' places are kept
  in.
- **libjanus: `cd_block_bytes_read()`** (#911). Reads `length` bytes from `offset` bytes past a FAD with one Play:
  the whole sectors go straight into the caller's buffer, and only a partial first sector and the last one through
  a one-sector buffer the caller gives, which holds the last sector afterwards. With a read hook (#17) set, the hook
  is called at most three times.
- **libjanus: `vdp2_tvmd_vblank_get()`** (#911). Whether the VDP2 is in its vertical blank now, read from TVSTAT
  with the display on and from the V counter with it off, as the blank waits read it, so a loop can count fields
  without waiting for one.
- **libjanus: the SMPC's peripheral ports** (#932). `smpc/port.h` reads and writes a port's pins, their directions, who
  drives the port and its latch of the VDP2's counters. A port a program takes isn't asked for by the INTBACK.
- **libjanus: an SMPC command sent before the next INTBACK** (#932). `smpc_smc_queue()` holds up to 4 and the
  V-blank-in sends one a field, 300 microseconds in, as Sega's SMPC manual asks.
- **libjanus: the INTBACK's end and its status** (#932). `smpc_peripheral_intback_t` has a `complete` callback;
  `smpc_peripheral_intback_status_request()` asks for the SMPC's status with the peripherals, and
  `smpc_peripheral_status_get()` gives it.
- **libjanus: `cdfs_filelist_walk_all()`** (#932). A folder's records with its own and its parent's.
- **libsgl: the ports, `slRequestCommand`, `Smpc_Peripheral`, `Smpc_Status` and six GFS functions** (#932): `GFS_Init`,
  `GFS_NameToId`, `GFS_Load`, `GFS_Open`, `GFS_Close` and `GFS_GetFileSize`.
- **SaturnRingLib on libsgl** (#932). The target `saturnringlib_sgl` makes the SGL folder SaturnRingLib's makefiles take
  as `SGLDIR`, from our libraries; its 39 samples link and run with nothing of theirs changed.
- **libjanus: `vdp1_sync_erase_rows_get()` and `vdp1_sync_erase_cover_set()`** (#924). In the variable mode
  (`vdp1_sync_interval_set(-1)`) the erase in the V blank has time for only the top rows of the buffer it changes to,
  179 of 224 at 320 x 224 on NTSC (ST-013-R3 Table 4.5, p. 50); the rows below keep the sprites drawn there two
  frames before. The first gives those rows for the display mode in use; the second writes the polygon in the erase
  colour that covers the rest, for a program that writes its own list for `vdp1_sync()` to put first in it.
  libgame2d and libmic3d already put one in theirs and now take both from Janus.
- **libjanus: `scsp_dsp_stop()`** (`scsp.h`, #973). Clears the SCSP's DSP program, so the DSP no longer writes sound
  RAM. `scsp_sound_init()` and `scsp_init()` call it; a program that loads a DSP program of its own calls it to take that
  one out again.
- **satasset: a sample at the lowest rate that keeps it** (#974). `satasset pcm` and `satasset song` take `--rate <hz>`
  and `--rate auto`: the lowest of the sample's rate, a half and a quarter whose loss, the energy that rate can't hold
  beside the whole, is under `--loss` (-34 dB). A loop stays a whole number of samples at the pitch it had (`--loop`, or
  the WAV's own), and a sample that plays once loses its silent end (`--silence`, -60 dB). A line for each sample says its
  rate in and out, the loss and the bytes before and after. `saturn_add_asset` passes them as `RATE`, `LOSS`, `SILENCE`
  and `LOOP`. Without them the output is what it was. With `--rate`, `pcm` also takes a WAV above 44.1 kHz.
- **libgame2d: the rotation map transparent past its sides** (#857). `setRotationMapOutside(map,
  MAP_OUTSIDE_TRANSPARENT)` shows nothing past a map of 512 x 512 or 2048 x 2048 dots, so a turned picture doesn't show
  its repeats at the screen's corners; without it a map repeats, as before. liblayer2d's `rotation_over_set()` changes
  the same register after `rotation_layer_set`.
- `cd_read_wait(read, fields)` waits for one background read and tells it, and `cd_read_release(read)` lets go of one
  untold: after either, its struct may go away (#994).
- `scsp_sound_pitch_set(slot, oct, fns)` changes a slot's pitch while it plays, and `scsp_sound_changes_set(changes,
  count)` the pitch, the level and place, or both, of up to 60 slots in one call, all or none (#999).
- `saturn_add_disc(... DISC_ORDER <file>...)`: the files' sectors one after another after the program, in the order
  the game reads them; `satdisc iso --order <list>` and `satdisc_iso_write_ordered`/`satdisc_iso_file_ordered` (#912).
- `saturn_asset_file(<variable> <source> FORMAT <format> NAME <file>)`: a converted asset as a file of the disc, with
  a header that says where each array is; `satasset --disc` (#913).
- `satvideo encode --jobs N`: the encoder works on several threads, by default one a core, with the same bytes (#987).
- `satvideo` warns when a video's rate leaves the 2x drive nothing to spare (#985).
- `satsym size` and the target `<name>_size`: what each symbol, file, section and asset takes of a program, the
  difference with another build, and `saturn_budget(<name> <memory> <bytes>)`, which fails the build past it (#692).
- `janus framecheck --report <folder>`: the expected, obtained and diff pictures of a frame that fails, and what
  differs; `frames.yml` puts them in a comment on the pull request where a runner has a BIOS (#690).
- libsgl: the folders and open files of GFS (#933); slPutPolygonX's Gouraud shading, slDec2Hex and slCurColor (#933);
  the movies, the 19 CPK functions (#936); the CD block's drive, CDC (#935); the sound, slInitSound, slPCMOn/Off/
  ParmChange/Stat, SND_Init, SND_ChgMap, SND_SetCdDaLev, SND_SetCdDaPan (#935). 0.30.0.
- libcodec: `codec/cinepak.h`, a Cinepak decoder, and `codec/film.h`, a FILM (.CPK) player with sound; both check a
  damaged file against the memory they were given (#936).
- libjanus: `scsp_sound_pcm_*` plays a sound straight from the program's memory (#935).
- libjanus: `cd_block_cmd_cd_system_init_all`, `cd_block_cmd_disk_range_play`, `cd_block_cmd_disk_position_seek`
  (#935).
- libjanus: a whole peripheral collection isn't followed by a BREAK to the SMPC any more; the window for a function
  after the V blank's callbacks ends 114 us before the V-blank-out (#486).
- libsgl: slInitSystem's and the frame's SMPC writes are SGL's (#486).
- SaturnRingLib's folder (`saturnringlib_sgl`) has Janus's sound driver (#935) and libcodec (#936).
- **`saturn_add_asset(... FORMAT song)`: a tracker's module as the game's music** (#707): a MOD, an XM, an S3M or an
  IT, with its own samples and no SoundFont, played by the same driver and the same `scsp_sound_song_*` calls; its
  channels are the song's tracks. `VOICES` is how many slots the game leaves it. An effect it doesn't carry stops the
  build and names its order, pattern, row and channel; `README.md` lists them.
- **Japanese text** (#696). `saturn_string_characters(<variable> <language.po>...)` gives a font just the characters a
  game's strings use; `saturn_add_asset()`'s fonts and strings take `ONLY`, `CACHE` and `ENCODING`, and PO files may
  be in Shift-JIS. liblayer2d's `text_cache.h` draws a font too large for VDP1 VRAM from a cache of its glyphs, and
  `text_wrap()` breaks a string into lines by the Japanese rules. The sample is `samples/japanese`: 645 characters at
  16x16.
- **Tiled, LDtk and Aseprite files** (#691). `saturn_add_asset()` takes a Tiled map (`.tmj`, `.tmx`), an LDtk project
  (`.ldtk`) or an Aseprite sprite (`.ase`, `.aseprite`) wherever it took a PNG, with `LAYER` and `LEVEL`, and has
  three formats of their own: `objects` (positions, types, shapes and custom properties), `grid` (what is solid) and
  `animation` (a sprite's tags as libgame2d animations, each frame as long as the file says). The sample is
  `samples/editors`.
- **libgame2d: `Animation.steps`** (#691), frames of different lengths in any order; one without steps is as it was.
- **satasset: `--plane`** (`PLANE`, #691) refuses a map larger than a plane, and a tile or a frame past a limit is
  named in the error.
- satasset's 3D textures in 16 and 256 colours: `--colors` and `--colors-material` (saturn_add_asset's `COLORS` and
  `COLORS_MATERIAL`), a quarter and half of the VDP1 VRAM of the RGB ones; `tlist_mesh_place` gives a mesh's textures,
  lookup tables and colour bank their places (#704)
- satasset puts a model in fewer VDP1 commands: triangles paired into quads, flat quads of one plane merged,
  `--optimize` (saturn_add_asset's `OPTIMIZE`, `OPTIMIZE_MATERIAL` and `WARP`), on by default; a glTF model can have
  textures, as its triangles pair into quads (#699)
- a 3D model carries its light in the Gouraud tables of its faces: satasset reads a glTF's vertex colours (`COLOR_0`),
  and `--lamps` (saturn_add_asset's `LAMPS`) lights a model from a list of lamps with the shadows of its own faces
  (#957)
- libjanus: `scu_ic_status_chg` writes the SCU's IST once instead of reading it and writing it back: an interrupt that
  came in between was lost. `vdp.h` and `vdp_frame.h` say how long a V-blank-in callback may last and what it delays
  (#1006).
- `replay_check.py --report` leaves the expected, obtained and diff pictures and the count of dots of the first frame
  of a recording that changed, as `framecheck.py --report`; `--write` keeps the pictures beside the hashes (#1002).
- liblayer2d: high-speed shrink (`hss_enable`) for scaled and distorted sprites, with what it leaves out said in
  `draw_list.h` (#706).
- libjanus: the V-blank-in's handler takes about half the time before a program's callbacks: slIntFunction's function
  starts 800 to 950 cycles after the V-blank-in instead of 1,470 to 1,640 (#1001). `callback_masked_call`, for a
  handler whose level masks everything already.
- **liblayer2d and libgame2d: a loading screen that moves by itself** (`layer2d/loading.h`, #914). `loading_start()`,
  a blocking load and `loading_stop()`: planes that scroll, colours that turn, screens or sprites that blink and words
  of VRAM, moved from the V-blank-in, and the screen given back as it was. libgame2d's `startLoading()`,
  `stopLoading()`, `loadingMapScroll()`, `loadingMapBlink()`, `loadingMapColors()`, `loadingSpritesBlink()` and
  `loadingSpriteColors()` go over it. The console hasn't run it.
- **libjanus: `mm_stats_type_walk()`** (#605) walks the blocks of one heap; `mm_stats_walk()` walks them all, as
  before.
- libmic3d's `lamp_group_set` and satasset's groups of lamps: a lamp of `--lamps`' file can name a group, and one call
  turns the group up, down or off while the program runs, by writing a number of words fixed when the mesh is made, on
  the faces of 16 colours (#1010)
- libmic3d leaves out a whole mesh out of view by its bounding sphere before it transforms a point of it: `mesh_t`'s
  `bound` (satasset writes it, `mesh_bound_make` for a mesh a program makes), `render_cull_set`,
  `render_mesh_stats_get` (#870).
- libmic3d's programs whose list changes take the VDP1's variable interval, and in double-density interlace
  `render_end` waits for the VDP1 (`vdp1_sync_draw_wait`, new in libjanus), so no field is drawn from half of two
  lists (#890).
- `sdk/tests/placement.py` links a disc again with its functions in other orders and its sources with other defines,
  and `demo3d.py --layouts` runs an A/B on them (#880).
- libmic3d draws a model by levels of detail, chosen by the dots it is across on the screen, with a margin against
  flicker: `render_levels_xform`, `render_levels_pick`, `mesh_levels_t` (#705).
- libmic3d leaves out meshes behind an occluder (`render_occluder_add`) and outside a portal (`render_portal_enter`,
  `render_portal_leave`) before it transforms them (#702).
- libmic3d: the slave's share of a split mesh can be set by the build, `CONFIG_MIC3D_SPLIT_POINTS_SHARE` and
  `CONFIG_MIC3D_SPLIT_FACES_SHARE`; half, the default, is the fastest measured (#883).
- **libgame2d: `loadFontCache`** (#1009), a font too large for VDP1 VRAM, a Japanese one, drawn with `drawTextFont` as
  any other: the program says how many different characters a frame's text uses, and VDP1 VRAM holds that many. The
  sample `samples/japanese` is on libgame2d now.
- **liblayer2d: `text_plane.h`** (#1008), the same on a scroll screen: text on an NBG whose VDP2 VRAM has room for the
  glyphs a page shows, not for the whole font. A glyph on the screen never gives up its place, and a page with more
  characters than there is room for isn't written and says so.
- liblayer2d: `text_cache_draw_cut()`, cut to a box; `texture_cache_use()`; `plane_map_update()`, which shows what the
  program changed of a plane's map; a plane's `tiles` may be NULL, a tile set the program writes (#1008, #1009).
- The benchmark (#698): `tests/bench`, one disc with five fixed scenes (many small meshes, the VDP1's fill, the 3D
  tech demo's valley, more textures than VRAM holds, files from the disc), and `tests/bench.py`, which compares two
  builds A B B A over several placements of their functions: median, spread, the sign of every order and the pictures.
  `tests/bench/baseline.md` is its baseline, and `bench_still` has a frame of each scene for `janus check`.
- `tests/mult_timing`, a console disc that times `mac.l` and `dmuls.l` with 0 to 3 other instructions after them
  (#954).
- **`janus update`, `rollback`, `versions`, `use`, `pin` and `migrate`** (#43). `janus update --check` says whether
  there is a newer release and what it changes; `janus update` downloads its package, checks its SHA-256 and leaves it
  beside the one you have, which `janus rollback` goes back to. `--from <package>` does it with no network. The SDK,
  the toolchains, the emulator, the tools and the skill move together. A project stays on the version
  `janus-version.txt` names (`janus pin`), and `janus migrate` moves it: it writes the names that only changed name
  and lists the rest with the lines that use it. A release from before this one has no `janus update`: unpack this one
  by hand, once.
- **gamemath: a 4-vector and a 4x4 matrix** (`gamemath/fix16/fix16_vec4.h`, `fix16_mat44.h`, #96): `fix16_vec4_add()`,
  `_sub()`, `_scaled()`, `_dot()`, `_length()`, `_normalized()`; `fix16_mat44_identity()`, `_mat43_from()`,
  `_transpose()`, `_mul()`, `_vec4_mul()`, `_pos3_mul()`.
- satasset makes a model's levels of detail from the model: `--level-faces 100,66,28` (`LEVEL_FACES 100 66 28` in
  `saturn_add_asset` and `saturn_asset_file`) gives a mesh of that many faces at most for each count, on the model's
  own points, characters and light, and the `mesh_levels_t` that `render_levels_xform` takes, each level from the size
  at which it is `--level-error` dots (`LEVEL_ERROR`, 1) off the model; a count the model can't get to fails the build
  and says the fewest (#1015)
- `saturn_add_disc(... FUNCTION_ORDER <file>)` and `saturn_add_program`'s: the program's functions in an order made
  from the program itself, that misses the SH-2's cache less (#703). `tests/function_order.py` makes the file: it
  traces what frames of the disc read on the native emulator, and the new `satsym order` finds the order on a
  simulated cache. `bench.py` and `demo3d.py --layouts` take `--function-order` to measure one.
- gamemath: `fix16_vec3_mat33_mul`, a row vector by a matrix, one row of `fix16_mat33_mul` to the bit (#698).
- Point lights in libmic3d, with a place and a reach: `light_mesh_init`, `light_mesh_update`, `light_mesh_xform` and
  `light_mesh_base_lights_set` add up to 8 to a mesh's Gouraud tables, over its baked light or the directional
  lights', and work out again only the ones that moved or changed (#958).
- `"from": "program"` in an `expected.json`: `janus check` and `framecheck.py` count its `frames` from the frame the
  program starts in, so a check of a picture that moves holds when the boot's length changes (#1017).
- Janus: the level of the CD's sound, whole and by up to 10 bands, measured by the SCSP's DSP: `scsp_cd_level_start()`
  and `scsp_cd_level_get()` (`scsp/cd_level.h`). No sound RAM and no 68000 time. A band can be of
  the left or the right side alone (`side`) (#1005).
- `tests/examples.py` takes the libyaul-examples checkout as `--examples DIR`, and refuses a folder that isn't one
  (#88).
- libmic3d: texture sets (`mic3d/texture_set.h`), for scenes with more textures than VDP1 VRAM holds: textures live in
  work RAM or the RAM cartridge and are loaded while they are drawn, the ones that cover most of the screen first and
  up to a cap of bytes a frame; what doesn't fit is drawn with a 32-byte version of itself, so no frame waits, stops
  or shows another texture's dots (#700).
- liblayer2d: `texture_cache_above`, a texture cache's textures by their place in VRAM (#700).
- Janus: `cpu_jobs_wait_begin` and `cpu_jobs_wait_end`, for a program that waits for its slave in a loop of its own:
  that time counts in the job system's costs (#1003).
- libmic3d: the split's costs count the master's wait for a mesh's points, which read 0 (#1003).
- demo3d.py refuses a disc older than the libraries it links, and says which target builds it (#880).
- **SaturnRingLib's 39 samples link and run on our libraries** (#933, #935, #936), each unchanged and with its own
  makefile: the eight with sound and the movie too. `saturnringlib_sgl` makes the three files its sound start looks
  for on the disc.
- libsgl: the level of the CD's sound, SND_StartVlAnl, SND_StopVlAnl, SND_GetAnlTlVl and SND_GetAnlHzVl, and
  SND_MoveData and SND_ChgEfct, which leave what is for Sega's driver (#935, #1005).
- `sdk/tests/console_probes`: discs whose screen answers what only a console can, for a photo, each with a control
  that fails on the native: `dma_vdp2` (#808), `dma_vblank` (#814), `list_clear` (#844), `srca_align` (#965),
  `hires_clear` (#589), `zone_cost` (#712), `blocking_read` and `boot_size_113` to `_911` (#915), `blocking_read_ask`
  (#963).
- `demo3d.py --layouts` takes `--against`, another disc of the folder on the same orders; `demo3d_area` and
  `demo3d_lists_area` purge the slave's cache by area (#882).
- Test discs for a console's photo: `vblank_late_console` (#1011), `perf_meter_times_console_walks` (#605), and
  `smpc_race`'s counts on its screen (#556).
- `sdk/tests/placement.py` links a disc again when `saturn_assets` converts its files (#700).
- `scsp_sound_sample_take()` and `scsp_sound_sample_write()`: a sample goes into sound RAM by pieces, in any order,
  when it isn't whole in work RAM; `scsp_sound_sample_load()` is the two together (#1020).
- libmic3d: with the work split, the slave SH-2 cuts the faces that cross the near plane and works out the pieces of
  the ones near the eye itself, which it left to the master before; a mesh drawn in pieces is worked out 1.48 times as
  fast as by the master alone, where it was slower before (#1014).
- libmic3d: `mic3d/subdivide_auto.h` draws textured faces near the eye in as many pieces as they need, by how far the
  texture would slide, with nothing prepared by the program (`render_subdivide_auto_set`); the copies of the textures
  cut in columns are made by libmic3d in the VDP1 VRAM the program gives it, and their room is used again (#959).
- liblayer2d: `texture_cache_peek`, a texture cache's entry without marking it used (#959).
- libmic3d: a face that crosses the sides of a portal's rectangle is drawn inside it alone, by the VDP1's user
  clipping, and one wholly outside it isn't drawn; `RENDER_CULL_PORTAL_FACES` turns it off (#1016).
- libmic3d: a command inserted in a portal (`render_cmdt_insert`) is drawn inside its rectangle, as the faces are
  (#1021).
- libmic3d: its render state is laid out in the order it is read, and a frame draws up to 1 % faster on the native
  (#1018).
- libcodec: another file can be read while a video (`codec/video_play.h`) or a FILM movie (`codec/film.h`, libsgl's
  CPK) plays, and the sound doesn't stop on a drive with the console's seek times. The drive goes to the other file
  for as long as what is ahead allows and comes back in the middle of a long read, and the pictures are decoded
  meanwhile, a movie's into the program's buffer. Beside a video 4 sectors take some 0.5 s and 256 KB 2.5 s, beside a
  movie 0.55 and 2.2 s, and more from a file far away: both headers have the table (#1022, #1024).
- `cd_block_ahead_read()` and `cd_block_ahead_end()` (`cd-block.h`): a file read in pieces, in order, in one trip of
  the drive (#1023). The sectors after a piece wait in the CD block for the next one, and any other use of the drive
  or of that partition lets them go first.
- **libjanus: `vdp_dma_table_set()`** (`scu/bus/b/vdp/vdp.h`, #1025): the frame's transfer list in memory of the
  program's, for one with no heap to spare.
- **libcodec: `CODEC_STREAM_BUFFERS()`** (`codec/stream.h`, #1026): the work RAM of each streamed sound by what it
  plays. For stereo music and a mono voice, `CODEC_STREAM_BUFFERS(0, 2, 8, 50)` and
  `CODEC_STREAM_BUFFERS(1, 1, 4, 50)`, take 23 KB less than the two at their default size.
- **libjanus: `save_end()`** (`bup/save.h`, #1027): the 24 KB of `save_init()` are the program's again until it next
  saves, in the same memory or in another.
- **libjanus: `dbgio_font_default_get()`** (`dbgio.h`, #1028): Janus's 8x8 font for a program that draws its own text,
  without starting dbgio, with `DBGIO_FONT_DEFAULT_GLYPHS`, `_SIZE` and `_GLYPH_BYTES`. A byte a row, bit 0 the left dot.
- **libcodec: `codec_stream_change()`** and `codec_stream_sound_change()` (`codec/stream.h`, #1029): the streamed music
  goes on into another file with no silence between them, the new one heard some 0.6 s after the call with 8 blocks.
- **libcodec: a streamed sound starts anywhere, says where it is and pauses** (`codec/stream.h`, #1046): the field `start` of
  `codec_stream_play_t`, `codec_stream_position_get()`, `codec_stream_next_get()`, `codec_stream_pause()` with the state
  `CODEC_STREAM_PAUSED`, and `codec_stream_sound_*()` of each. A tune takes the music's place and the music goes on from
  where it was, or into the same music at another tempo.
- libmic3d draws a mesh lit flat by one light's level (`LIGHT_FLAT_RULE_ONE_LEVEL`) with a fifth fewer cycles in its
  faces, the same pictures (#1030).
- **sdk/cmake: `INTEGER_PRINTF`** in `saturn_add_disc()` and `saturn_add_program()` (#1031): `printf` and `scanf` with no
  floating point, 7 to 9 KB of high work RAM less. `%f`, `%e` and `%g` print `*float*`.
- A program without `CRASH_SYMBOLS` no longer has the code that reads them (#1033): 3.3 KB of high work RAM less.
- `mic3d/model_draw.h`: a lit face with a texture gets one of 32 grey Gouraud tables of the program's (`light_tables`); a
  depth cue whose range's last key takes the last level (`last_key_top`); a point nearer than `least_z` taken at that z;
  `model_faces_draw`, a model's faces from points placed before; a list can give the faces in parts and take their
  commands in a row (`next`, `row`). `model_points_place` returns whether a point is far out (#508, #626, #386, #1044).
- `draw_list_work.h`: a record drawn before the frame's close, in parts, by the two SH-2s at once
  (`draw_list_work_record_ready`, `_part_next`, `_part_row`), and a work in parts in the call (`_parts_run`) (#1043, #1044).
- libsgl: lit faces with a texture (#508); slSetDepthLimit with depth below step (#626); slNearClipFlag, and the points more
  than 512 dots from the center where SGL puts them (#386); a model is drawn with the points it had at the call (#1043);
  the slave SH-2 draws the models with slSynch: SaturnRingLib's teapots run at one list a field, from one every three
  (#1044).
- libjanus: `vdp2_access_place_data` places the VDP2's reads by the bank each screen's data is in, two banks for a
  bit map, with `vdp2_access_halves_place`, `_fill` and `_read`; libsgl's slScrAutoDisp puts each read where the map,
  page and bit map calls left the data (#1040).
- libjanus: `VDP_FRAME_ROTATION_SHOWN`, the rotation parameter tables copied to VRAM only while RBG0 or RBG1 is on;
  libsgl uses it, as SGL does (#1041).
- gamemath: `fix16_screen_plane.h` gives a plane's depth over the screen, the scales of a coefficient table made for the
  view and the place in a table of reciprocals; libjanus: `vdp2_fields_coeff_scale` and `_scale_word`. libsgl's
  slScrMatSet writes the coefficients slKtableRA/RB asked for, or reads slMakeKtable's with K_FIX: planes in perspective
  show (#947).
- Janus: a DSP program of the program's own, an echo or any other effect (`scsp/dsp.h`): `scsp_dsp_program_load()` loads it
  with its bounds checked, `scsp_sound_dsp_ring_take()` gives its ring buffer sound RAM, and `scsp_sound_dsp_send_set()` and
  `scsp_sound_dsp_return_set()` say how much of each slot goes in and how loud it comes out. The sound driver has a command
  more, SEND, and a slot's send stays whatever plays on it (#1019).
- libsgl: `SND_MoveData` and `SND_ChgEfct` run a DSP effect of the program's own, by its area map (#1019).
- libgamemath's `lcg.h`: `lcg_unit_round` and `lcg_unit_next`, a value from 0 to 1.0; libsgl has `slRandom` (#774).
- Janus's SMPC (#948): the command queue in the program's memory and all of it in one V-blank
  (`smpc_smc_queue_config_set`), an INTBACK asked for each V-blank (`smpc_peripheral_intback_t`'s `due`), the status as
  soon as it comes (`status_ready`) or in every INTBACK (`smpc_peripheral_intback_status_every_set`), and guns on ports
  the program drives (`smpc_peripheral_guns_auto_set`).
- libsgl: `Smpc_Peripheral` and `Smpc_Status` change when SGL's do, with its pushes, mouse sums, wheel, keyboard and guns;
  slRequestCommand takes 31 commands; SMPC_GETSTS and SMPC_GETPER last (#948).
- libsgl's GFS opens as many files at once as GFS_Init says, and gives GFS_ERR_CDOPEN with the drive's door open (#948).
- **liblayer2d: two screens that read the same characters** (`plane_banks.h`, #1057). `plane_banks_screen_t` has a new
  last field, `cg_shared`: `PLANE_BANKS_CG_SHARED(n)` says that the screen reads NBGn's characters. The plan counts their
  bytes once and gives each screen its own reads in every bank they go through, so NBG0 and NBG1 can share 256 KB of
  tiles of 256 colours. 0, what a cleared struct has, is a screen with its own characters: no existing plan changes.
- **liblayer2d: two planes over one tile set** (`scroll_plane.h`, #1067). `plane_t` has a new last field, `cg_shared`:
  `PLANE_BANKS_CG_SHARED(n)` says that the plane's tiles are the ones of NBGn's plane, written and counted once. A tile
  set may be larger than a bank (128 KB). 0 is a plane with tiles of its own: no existing plan changes. `plane_banks`
  no longer plans a bit map in the last bank of characters or names that span banks, where both would need the bank's
  start.
- **libjanus: a SAROO's 8 MB of RAM beside the cartridge's 4** (`saroo.h`, #1062): `saroo_ram_init()`,
  `saroo_ram_area_get()` and `saroo_ram_size_get()` (`SAROO_RAM_ADDR`, `SAROO_RAM_SIZE`). Nothing is written without the
  SAROO's ID, and what `dram_cart_init()` finds is as before. `dram_cart_heap_saroo_add()` (`mm/dram_cart_heap.h`) puts
  them in the cartridge's heap, 12 MB in one piece with the 4 MB cartridge, for the program that asks. Not run on a
  console yet: `tests/saroo_ram` is the disc that asks it.
- **libjanus: `overlay_unload()`** (`mm/overlay.h`, #1059). It takes the overlay out of the region, so the next
  `overlay_load()` or `overlay_load_start()` reads its file again: a level started over has its overlay's data as the
  disc has it. A load of the overlay that is in still reads nothing. A load in the background is dropped, and
  `overlay_load_poll()` gives the new `OVERLAY_ERROR_UNLOADED` until the next one.
- **`saturn_add_overlay()` takes C++ sources** (#1058). The resident code and each overlay have their own copy of every
  inline function, template, inline variable and virtual table they use, and the build stops if anything is left that ld
  could share. A static object with a constructor or a destructor stops the build, as does a function's static variable
  whose type has a destructor; `mm/overlay.h` has what else an overlay in C++ can't have.
- **libjanus: `scsp_sound_play_together(parts, count)`** (`scsp.h`, with `scsp_sound_part_t` and `SCSP_SOUND_TOGETHER_MAX`) starts up to 14
  slots at the same sample: the parts of one sound, a slot each, that a `scsp_sound_play()` each starts some samples apart
  (#1064). It queues all of them or none, and a long sample may be one of them. The sound driver takes three commands
  more (`HOLD`, `HOLD_STREAM`, `START`), so sound RAM has a little less free: a sample's address is the program's to read
  from `scsp_sound_sample_t`, as before.
- **libjanus: `vdp2_scrn_external_set()`** (`vdp2/scrn_shared.h`, #1061), with `vdp2_scrn_external_area_t`: the VDP2 takes
  the external screen (EXBG), a cartridge's or the Video CD card's 24 bits of colour, in NBG1's place. Not measured on
  a console yet; `sdk/tests/external_screen` is the disc for it.
- **liblayer2d: the screens every game needs** (`notice.h`, #1095). `notice_cartridge_need()`, `notice_save_ask()`,
  `notice_ask()` and `notice_stop()` tell the player that the RAM cartridge isn't there, the disc can't be read, the backup
  memory is full, unformatted or failing, or the game stopped by an error. The texts, the letters and the background are
  Janus's, or the game's with `notice_text_set()` and `notice_style_set()`. The programs of `janus new` and `janus new --2d`
  call it for their saved game; the first links liblayer2d now, and takes 55 KB more: 18 of code and data and 37 of zeroed
  memory, 24 of them the work area `save.h` needs. `samples/notices` shows them all. Not run on a console
  yet.

### Changed

- **gamemath: the vector lengths past 32.0 are the exact root's floor, and faster** (`fix16_vec2_length`,
  `fix16_vec3_length`, `fix16_vec4_length`, #1270): they were up to about 3,000 steps of 1/65536 short near 32767.0. Under
  32.0 they give the same bits. What a program may see: `.length()` of the C++ vectors, and a sound's place
  (`scsp_place_*`) when a source is 32.0 or more away on an axis.
- **`BONES_FACE_NEARER()` counts when a model is drawn into a scene**, as it does alone (`mic3d/bones.h`, #1266): grounds and
  faces that cross the near side too. A program whose flagged faces were in a scene gets another picture; one that moved
  its other faces further to make up for it takes that out.
- **An overlay of another build is `OVERLAY_ERROR_BUILD` whatever else differs** (#1267): the build id is looked at before
  the header's other fields, so a file wrong in both no longer gives `OVERLAY_ERROR_HEADER`.
- **The sound driver is 160 bytes larger** (#1265), and `codec_stream_file_t` has two more fields, `bits` and `level`.
- **`playSound` and `playSoundEx` with every slot taken** (#1243) no longer stop the program with an assert: they take
  the slot of the quietest sound that isn't looped (the oldest, among equals), or play nothing.
- **A file's sector buffer comes from the heap** (#1220): naming `fopen()` no longer brings 16 KB of buffers into a program
  (`.bss` 16,272 bytes smaller). Each file open holds 2 KB of heap from `open()` to `close()`; with no room `open()` fails
  with `ENOMEM`. A program that takes its whole heap must leave that much for its files, or open them first.
- **The sound driver is about 2.2 KB larger** (#1221), and `scsp_sound_feed_t` has one more field, so a program built
  against the old header must be rebuilt.
- **The slices an update of the QOA pool decodes may change between two updates** (`codec/qoa_pool.h`, #1225): written in
  `config.slices`; 2 or more, and with a job never more than the job's memory was sized for. It only was not said.
- **By interrupt the PC link takes no rate above 69,985 bit/s** (74,574 at 352 dots, #1215): `pc_link_open()` gives
  `PC_LINK_ERROR_RATE`. Above it the V-blank-in's handler lost characters, more or fewer by where the code fell. Polling and
  DMA take every rate.
- **`codec_qoa_pool_replace()` waits for the decoding's job while the release runs** (#1212): 1.4 to 2.3 ms less in a pool
  with beginnings. Its header says why the new sound can still be a frame later than with room elsewhere.
- **`math3d_view_distance_calc()` takes every bit of the angle** (#1210), and `render_perspective_set()` with it: within
  0.01 % of the exact distance, where it moved in steps of up to 32 dots. An angle whose half is on an entry of the sine
  table, as 90 degrees, gives what it gave; 60 degrees on 352 dots gives 304.83 in place of 306.29.
- **The crash screen waits for a DMA in progress before it takes the machine** (#1204), and an INTBACK left between its
  batches no longer can hold it.
- **`draw_list_init()`'s command tables are always in high work RAM** (#1202), which the SCU's DMA reaches, whatever rule
  `malloc` has.
- **libsgl: a frame's list goes to the VDP1 as SGL's does** (#550): every `slSynch` leaves its list waiting, the ones that
  return at once too, and it goes at the V-blank-out that finds `SynchCount` at 0 or less. `SynchCount` steps at the
  V-blank-out, so a `slSynch` made inside the V blank may return one V-blank-in earlier than before. Janus's `vdp_frame`
  has both as options, `count_at` and `list_each_wait`, off by default.
- **libsgl: after `slNearClipFlag(0)`, a face with `UseNearClip` and a corner outside the VDP1's vertex range isn't drawn**
  (#1056), as with SGL. libmic3d has it as `model_view_t`'s `near_clip_within`.
- **A DMA the SCU doesn't take asserts at the call** (#1154, `<scu/dma_rules.h>`): a source in low work RAM, both ends on
  one bus, a write to the A-bus, a size past the level's or an indirect table off 32 bytes, in `scu_dma_config_set()`,
  `scu_dma_transfer()`, `vdp_dma_enqueue()`, `vdp_dma_xfer_enqueue()`, `vdp1_sync_cmdt_put()` and
  `vdp1_sync_cmdt_unread_put()`. It stopped the program for good at the next V-blank-in, or did nothing right.
- **libmic3d: a face is drawn in the sort's order whatever its attribute's `link_type` says** (#1174). A mesh made in code
  with it left at 0 broke the list's order.
- **`mic3d/bones.h`: a mesh's textures are aligned to 4 bytes** (#1188), as they are read: `bones_texture_t` says it to the
  compiler, and a scene asserts it. One aligned to 2 stopped with an address error.
- **libmeter with `PERF_METER_OUTPUT_PROGRAM` doesn't link dbgio** (#1178), 30,960 bytes of high work RAM in the program
  that showed it, when the config given to `perf_meter_init` is a `const` or a local the compiler can read. `perf_meter_init`
  is now an inline function that chooses at build time; a call builds as before. Its VDP1 time is libjanus's, and reads some
  120 to 190 cycles lower than before, on the emulator, nearer to the emulator's own.
- `draw_list_init` returns `bool`: false when the heap has no room, leaving a list of no tables that refuses every add and
  window and writes nothing, with asserts and without them. It no longer stops the program there (`initGame()` still does)
  (#1152).
- The template's skill and its `STRUCTURE.md` say the order of a port's memory: the whole game works with the 4 MB RAM
  cartridge first, and then it is optimised to do without it. A finished port asks for the cartridge only if it really
  doesn't fit or runs better with it, with the measurement.
- **A disc kit lists each of its files with its size and CRC-32** (version 2, #1103), and the disc maker,
  `pack_disc_maker.py` and `satdisc_kit_image()` refuse one with a file missing or cut, naming it. A kit built before has no
  list and is refused: build it again.
- **`cd_read_start()` refuses a buffer in the VDP1's frame buffer** with `CD_READ_ERROR_ARGUMENT` (#1120): the VDP1 swaps it
  while a read goes on.
- **A disc's audio tracks are files beside its cue**, `<name>-01.bin` on, and no longer `<name>.audio/01.bin` (#1116):
  Mednafen refuses a cue with a folder in a path, with its settings as they come. Copy them with the cue and the image. A
  build takes the old folder away.
- `satdisc cue` takes the image and the tracks' names, `satdisc cue <image.iso> [<track.bin>...]`, and not a folder.
  `satdisc_cue_file()` takes no folder's name, and `satdisc_track_name()` gives a track's (#1116).
- **libjanus: `read()`, `write()` and `close()` are weak names** (#47), so that libnet's know a socket too. A program that
  doesn't use libnet builds to the same bytes.
- **libcodec: a stream that begins at an odd sample goes by the SCU's DMA too** (#1078). The CPU copied it whole.
- **Janus no longer keeps a heap of its own** (#1025): 40,960 bytes of work RAM are the program's, and a program is
  smaller by 37 KB with nothing changed in it. The frame's transfer list starts in 192 bytes of its own, and
  `vdp_dma_capacity_set()` takes its room from the program's heap (`malloc`); it returned false when Janus's was full,
  and does when the program's is. `mm_stats`'s `MM_STATS_TYPE_JANUS` has no blocks any more.
- **libsgl: `slInitSystem` starts the rotation parameter tables by the display's size** (#677). On a TV mode other than
  `TV_320x224`, `TV_320x240`, `TV_320x256` and `TV_704x480` it wrote 320x224's screen start (Xst and Yst, B0H and C8H);
  now 256 - width / 4 and 256 - height / 4, the rule those four keep. Those modes aren't measured: our choice.
- **libmic3d: `workarea_mic3d_t` no longer has `z_values`** (#955), which libmic3d never used. A program made for 0.1
  takes out its `static workarea_mic3d_z_values_t` and the `.z_values` line of its `workarea_mic3d_t`. With the field
  `workarea_mic3d_t.z_values` go `struct workarea_mic3d_z_values` and its `workarea_mic3d_z_values_t`,
  `POOL_MIC3D_Z_VALUES_COUNT`, `WORKAREA_MIC3D_Z_VALUES_BYTE_SIZE`, `WORKAREA_MIC3D_Z_VALUES_ALIGNMENT` and
  `STRUCT_MIC3D_Z_VALUES_BYTE_SIZE`.
- **libmic3d: `model_points_place()` returns a `bool`** (`mic3d/model_draw.h`, #386): true when a point may be far out. A
  call that ignores it builds as before; a pointer to the function needs the new type.
- **liblayer2d: `draw_list_work_record_t.taken` and `draw_list_work_record_t.commands` are `uint16_t`** (#1044): VDP1
  VRAM holds 16384 commands. With its parts' fields the record takes 14 bytes where it took 8.
- **The disc's `COMPRESSED` files are LZ4, no longer LZSA2** (#34), because the console's own drive loads a program
  file fastest with it (110,644 bytes in 340 ms, against 378 as LZSA2 and 524 as the file is). A project's next build
  packs its files again; a file packed by 0.1 and kept is refused by `fs_load()` and `fs_unpack()`
  (`FS_LOAD_OTHER_FORMAT`). LZ4's files are larger (13% on a program). `bcl_lz4_decompress_service()` (`bcl/bcl.h`) is
  `bcl_lz4_decompress()` with a call every few kilobytes, with which `fs_load()` keeps a streamed sound going as before.
- **libjanus: `memcpy`, `memmove`, `memcmp` and `memchr` written for the SH-2** (#926), in place of picolibc's in every
  program. On the native a 1 KB aligned copy takes 1,080 cycles where it took 1,595, `memmove` 1,087 where it took
  10,351, `memcmp` 1,824 for 13,321 and `memchr` 1,820 for 11,273. Some copies of under 64 bytes, unaligned, take up to
  42 cycles more. With both addresses and the size even, `memcpy` stores no byte, so a palette can go to the color RAM
  with it whatever its length. The approach follows [sh4zam](https://github.com/gyrovorbis/sh4zam)'s (Falco Girgis).
- **`saturn_add_program()` and `saturn_add_disc()`: a program's own headers come before the libraries'** (#669). A
  library's folder (`mic3d`, `layer2d`, `tga`...) is given with `-idirafter`, so a program's `types.h`, `config.h` or
  `text.h` is the one its `#include` finds. A program that counted on finding the library's in place of its own writes
  `<mic3d/types.h>`. A program on `sgl` alone no longer sees the headers of the two libraries linked behind it.
- **libgame2d: `setTileMapMosaic()` over 1 is the size of every map that has a mosaic** (#859). A second size stopped
  the program while another map had one, so two maps couldn't shrink theirs together. 1 takes it off its map alone.
- **libgame2d: `drawRotationMap()` and `drawRotationFloor()` take any point** (#862). One past 8191 dots stopped the
  program; it is now taken inside the map, which repeats.
- **liblayer2d: a scroll plane jumps by whole maps without writing it again** (#861). `plane_scroll_set()` writes only
  the tiles that differ from those the page holds.
- **libjanus: `bup_init()` and `save_init()` leave the SCI as the program had it** (#967). The BIOS's library took it, and
  no `printf`, log or crash text came out afterwards.
- **libjanus: `read()` on a disc file takes a call's sectors with one Play** (#911). It sent one Play a sector.
  Now the bytes in the file's buffered sector are copied with no command and the rest come from
  `cd_block_bytes_read()`; the position, `lseek()` and the buffered sector are as before. picolibc's `fread`, as the
  toolchain builds it now, calls `read()` 512 bytes at a time, so one big `fread` still sends a Play a sector until
  picolibc is built with fast-bufio (#917); a `read()` on `fileno(f)` gets the whole length today.
- **libjanus: `cd_block_sectors_read()` asks again for a sector the CD block answers WAIT to, and gives up after
  900 fields** with `CD_BLOCK_ERROR_TIMEOUT` (#911, #821). Before, a WAIT ended the read with an error and a drive
  that never had the sector hung it. It also takes a destination at an odd address.
- **The `sh2eb-elf` toolchain: picolibc built with fast-bufio** (#917). Its `fread` and `fwrite` of a buffered file
  copy whole runs from and to the 512-byte buffer and hand a request of 512 bytes or more to `read()` and `write()`
  whole; before, every byte went through `getc` or the stream's `put` (about 186 CPU cycles a byte on the native),
  and `fread` refilled the buffer with a `read()` of 512 bytes. A 2.8 MB `fread` from the disc is one Play
  (`read()`, #911). Only `fread` and `fwrite` change. Programs pick it up when they are built with the new
  toolchain; the configurations are in `sdk/toolchain/janus-build-scripts/configs/sh2eb-elf`.
- **gamemath: `fix16_round_int32_to()` is right at both ends of fix16** (#953). From 32767.5 up and from -32767.5 down
  the sum overflowed and it gave the other sign; now 32768 and -32768.
- **CMake: a project under a folder with a Windows short name builds** (#20). `C:/Users/RUNNER~1` was written long in
  some of the build's paths, and Ninja found no rule for the sound driver's binary.
- **satasset: `song`'s `--driver` is optional** (#27). Without it the song's size isn't checked against the sound RAM
  the driver leaves.
- **libmic3d: less than half the master SH-2's time** (#928, native emulator). demo3d's master takes 174,162 cycles a
  drawn frame in libmic3d where it took 381,682, and hires draws 30 frames a second where it drew 20, on the console
  too. What a point is past (the near and far planes, the screen's sides, the VDP1's coordinates) is worked out once,
  with the point, and a face wholly inside the screen takes one test. The frames are the same.
- **libmic3d: `light_entry_color()`** (#928, `mic3d/shade_rules.h`). A colour moved by a Gouraud entry's three
  channels.
- **libmic3d: `workarea_mic3d_t`'s `z_values` may be NULL** (#928): nothing uses it (#955). The work area's general part
  (`workarea_mic3d_work_t`) is 16 bytes, it was 80: `workarea_mic3d_work_t.pool` is 15, it was 79.
- **gamemath: `FIX16_SCREEN_PLANE_SPLIT` is gone** (#927). It was the step of the screen plane's old division, of no use
  outside it.
- **liblayer2d and libgame2d: what a frame costs the master SH-2** (#929). `draw_list_sprite_add` and
  `draw_list_shape_add` check and write their table once (445 to 162 cycles for a sprite), the sort goes by the depths'
  digits, a character of a font's first run is found with one look, and `drawText`, `drawRectangle`, `drawCircle`,
  `drawSprite` and `drawTileMap` take a quarter to seven tenths of what they took. `clearBackgroundGradient` and a
  rotation floor work out their lines when they change, not each frame. The frames are the same.
- **liblayer2d: a tile that scrolls into a plane takes about 93 cycles, it took 159** (#944). A column of 64 tiles
  that comes in takes `drawTileMap` 6,741 cycles, it took 10,965. The names in VRAM are the same.
- **liblayer2d: `sprite_turn_fine_dots()`** (#929). A turned sprite's corners in whole dots, in 32 bits, for the turns
  that fit them.
- **libjanus: gamemath in fewer cycles, the same bits** (#927). `fix16_sqrt` 279 cycles to 99, `fix16_vec3_normalize`
  482 to 240, `fix16_mat33_rotation_create` 764 to 249, `fix16_mat43_mul` 366 to 296, `fix16_vec3_cross` 145 to 125,
  `uint64_sqrt` 904 to 160, `fix16_mat43_inplace_lookat_sincos` 2,566 to 1,082, `fix16_screen_plane_ramp_calc` 2,379 to
  551, `fix16_str` 750 to 190 and `uint32_loop_log2` 445 to 32 (native emulator). The result of `fix16_mat33_mul` and
  of `fix16_mat43_mul` may now be either operand; the vector of the three matrix by vector products may be the result.
- **libjanus: `gamemath.h` includes `fix16_quat.h` and `fix16_screen_plane.h`** (#927), and the second compiles as C++.
- **libjanus: `cpu_cache_area_purge`, the SMPC interrupt, the job system's bookkeeping, `vdp1_env_preamble_populate` and
  `cpu_perf_count_get` cost less** (#931). The purge of 1,024 bytes takes 193 cycles where it took 1,756.
- **libjanus: `malloc()` and `free()` take under half the cycles** (#930): 1,128 to 502 for 64 bytes and its free. The
  same blocks at the same addresses. A program grows by 1,088 bytes.
- **libbcl: LZSA2 unpacks in 54% of the cycles, PRS in 80%, LZ77 in 82%, LZ4 in 83% and Huffman in 51%** (#942), into
  high work RAM. The same output.
- **libbcl: `bcl_lz4_decompress` is a decoder of ours** (#950): the same output and the same blocks refused as LZ4's,
  in less than half the cycles into high work RAM and VRAM (the compression test's corpus, native emulator), and a
  program that loads with `fs_load()` is 416 bytes smaller (`sdk/tests/fs_load`).
- **libcodec: the QOA decoder takes 2% fewer cycles** (#942). The same samples.
- **libjanus: opening a file whose folder was read before takes 0.4 ms, not 36 to 62** (#942). A program that clears
  HIRQ's DCHG itself after a disc change calls `cd_block_init()` before it looks for a file.
- **libjanus: dbgio's text takes half the cycles** (#942), and a CD sector's copy 15% fewer: 6,392 to 5,464. The same
  screen and the same bytes.
- **libjanus: a background read's sectors are copied by the SH-2's DMAC** (`cd-block/read.h`, #925), on channel 1,
  while the program runs. While a read is queued the program leaves that channel alone and doesn't call
  `cpu_dmac_disable()`; `cd_read_config_t` has a new member, `copy`, and `CD_READ_COPY_CPU` in it asks for the CPU's
  copy as before. `cd_read_stats_t` is longer: `dma`, `cpu`, `transfer`, `master` and `starved` at its end.
- **libgame2d: the variable mode's erase area ends at row 178, not 175** (#924). It took 176 rows from 58,812 dots
  divided by 320; Table 4.5 counts a row as (X3 - X1 + 1) x 8 dots, 328 at 320 dots (X3 = 40), so the blank reaches
  179 rows, and the covering polygon now starts at row 179. What a frame shows is the same. The rows come from
  `vdp1_sync_erase_rows_get()`, so libgame2d follows the display mode instead of a number for 320 x 224 on NTSC.
- **libmic3d: the erase rows and the clear polygon come from libjanus** (#924), its own copies removed. Same rows
  and the same command table.
- **libjanus: the slave is handed every job only it may run when it is posted** (`cpu/job.h`, #976). It held two jobs at
  most, and a third with `.where = CPU_JOB_SLAVE` waited for the master's next `cpu_jobs_*` call with the slave idle. A
  job the master may run too still goes to the slave only while it holds fewer than two, so one posted later for the
  slave alone can run before it.
- **libjanus: `vdp2_access_place` refuses what the VDP2 wouldn't show** (#673). It returns false, writing nothing,
  for a color count a screen's reduction doesn't allow (ST-058-R2 p. 129) and for NBG2 or NBG3 when NBG0's or
  NBG1's reduction hides it (Table 5.2, p. 130); before, it placed them. `vdp2_access_reduction_allows()` and
  `vdp2_access_hidden_nbgs()` give the rules.
- **libjanus: a put to the VDP1 no longer empties the whole cache** (`vdp1_sync_cmdt_put()` and the other puts, #938).
  The SCU only reads work RAM there, which the cache writes through. A program that writes work RAM behind the cache
  (a DMA, the other CPU) purges its own lines (`cpu_cache_area_purge()`) or reads them through `CPU_CACHE_THROUGH`:
  the put no longer does it by accident. `usb_cart_dma_read()` purges what it wrote. So do libsgl's `slDMACopy` and
  `DMA_ScuMemCopy`, for a program made for SGL that reads the copy with no purge of its own.
- **libjanus: `smpc_peripheral_t.previous_data` is a pointer, not an array** (#919), and `parent`, `peripherals`
  and `previous_data` come before `data`. A program that reads them compiles as before; one that builds the struct
  itself points `previous_data` at bytes of its own, and one that copies a whole struct gets a copy whose
  `previous_data` still points at the driver's. A program that places the driver's buffers by section still
  finds them as `.bss._oreg_buf*`, `.bss._peripherals_memb*` and `.bss._devices*`.
- **libjanus: dbgio's flush sends only the rows that changed** (`dbgio_flush()`, both VDP2 devices, #952), not the
  whole page of 64 x 32 cells. What a program writes itself into dbgio's page in VRAM stays in the rows dbgio hasn't
  written since the last flush; before, the flush put the whole page back. Text printed between the flush and the V
  blank still shows in that V blank.
- A background read's ticks run at `copy_level` whole (level 7 by default), so an H-blank-in handler, a timer's or the
  sound request's comes within its line during a read: 828 cycles late at worst on the native, where it was more than
  a line and lines were lost (#996).
- A blocking read (`cd_block_sectors_read()`, `fs_load`, `fread`) asks how many sectors are ready only when it knows
  of none (#963).
- `satvideo`'s and `saturn_video_file`'s default picture rate is 170 KB a second, from 200 (#985).
- The video player shortens the wait after a pause of the drive's, and stops the picture and not the sound while
  another read has the drive (#984).
- `satdisc` refuses a file in the disc's root whose name comes before `A.BIN`, which the BIOS would read as the
  program (#912).
- **The song image's format is 4** (`scsp/song.h`, #707): the events LOOP and ONCE. A song an older satasset wrote
  isn't played by the new driver: build it again.
- libmeter's memory page walks each heap once and not three times (#605): `perf_meter_memory_get()` takes 533 cycles
  for high work RAM where it took 1,336, on the native.
- libgame2d: `drawTextFont` returns whether the text was drawn: always, but with `loadFontCache` in `FRAME_SYNC_FIELD`
  when the frame before's characters hold the room (#1009).
- liblayer2d: `text_cache.h` draws text that stays on the screen in half the time (#1009).

### Fixed

- **`janus migrate` lists a project's files in the same order on every computer** (#1271), by their names: it was the disk's own
  order, which changes from one Linux computer to another. So is every other folder that `janus` reads.
- **A texture set draws a texture's small version until its load has been sent** (`mic3d/texture_set.h`, #1264): a frame that
  ended early in the field was drawn before the DMA queue went, with what was in the place before.
- **`smpc/peripheral.h` had two keys the other way round**: a keyboard's Q is the pad's R and its E the pad's L. Comments
  only.
- **libmic3d's Gouraud depth cue leaves alone the faces it can't shade** (#1237): a shadow face came out with colour
  calculation 5, which the VDP1 prohibits, and a colour bank's was asked to shade codes that aren't RGB. Those faces,
  and the MSB ON ones, keep their mesh's mode and Gouraud table.
- **A list that ends as the display starts no longer has its frame shown early and then erased** (#1263): in the variable mode
  the change asked for in the first 180 cycles of line 0 was still the last V blank's, so the frame came a field early with
  no erase, and the next V blank blacked out its first rows until the change after it. The call waits for line 2.
- **`disc_maker_add()` doesn't take MinGW's SDL 3 with MSVC** (#1262), which CMake finds when MSYS2
  is in the `PATH`: the maker didn't compile.
- **`scsp_dsp_program_load()` clears TEMP and MEMS** (#1238), and no longer lets a program write its ring in the wrong
  format while its steps go in, which was heard as a click an echo later. libsgl's `SND_ChgEfct` gives an effect that
  reads floats a silent ring.
- **`fix16_lerp()` and `fix16_lerp8()` give a from a to a** (#1239). Each of their two products was cut to fix16 on
  its own, so a result could be one step low, and outside a and b when they were close. The sum is now cut once: from
  t = 0 to 1.0 (0 to 255) never outside a and b, a and b themselves at the ends. Some results are one step higher than
  before. One cycle more a call.
- **libsgl: `slInversMatrix`, `slLookAt` and `slScrMatConv` give SGL's words in every recorded case** (#1254), a view straight
  up or down and one after any matrix among them. `slInversMatrix` takes about 2,150 cycles in place of 1,070.
- **`sdk/host`'s division unit** no longer saturates two negatives whose quotient is exactly 2^31 (#1254), as the SH-2.
- **A textured face cut by the near plane or a guard plane no longer has its texture slanted or turned** (libmic3d, #1227,
  #1230).
- **The allocator's NULLs set `errno` to `ENOMEM`** (#1231): `malloc`, `calloc`, `realloc`, `memalign`, `lwram_malloc`,
  `dram_cart_malloc` and the rest, under a rule too, so `fopen()` with a full heap says `ENOMEM` whichever of its two
  allocations fails. A request past 1 GB gives `NULL`: `realloc` cut the block to nothing and returned it.
- **An overlay that includes a header of the project's own `add_custom_command` builds from clean** (#1232), when the header
  is among the program's sources, or a target of the project's makes it and the program has `add_dependencies()` on it.
- **The repository's programs are the same from a tree at any path** (#1228): a test's or a sample's assert names its file
  from `sdk/`, and the build id of a program with overlays no longer hashes the debug information. A game on an installed
  Janus keeps its `__FILE__`; with overlays its build id has another value than before (20 bytes of `A.BIN` and of each
  `.OVL`).
- **The crash screen is silent** (#1213): an exception's screen and an assert's stop the sound CPU and mute the SCSP, so a
  looped sound or a stream's last block no longer rings while the screen is up.
- **satasset: a COLLADA node that mirrors gives its faces with their front out** (a negative scale on one or three axes,
  #1214), as a glTF's.
- **An overlay that includes its program's assets builds from clean** (#1217): it waits for the headers of
  `saturn_add_asset`, `saturn_add_button_art`, `saturn_add_dsp_program` and `saturn_asset_file`.
- **An overlay that defines what the whole program has once no longer links** (#1218, #1219): `main`, `user_init()`,
  `user_early_init()`, `sys_start`, `malloc`'s family, `read`, `write`, `close`, the standard streams, `watch.h`'s hooks and
  C++'s global `operator new` and `delete`. It replaced the program's, or crashed it at its start, with no word. A class's own
  operators aren't affected.
- **libsgl writes the VDP1's frame buffer change as SGL does** (#1206), by SynchConst, SynchCount, the TV mode and the
  dynamic frame: a program at 30 or 20 frames a second no longer has a long list cut at every field, and
  `slDynamicFrame()` works. `vdp_frame` has it as options: `change`, `change_interlaced` and `vdp_frame_change_wait()`.
- **libmic3d: `render_list_call()` leaves the interrupt mask as it is** (#1209). It asked `vdp1_sync_busy()`, which unmasks,
  so a pending V blank ran its handlers inside the caller's masked part. liblayer2d's list looked the same way.
- **A background read that never got a sector** (#1207): in a program whose idle starts less than a take before the V blank,
  `cd_read` left the read waiting for good, and every read behind it. It now gets its sector as any other that starves.
- **libmic3d: a textured face with two or three of its corners before the near plane, or past a side, keeps its character's
  corners in their places** (#1134, #1193). With A and B past it, the character came out turned a quarter; with C or D
  alone left, the triangle had it out of place.
- **libmic3d: `gst_put()` and the lights' tables are sent from a RAM or ROM cartridge** (#1195), where nothing was sent and
  nothing said. An address it can't send from asserts and names it.
- **libcodec: a sound of two channels of `codec/qoa_pool.h` that loses one of its slots stops on the other too** (#1194).
  It went on reading room that the pool had given to another sound.
- **`saturn_add_asset()` and `saturn_asset_file()` take the options of `FORMAT bones`** (#1196): SCALE, RATE, STEP, ANIMATION
  (as many as wanted), DARKEST, LOST, SHAPE_MATERIAL and WARP. The model is made again when a file its glTF names changes, and
  an option of another format stops the configure by its name.
- **The headers say what an overflow of the DIVU stops** (#1192): nothing, unless the program raises the interrupt's level
  on each CPU. A valid scene overflows: a point on the camera's plane.
- **libmic3d: a copy that draws split sets its own DIVU overflow handler on the slave** (#1168), so a second copy, in an
  overlay, sees its own overflows.
- **libmic3d: a division that overflows saturates again** (#1198), the program's `fix16_div()` after `mic3d_init()` and
  `render_points_xform()` of a point on the camera's plane included. libmic3d sets its overflow handler only on a CPU whose
  DIVU level the program raised; one that wants its asserts raises it before `mic3d_init()`.
- **libjanus: a Stunner's shot not yet taken lasts the waits with the display off** (#1199). `vdp2_tvmd_vblank_get()` and what
  uses it dropped it.
- **`<name>_size` and `saturn_budget()` count a mesh of bones' characters and palettes, and a mesh's Gouraud tables and bank
  of 256 colours** (#1200). A disc's file of a mesh with no textures no longer stops the report.
- **`cd_read_start()` refuses a range that passes the end of the disc**, `CD_READ_ERROR_RANGE` (#1179). The read never ended.
- **`saturn_add_overlay()`: an overlay whose sources are C or C++ and assembly builds** (#1167).
- **gamemath: `DEG2ANGLE()` and `RAD2ANGLE()` of a half turn or more wrap in C** (#1159), as in C++: `DEG2ANGLE(180.0)` is
  -32768 and `DEG2ANGLE(270.0)` -16384, where C gave 32767.
- **gamemath: `M_PI` and the seven others don't warn after `<math.h>` or `<cmath>`** (#1171), and are `double` there in either
  order; with `<math.h>` first they were `float`. Without it they are `float`, as before.
- **libmic3d: `camera_lookat()` places the camera** (#1170): it left the position itself in the camera matrix's translation,
  right only for a camera on the axis it looks along, until a `camera_moveto()` with the same camera. A program that calls both
  draws the same. `fix16_mat43_lookat()` does what it did, and its text says so.
- **`cpu/wdt.h` compiles included first** (#1151): it named types no header it included had.
- **`gamemath/float.h` no longer defines `fmod` and `fmodf` of its own** in C++ (#1151): they are the C library's, so
  `<math.h>` and `<cmath>` go with gamemath in either order.
- **libmenu: `scroll_menu_action_call()` acts on the lit entry** once the view has moved (#1166): with the whole list in
  the entries it took the entry at the cursor's row in the view, not the one the cursor was on. A cursor moved before
  the first update now moves the cursor and not only the view, and `scroll_menu_init()` clears the input and update
  callbacks.

- **A list put before the last one's sync ends is drawn** (#1131): `vdp1_sync_render()` waits for the VBLANK-OUT that ends that
  sync. It dropped the list and said nothing, so a loop of put, render and sync with no wait drew one list in twenty. Where
  that VBLANK-OUT can't come (the render callback, a V-blank-in callback) it asserts.
- **`vdp1_sync()` on a list put and not rendered renders it** (#1137), in the fixed and variable intervals: its sync never ended.
  And a put made while the last one's transfer is still going, its sync over, waits for that transfer:
  `vdp1_sync_render()` could start a list half sent.
- **The disc maker's packager refuses a file the kit doesn't list** (#1132), and says which.
- **`satasset mesh --optimize none` numbers a decided model's points as the file has them** (#1133): a decision that changes no
  face no longer changes the bytes.
- **The disc maker configures where SDL 3 is installed as a package** (#1135). CMake stopped at its target, an alias.
- **`cpu_sync_mutex()` could take the lock of another address** (#1121): with an index in a loop, or a second lock in the same
  function, `tas.b` was given a register that didn't hold the lock's address. It and `cpu_sync_spinlock()` now take the
  address whole and tell the compiler that they change T and memory, and `cpu_sync_mutex_clear()` keeps the writes made
  under the lock before the release.
- **A put made before the frame buffer change calls the render callback no second time** (#1126), in the fixed and automatic
  intervals and in the variable one with a frame cap; in the automatic one that list's sync ends a field sooner.
- `vdp1_sync_put_wait()` waits for a put whose sync ended while it was still going (#1126); it returned at once, with the
  list still being read.
- **MCP on a console: the breakpoints of a session that died no longer block the next one's** (#1127): a session begins as
  gdb's does, with `qSupported` at the first stop it sees.
- **A stack in high work RAM over the program doesn't link** (#1123): `janus.x` names that CPU's stack and what to change. It
  failed much later, as a stack overflow.
- **`malloc()`'s heap and the crash screen's symbols stop under a stack in high work RAM** (#1128). The heap ran over it.
- **gdb's breakpoints don't outlive the PC link** (#1091): they are taken out at `pc_link_close()`, at gdb's detach and its
  kill, and when another gdb connects. A kill left the program dead; it goes on now.
- On Windows the host tools and the disc maker take paths with any letter: a project or a player's folder such as `セーブ` no
  longer fails with a file not found (#1094). All but `satdisc` and `janus` need Windows 10 1903 or later for it.
- On Linux and macOS a run of the disc maker that starts once its maker has been killed ends, and writes nothing (#1102).
- **A program's file no longer holds its `.bss` as zeros** (#1112), which the console read from the disc at power on: the
  cache-through partition is loaded before `.bss`. `samples/hello` goes from 126,104 bytes to 80,760 and `samples/video`
  from 630,912 to 116,480. A file with the crash screen's symbols still holds them, its table being after `.bss`.
  `___end` is now `___bss_end`.
- **`malloc()` no longer gives NULL with a free block that is large enough** (#1118). The search started at the size
  rounded up to the next class (8 KB apart from 256 KB on), so a free block of the size's own class was passed over. It is
  looked at before NULL, in every heap. The usual path takes the same cycles.
- dbgio's VDP2 devices show nothing until something is printed (#1110): the blank page is in VRAM from the start. Until
  then its cells showed whatever the program kept at VRAM-B1's start. On a screen of more than 256 lines the rows below
  the 32nd are blank too.
- libjanus: a notification sent to the slave right after `cpu_dual_comm_mode_set()` is no longer lost to the slave's
  start. The call returns some 3,200 cycles (120 us) later, and so every program starts that much later (#1089).
- The first read after `cd_block_init()`, and `overlay_load()` in a program that never called it, have a test of their own
  (#1111): #1107, below, is what mended them.
- libjanus: the slave's wait for work leaves its registers as they were at every turn, so an emulator that skips waiting
  loops skips it. Since #992 it counted its turns, and an idle slave cost some 300,000 instructions a frame. A
  notification that is lost now costs up to 20 ms, one overflow of the slave's timer, and not 0.1 (#1113).
- **A program that prints no longer hangs where there is no serial port** (#1117). `printf` waited for the SCI with no limit,
  so in Mednafen 1.29 a disc stopped for good at the first one. Now it waits once, 20 ms at the most, the text is lost, and
  the program goes on. On an SCI that sends, nothing is lost and the text is the same.
- libjanus: log lines still going out when `bup_init()` or `save_init()` is called go out whole (#1117). The BIOS's backup
  library cut them in the middle.
- libgame2d, `FRAME_SYNC_FIELD`: a background colour that changes each frame goes with its frame. It was written over the
  colour on the screen, two frames early (#1104).
- **libjanus: the CD block's settings wait for their own flag, and a WAIT is asked again** (cheviman/saturn-fullset#1107).
  On an emulator that answers WAIT to a setting sent before the one before was carried out, it came back as an error and
  the first file didn't open; no console has been seen to answer so. The same for the reads of the table of contents and of the subcode, and for a copy or a move of sectors.
- **`janus run --mcp [<project>]` names the project's folder to the emulator** (cheviman/saturn-chevoz#357). A server
  started outside that folder took no file of it.
- **`sh2eb-elf.cmake` refuses a CMake made for MSYS or Cygwin** (#1098), which Git Bash may find before the native one. It said that
  the toolchain wasn't there; now it names the CMake that is running and the one that is needed, and how the build folder is
  used again.
- **libmic3d: what `render_near_level_set()` and `render_perspective_set()` say of themselves** (`mic3d.h`, #23): the near plane is the view
  distance halved one time more than the level, and the perspective takes an angle. The code didn't change.
- **The log's serial rate at 320 dots** (#1079): it was 4.9% under 9600 bit/s, past what a receiver can be asked for. The
  divisor comes from the CPU's clock now, 0.6% off at 320 dots and 1.3% at 352, and changes with the horizontal resolution.
- `vdp2_tvmd_display_res_set()` between 320 and 352 dots with log lines still going out: the program never came back from the
  boot ROM on the emulator. The line is stopped for the change and goes on after it (#1079).
- **satasset: the normals of a glTF node that is turned go with it, and the faces of a mirrored one look out** (#141): until now the
  light on such a model was wrong.
- **satasset: a glTF or COLLADA file that names a network share or a device, or that asks for memory it has no data for, is refused**
  (#1047).
- **A disc of some 350 files or more in FILES builds on Windows** (`saturn_add_disc`, #1053): the command that copied them went
  over the length Windows gives one.
- **libjanus: a background read no longer costs a frame now and then** (`cd-block/read.h`, #982). The reads' timer
  interrupt is at level 15, as the V blank's, so a tick running as the blank came held its handler past the time VBE is
  read (#977), and the frame buffer change waited a field. A tick now lets the V-blank-in interrupt in. And no sector is begun that the DMAC
  would still be copying at the V blank: on a console that copy held the handler too, and 27 of 81 frames were late.
  `cd_read_stats_t` has `blank`, the V blanks that found one under way. Not yet confirmed on the console.
- **libcodec: a file read while a sound or a video plays came back cut on the console's own drive** (#997). The CD block
  answers some transfers WAIT, and `cd_block_sectors_read()`, `fread()` and `fs_load()` took it for an error; it's asked
  again now, for 15 s at most. A SAROO never answers it. Not yet confirmed on the console.
- **The sound driver lost the music when a second sound was streamed over it on a console** (#990). It read a slot's
  position right after it picked the slot, and the console still gave the last one's.
- **libjanus: on a SAROO, one CD command answered WAIT made the next reads fail** (#991). A SAROO leaves nine commands
  unanswered, and the answer before theirs was taken for a refusal.
- **libcodec: a sound from the disc ran out while the program read a big file from a SAROO** (#995). The sound was decoded
  only while the read waited for a sector, and a SAROO never keeps it waiting.
- **libjanus: a program's first list could hang it in the variable mode** (`vdp1_sync_interval_set()` with a negative
  interval, #983). The call returned at line 0, before the frame buffer change it asks for, and a list started in
  between was cut: its draw never ended. It now returns after the change, about two lines later.
- **libjanus: the same in the fixed mode** (`vdp1_sync_interval_set()` with a positive interval, #989): a list started
  right after the call and still drawing at that field's end was cut. The call now returns once the change it asks for
  has come, up to a field later, so a program that changes the interval while it runs gives that call up to a field.
  Call it from the program, not from an interrupt. Not yet confirmed on the console.
- **libmic3d: a cut face with a corner thousands of units away is cut right** (#964). Past a distance that depends on
  the view (about 5,100 units with a 90 degree view in 320 dots) the guard planes' reach did not fit 32 bits, and a face
  across the near plane or past the screen kept a sliver of itself or nothing. Such a face is cut in 64 bits now; the
  others give the same command list as before.
- **libmic3d: a face drawn as pieces with corners more than 32,768 units apart gets its pieces' corners right** (#980).
  The points between its corners were worked out in 32 bits, so the pieces landed anywhere. A face with a corner
  farther than 16,384 units on any axis, in view space, is worked out in 64 bits now; the others give the same command
  list as before.
- **libjanus: sprites no longer leave a trail when the pads are read each frame** (#977). In the variable mode
  (`vdp1_sync_interval_set(-1)`) the V-blank-in handler asked for the V blank's erase after the SMPC's step, 0.6 to 1.2
  lines in, and the console looks for it at about 0.75. It is asked for first now, and with `VDP1_SYNC_CHANGE_COMMIT` in
  the display, before the blank starts. A handler held so long that the erase would miss leaves the change for the next
  blank, and `vdp1_sync_change_late_get()` counts it, in either option.
- **libgame2d: a scene change that loads maps goes dark once** (#920). Each load turned the screen off and on again,
  and the old frame showed between them. Now `loadTileMap`, `loadRotationMap`, `unloadTileMaps`, `unloadRotationMap`
  and the first `setTileMapLineScroll` leave the screen off until the frame's `endFrame` shows it.
- **libjanus: `cd_block_sector_read()` no longer waits forever for a sector** (#975). With an audio CD in the drive
  `fopen()` hung there; the read now ends in `CD_BLOCK_ERROR_TIMEOUT`, as the reads of several sectors do.
- **libmic3d: a twisted face cut by the near and guard planes no longer writes past its corners** (#962). A face whose
  four corners aren't in one plane can leave more than the nine corners the arrays held, and wrote them over the stack.
- **libjanus: `fix16_mat43_inplace_invert`, and C++'s `fix16_mat43_t::invert()`, gave a wrong translation** (#941): y
  and z were worked out from the x already written.
- **libjanus: a DSP job's `collect` may post jobs and ask for them** (#949); before, its own job could be left never
  done.
- **libjanus: a CD block command could lose another flag of HIRQ that rose while it cleared its own** (#956), and a wait
  on that flag ran to its bound.
- **libjanus: `cd_block_transfer_data_dmac()` left the cache with what the buffer held before** (#938).
- **libjanus: a report of the SMPC processed late no longer misreads a Stunner's port** (#931).
- **libjanus: `scsp_init()` stops the SCSP's DSP** (#973). The BIOS leaves its effects program running there, and it
  writes 64 KB of sound RAM at `0x30000` at every sample: a program that started the sound with `scsp_init()` and put
  its own samples there played noise. `scsp_sound_init()` already stopped it.
- **libjanus: background reads under frames of one and two fields** (`cd-block/read.h`, #940). `cd_read_idle()`'s
  window ends at the V blank the program waits for, whatever the last frames' lengths: a frame of two fields after one
  of one had no window, and a read could stand still for as long as they alternated. And a read with no sector for
  60 ms (`CD_READ_STARVED_US`) takes one with no window.
- **libjanus: `cpu_cache_line_purge()` and `cpu_cache_area_purge()` take a cache-through address** (#946). Given one
  (`0x26...`) they wrote to the cache's address array and left the lines asked for in the cache; now both partitions'
  addresses purge the same lines.
- **libjanus: a background read into sound RAM writes it in 16-bit words** (`cd-block/read.h`, #943), as the SCSP asks
  of the main CPU: the bytes of a sector only partly the read's went there with `memcpy()`.
- **libmic3d: a mesh drawn split no longer waits forever when the slave holds two of the program's jobs** (#976). Its
  half stayed in the master's table while the master waited for it without calling the job system.
- `cpu_jobs` no longer hangs when a program's clear of FTCSR loses the other CPU's notification: both waits look at
  the shared counts too (#992).
- A background read taken back no longer leaves its struct in the engine until the next command (#994).
- `satasset pcm` keeps a WAV's loop when it converts it (stereo, another rate), at a rate the loop is a whole number
  of samples at (#986).
- **satasset: a .mid's song with a long silence could come out broken** (#707). A gap of 131,071 samples (3 s), and some
  longer ones, made the song's last events run into its samples. Convert such a song again.
- **libjanus: `vdp1_sync_cmdt_put()` could wait for ever** (#696) when the VBLANK-OUT that ended the list before came
  just as it was called.
- satasset's glTF reader: a node's rotation given as a quaternion was read as a matrix that is no rotation, and the
  model came out squashed (#699)
- satasset's glTF reader: an offset or a length that is negative, a fraction or too large for its buffer is refused by
  name; one that wrapped was read outside the buffer (#957)
- `time()`, `gettimeofday()`, `timespec_get()` and `clock_gettime(CLOCK_REALTIME)` in a program that doesn't read the
  pads wait for the SMPC once a second at most instead of every field: `CLOCK_MONOTONIC` carries the RTC's seconds
  between, and a new second can be seen up to two fields late. The first second still asks every field (#1012).
- The same calls give the clock `smpc_rtc_settime_call()` has just set, where they gave the old one for up to 16 ms
  (#1012).
- The packages carry the licences of the fonts the emulator embeds, which they lacked (#878).
- libsgl: a program that turns the display on and never calls slSynch had a black screen: VDP2's registers now go
  every SynchConst V-blank-ins, as SGL's (#933). In vdp_frame it is an option, `regs_each`, off by default.
- libsgl: slGouraudTblCopy copies with the SCU's DMA. With a thousand tables, inside slIntFunction's function, the
  CPU's copy ran past the V-blank and slSynch never returned (#933).
- `samples/hires`: the nearest polygons were missing, since the frame buffers changed before the VDP1 ended the list;
  the sample is in the variable interval. `hires_auto` and `hires_low_auto` keep the old one, as the control (#417).
- **liblayer2d: a plane could be missing on the console when the CPU has a bank of the same VRAM** (`plane_banks`,
  #1038). `cpu_banks` gave the CPU timings at which the other half of the VRAM (A0 and A1, B0 and B1) reads a screen,
  and the console doesn't make that read. Those timings have no access now, in `plane_banks_work_out()` and so in
  `plane_layer_set()`, and `plane_banks_check()` refuses a plan that gives them to the CPU. A set where no timing is
  free in both halves is refused with `PLANE_BANKS_LACK_CPU`.
- **libjanus: the same in `vdp2_access_place()` and in dbgio** (#1039). The placement gave the CPU all of the other half
  of a divided VRAM, so the console made none of its reads: those timings have no access now, and
  `VDP2_ACCESS_FILL_CPU` in `vdp2_access_vram_rows()` too. dbgio started after a program's planes put its reads where
  VRAM-B0 gave the CPU the timing, and its text wasn't displayed: it takes others or stops with the assert it had
  for no free timings, and `dbgio_flush` moves them if B0 takes them later. libsgl's patterns are the same.
- A file read in pieces waited 131 ms for the drive at each piece on the console's drive: `read()`, and so `fread`,
  and libsgl's `GFS_Fread` take a file read in order in one trip (#1023). 610 KB in pieces of 10 KB: 10.6 s before,
  2.2 s now, what it takes in one go.
- The tools for Windows carry their name, version and author. An antivirus had taken a build of `janus.exe`, which had
  none, for a trojan (#1036): GETTING_STARTED says what to do then.
- A frame drawn over an old one, now and then: the V-blank-in handler asked whether the VDP1's erase was
  still in time and wrote it up to 76 dots later, past the VDP1's look at it. It is written within 44 now (#1035).
- libsgl: `SND_GetAnlHzVl` gives the low notes in `high` and the high ones in `low`, as SGL's; the levels fall in silence as fast as
  SGL's, and stay as they were after `SND_StopVlAnl` (#1052).
- libcodec: a streamed stereo sound with a window of 4 sectors (`CODEC_STREAM_BUFFERS`) keeps the feed as full as with 8: it
  went on a block (93 ms) short, and a program late by 0.4 s could hear a silence (#1026).
- `cpu_dmac_memset` writes every byte of a count that isn't a multiple of 4, and nothing for 0 (#1054).
- libsgl leaves the master's FRT counting the clock / 128, as SGL does: a program that times itself by FRC reads what it
  read with SGL. Janus's start takes it as an option (`sys_start_t`'s `frt_clock_div`), and `cpu_frt_clock_div_get` reads
  it (#1055).
- `perf_meter`'s VDP1 time is there with `vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)` too, where it wasn't known (#1068).
- `cpu_dmac_transfer` copies every byte of a count that isn't a multiple of 4, and nothing for 0 (#1042).
- libsgl's slDMACopy purges the whole cache at the call and DMA_ScuMemCopy nothing, as SGL's (#981).
- libsgl: a V-blank-out that comes during slIntFunction's function runs right after it, and slInitSystem clears the
  function; Janus's `vdp_sync_frame_t` gains `after_pass` for it (#1045, #1000).
- libsgl leaves the master's on-chip vector numbers and levels as the BIOS or the program put them; a program that asks
  Janus for a DMAC interrupt on the master gives it its level itself (#536).
- **An overlay's constructors stop the link** (#1058), in C too (`__attribute__((constructor))`): `--gc-sections` dropped
  them before the check, so the program linked and they never ran.
- **`vdp1_sync_interval_set()` in double-density interlace** (#1060): called with the automatic mode set, it left the
  VDP1 changing its frame buffers every field, and a first list longer than its field hung the program.
- **`vdp1_sync_interval_set()` with a negative interval erases the first list's buffer** (#1063), which held whatever was
  drawn there before. Nothing is erased with `VDP1_SYNC_MODE_CHANGE_ONLY` set before the call. A positive one, the fixed
  mode, erases it too when it is called in the display (#1066); in the V blank it can't without a field more.
- **`vdp1_sync_interval_set()` with a list still synced** no longer leaves `vdp1_sync_wait()` waiting for ever when the mode
  before was the variable or the fixed one: the sync ends with the change the call makes.
- **`<janus.h>` compiles as C++ again** (#1065): since #947 `gamemath/fix16/fix16_screen_plane.h` took a `fix16_t`, a class
  in C++, for a number. The SDK's build compiles the headers as C++17 and C++20 now (`tests/headers_cxx`).

## 0.1.0 (20-12-2026)

The first release: an SDK for the Sega Saturn that needs none of Sega's libraries, in one package per platform
(Windows x64, Linux x64, macOS universal).

### What it holds

- **The toolchains:** GCC 14.3.0 for the SH-2 (`sh2eb-elf`, C and C++, picolibc) and for the 68000 (`m68k-elf`),
  built by CI from the recipes in `sdk/toolchain/`, with their sources beside the package (#19, #659).
- **The libraries,** each documented function with an example in its header (#44):
  - libjanus, the base (libyaul renamed): the CPUs, the buses and DMA, interrupts, the CD block, VDP1, VDP2, the
    SCSP and the SMPC;
  - liblayer2d and libgame2d: 2D, from the VDP1's draw lists and the VDP2's layers up to sprites, sounds, music,
    fonts and tile maps (#46);
  - libmic3d: 3D meshes on the VDP1, with their faces' work split between the two SH-2s (#871);
  - libbcl, libcodec, libtga: compression, file loading and packing, QOA sound and streams, TGA pictures;
  - libtask, libfiber, libmenu, libmeter: a frame's tasks, fibers, menus, and the CPU and VDP meter;
  - libsgl: SGL's names over our libraries, so a program written for SGL builds unchanged and moves to our names at
    its own pace (#484).
- **Janus,** the command that makes a project (`janus new`), builds it, runs it on the emulator (`janus run`) and
  checks its frames against a reference (`janus check`, #658). A new project carries the instructions for an AI
  agent and the emulator's MCP server, so the agent can debug the program with breakpoints (#52, #11).
- **The host tools** for assets, discs and packs (satasset, the disc builder, the symbol and frame tools).
- **chevoz,** the low-level emulator the SDK is tested on, as a window and as a headless program.
- **The samples** (21), two of them demos written only with these libraries: EMBER TIDE, a 2D game (#664), and a 3D
  flight through a valley (#666).
- **The documentation:** getting started from a clean machine to a disc on the console (#474, #740) and the
  reference generated from the headers (#662).

### Known not to work

The open issues of the release, by number, are listed in its notes.
