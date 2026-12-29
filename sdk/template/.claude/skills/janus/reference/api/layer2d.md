<!--
	Name:         layer2d.md
	Description:  liblayer2d's calls, one line each, to find the one a task needs (#52); drafted from the headers by the
	              local worker and read against them
	Version:      0.1.16
	Created:      17-12-2026
	Modified:     29-12-2026 (0.1.16: LOADING_FADE, #1187; 0.1.15: runs in the frames' region, #1183; 0.1.14: draw_list_frames_set and draw_list_show, #1182; 0.1.13: called runs of several arrays and in parts, #1181; 0.1.12: draw_list_cmdts_add and the called runs, #1180; 0.1.11: the fade by mix, #1161; 0.1.10: text_width, #1150); 27-12-2026 (0.1.9: notice.h, #1095); 26-12-2026 (0.1.8: cg_shared, #1057); 24-12-2026 (0.1.7: texture_cache_peek, #959); 24-12-2026 (0.1.6: texture_cache_above, #700); 24-12-2026 (0.1.5: loading.h, #914); 23-12-2026 (0.1.4: texture_cache_add_end, #988); 22-12-2026 (0.1.3: rotation_over_set, #857); 21-12-2026 (0.1.2: texture_cache_add's cost, #968; 0.1.1: texture_cache.h, #904); 17-12-2026
	Author:       Sebastian Toyos
-->

# liblayer2d: the calls

From `layer2d/draw_list.h`, `sprite_command.h`, `scroll_plane.h`, `page_plane.h`, `rotation_plane.h`, `plane_banks.h`, `text.h`, `text_cache.h`, `text_plane.h`, `fade.h`, `loading.h`, `notice.h`, `window.h`, `sprite_vram.h`, `sprite_format.h`, `vram_pool.h`, `texture_cache.h`, `gradation.h`, `back_lines.h`, `sprite_turn.h` under `<Janus>/sh2eb-elf/include/`. This page finds the call; **the header is the reference** for
using it (its limits, its cost, which chip it touches, and what it asserts on).

## Draw List (VDP1 command tables)

- `DRAW_LIST_PREAMBLE_COUNT` — 3: system clip, user clip, local coords; not the program's.
- `DRAW_LIST_END_COUNT` — 1: the end command closing every list.
- `DRAW_LIST_WINDOW_COUNT` — 2: user clip + local coords per window.
- `DRAW_LIST_FAR_NONE` — `UINT16_MAX`: no far limit on a window.
- `draw_list_mode_t` — `DRAW_LIST_MODE_STOP` (assert) or `DRAW_LIST_MODE_REFUSE` (return false).
- `draw_list_window_t` — user clip (`clip_ul`, `clip_lr`), local coords, far limit; X 0..1023, Y 0..511.
- `draw_list_form_t` — `DRAW_LIST_FORM_NORMAL`, `DRAW_LIST_FORM_SCALED_ZOOM`, `DRAW_LIST_FORM_SCALED_CORNERS`, `DRAW_LIST_FORM_DISTORTED`.
- `draw_list_sprite_t` — form, zoom point, 4 vertices, character VRAM/size, flip, draw mode, colour bank, LUT/Gouraud bases.
- `draw_list_shape_kind_t` — `DRAW_LIST_SHAPE_POLYGON`, `DRAW_LIST_SHAPE_POLYLINE`, `DRAW_LIST_SHAPE_LINE`.
- `draw_list_shape_t` — kind, 4 vertices, colour, draw mode, Gouraud base.
- `draw_list_init()` — the list from the heap, as long as the command table region; false (a list of no tables) with no room; call again after `vdp1_vram_partitions_set`.
- `draw_list_memory_init(memory, tables)` — the list in the program's memory, no heap and no `malloc` linked; `DRAW_LIST_MEMORY_SIZE(tables)` bytes on `DRAW_LIST_MEMORY_ALIGN`; `tables` counts the preamble and the end.
- `draw_list_memory_split_init(tables_memory, sort_memory, tables)` — the same in two parts, `DRAW_LIST_TABLES_SIZE` (not in low work RAM) and `DRAW_LIST_SORT_SIZE` (may be).
- `draw_list_capacity_get()` — max tables including preamble and end.
- `draw_list_mode_set(mode)` / `draw_list_mode_get()` — set/read the full-list or out-of-range behaviour.
- `draw_list_begin(coords)` — opens a frame's list; waits for previous transfer; NULL takes display mode.
- `draw_list_window_open(window)` — opens a window; false when full or coords out of range in REFUSE mode.
- `draw_list_sprite_add(sprite, depth)` — adds one sprite table; false for depth past far limit or (REFUSE) full/out-of-range.
- `draw_list_shape_add(shape, depth)` — adds one shape table; same rules as sprite_add.
- `draw_list_cmdts_add(cmdts, count, depth)` — copies the program's own command tables (another library's, the slave's) at a depth, in their order; for a few. No jumps, end or clip tables; a local coordinate set holds only among them.
- `draw_list_cmdts_linked_add(cmdts, place, first, count, depth)` — the same for an array linked by CMDLINK (`bones_model_linked_build`'s).
- `DRAW_LIST_RUN_SIZE(capacity, places)`, `draw_list_run_t`, `draw_list_run_init(run, vram, capacity, places)` — a called run: many of the program's tables in its own VDP1 VRAM, one table of the list calling them.
- `draw_list_run_add(run, depth)` / `draw_list_run_put(run, cmdts, count)` — takes the place in the sort / sends the tables (SCU DMA), before or after, until `draw_list_submit()`; high work RAM.
- `draw_list_run_place_get(run)` / `draw_list_run_linked_put(run, cmdts, count, first, last)` — the table number to build linked tables for, and their send.
- `draw_list_run_append(run, cmdts, count)` — another array after what the run has, in order.
- `draw_list_run_chain_put(run, cmdts[], counts[], arrays)` — the arrays of one chain (`bones_scene_link`'s two, made for `draw_list_run_place_get`), sent one after the other.
- `DRAW_LIST_RUN_PARTS_SIZE(capacity, places, parts)`, `draw_list_run_parts_init(run, vram, capacity, places, parts)` — a run cut in up to `DRAW_LIST_RUN_PARTS_MAX` (4) parts that share its capacity.
- `draw_list_run_part_add(run, part, depth)` — takes a part's place in the sort, in the window open now.
- `draw_list_run_part_append(run, part, cmdts, count)` / `draw_list_run_cut_put(run, cmdts, count, cut)` — sends part by part, in their order; one array cut in parts 0 and 1 (`bones_model_build`'s `behind`).
- `draw_list_frames_set(vram, tables)` — the list in two places: each goes to the region, beside the one the VDP1 has; 0 tables: table 0 again.
- `draw_list_show()` — after `draw_list_submit()`: waits for the list shown to be on screen and makes this one the drawn one (one word of table 0); replaces `vdp1_sync`/`vdp1_sync_wait`. Automatic interval: returns at once; call it then `vdp2_sync()` with interrupts masked, region of three frames.
- `draw_list_run_region_init(run, parts)` / `draw_list_run_room_take(run, count)` — a called run that shares the frames' region: each list takes its tables there before the sends and `draw_list_run_place_get()`.
- `draw_list_count_get()` — tables in the list now, preamble included.
- `draw_list_refused_get()` — refused calls since `draw_list_begin`; far-limit refusals not counted.
- `draw_list_submit()` — sorts last window, closes with end, puts at table 0 via `vdp1_sync_cmdt_put`.

## Sprite Command Words (VDP1 command table)

- `SPRITE_COMMAND_LINK_WORD`..`SPRITE_COMMAND_GRDA_WORD` — word indices 1..14 in a 15-word table.
- `SPRITE_COMMAND_READ_WORDS` — 15: the words the VDP1 reads.
- `SPRITE_COMMAND_COMM_MASK` / `SPRITE_COMMAND_COMM_SCALED` / `SPRITE_COMMAND_LOW_BYTE` / `SPRITE_COMMAND_ZP_SHIFT` / `SPRITE_COMMAND_ZP_MASK` — CMDCTRL field masks/shifts.
- `SPRITE_COMMAND_ZOOM_CODE_MASK` / `SPRITE_COMMAND_ZOOM_PLACE_MASK` / `SPRITE_COMMAND_ZOOM_ROW_SHIFT` / `SPRITE_COMMAND_ZOOM_FAR` / `SPRITE_COMMAND_ZOOM_CENTER` — zoom point code constants.
- `sprite_command_texture_t` — width, height, address (÷8), size word.
- `sprite_command_look_t` — texture index, draw_mode, color, gouraud, ctrl.
- `sprite_command_place_t` — zoom-point position (16.16) and scales (16.16).
- `sprite_command_limits_t` — window left/top/right/bottom, local_x/y, margin_x/y.
- `sprite_command_start_t` — `SPRITE_COMMAND_START_A` or `SPRITE_COMMAND_START_ZOOM_SIDE`.
- `sprite_command_dot(position)` — floor of a 16.16 position to its dot, low 16 bits.
- `sprite_command_zoom_point_valid(code)` — true when code is one of the nine zoom points.
- `sprite_command_zoom_point(ctrl, otherwise)` — ZP from ctrl, or fallback.
- `sprite_command_inside(limits, x, y)` — true when a 16.16 point is inside the limits.
- `sprite_command_corners_inside(limits, corners)` — true when all four corners are inside.
- `sprite_command_turned_inside(limits, corners)` — same for turned corners.
- `sprite_command_scaled_size(size, scale)` — display width: `floor(size * |scale| / 2^16) - 1`, min 0.
- `sprite_command_table_set(command, table)` — copies 15 words verbatim.
- `sprite_command_character_set(command, look, table)` — writes CMDPMOD, CMDCOLR, CMDGRDA, CMDSRCA, CMDSIZE.
- `sprite_command_corners_set(command, look, table, corners)` — four-corner sprite: CMDCTRL + character + vertices.
- `sprite_command_scaled_set(command, look, table, place, zoom_otherwise)` — scaled sprite from zoom point.
- `sprite_command_turned_set(command, look, table, corners, rule, zoom_point, start)` — turned sprite.
- `sprite_command_zoom_start(command, zoom_point)` — rotates command start to the zoom-point side.

## Scroll Planes (VDP2 NBG0–NBG3)

- `PLANE_SCREENS` — 4.
- `PLANE_PAGE_CELLS` (64) / `PLANE_PAGE_TILES_BIG` (32) — tiles per page side.
- `PLANE_CELL_DOTS` (8) / `PLANE_TILE_DOTS_BIG` (16) — dot sizes.
- `PLANE_CRAM_BLOCK` — 256: colour RAM offset unit.
- `plane_cell_t` — uint32_t map entry: tile (15-0), palette (23-16), flags (31-24).
- `PLANE_FLIP_H` / `PLANE_FLIP_V` / `PLANE_SPECIAL_PRIORITY` / `PLANE_SPECIAL_COLOR` — cell flag bits.
- `PLANE_CELL(tile, palette, flags)` / `PLANE_CELL_TILE` / `PLANE_CELL_PALETTE` / `PLANE_CELL_FLAGS` — cell field accessors.
- `plane_t` — screen, colours, bitmap, tiles, map, picture, palettes, priority, opaque, bank choices, reduction, line/column scroll, and `cg_shared`: `PLANE_BANKS_CG_SHARED(n)` when its tiles are NBGn's plane's, loaded once.
- `plane_layer_config_t` — cram_first/count, reserved bytes per bank, cpu_banks, lines_bank.
- `PLANE_LAYER_CONFIG_DEFAULT` — colour RAM from 0, mode 1, dbgio's 16 KB kept.
- `plane_state_t` — per-plane VRAM addresses, pattern name info, map window, scroll, zoom.
- `plane_layer_t` — four `plane_state_t`, bank plan, display size, cell scroll table.
- `plane_lines_t` — interval, x/y/zoom arrays for line scroll.
- `plane_layer_set(layer, planes, count, config)` — places all planes; asserts on what a screen can't take.
- `plane_scroll_set(layer, screen, x, y)` — scrolls plane; streams map tiles into the page.
- `plane_map_update(layer, screen, column, row, width, height)` — shows the entries of its map the program changed; in the vertical blank.
- `page_plane_set(planes, layout)` — NBG0 and NBG1 whose characters and names the program writes, in one copy or two (`page_plane.h`).
- `page_plane_copy_get(planes, which)`, `page_plane_copy_flip(planes)` — the addresses of the shown or the spare copy; the change, at the next `vdp2_sync()`.
- `page_plane_lines_get(planes, screen)`, `page_plane_columns_get(planes)` — the frame's line or column table, to write in VRAM; once a commit.
- `page_plane_lines_fields_get(planes, screen, fields)` — the frame's line table with some of the layout's fields, x alone for example.
- `plane_zoom_set(layer, screen, x, y)` — coordinate increments (NBG0/NBG1 only); asserts past 8.
- `plane_lines_set(layer, screen, lines)` — writes line scroll table; NULL turns it off.
- `plane_columns_set(layer, screen, values)` — vertical cell scroll values (NBG0/NBG1 only).
- `plane_mosaic_set(layer, screens, h, v)` — mosaic blocks of h×v dots; 1..16 each way.
- `plane_vram_get(layer, screen)` — VRAM address of characters or bit map.
- `plane_layer_usage_add(layer)` — registers VRAM usage; false when no room.

## Plane Banks (VDP2 VRAM bank planning)

- `PLANE_BANKS_SCREENS` (4) / `PLANE_BANKS_BANKS` (4) / `PLANE_BANKS_BANK_SIZE` (0x20000).
- `PLANE_BANKS_ANY` (0xFF) / `PLANE_BANKS_NONE` (0xFE) — sentinel bank values.
- `PLANE_BANKS_DBGIO_SCREEN` — 3: NBG3 is dbgio's.
- `plane_banks_colours_t` — 16, 256, 2048, 32768, 16770000 colours.
- `plane_banks_screen_t` — on, bitmap, colours, reduction, vcs, sizes, fixed banks, `cg_shared`.
- `PLANE_BANKS_CG_SHARED(n)` — `cg_shared`'s value for a screen that reads NBGn's characters: their bytes count once (0: its own).
- `plane_banks_screens_t` — four screens, hires, vcs_size/bank, cpu_banks, reserved, dbgio flag.
- `plane_banks_plan_t` — pn_bank/cg_bank per screen, vcs_bank, cycle patterns.
- `plane_banks_lack_t` — FED, LACK_SETTING, LACK_DISPLAY, LACK_SPACE, LACK_READS, LACK_CPU, LACK_DBGIO.
- `plane_banks_fail_t` — lack kind + which screen/bank.
- `plane_banks_work_out(screens, plan)` — plans banks; returns first fault.
- `plane_banks_check(screens, plan)` — validates any plan against all rules.
- `plane_banks_set(screens, plan)` — plans and writes cycle patterns; asserts on fault.
- `plane_banks_kept(bank, reserved)` — bytes kept at bank end (program's or dbgio's).

## Rotation Planes (VDP2 RBG0/RBG1)

- `ROTATION_SCREENS` (2) / `ROTATION_PARAMS` (2) / `ROTATION_TABLE_BYTES` (0x60) / `ROTATION_TABLE_B` (0x80).
- `ROTATION_TABLES_BYTES` (0x100) / `ROTATION_COEF_BYTES` (0x1000) / `ROTATION_TABLES_END_BYTES` / `ROTATION_TABLES_TWICE_END_BYTES`.
- `ROTATION_PLANES_SIDE` (4) — display area is 4×4 planes.
- `ROTATION_COEF_MSB` / `ROTATION_COEF_LC_SHIFT` / `ROTATION_COEF_LC_MASK` — coefficient fields.
- `rotation_screen_t` — `ROTATION_SCREEN_RBG0`, `ROTATION_SCREEN_RBG1`.
- `rotation_param_t` — `ROTATION_PARAM_A`, `ROTATION_PARAM_B`.
- `rotation_mode_t` — `ROTATION_MODE_A`, `ROTATION_MODE_B`, `ROTATION_MODE_COEFFICIENT`, `ROTATION_MODE_WINDOW`.
- `rotation_over_t` — `ROTATION_OVER_REPEAT`, `ROTATION_OVER_PATTERN`, `ROTATION_OVER_CLEAR`, `ROTATION_OVER_CLEAR_512`.
- `rotation_image_t` — map, dimensions, over process, over_cell, plane_pages (1, 2 or 4).
- `rotation_plane_t` — screen, colours, bitmap, tiles, images, picture, palettes, priority, mode.
- `rotation_layer_config_t` — cram, rbg0 banks, table_bank, tables_at_end, reserved, tables_twice.
- `ROTATION_LAYER_CONFIG_DEFAULT` — standard bank/layout defaults.
- `rotation_state_t` — per-screen VRAM addresses, pattern name info.
- `rotation_layer_t` — two states, table/coef VRAM, display area size.
- `rotation_view_t` — angles, scales, centre, view point, shift.
- `rotation_floor_t` — yaw, height, horizon, focal, centre_x, plane point, line colours.
- `rotation_camera_t` — view matrix rotation (libmic3d's), position, focal, centre.
- `rotation_surface_t` — a level plane with a map: height, dots a unit, origin, flips.
- `rotation_layer_set(layer, planes, count, config)` — places screens; asserts on faults.
- `rotation_view_set(layer, param, view)` — writes parameter table for a view; turns coef off.
- `rotation_floor_set(layer, param, floor)` — writes table + coefficient table for a floor; turns coef on.
- `rotation_camera_set(layer, param, camera, surface)` — floor or ceiling as a camera sees it (no roll); A floor, B ceiling.
- `rotation_tables_put(layer)` — with tables_twice, shows the frame's tables with the next `vdp2_sync`.
- `rotation_reread_set(param, xst, yst, kast)` — per-line re-read flags for Xst/Yst/KAst.
- `rotation_over_set(param, over)` — changes the screen-over process after `rotation_layer_set` (not PATTERN).
- `rotation_start_set(layer, param, xst, yst)` — writes screen start mid-frame from interrupt.
- `rotation_vram_get(layer, screen)` — VRAM address of characters or bit map.
- `rotation_layer_usage_add(layer)` — registers VRAM usage; false when no room.

## Text Rendering

- `text_font_t` — glyphs, chars, char_glyphs, widths, count, glyph_width/height/size.
- `TEXT_FONT(sym, SYM, widths_)` — builds a `text_font_t` from satasset symbols.
- `TEXT_NO_GLYPH` (-1) / `TEXT_REPLACEMENT_CHARACTER` (0xFFFD) / `TEXT_MISSING_CHARACTER` ('?').
- `text_utf8_next(s, point)` — decodes one UTF-8 sequence; returns pointer past it.
- `text_glyph_find(font, point)` — binary search; returns glyph index or `TEXT_NO_GLYPH`.
- `text_glyph_get(font, point)` — glyph or fallback '?'; `TEXT_NO_GLYPH` if font has neither.
- `text_glyph_advance(font, glyph, spacing)` — pen advance in dots.
- `text_width(font, spacing, utf8)` — dots the pen moves in the widest line, the last glyph's spacing counted.
- `text_vdp1_t` — font pointer, glyph/LUT VRAM bases, spacing.
- `text_vdp1_load(text, font, palette, spacing)` — places glyphs + LUT in VDP1 VRAM; false when no room.
- `text_vdp1_draw(text, utf8, x, y, depth)` — draws string as VDP1 sprites; returns sprite count.
- `text_box_t` — left/top/right/bottom clipping box.
- `TEXT_BOX_MIN` (-770) / `TEXT_BOX_MAX` (1023) — box limits within VDP1 vertex range.
- `text_vdp1_draw_cut(text, utf8, x, y, box, depth)` — draws only glyphs touching box; returns sprite count.
- `text_vdp2_write(font, map, map_width, map_height, column, row, palette, utf8)` — writes glyphs into a plane map; returns glyph count.
- `text_wrap(font, spacing, utf8, width, out, size)` — breaks a string into lines of a width, by the Japanese rules too; false when out is short.
- `text_cache_t` — a font drawn from a cache of its glyphs in VDP1 VRAM: for a Japanese one, too large to load whole.
- `text_cache_init(cache, font, palette, spacing, records, glyph_count)` — room for glyph_count glyphs; false when no room.
- `text_cache_deinit(cache)` — gives the room back.
- `text_cache_frame_next(cache)` — once a frame, before its first draw.
- `text_cache_draw(cache, utf8, x, y, depth)` — copies the glyphs not there and draws; `TEXT_CACHE_DRAWN`, or nothing drawn: `TEXT_CACHE_WAIT` (the next frame can) or `TEXT_CACHE_FULL` (more characters than the cache holds).
- `text_cache_draw_cut(cache, utf8, x, y, box, depth)` — the same, only the glyphs with a dot in box: only those take room.
- `text_plane_t` — the same on a scroll screen: the plane's tile set has room for a number of glyphs, `TEXT_PLANE_TILES(glyphs, width, height)` tiles left empty (`tiles` NULL), 16 colours, 8x8 cells; no VDP1 command.
- `text_plane_init(text, layer, screen, font, shown, cells, glyphs, glyph_count)` — after `plane_layer_set`; `shown` is the plane's map, `cells` another as large.
- `text_plane_write(text, utf8, column, row, palette)` — copies the glyphs not held (the characters' bank needs `cpu_banks`) and writes the text to show; `TEXT_PLANE_WRITTEN`, or nothing written: `TEXT_PLANE_WAIT` (after the next commit it is) or `TEXT_PLANE_FULL`.
- `text_plane_clear(text, column, row, width, height)` — empties a box of cells; a page is cleared before the next one.
- `text_plane_commit(text)` — in the vertical blank: shows it.

## Fades (by colour offset, or by mix towards a colour)

- `FADE_OFFSET_MIN` (-256) / `FADE_OFFSET_MAX` (255) — 9-bit two's complement range.
- `FADE_TO_BLACK` (-255) / `FADE_TO_WHITE` (255) — convenience offsets.
- `fade_t` — screens, offset select, from/to offsets, steps, current step.
- `FADE_RGB_NONE` / `FADE_RGB_BLACK` / `FADE_RGB_WHITE` — preset colour offsets.
- `fade_start(fade, screens, select, from, to, steps)` — turns offset on; registers reach VDP2 at next sync.
- `fade_step(fade)` — advances one step; false at end.
- `fade_offset_get(fade, step)` — computes offset at any step.
- `fade_stop(fade)` — turns offset off for the fade's screens.
- `fade_mix_t`, `fade_mix_group_t` — a mix towards `color`: line colour and back screen places (`back_vram`, three, `FADE_MIX_BACK_PLACES`), two groups of screens with their amounts (0 to `FADE_MIX_WHOLE`, 32) and sprite ratio registers (`FADE_MIX_SPRITE_ALL`).
- `fade_mix_start(fade, mix, steps)` — a fade by mix that `fade_step` advances and `fade_stop` ends; not with half transparency.
- `fade_mix_begin(mix)`, `fade_mix_put(mix, first, second)`, `fade_mix_end(mix)` — the same with the program's own amounts, one put a `vdp2_sync`.
- `fade_mix_amount_get(fade, group, step)` — a group's amount at any step.

## loading.h: a loading screen that moves by itself from the V-blank-in while the program waits on the drive
- `loading_piece_t` — a piece: what moves, a step's fields and what it has moved; the program's memory until the stop.
- `LOADING_SCROLL(screen, fields, dx, dy)` — a scroll plane moves (NBG0 to NBG3; NBG2 and NBG3 by whole dots).
- `LOADING_COLOURS(address, count, fields)` — 2 to 256 colours of colour RAM turn a place a step.
- `LOADING_BLINK(screens, fields)` — planes or all the sprites hidden and shown.
- `LOADING_WORDS(address, words, values, frames, saved, fields)` — words of VRAM (pattern names) take each frame's values.
- `LOADING_FADE(select, from, to, fields)` — colour offset A or B steps from one value to another, a step a field, and stays.
- `loading_fade_to(piece, to, fields)`, `loading_fade_done(piece)` — turns a fade to another offset from where it is; whether it got there.
- `loading_start(pieces, count)` — from the next V-blank-in, over the VDP2's own registers: Janus's shadow stays the program's.
- `loading_stop()` — gives the screen back as it was; returns after the next V-blank-in.
- `loading_on()`, `loading_fields_get()` — whether it is on, and the fields it has moved in.

## notice.h: the screens every game needs (no cartridge, disc, backup memory, the game's error)
- `notice_cartridge_need(bytes)` — after `dram_cart_init()`: goes on if the RAM cartridge has them, else says so and never returns.
- `notice_save_ask(status)` — a `save.h` call's status: full, unformatted or failing is told and waits for A; `SAVE_OK` and `SAVE_NOT_FOUND` show nothing. True when there was nothing to tell.
- `notice_ask(text)` — any text, waits for A and gives the screen back; false when malloc's heap had no room (some 20 KB) to keep what it covers: the program loads VRAM-B1's end and the first palettes again.
- `notice_stop(text)` — any text, never returns: `notice_stop(notice_text_get(NOTICE_DISC))`, `NOTICE_ERROR`.
- `notice_text_set(id, text)`, `notice_text_get(id)` — the texts, UTF-8; Janus's own are English.
- `notice_style_set(style)`, `NOTICE_BACKGROUND(sym, SYM, back, dx, dy)` — the game's letters (8 dots wide) and a tile4 background that moves; in the program, not in the cartridge.

## Windows (VDP2 masking)

- `window_t` — `WINDOW_W0`, `WINDOW_W1`.
- `window_screen_t` — NBG0–NBG3, RBG0, SPRITE, ROTATION.
- `window_area_t` — `WINDOW_AREA_INSIDE` or `WINDOW_AREA_OUTSIDE`.
- `window_logic_t` — `WINDOW_LOGIC_OR` or `WINDOW_LOGIC_AND`.
- `window_use_t` — w0/w1/sprite flags, areas, logic.
- `window_span_t` — x0, x1: one line's horizontal span.
- `window_rect_set(window, x0, y0, x1, y1)` — sets a rectangular window; turns line table off.
- `window_lines_set(window, vram, table, spans, y0, count)` — sets a line window; writes table to VRAM.
- `window_lines_sync()` — queues pending line tables on DMA; stays pending if queue full.
- `window_screen_set(screen, use)` — assigns windows to a screen; NULL shows it whole.
- `window_sprite_mask_set(on)` — enables/disables sprite window (SPCTL SPWINEN).

## Sprite VRAM Allocation (VDP1)

- `SPRITE_VRAM_ALIGN` (8) — minimum alignment for all VRAM addresses.
- `SPRITE_VRAM_LUT_SIZE` (32) / `SPRITE_VRAM_GOURAUD_SIZE` (8) — block sizes.
- `SPRITE_VRAM_CHAR_BLOCK_DEFAULT` (32) — default character block size.
- `sprite_vram_kind_t` — `SPRITE_VRAM_CHAR`, `SPRITE_VRAM_LUT`, `SPRITE_VRAM_GOURAUD`.
- `sprite_vram_init(char_block_size)` — cuts regions from `vdp1_vram_partitions_get`; -1 on bad size.
- `sprite_vram_deinit()` — releases pools.
- `sprite_vram_alloc(kind, size, fail)` — places bytes; NULL when no room.
- `sprite_vram_free(kind, addr)` — frees; -1 for unknown address.
- `sprite_vram_free_get(free)` — total free bytes across all regions.
- `sprite_vram_load(dst, src, size)` — queues DMA copy for next VBLANK-IN; false when queue full.

## VRAM Pool

- `vram_pool_t` — wraps `memb_t`; blocks of one size in a VRAM region.
- `vram_pool_fail_t` — asked, free, largest: why an allocation failed.
- `vram_pool_init(pool, base, size, block_size, align)` — cuts region; -1 on bad alignment or empty.
- `vram_pool_deinit(pool)` — frees references; region contents stay.
- `vram_pool_alloc(pool, size, fail)` — places rounded-up bytes; NULL when no free run.
- `vram_pool_free(pool, addr)` — frees; -1 for invalid address.
- `vram_pool_free_get(pool)` — total free bytes.
- `vram_pool_largest_get(pool)` — longest contiguous free run.

## Texture Cache (VDP1 textures loaded as they are drawn)

- `TEXTURE_CACHE_UNIT` — 20H: where a character starts (CMDSRCA); sizes round up to it.
- `TEXTURE_CACHE_KEPT_FRAMES_DEFAULT` — 2: the list being built and the one the VDP1 draws.
- `TEXTURE_CACHE_GAP_LISTS` — the cache's lists of gaps by size; a program doesn't use it.
- `texture_cache_entry_t` — key, vram, size, used_at, user (the program's word); the rest is the cache's. 44 bytes a texture held, plus 348 for the `texture_cache_t`.
- `texture_cache_stats_t` — hits, misses, evictions, failures, record_failures, entries, bytes_used, largest_gap.
- `texture_cache_init(cache, base, size, records, record_count, kept_frames)` — region and work-RAM records; -1 on a bad argument.
- `texture_cache_clear(cache)` — drops every texture; frame and counts stay.
- `texture_cache_frame_next(cache)` — once a frame, before its finds.
- `texture_cache_frame_get(cache)` — the current frame.
- `texture_cache_find(cache, key0, key1, key2)` — the texture or NULL; a hit marks it used by this frame.
- `texture_cache_peek(cache, key0, key1, key2)` — the texture or NULL, and marks nothing: for the other CPU to ask, with nothing older of the records in its cache.
- `texture_cache_use(cache, texture)` — a hit without the search, for a record kept from the frame before whose key the program has checked.
- `texture_cache_add(cache, key0, key1, key2, size)` — places it, evicting the oldest unkept ones if needed; NULL (and nothing evicted) when the kept ones leave no room. The program writes the texture. Cost: no walk of the textures held, with a gap that fits or evicting; a frame's first failure walks them all, and the same or larger sizes then fail at once until the next frame. Microseconds at 1400 textures, on the emulator (#968, `sdk/tests/texture_cache_cost.py` in Janus's repository; //? the console hasn't run it): 54 with a gap that fits, 113 evicting, 2204 failing first, the records in high work RAM; 73, 150 and 6714 in low.
- `texture_cache_end_t` — `TEXTURE_CACHE_END_LOW` or `TEXTURE_CACHE_END_HIGH`: the region's first byte up, or its last byte down.
- `texture_cache_add_end(cache, key0, key1, key2, size, end)` — places it from that end: in the first run of gaps and unkept textures that holds it, evicting only what lies there; NULL (and nothing evicted) when no run does. For textures of two kinds, the long-lived from one end and the short-lived from the other: with `texture_cache_add` the long-lived scatter, and large ones then find no room. With one kind use `texture_cache_add`, which evicts the oldest. Cost: a walk of the textures between that end and the place. Microseconds at 150 and 600 textures, on the emulator (#988, the same script; //? the console hasn't run it): 51 and 50 into a gap at its end, 88 and 88 evicting what lies there, 306 and 1078 into a gap behind every texture, the records in high work RAM; 67 and 64, 109 and 109, 803 and 3038 in low.
- `texture_cache_remove(cache, texture)` — takes one out, kept or not.
- `texture_cache_above(cache, texture)` — the texture just above in VRAM, or the lowest with NULL; NULL at the end.
- `texture_cache_stats_get(cache, stats)` — the counts and the largest gap; walks every texture held, so not each frame.

## Sprite Format (VDP2 sprite type and colour)

- `SPRITE_FORMAT_LEVELS` — 8 priority and 8 ratio registers.
- `sprite_format_request_t` — priorities, colours, ratios, shadow, byte_dots, rgb.
- `sprite_format_t` — type, bit positions for priority/cc/sd/dc, rgb flag, cram_region.
- `sprite_format_set(format, request, numbers, palettes, palette_words, cram_region)` — picks type, writes registers and palettes; asserts when no type fits.
- `sprite_format_force(format, request, type, numbers, palettes, palette_words, cram_region)` — same with a given type.
- `sprite_format_colour(format, priority, ratio, dot_colour, shadow)` — builds CMDCOLR word; asserts past field limits.
- `sprite_format_normal_shadow(format)` — normal shadow dot colour code.
- `sprite_format_transparent_shadow(format)` — 0x8000 transparent shadow word.
- `sprite_format_shadow_set(screens, transparent)` — writes SDCTL: which screens shadows darken.

## Gradation (VDP2 blend)

- `gradation_set(screen)` — turns gradation on for one screen; asserts on unsupported modes.
- `gradation_clear()` — turns gradation off (BOKEN 0).

## Back Screen Gradient

- `back_gradient_fill(table, count, top, bottom)` — fills RGB1555 gradient table; entry 0 is top, last is bottom.

## Sprite Turn (VDP1 distorted sprite)

- `sprite_turn_t` — position, zoom point, scale_x/y, angle, rule.
- `sprite_turn_corners(turn, width, height, corners)` — computes four turned corners; no VDP1 write.
- `sprite_turn_corners_sincos(turn, width, height, sine, cosine, corners)` — same with pre-computed sin/cos.
- `sprite_turn_add(sprite, turn, depth)` — adds turned sprite as distorted sprite via draw list; asserts on out-of-range corners.
