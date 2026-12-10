<!--
	Name:         README.md
	Description:  libsgl, the SGL face (#18): what it is, what it sits on (#15), where its parts come from,
	              how it is checked
	Version:      0.22.0
	Created:      28-11-2026
	Modified:     07-12-2026 (0.6.3: SpriteBuf's entries and halves, sgl_list.py's counts, #509, #511; 0.7.0:
	              slPerspective, the projection, the options of a face, #506, #507, #508; 0.7.1: both joined; 0.7.2:
	              a table's 16th word never written, #509, #511; 0.8.0: a negative frame count's clearing command,
	              #505)
	              08-12-2026 (0.9.0: slScrAutoDisp, #531; the corners with all four outside, #526; slIntFunction,
	              #547; 0.10.0: libsgl as SGL's face over our libraries, and the build's check of SGL's names, #484;
	              0.11.0: the VDP2's registers are Janus's shadow, and which scroll functions call Janus, #571;
	              0.11.1: why slLight and slSetDepthLimit keep their own code, #574; 0.11.2: libsgl
	              keeps no working code of its own, #484; 0.12.0: slLight's colour and slSetDepthLimit's level are
	              libmic3d's rules, #580; 0.13.0: slDispSpriteHV's corners by liblayer2d's sprite_turn_fine,
	              SGL's size an exception, #577; 0.14.0: the events over libtask, #578)
	              09-12-2026 (0.15.0: libtask's stacks bounded, SGL's exceptions over them counted, #578; 0.16.0:
	              the VDP1's list is liblayer2d's draw_list_work, #579; 0.17.0: the sine, the cosine and
	              slPerspective's distance are gamemath's, SGL's errors over them, #576; 0.18.0: the layout, the
	              stack's start, slRotAX, slInversMatrix and slLookAt are gamemath's, slInversMatrix's translation an
	              exception, #585; 0.19.0: a sprite's words, dots, scaled size and limits are liblayer2d's
	              sprite_command, SGL's errors at angle 0 over it, #587; 0.20.0: the frame's pacing
	              and V-blank steps are Janus's vdp_frame, given SGL's choices, #582; 0.21.0: the models are libmic3d's
	              model_draw with SGL's choices as its options, #586; 0.22.0:
	              slInitSystem's state is Janus's first state, the base state and the cells Janus's, #584)
	Author:       Sebastian Toyos
-->
# libsgl: the SGL face

SGL's and SBL's names, structures and behavior on top of Janus, so that SaturnRingLib (#82) and SGL games
build against our code instead of Sega's library (#18). It is written on the implementation side of the
clean room ([`docs/cleanroom.md`](../../../docs/cleanroom.md)): from [`spec/`](../../../spec/README.md), the
hardware manuals and Janus, never from Sega's material.

## The parts

| | what | from |
|---|---|---|
| `include/<header>.h` | the headers a program includes by name (`sgl.h`, `sl_def.h`, `sega_gfs.h`...): types, enumerations, constants, prototypes, variables | written by `gen_interface.py` from `spec/sgl/interface.json`; never edited by hand |
| `include/<header>_macros.h` | each header's macros, included at its end | written by hand from the behavior `interface.json` gives each macro in words |
| `interface_check.c` | every structure's size and member offsets, every enumeration and every constant's value, size and signedness, asserted at compile time | `gen_interface.py`; built into the library, so every build checks the layouts |
| `sgl_names.txt` | the SGL face's headers and its functions' and variables' names, which the build keeps out of every other library (#484) | `gen_interface.py`; read by `sdk/cmake/sgl_names_check.cmake` |
| `include/libsgl.h` | libsgl's own notes, which SGL doesn't have: what the drawing calls wait for (#18), and Janus's `sys_crash_screen_set` for its crash screen (#364, #583) | by hand; `gen_interface.py` doesn't write or check it |
| `macro_check.cpp` | which field each accessor names and what the computed macros give, asserted at compile time | by hand, from `interface.json`'s sentences |

A program asks for it as `LIBRARIES sgl` (`saturn_add_disc`), which adds `include/sgl/` to its include
path.

## The face over our libraries (#484)

What a program does through libsgl exists first in libraries of ours, with our names, and libsgl is SGL's face over
them: where an SGL function gives exactly what one of ours gives, libsgl calls ours; where it doesn't, ours gains
the option, the lower-level call or the caller-given memory or table SGL's result needs, and libsgl calls it with
SGL's choices (`docs/decisions.md`). #484 holds the audit, function by function, and the issues that add what ours
lacked (#569 to #574, then #576 to #581). The code below still marked SGL's own is what #576 to #581 move. The dependency goes one way, and the build enforces it:
`gen_interface.py` writes `sgl_names.txt` (every header a program includes by SGL's name, every SGL function and
variable), and `sdk/cmake/sgl_names_check.cmake` fails the build of any library but libsgl that includes one of
those headers or defines or calls one of those names.

slLight and slSetDepthLimit are libmic3d's rules with SGL's values (#580). libmic3d's flat lighting has, beside
its sum of up to three lights (#574), one light's level (`LIGHT_FLAT_RULE_ONE_LEVEL`): (10000H - d) / 1000H, d
counted the other way from the back, kept in 0..31, each channel moved by it less 16 and bit 15 set; and its depth
cue, beside the even spread, levels by a shift (`render_depth_cue_shift_set`): 2 to the levels over 2 to the
range keys from near, so the key less near shifted right by their difference, kept below 2 to the levels, added
to a table number. Both are functions of their inputs alone in `mic3d/shade_rules.h` (`light_level_one_color`,
`render_depth_shift_grda`), which libmic3d's `model_draw` calls (#586) for each UseLight and UseDepth face of
`polygon.c`'s models with SGL's values as they
were given: the model's matrix, slLight's light, the face's normal, the side its Single_Plane test finds and its
colour; slSetDepthLimit's near, depth and step, and slSetDepthTbl's table number (0, polygon.md). libsgl computes
none of it; what stays libsgl's is SGL's: its light and limits, their defaults before any call, and which faces
take them.

## What it sits on (#15)

The 2D layer (`liblayer2d`, #15) and libsgl both stand on Janus's raw VDP1 and VDP2; libsgl stands beside the
layer's setters, not on them:

- **The VDP2's registers.** SGL's copy of registers 0x000 to 0x11E is Janus's register shadow (`vdp2_regs_shadow`,
  `vdp2_ioregs_t`: the same 288 bytes in the same order), not a second image (#571). Every scroll function changes
  the shadow, never the VDP2 during the call, and the V-blank-in after `slSynch` sends its 144 words to the VDP2,
  as `spec/sgl/system.md`'s transfer gives them: the register step of Janus's frame (`vdp_frame.h`, #582), an SCU
  DMA on level 2 started from Janus's V-blank-in handler and not waited for, SGL's choice in `system.c`. Janus's
  `vdp2_sync` isn't used, because a request made inside Janus's V-blank-in callback is lost and it would add an
  FBCR write SGL's frame doesn't have (`docs/decisions.md`). A register the layer's `plane_layer_set`, `rotation_layer_set`, `window_*`
  or `fade_*` put in the shadow is the same word SGL's functions change, and goes out with SGL's frame.
- **What it takes from the layer** is what is the hardware's rule and keeps no state, called instead of
  written again: the pattern name words and their supplement (`pattern_name.h`), a sprite's colour word for
  its type and the normal shadow's dot colour (`sprite_format_colour`, `sprite_format_normal_shadow`), and
  `plane_banks_check` to judge a set of cycle patterns by Table 3.4 and Figure 3.5 of ST-058-R2. Where
  `spec/` gives SGL a value the hardware's rule doesn't, `spec/` wins: the face is judged against SGL. So
  slPage doesn't use `pattern_name.h`: which address bits it takes don't depend on the character number's size,
  as the hardware's do. None of the 61 scroll functions needs any of these. The VDP2's own field and address rules
  (where a field is, an address's bank, page and coefficient number, the rotation table's layout) are Janus's
  `vdp2/fields.h` (#484), which `scroll.c` calls; what is SGL's stays in `scroll.c`.
- **The VDP1's list is liblayer2d's `draw_list_work`** (#579): `list.c` (#271) keeps only SGL's choices and hands
  them to it. `draw_list_work` builds each command in the memory the program gives (`draw_list_work_t`): entries of
  the size it gives in two halves that alternate at each close, the SCU's indirect table in the program's array,
  the number of words sent of each table, the head tables the program gives written word by word, and the near
  limit as a distance the program keeps shifted right. `draw_list` itself is unchanged, its defaults the same.
  libsgl passes SGL's work area as sprite.md says SGL uses it (#509), and its values raw, computing nothing (#484):
  SpriteBuf and SpriteBufSize in two halves, each command built in a 36-byte entry of the frame's half; SortList and
  SortListSize, the SCU's indirect table (12 bytes for each command); MaxPolygons the command limit and MaxVertices
  the point limit (Pbuffer's 16 bytes a point); slZdspLevel the shift of slPerspective's screen distance (polygon.md),
  which takes SGL's 1 to 7 only; slInitSystem's window `draw_list_work_window_screen`'s, END's longwords
  `draw_list_words_long_set`'s and the clearing command's place `draw_list_words_screen_cover_set`'s; slWindow's
  refusal once the second window is set is draw_list_work's `DRAW_LIST_WORK_WINDOW_LATER_REFUSES`. The models wait
  for slSynch as draw_list_work's records (`draw_list_work_reserve`), not in SpriteBuf, whose words SGL leaves as
  they were: a reserve of 512 (`SGL_MODELS`; the most a frame of sgl_list.py's records needs is 459), which
  draw_list_work walks at the close in call order, calling polygon.c's draw for each (`draw_list_work_drawn`). Until
  #579 they grew on Janus's heap and no frame was refused for its count of models; now the 513th model of a frame is
  refused, its call returning 0, and counted (`draw_list_work_refused_get`). The corner a command of four corners
  starts at is draw_list_work's `DRAW_LIST_WORK_CORNERS_FIRST_INSIDE`, and the clearing command of a negative frame
  count its `DRAW_LIST_WORK_CLEAR_EACH_FRAME`, with SGL's choice of modes that skip it (TV_704x480; whether the
  hardware needs that is #589's console probe to say). On top of the calls libsgl keeps one SGL exception: with all four
  corners outside the window ours leaves the command as given, and SGL puts another corner first by rules of its own
  (4068 of list_corners_out.txt's 8191 calls, 2090 of list_corners_turned.txt's 3071 commands, 2124 of
  list_corners_quads.txt's 3072 quads). A table's 16th word, which the VDP1 doesn't read, is never
  written: libsgl sends 15 words, and it keeps what VDP1 VRAM held (sprite.md, #505, #513), so each command goes
  to VRAM as 30 bytes. The opening tables (the system clip, the local coordinates) and END are libsgl's words, only
  those system.md's rule gives (#319, #350), which `draw_list_work` writes as given. With a negative frame count
  every frame's list starts with SGL's own command in table 3, a scaled 8x1 character of color 0 stretched over the
  screen, a third head table, and the frame's commands go from table 4 on (system.md, "Frames with a negative frame
  count", #505); not in TV_704x480, as measured. `sdk/tests/sgl_list/negative.c` makes system.md's run again, on
  the PC and on the native, which `sgl_list.py` judges. libsgl links liblayer2d (`build.sgl.mk`, `saturn.cmake`).

## The scroll functions and Janus (#571)

Each of scroll.c's 62 functions, and slTVOff and slTVOn, calls Janus's setter where the registers come out the same
in every state of `spec/`'s records, and keeps SGL's rule where they don't. Which is which was decided by swapping
each candidate setter into a copy of `scroll.c` and replaying all 25570 states (`sgl_janus_candidates.py`), not by
reading: a setter that misses one state stays out, with the state it misses.

| functions | calls | why |
|---|---|---|
| slScrPosNbg0 to slScrPosNbg3 | `vdp2_scrn_scroll_x_set`, `vdp2_scrn_scroll_y_set` | every state SGL's: NBG0 and NBG1's whole FIXED in sc0 and sc1, NBG2 and NBG3's whole part rounded down |
| slScrScaleNbg0, slScrScaleNbg1 | `vdp2_scrn_reduction_x_set`, `vdp2_scrn_reduction_y_set` | every state SGL's, with SGL's step (`_sgl_scale_step`) as the argument |
| slScrTransparent | `vdp2_scrn_display_get`, `vdp2_scrn_display_set` | every state SGL's: BGON's high byte from the argument, its low byte kept |
| slOverRA, slOverRB | `vdp2_scrn_rotation_sop_set` | every state SGL's: RAOVR and RBOVR cleared and the mode ORed in |
| slOverPatRA, slOverPatRB | `vdp2_scrn_rotation_over_pattern_set` (new, #571) | every state SGL's: OVPNRA and OVPNRB whole (ST-058-R2 4.10, p. 115-116) |
| slTVOn | `vdp2_tvmd_display_set` | DISP set in the shadow and nothing written during the call, as system.md gives it (`sgl_handover.py`) |
| slTVOff | SGL's | TVMD written during the call with DISP cleared and the other bits kept (system.md, #250); `vdp2_tvmd_display_clear` clears BDCLMD too (0000 where system.md has 0100) and writes nothing during the call |
| slColOffsetA, slColOffsetB | SGL's | each colour written whole, 16 bits (-1 gives FFFF); `vdp2_scrn_coff_rgb_set` keeps 9 (01FF): 29 and 26 differences |
| slColOffsetOn | SGL's | CLOFEN is the argument whole, 0x80 and 0x100 included; `vdp2_scrn_coff_set` and `_unset` keep the screens' bits alone: 9 differences |
| slColOffsetAUse, slColOffsetBUse | SGL's | CLOFEN and CLOFSL changed by the argument whole (#380); `vdp2_scrn_coff_set` keeps the screens' bits alone: 90 and 84 of #380's 153 states differ |
| slRparaMode | SGL's | RPMD is the argument (4 gives 0004); `vdp2_scrn_rotation_rp_mode_set` changes the mode and keeps bit 1 (0006): 15 differences |
| slColRAMMode | SGL's | RAMCTL's mode changed in the shadow alone; `vdp2_cram_mode_set` writes RAMCTL to the VDP2 during the call: 19 differences |
| slCharNbg0, slCharNbg1, slCharNbg2, slCharNbg3, slCharRbg0 | SGL's | the two arguments ORed whole into the screen's byte of CHCTLA or CHCTLB, the type shifted SGL's way for NBG2 and NBG3, and every bit past the field stays (round 2). Janus's `vdp2_scrn_char_size_set` and `vdp2_scrn_cell_ccc_set` take a whole `vdp2_scrn_cell_format_t` and write the field alone |
| slPlaneNbg0 to slPlaneNbg3, slPlaneRA, slPlaneRB | SGL's | the field cleared and the argument ORed into the field's byte, past the field included (#380, 432 lines); `vdp2_scrn_plane_size_set` takes a cell format and writes the field alone |
| slMapNbg0 to slMapNbg3, sl1MapRA, sl1MapRB, sl16MapRA, sl16MapRB | SGL's | the planes from the address as SGL divides it, the whole address and not its place in VRAM, the map offset's unused bit cleared, and sl1Map's bank taken from every other bank first (#270, #380); `vdp2_scrn_map_set` and `vdp2_scrn_map_plane_set` take a cell format and a VRAM offset, and the rotation map's own copy of MPABRA (`vdp2_scrn_rotation_cell_format_set`) writes every register a cell format names |
| slPageNbg0 to slPageNbg3, slPageRbg0 | SGL's | slPage's address bits: which bits are the palette and the character doesn't depend on the character number's size, as the VDP2's does (scroll.md, #270, #380); `vdp2_scrn_pnd_set` writes the hardware's supplement |
| slBitMapNbg0, slBitMapNbg1, slBitMapRbg0 | SGL's | its bits cleared and the arguments ORed in whole, the map offset from the address's bits 20 to 17 (#270); `vdp2_scrn_bitmap_format_set` writes a whole bitmap format, and asserts where SGL writes |
| slBMPalette, slPriority, slColRate, slZoomMode | SGL's | the byte the number names, from the register the function is for on into the registers after it, and nothing past 11FH or before 000H (#380, #521); `vdp2_scrn_priority_set`, `vdp2_scrn_cc_ratio_set` and `vdp2_scrn_reduction_set` take a screen and mask the value to its field |
| slSpriteCCalcNum, slSpriteCCalcCond | SGL's | the argument with its bytes swapped, ORed into SPCTL, the field's other bits kept (round 2); `vdp2_sprite_cc_condition_set` asserts on the arguments SGL takes |
| slColorCalc, slColorCalcOn | SGL's | CCCTL's bits 11 to 0 replaced, or its low byte replaced whole, the other bits kept (#380); `vdp2_scrn_cc_set` sets one screen's bit, and asserts on the back screen, which CCCTL's low byte has a bit for in SGL's argument |
| slBack1ColSet | SGL's | the color written at the address as given and BKTAU and BKTAL the whole address in words, BKTAU's bit 15 cleared (#380: 0x25E3FFFE gives 12F1 FFFF); `vdp2_scrn_back_color_set` writes the bank's bits and clears the rest, and keeps its color in a buffer of its own |
| slKtableRA, slKtableRB | SGL's | KTCTL's and KTAOF's bits from the mode and the address as #380's rule gives them, and the rotation tables' copy; `vdp2_scrn_rotation_coeff_params_set` writes KTCTL from a whole parameter set |
| slRparaInitSet, slCurRpara, slScrMatSet, slScrMatConv | SGL's | the rotation parameter tables' own copy in libsgl's memory, which every V-blank-in copies to where RPTA points (scroll.md, #250); Janus's `vdp2_scrn_rotation_rp_table_set` sets RPTA for one table in VRAM |
| slMakeKtable | SGL's | writes the coefficient table to VDP2 VRAM during the call, by SGL's arithmetic (#380) |
| slScrAutoDisp | SGL's | SGL's choice of cycle patterns (scroll.md, #522, #531); the VDP2's access limits are Janus's `vdp2/access.h`, which it calls |

### Every write through Janus (#581)

The table says whose rule each function keeps. Since #581 a function that keeps SGL's rule still writes the VDP2
only through Janus: it computes SGL's value and hands it to one of Janus's register-level calls, and no scroll
function, slTVOff or slTVOn touches the register copy, a VDP2 register or VDP2 VRAM itself. This is #581's first
step: the arithmetic that builds those values is still libsgl's, and #484's rule moves it out (each piece an option
of Janus's, or an `SGL exception:` step where SGL is against the field or ST-058-R2).

| SGL's rule | Janus's call |
|---|---|
| a field cleared and a value ORed in under a mask: slChar*, slPlane*, slPage*'s CHCTLA and MPOFN, slBitMap*, slOverPat*, slSpriteCCalc*, slColorCalc*, slColRAMMode, slColOffsetAUse, slColOffsetBUse, slKtableRA, slKtableRB, slScrAutoDisp's BGON | `vdp2_regs_bits_set` (`vdp2/map.h`) |
| the byte the number names: slBMPalette, slPriority, slColRate, slZoomMode | `vdp2_regs_byte_bits_set`, after libsgl's own check that the byte is inside 000H to 11FH |
| a register written whole: the maps, MPOFR, the colour offsets, RPMD, RPTA, the cycle patterns, RAMCTL's banks | `vdp2_regs_word_set`, and `vdp2_regs_word_get` for every read |
| slTVOff: TVMD with DISP cleared, written during the call | `vdp2_regs_bits_set(TVMD, ...)`, then `vdp2_regs_write_now(TVMD)` |
| slRparaInitSet, slCurRpara, slScrMatSet, slScrMatConv: the tables' copy in libsgl's memory | `vdp2_scrn_rotation_tables_set`, copied by `vdp2_scrn_rotation_tables_sync` at each V-blank-in (`vdp2/scrn_rotation.h`) |
| slMakeKtable | `vdp2_scrn_coeff_table_write` |
| slBack1ColSet | `vdp2_scrn_back_color_address_set` (`vdp2/scrn_shared.h`) |

The rotation tables go where libsgl says, not where RPTA points: for 0x25E10080, SGL copies table A to 0x25E10080,
where the VDP2 reads table B (RPTA6 set, ST-058-R2 6.3, p. 158-159). Janus's call takes the address from its caller,
so that SGL's choice stays libsgl's (`docs/decisions.md`, #581). `sdk/tests/vdp2/vdp2_test.c` checks the calls
against the manual, and `py sdk/tests/vdp2/regs_controls.py` breaks each rule in a copy and expects its checks to fail.

## Checking it

```
py sdk/tests/sgl_interface.py --srl <SaturnRingLib checkout without modules/sgl>
```

checks that the headers are what `gen_interface.py` writes, the two checks above, every header alone from C
and from C++, and every SaturnRingLib sample compiled (not linked) against them. How to check SaturnRingLib
out without Sega's `modules/sgl` is in the script's header.

```
py sdk/tests/sgl_names.py <build>               (no other library uses SGL's names; five controls)
py sdk/tests/sgl_registers.py --cc gcc          (and --controls)
py sdk/tests/sgl_list.py --cc gcc               (and --controls)
py sdk/tests/sgl_list.py <reference>            (and --wrong)
py sdk/tests/sgl_janus_candidates.py            (which scroll functions call Janus; one control)
py sdk/tests/sgl_handover.py <reference>        (and --control lost|quiet|clear)
```

The first replays scroll.md's records on the PC, register by register. The others replay
`spec/sgl/records/list_*.txt` on the PC and on the native, comparing VDP1's tables word by word and what each call
returns. Both read the calls and the values from `spec/` when they run. Anything they can't read or replay fails
unless it is listed with its reason, and each run's counts must be the ones its records have.
`sgl_janus_candidates.py` swaps each Janus setter into a copy of `scroll.c` and runs `sgl_registers.py` on it: it
fails when a setter that leaves every state SGL's isn't called, or one that misses a state is; its control (NBG3's
setter in slScrPosNbg2) must miss. `sgl_handover.py` runs system.md's hand-over on the native (#571): the 144 words
of the frame after V-blank-in, each run's registers at its end, and slTVOff and slTVOn by #250's steps. On Windows, gcc is
WSL's, or `--cc` takes Visual Studio's clang (`VC/Tools/Llvm/x64/bin/clang.exe`).

## Where it stands (30-11-2026; scroll 08-12-2026)

| module | functions | done | missing, and what each one waits for |
|---|---|---|---|
| system | 14 | 10 | slCheckIntBackSet, slSlaveFunc, SYS_CheckTrack and SYS_Exit: system.md has their sections now (#250, #251, #252), libsgl doesn't have them yet. slSynch's own `//?` are #257's |
| event | 9 | 9 | #16 waits for its verdict; #331's answers are in (#402), but a MaxEvents above 256 and a take above 7FFF other than FFFF, which event.md didn't run |
| math | 25 | 23 | slCheckOnScreen and slConvert3Dto2DFX: no rule (#256); slInversMatrix and slLookAt aren't exact in every case (#256) |
| scroll | 62 | 62 | none: slScrAutoDisp by #522's rule (#531) |
| sprite | 3 | 3 | none: slDispSpriteHV turns by #361's sine (#401) |
| polygon | 17 | 9 (slWindow, slZdspLevel, slPerspective, slLight, slSetDepthLimit, slPutPolygon, slPutPolygonS, slPutPolygonX, slDispPolygon) | slSetDepthTbl, slNearClipFlag, slSetAmbient, slSetFlatColor and the Gouraud ones (#250); lit and depth faces in a model of several faces wait for the judge (#508) |
| peripheral, print, sound, cd, cinepak | 67 | 0 | not written: most have no record (#250, #251, #252) |

- The interface: 197 functions, 97 types, 144 constants, 43 macros, 34 variables, as `interface.json` has
  them. SaturnRingLib's 38 samples compile against it; the 39th needs its own pre-build step.
- The functions come module by module, from `spec/sgl/<module>.md`:
  - **math** (`math.c`, `math_internal.h`, `sine_table.inc`): 23 of its 25. On the native, `py
    sdk/tests/sgl_math.py <reference>` gives 23 of math.md's 30 cases word for word (the stack, get, load,
    unit, transpose, translate, scale, every rotation, the point, four of slLookAt's six); on the PC, `py
    sdk/tests/sgl_math_records.py` runs `spec/sgl/records/`: slInversMatrix 492 of 646 cases, slLookAt 46 of 83.
    What differs is what math.md's rules don't reach yet (#256): slInversMatrix's general rotation part,
    slLookAt's turn by the angle (the last bit) and its view straight up or down. The sine and cosine are
    gamemath's (#576, `fix16_sincos_trunc_step` with 32768 steps a turn, the true value truncated toward zero), with
    SGL's errors kept over the call as `SGL exception:` lists in `sine_table.inc`: 2 sine and 3891 cosine steps of
    32768, which `gen_sine.py` finds against gamemath's table and checks with math.md's SHA-256. `slCheckOnScreen` and
    `slConvert3Dto2DFX` are not there: math.md gives one value each for arguments it doesn't state, and no
    rule. The stack and its products are gamemath's (#569, `fix16_mat43_stack.h`): slPushMatrix,
    slPushUnitMatrix, slPopMatrix, slGetMatrix, slLoadMatrix, slUnitMatrix, slUnitAngle, slUnitTranslate,
    slMultiMatrix, slTranslate, slScale, slRotXSC, slRotYSC, slRotZSC, slRotX, slRotY, slRotZ, slTransposeMatrix's
    rotation, slCalcPoint and slCalcVector call it, with SGL's layout turned where a matrix crosses the face
    (gamemath's `fix16_mat43_t` holds the same transform transposed); polygon.c and scroll.c read the current
    matrix with slGetMatrix. The rest is gamemath's too (#585, `fix16_mat43_affine.h`), with SGL's choices passed:
    the words by columns (`fix16_mat43_words_load`/`_store`, `FIX16_MAT43_LAYOUT_COLUMNS`), the stack's depth and
    start level (#255, `fix16_mat43_stack_level_init`), slRotAX's turn about any axis
    (`fix16_mat43_inplace_axis_sincos_rotate`), slInversMatrix's inverse (`fix16_mat43_cofactor_invert`), both with
    each product floored on its own (`FIX16_MAT43_SUM_PRODUCTS_16_16`), and slLookAt
    (`fix16_mat43_inplace_lookat_sincos`). What stays SGL's own, marked in `math.c`: the sine's exceptions,
    slInversMatrix's translation (an `SGL exception:`, its low 8 bits lost: 403 words in 154 of the record's 646
    cases), the translation slTransposeMatrix clears, and slCalcPoint's returned address. On the PC (`--cc`), `sdk/tests/gamemath_host/` stands in for gamemath's SH-2 code.
  - **system** (`system.c`, `sgl_internal.h`): slInitSystem, slSynch, slDynamicFrame,
    slTVOff, slTVOn, slDMACopy, slDMAWait, DMA_ScuMemCopy, slIntBackCancel, and the variables SaturnRingLib
    declares itself (SynchConst, SynchCount, MsScreenDist, VDP2_EXTEN, VDP2_RAMCTL, #257). The frame is Janus's
    `vdp_frame` (`vdp_frame.h`, #582) and `system.c` gives it SGL's choices, each one of its options: SynchConst and
    SynchCount are the frame's fields and count; the count's rule at 0 (made up below 0 with a positive third
    argument and frames of 2 fields or more, back to 1 in interlace, kept otherwise); slSynch's wait; the registers
    by the DMA above; the rotation tables at every V-blank-in; slIntFunction's function at mask 0 and then 0080 to
    the SCU's IST; FBCR 0000 and then the list at the V-blank-out after a slSynch that waited. slSynch,
    slIntFunction and slDynamicFrame do no work of their own; `py sdk/tests/vdp_frame.py <reference> --controls`
    checks each option of the frame on the native, and a control for each.
    slInitSystem's state is Janus's `first_state_set` (`kernel/sys/first-state.h`, #584) with SGL's description:
    the clock step before Janus's chips start, then Janus's base state and what system.md gives for the tv
    argument, in system.md's order. Janus's `gen_first_state_base.py` writes the base state from system.md (#255),
    and `sdk/tests/first_state.py` checks the init itself; `py sdk/tests/sgl_system.py <reference>`
    dumps `sdk/tests/sgl_system`'s four discs (TV_320x224, 320x240, 320x256, 704x480) at frame 1200 and finds
    every VDP2 register, VDP1 table, grey ramp, color RAM word and VDP2 VRAM region slInitSystem writes equal to
    system.md's. Of VDP1's four command tables it writes only the words slInitSystem writes (#319): tables 0 and
    1 whole, table 2's CMDCTRL, CMDLINK, CMDXA and CMDYA, table 3's CMDCTRL; the other 25 of the 60 words
    system.md gives keep what was in VDP1 VRAM (`gen_first_state_base.py`, `VDP1_WRITTEN`; which words SGL writes is
    not settled word by word in `spec/`, #350). `sgl_system.py`'s `fill` disc marks the tables before
    slInitSystem and finds the mark in every word left and system.md's value in every word written.
  - **the start** (`start.c`, `workarea.c`, `sgl_layout.h`, `specs/sgl-main.specs`, #269, #583): a program with
    `LIBRARIES sgl` starts through Janus's start (`janus-crt0`, `__sys_init`) with SGL's description of it,
    `start.c`'s `sys_start` (Janus's `sys/init.h`): R15 and GBR at `MasterStack`, SR 000000F0, the heap to
    060FB800, no chip started before `main` and the master's exception vectors the BIOS's; libsgl has no start code
    of its own. So what the BIOS left in VDP1 VRAM and color RAM is kept; `slInitSystem` starts Janus's chips
    (`__sys_init_kept`). Janus's crash screen is `sys_crash_screen_set`, before `slInitSystem` or after it. m224's whole
    VDP1 VRAM has the reference's SHA-256 with the record's values put in the 25 table words libsgl leaves (#319:
    they hold the BIOS's bytes, which follow the IP, and the record's program's own). `sgl_system.py` checks the start too: its `bios` disc (no start
    file) and its `pre` disc (stopped at `main`) hold the same VDP1 VRAM, VDP2 VRAM, color RAM and sound RAM, and
    its `start` disc reads SR 000000F0 and GBR 060FFC00 at `main` and a thread-local variable's initializer where
    GBR points. Color RAM follows the IP the disc boots with (docs/decisions.md).
  - **the cells** (Janus's cell set, `kernel/sys/first-state-cells.bin`, `first-state-cells.inc`,
    `gen_first_state_cells.py`, #362, #584): SGL's own 19552 bytes of VDP2 VRAM data are
    SGL's, given in system.md only by place, size and hash, so the two 9664-byte regions (0x25E00040 and
    0x25E60040) get Janus's cell set: 151 cells of 256 colors drawn from Janus's dbgio font (libyaul's, MIT),
    character k + 1 in cell k, a lit pixel color 1. `slInitSystem` copies the block, in the program once, to both;
    nothing else reads it, so the judge can replace it with SGL's on the spec side's machine (#362).
    `sgl_system.py` checks both regions against `first-state-cells.bin` and finds the block once in every mode's ISO; its
    controls, `--control twice` (the block twice in the program) and `--control empty` (the second region cleared
    after slInitSystem), must fail:

    ```
    py sdk/tests/sgl_system.py <reference>
    py sdk/tests/sgl_system.py <reference> --control twice
    py sdk/tests/sgl_system.py <reference> --control empty
    ```
    The 352 family (TV_704x480 among the modes whose HRESO is odd, #269): `slInitSystem` changes the clock to the 352
    mode's 28.6364 MHz through the boot ROM's routine when the BIOS left the 320 mode's (SMPC ST-169-R1, Table 1.1
    and p.30), so a field lasts NTSC's 16.715 ms in every mode. `sgl_system.py` compares m704's audio samples over
    the 300 fields from frame 1200 to 1500 with m224's, and doesn't expect the BIOS's bytes in m704's VDP1 VRAM and
    color RAM (VRAM is not retained after the clock change, p.30). Its control is the discs of a build from before
    #269 (`git worktree add <dir> fb17dc86`, built as `sgl_system.py` builds them), which must fail the field's
    length:

    ```
    py sdk/tests/sgl_system.py --discs <the control's discs>
    ```
    `slIntFunction` (#547): the program's function from the end of Janus's V-blank-in handler (the frame's step
    after the handler, `vdp_frame_after_set`, #582), after the VDP2 registers' transfer starts, at interrupt mask 0, then 0080 to the SCU's
    IST, as system.md gives it; `sgl_system.py` replays `records/intf.txt`'s six runs, and its controls
    `--control intf_once` (the function called once less), `--control intf_null` (still called after NULL) and
    `--control intf_ist` (no IST write: the three runs that stop in the record go on) must fail.
    `slCheckIntBackSet`, `slSlaveFunc`, `SYS_CheckTrack` and `SYS_Exit` are not there yet: system.md has their sections
    now (#250, #251, #252).
  - **scroll** (`scroll.c`): all 62 of its functions, each checked against its records and its rules by `py
    sdk/tests/sgl_registers.py --cc gcc` (built and run on the PC, the copy of the registers in an array between
    guard words): every call of round 1 and round 2, #270's runs, and the sweeps of #380's rules, replayed in order
    from the base state, with all 144 registers compared after each, and the rotation tables in VRAM after the
    V-blank's copy: 25570 states in 69 runs (08-12-2026, Windows), #270's 5928 of 5928 among them, with no
    difference. Round 2's lines keep what the ones before them left, which 28-11's drafts of six functions hadn't
    taken into account (`scroll.c`'s header). The rotation parameter functions (#521): slRparaInitSet, slCurRpara,
    slScrMatSet (records/slScrMatSet.txt's 480 tables; the one past 2^31 without KAst, dKAst and dKAx), slScrMatConv
    (3 of the 240 cases checked, the others need slInversMatrix's #256), slKtableRA/RB, slMakeKtable (its SHA-256)
    and slMapNbg2. A number past 11FH writes nothing (docs/decisions.md). slColOffsetBUse follows #380, which its
    round 2 contradicts (set aside, with the reason). `--controls` also runs 16 copies of `scroll.c` with one rule
    broken in each, which must fail. slScrAutoDisp (#531): both of its records, every line from the base state in the
    resolution it names, forward and reversed, its return and all 144 registers; the cycle patterns' rule is SGL's
    choice within the VDP2's limits, which are Janus's `vdp2/access.h`; `--controls` runs nine broken copies of it,
    each of which must miss as many lines as scroll.md says (249, 8, 94, 239, 2010, 1594, 250, 632 and 38).
  - **event** (`event.c`, #16): all nine of event.md's functions (slInitEvent, slSetEvent, slSetEventNext,
    slCloseEvent, slExecuteEvent, slGetEvent, slReturnEvent, slGetWork, slReturnWork) and the list's five
    variables (EventTop, EventLast, EventNow, EventCount, WorkCount), in libsgl's own memory, not at SGL's
    0x060FFC00, where the start puts the master's thread-local block. Nothing starts the lists but slInitEvent
    and nothing runs them but slExecuteEvent. `py sdk/tests/sgl_events.py <reference>` runs
    `sdk/tests/sgl_events`'s 19 discs (event.md's scenarios s0 to s17 and s0 without the fill) at frame 1500 and
    finds every printed line as the test expects it: the order, the returns and the counts event.md states, and
    the rest (several `next` and counts in the runs) worked out from its rules, not recorded. It is libsgl's own
    probe, not the spec side's: that probe built against libsgl and its verdict against Sega's SGL are still to
    be run, so #16 stays open. It also has a control (s2's disc with
    its switch off) whose chips' dumps equal s2's. The same run replays `spec/sgl/records/event_open.txt` (#331's
    answers, #402) with `sgl_events/open.c`: its 22 parts, 179 tokens (the three with an entry's absolute address
    compared by their distances, as the disc lays its arrays out as the record's probe did) and 48 push lines,
    with no difference; its control, event.c with no SGL exception, differs in 11 parts and 38 push lines (the
    exceptions' own, below). s17's cycle counts are SGL's own code's and are not compared. Every list and
    free-stack operation is libtask's list over the caller's memory (`task_list.h`, #578): `event.c` hands it
    SGL's own structures and choices and does no work of its own but the exceptions below. EVENT's `work`, `next`,
    `before` and `exad` and WORK's `next` are the layout's offsets; EventTop, EventLast and EventNow its heads and
    running place; RemainEvent and RemainWork with EventCount and WorkCount, and MaxEvents and MaxWorks as their
    capacities, its two free stacks; its run goes on from the running event's own link (task_list.h, THE RUN), and
    functions with no argument and the neighbours' link writes alone (#364's s9) are its options. slInitEvent is
    `task_list_memory_start`, slGetEvent and slReturnEvent the entry take and give, slSetEvent and slSetEventNext
    the adds, slCloseEvent the unlink, the entry's give and its chain of works given back, in that order,
    slExecuteEvent the run, slGetWork the block take, slReturnWork the block give. libtask's stacks are bounded:
    a take refuses an empty stack and a count above its capacity, a give a count at or above it, and the chain
    give stops at the first block refused and returns it. The description is a constant and libtask's calls are
    inline, so each folds SGL's offsets in; the capacity's compare costs a few cycles a call (docs/decisions.md).
    **SGL's exceptions** (`SGL exception:` in `event.c`, each on top of libtask's refusal, all SGL errors: a count
    read past an array's capacity, which SGL never checks), with the parts of `records/event_open.txt` each one
    makes:
    - a take past MaxEvents (slGetEvent, slSetEvent, slSetEventNext): RemainEvent at the signed count less one,
      the count less one kept; 3 parts.
    - an event given back past MaxEvents (slReturnEvent, slCloseEvent): RemainEvent at the count's low byte, the
      count plus one in 16 bits; 3 parts and 22 push lines.
    - slCloseEvent's works past MaxWorks: the rest of the chain libtask stops at, each at RemainWork at the count
      read with no sign, each next read after its work is written; 2 parts and 8 push lines.
    - a work taken past MaxWorks (slGetWork): RemainWork at the signed count less one, its next cleared; 1 part.
    - a work given back past MaxWorks (slReturnWork): RemainWork at the signed count; 2 parts and 8 push lines.

    In all, 11 of the 22 parts and 38 of the 48 push lines. The open control is `event.c` with every exception's
    condition false: it must differ in those. s9's control drops `TASK_LIST_LINK_WRITES_ALONE` and writes
    slCloseEvent's two neighbour links side by side, the schedule a late address error lets the second one out of.
  - **the list, sprite and polygon** (`list.c`, `sprite.c`, `polygon.c`, `list_internal.h`, #271): a call takes its
    place in the frame, slSynch draws the models, sorts each window's commands and leaves the list ready, and the
    V-blank-out that follows puts it in VDP1 VRAM from table 3 on, then END, with nothing written past it. The keys,
    the near plane, the z and the coordinates that return 0, the corner a command starts at (with the four outside
    too, #386: records/list_corners_out.txt's 8191 calls; slDispSpriteHV with an angle and slPutPolygon's own rule,
    #526: records/list_corners_turned.txt's 3072 calls and records/list_corners_quads.txt's 3072 quads; the VDP1's
    part, a command started at another corner, is Janus's `vdp1/corners.h`), the windows and the limits
    of MaxPolygons, MaxVertices and SortListSize are sprite.md's. slDispSpriteHV turns by sprite.md's rule (#401)
    through liblayer2d's turned sprite (#577): `sprite_turn_fine_corners` (`liblayer2d/sprite_turn_fine.h`) with
    SGL's option, A worked out and the other corners walked by its sides, every product taken to 16.16
    (SPRITE_TURN_CORNERS_SIDES_16_16), and SGL's sine of #361 from math.c's quarter table (gamemath's at the join,
    #576), passed as the sine and cosine; the corners come back to 1/65536 of a dot, the limits are checked on them,
    and `sprite_turn_fine_dot` rounds each down to the command's dot. SGL's B at A plus the whole scaled size and
    its middle zoom point at half the size are an `SGL exception:` over the call: the texture passed one dot wider
    and taller (`SGL_HV_EXCEPTION_DOTS`). The rest of a sprite's command is liblayer2d's sprite's words (#587,
    `liblayer2d/sprite_command.h`): the texture table's entry and SPR_ATTR, which are its texture and look word for
    word, as PMOD, COLR, SRCA, SIZE and GRDA; a 16.16 position as its dot, rounded down; the scaled size, the
    texture's times the scale less 1 (ST-013-R3 Figure 6.2, p. 75); the zoom point read from dir; and the limits a
    corner must be inside. SGL's choices are passed: the window's edges with 320 dots across and 512 down past them,
    the center for a code that isn't a zoom point, and the turned sprite started on the zoom point's side
    (`SPRITE_COMMAND_START_ZOOM_SIDE`, an option of ours; the default starts at A). With angle 0 slDispSpriteHV keeps
    three `SGL exception:`s over the call: x compared by its whole part and y as it is (taken out, 12 returns in
    list_z differ), CMDCTRL's command dir's XOR 3 where ours writes the scaled sprite's 0001B, Table 6.1 (72 words in
    list_sprites), and a code in dir that isn't a zoom point kept where ours gives the center, p. 73 (56 words). What
    stays in sprite.c is SGL's: those, the size's and its sine's (over our table). A program on SGL's face links
    liblayer2d with libsgl (`saturn.cmake`). slPerspective (`perspective.c`, #506) is polygon.md's
    rule through gamemath's `math3d_view_distance_fov_calc` (#576: steps of 8, the half's tangent truncated toward
    zero), with SGL's wrong tangents above 45 degrees, 5622 of the 8193, kept over the call as the `SGL exception:`
    table `gen_tan.py` writes from `records/slPerspective.txt`; slZdspLevel takes 1 to 7. `polygon.c` has the
    flat models, in libsgl.a since `interface.json` gives Single_Plane 0 and Dual_Plane 1 (#386); only the flag's
    bit 0 counts. Its projection (through Janus's `math3d_view_point_project`, the distance's fraction cleared),
    which Single_Plane faces it draws and near and far by the face's key are polygon.md's (#386, #507). Textured,
    lit and depth-shaded faces follow polygon.md's "Options in a model", slLight and slSetDepthLimit (#386, #508):
    the texture table entry's words, each color channel moved by the light's index, and the depth's level in
    CMDGRDA with Gouraud's bit. Since #586 `polygon.c` computes none of it: a model is libmic3d's `model_draw`
    (`mic3d/model_draw.h`), handed SGL's choices as its options (the perspective with the distance whole, else the
    shift; the back by the normal times corner A, else by its z; SORT_BFR, SORT_MIN, SORT_MAX and SORT_CEN as
    the key before, the least, the greatest and the mean; the near clip as a shift of 1; slDispPolygon's faces
    all taking the first attribute), its records' layout as offsets and masks and the current matrix in
    gamemath's layout; each command goes back to `list.c`, whose corner exception runs on it. A program on SGL's
    face links libmic3d after libsgl (`saturn.cmake`). `sdk/tests/sgl_cubes` holds the discs for the judge's verdict on cubes with each
    option (`sgl_cubes.py` builds and runs them).
    `py sdk/tests/sgl_list.py` replays the records, on the PC and on the native, with no difference: their 5555
    cases as it counts them (with polygon.md's own quads, #507 and #508), 260,625 words of 20,812 commands (each
    line's command in 4 frames, the words it keeps from SpriteBuf included, #511), 25,581 colors in their order,
    50,731 values returned and 7,519 ENDs (native, 08-12-2026, #526); on the PC also the SHA-256 of `list_turns.txt`'s 65535 angles (#401),
    which the native leaves out for its time (millions of calls by halving). Its controls include slDispSpriteHV passing liblayer2d's
    default corners, and slDispSpriteHV without its exception on the size (#577), each failing in `list_turns.txt`. Left out, each counted by its reason when it runs:
    36 polygons with a point more than 512 dots out, one
    model with several colors (2 scenarios), the lists when quads pass MaxVertices (6 scenarios) and after a
    SortListSize overflow (2 frames), the 5 scenarios that stop SGL's program, how many bytes SGL writes in its own
    buffers (21 lines).
  - The other modules aren't written: peripheral, print, sound, cd and cinepak. Most of their functions have no
    record (#250, #251, #252).
