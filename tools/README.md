# tools

The programs the SDK's build runs on the PC. They are plain C11 with no dependencies, so they build
the same on Windows, Linux and macOS, and the build of a game needs no shell.

| tool | what | replaces |
|---|---|---|
| `satdisc iso [--full-names] [--order <list.txt>] <cd-dir> <IP.BIN> <out-dir> <name>` | the disc image (ISO 9660 level 1, IP.BIN in the system area; folders, and names that aren't 8.3 in a Joliet tree, #195); with `--full-names` the primary volume holds full ISO 9660 names, up to 31 characters with the '.', cut as SaturnRingLib's `xorrisofs -full-iso9660-filenames` cuts them (#248, `docs/decisions.md`); with `--order` the files the list names, a path of the disc a line, go right after the program and in that order (#912, `saturn_add_disc`'s `DISC_ORDER`) | libyaul's `make-iso` (a shell script around xorriso) |
| `satdisc cue <image.iso> [<track.bin>...]` | the cue sheet beside the image: the data track, then the audio tracks in the order given, each the name of a file beside the image (#1116) | libyaul's `make-cue` (a shell script) |
| `satdisc track <audio> <track.bin>` | an audio track's file for the cue: 2 seconds of silence (the pregap the cue gives it), the audio as it is (16-bit stereo at 44,100 Hz, little-endian, left first, alone or in a WAV, #494), its last sector padded with silence; `saturn_add_disc`'s `AUDIO_TRACKS` runs it (#177) | |
| `satdisc kit <kit-directory> <lines.txt>` | a disc kit's `image.txt` (`disc/satdisc_iso.h`, "A disc's kit") from those lines, with every file of the kit, its size and its CRC-32 (#1103); `saturn_add_disc`'s `<name>_kit` runs it | |
| `satasset rgb555\|pal4\|pal8\|tile4\|tile8\|sprite4\|sprite8\|sprite16 <in.png> <out.c> <out.h> <symbol> [--cell 8\|16] [--no-flip] [--map <name> <in.png>]... [--frame WxH]` | a PNG as the RGB1555 words the VDP draws (#33), or as a 16- or 256-colour bank: 4- or 8-bit indices, rows in order, the left pixel in the high nibble, and the palette words, index 0 the transparent code (#83); a VDP2 tile set, each tile kept once, and its map as two-word pattern names, and with `--map` one more map for each other picture, `<symbol>_<name>_map`, over that one set, its tiles and palettes the ones of all of them (#1077; `--layer` and `--level` after a `--map` are its picture's), or a sheet's frames as VDP1 characters padded to 8 dots, with their bank (#129); in a C array and its header; `saturn_add_asset` runs it | libyaul's `satconv` (GPLv3, not copied); PNG read by stb_image (public domain, `third_party/stb`) |
| `satasset <format> <map.tmj\|map.tmx\|file.ldtk\|sprite.aseprite> <out.c> <out.h> <symbol> [--layer <name>] [--level <name>] [--plane 1x1\|2x1\|2x2] [--depfile <path>] ...` | the same formats from the file of the editor (#691, `asset/editor.h`): a Tiled map's or an LDtk level's tile layers, all the visible ones as the editor draws them or the one named, and an Aseprite sprite's frames, one under another; what it makes is what the PNG of the same picture gives, but for an indexed sprite's palette, which keeps its order. `--plane` (a PNG takes it too) refuses a map larger than that many pages. What isn't in the output (a layer's opacity, tint or offset) is said on stdout; what can't be read (an infinite or isometric map, zstd, blend modes, tilemap layers) is an error | our own readers, written from the formats' public descriptions; JSON by cJSON (`third_party/cjson`), deflate by stb_image |
| `satasset objects\|grid <map.tmj\|map.tmx\|file.ldtk> <out.c> <out.h> <symbol> [--layer <name>] [--level <name>]` | a map's object layers or a level's entities as a table of a struct with their custom properties as fields; a layer of numbers, LDtk's IntGrid or a Tiled layer's tile numbers (its tiles' classes are the names), as bytes, `[y][x]` (#691, `asset/editor_out.c`) | |
| `satasset animation <sprite.aseprite> <out.c> <out.h> <symbol> [--hz 50\|60]` | a sprite's tags as libgame2d's `Animation`: direction, repeats and each frame's milliseconds in frames of the screen, the running total rounded so an animation is as long as the editor's to half a frame (#691) | |
| `satasset font <sheet.png> <chars.txt> <out.c> <out.h> <symbol> [--glyph <w>x<h>] [--widths]` | a sheet of glyphs (8x8 by default; any multiple of 8 dots wide up to 248 and up to 255 high, #695), cut as sprite4 cuts one, and the UTF-8 file of its characters in the sheet's order, as a font: the glyphs (`<symbol>[]`, each a VDP1 sprite and one or two VDP2 characters), their bank, the code points ascending with each one's glyph (`<symbol>_chars`, `<symbol>_char_glyphs`) and with `--widths` each glyph's columns up to its rightmost dot (#38, `asset/chars.c`) | |
| `satasset font <font.bdf\|font.ttf\|font.otf> <chars.txt> <out.c> <out.h> <symbol> [--glyph <w>x<h>] [--widths] [--size <dots>] [--levels 2\|16] [--threshold <1-255>]` | a font file as the same font: a BDF font's bitmaps as they are, a TrueType or OpenType font rasterized at `--size` dots to the em, 16 levels of coverage or 2 at a threshold; every glyph on the font's baseline (`<SYMBOL>_BASELINE`) with the pen `<SYMBOL>_ORIGIN_X` dots into it, in the smallest cell that holds them or the one `--glyph` asks for, and with `--widths` each glyph's advance as the file gives it; refused, naming the character, when the font has no glyph for it, a glyph doesn't fit, or the font is past a VDP1 character or VDP1 VRAM (#695, `asset/fontfile.c`) | stb_truetype 1.26 (public domain or MIT, `third_party/stb`), the rasterizer; FreeType (not used: one file, no build of its own) |
| `satasset strings <chars.txt> <out.c> <out.h> <symbol> <language.po>...` | a game's strings, one gettext PO file per language, each msgid a string's name and its msgstr the text, as one table of UTF-8 strings (`<symbol>[<SYMBOL>_LANGUAGES][<SYMBOL>_STRINGS]`, `<SYMBOL>_LANG_<NAME>` by the file's name, `<SYMBOL>_STR_<KEY>`) and `<symbol>_console`, the game's language for each of the console's (ISO 639-1 file names); refused when a string has a character the font's characters file lacks, naming the file, line and code point (#38, `asset/po.c`) | gettext's msgfmt (not used: our own reader of the PO format) |
| `satasset characters <out.txt> <language.po>... [--with <chars.txt>] [--encoding utf-8\|shift_jis]` | the characters the strings of those PO files use (and the ones in `--with`), once each, as a characters file: what `font` and `strings` take, so a font file with thousands of characters gives a font of the few hundred the text needs. A sheet's font takes it in `--only`. `--cache <glyphs>` in `font` lets a font past VDP1 VRAM through, to be drawn from liblayer2d's `text_cache.h`, and in `strings` refuses a string with more different characters than that, naming it. PO files whose header says `charset=Shift_JIS` are read as Windows' code page 932, and `--encoding shift_jis` reads a characters file so; what is written is UTF-8 (#696, `asset/sjis.c`) | the table of `asset/sjis_table.inc` is written by `sjis_table.py` from Python's `cp932` codec |
| `satasset mesh <in.obj\|in.gltf\|in.glb\|in.dae> <out.c> <out.h> <symbol> [--depfile <path>] [--sort <type>] [--sort-material <material> <type>]... [--colors rgb\|16\|256] [--colors-material <material> <mode>]... [--optimize none\|pair\|merge] [--optimize-material <material> <level>]... [--warp <pixels>] [--bake] [--bake-bend <degrees>] [--bake-density <dots>] [--lamps <file>] [--level-faces <count>[,<count>]...] [--level-error <dots>] [--frame <file>]... [--animation <name>] [--animation-frames <count>] [--frame-bits 8\|16] [--frame-normals all\|points\|faces\|none] [--view <file>] [--fixed] [--decisions <file>\|--no-decisions] [--costs <file.json>] [--max-faces <count>] [--max-ms <ms>] [--sheet <file.png>]` | a Wavefront OBJ model, coloured by its MTL materials, as libmic3d's mesh: fix16 points, polygons, one VDP1 polygon attribute and one normal a face (`<symbol>_polygon_normals`, for flat lighting, #618), the model's normals, and the sphere round its points (`bound`, by which libmic3d leaves out a mesh out of view, #870); a face of a material with `map_Kd` as a distorted sprite of the rectangle its `vt`'s name, cut from the picture as an RGB character (`<symbol>_characters`, `<symbol>_textures`, #140); the depfile lists the MTL files and pictures read (#85, `asset/model.c`); or a glTF 2.0 model, the triangles of its default scene through its nodes' matrices, coloured by `baseColorFactor` or with a `baseColorTexture` whose triangles all pair (#699), into the mesh its OBJ export gives, the depfile listing its buffers and pictures (#141, `asset/gltf.c`); in as few VDP1 commands as it goes (#699, `asset/mesh_opt.c`, which states the limits): pairs of triangles into quads, a textured one only when its picture stays within `--warp` pixels, 0.5, of where the triangles put it, flat quads of one plane merged, up to 16, and the faces ordered so that neighbours share points; `--optimize pair` doesn't merge, and `none` writes a command a face as the file has them, which `--optimize-material` says of one material; with `--bake`, a character drawn for each textured face whose texture coordinates are no rectangle's, a lone triangle too, instead of refusing the model (#699, `asset/mesh_bake.c`): two textured triangles then pair with any coordinates when they are bent by `--bake-bend` degrees at most, 20, in every frame of an animated model, the least bent first, and what can be cut from the picture still is; a drawn character has as many dots as the picture has there, or `--bake-density` a unit of the model at most, which is what makes a model with a large picture fit in VDP1 VRAM, and the tool prints how many characters it drew, their bytes and their dots a unit; every face sorted by its centre (`SORT_TYPE_CENTER`) unless `--sort` names another of libmic3d's sort types for the mesh, or `--sort-material` one for a material's faces (#894); with `--colors`, or `--colors-material` for a material, the characters in 16 colours, 4 bits a dot and a lookup table after them, or in 256, 8 bits a dot and one colour bank for the model (`<symbol>_palette`), each colour the picture's where they fit and the nearest of a table made for them where they don't (#704, `asset/colors.c`); with a light, a glTF's `COLOR_0` or the lamps of `--lamps`' file with the shadows of the model's own faces (#957, `asset/lamps.c`), a Gouraud table for each face whose corners need one, equal ones shared (`<symbol>_gourauds`, which the program copies to VDP1 VRAM and names with `gst_set`); the lamps that name a group have lookup tables of their own for the 16-colour faces they light (`<symbol>_lamps_<group>`), so that `lamp_group_set` turns them up, down and off by writing a number of words the mesh's header says (#1010); with `--level-faces`, the model's levels of detail (#1015, `asset/mesh_levels.c`, which names the published method and says what a level keeps and gives up), each of that many faces at most, on the same points and characters, in the `mesh_levels_t` `<symbol>_levels` that `render_levels_xform` takes, each drawn from the size at which it is `--level-error` dots, 1, off the model; a count the model can't get to is an error that says the fewest it can; or a COLLADA 1.4 or 1.5 model (#1047, and with a skin and the animations of its joints, #1088; `asset/dae.c`, which states what it reads and refuses the rest naming the file and the element, over `asset/xml.c`, a reader of the XML such a file has and of no document type nor external entity); with `--frame`, a file a frame after the input, or `--animation`, a glTF's animation of its nodes, morph targets and bones (#1084: each point goes by its joints' matrices, as much as it weighs on each; weights that don't add up to 1 and a joint the skin doesn't have are refused by the vertex's number) or a COLLADA's of its bones (#1088, whose weights are made to add up to 1), a model animated by its points (`asset/mesh_frames.c`): the first frame's faces, colours and pictures, and for each frame its points and normals in `--frame-bits`, 16, a number, as the `mesh_frames_t` that `render_frame_xform` and `render_between_xform` take. A frame of other triangles is refused with its file and the face; a point is one in every frame or two in all of them, so a hard edge's corners stay apart while the points' normals are written (`--frame-normals`); faces are paired where they pair in every frame, never merged; and the tool prints the bytes of a frame and how far a coordinate comes back from the file's. With `--view <file>` the model is seen from the side the file says (#1048; `mesh_view.c`), and `--fixed` writes the faces that show from there, back to front and lit, a list a frame in `<symbol>_fixed`, for `render_fixed_xform`: the tool prints how many of the faces each has, how many cover each other in a ring and how many dots of the pictures aren't the nearest face's; what a person decided of the model, in the text file `<in>.decisions` beside it or in `--decisions`' (#1049, `asset/mesh_decide.c`), applied over the model as its tool exported it: pairs joined, quads split, faces deleted, coloured or added, points moved and welded; the format is in [`model/README.md`](model/README.md), and a decision the model no longer has a place for is named with its line. It always says what the model is estimated to cost (#1050; `mesh_cost.c`): its memory and, with `--view`, each frame's commands, dots and time of the VDP1 and of the master SH-2, from measured figures alone; `--costs` writes that as JSON, and `--max-faces` and `--max-ms` fail with the frame and its figures when the model goes over; `model_cost` (`model.h`) gives another tool the same figures. `--sheet`, with `--view`, writes a PNG to compare by eye (#1051; `mesh_sheet.c`): some frames of the model as its file has it, with its decisions, beside the same drawn converted, and from its lists with `--fixed` | our own readers, written from the OBJ and MTL statements and the Khronos glTF 2.0 specification; the glTF's JSON read by cJSON (MIT, `third_party/cjson`) |
| `satasset bones <in.gltf\|in.glb\|in.dae> <out.c> <out.h> <symbol> [--scale <units>] [--rate <frames>] [--step <n>] [--animation <name>]... [--darkest <shade>] [--lost <part>] [--shape <material> <shape>]... [--warp <pixels>] [--depfile <path>]` | a glTF's or a COLLADA's (#1088) skin as `mic3d/bones.h`'s mesh of bones (#1173): each point with the joint that weighs most on it, faces and pictures as `mesh` makes them, a ramp of shades a colour and a palette for each two shades of 4-bit characters, every animation's frames; `--disc` too. When it and when `mesh`'s `mesh_frames_t`: the janus skill's `models.md` | `asset/bones_mesh.c`, over `gltf.c`, `dae.c` and `model.c` |
| `satasset pcm <in> <out.c> <out.h> <symbol> [--rate <hz>\|auto] [--loss <dB>] [--silence <dB>] [--loop <first>] [--channels 1]` | a mono 8- or 16-bit WAV, or with `--channels 1` any sound `qoa` takes (converted to mono 16 bits, #50), as the two's complement samples the SCSP reads, with the OCT and FNS that play it at its rate (#84, `asset/pcm.c`); with `--rate`, at the lowest rate that keeps it (below, #974, `asset/rate.c`) | our own reader, written from the WAV's RIFF chunks |
| `satasset song <in.mid> <out.c> <out.h> <symbol> --soundfont <in.sf2> [--driver <driver.bin>] [--rate <hz>\|auto] [--loss <dB>] [--silence <dB>]` | a Standard MIDI File and its instruments in a SoundFont 2 as the song image Janus's 68000 sound driver plays (`scsp/song.h`): every note's zones, pitch (OCT/FNS), level (TL), place (DIPAN), volume envelope (AR, D1R, DL and RR from the zone's attack, decay, sustain and release, by the console's measured rates, #202) and voice worked out, its times in samples through the tempo map, the samples the notes play; warns, with the numbers, when the song needs more than 32 voices at once or more sound RAM than the driver's image leaves, and says what of the files it doesn't carry; with `--rate`, each instrument's sample at the lowest rate that keeps it, its notes at the pitch they had (below, #974) (#107, `asset/song.c`, `song_build.c`, `smf.c`, `sf2.c`) | our own readers, written from the SMF 1.0 and SoundFont 2.01 specifications |
| `satasset song <in.mod\|in.xm\|in.s3m\|in.it> <out.c> <out.h> <symbol> [--voices <1-32>] [--driver <driver.bin>] [--rate <hz>\|auto] [--loss <dB>] [--silence <dB>]` | a tracker's module as the same song image: played tick by tick here, its rows and effects become the driver's key ons, pitches and levels; an effect the image doesn't carry, a channel past `--voices` and a sample a slot can't play are refused, naming the order, pattern, row and channel, or the sample (`sdk/README.md` lists the effects) (#707, `asset/module.c`, `module_song.c`) | our own readers and player, written from the formats' descriptions and measured against libopenmpt's render (`tests/satasset_module.py`) |
| `satasset qoa <in> <out.qoa> <out.h> <symbol> [--rate <hz>] [--channels 1\|2] [--wav <decoded.wav>] [--pcm <encoded.wav>]` | any sound as a QOA file for libcodec (`codec/qoa.h`, #50): a WAV of any integer or float PCM, or through ffmpeg whatever it reads (MP3, Ogg, FLAC, the sound of an MP4), resampled down to 44.1 kHz or `--rate`, mixed to `--channels`; the header has its rate, channels, samples, size and the OCT and FNS that play it, and the line on stdout its bit rate and signal to noise ratio. Each file is decoded by QOA's reference decoder and by libcodec's, which must agree. `--wav` and `--pcm` are the two sides of a listening test (`asset/qoa.c`, `asset/audio.c`) | our own reader and resampler; QOA's reference encoder, Dominic Szablewski, MIT (`third_party/qoa`) |
| `satasset pcmfile <in> <out> <out.h> <symbol> [--bits 8\|16] [--rate <hz>] [--channels 1\|2] [--wav]` | any sound `qoa` takes as a file of samples that libcodec plays from the disc with nothing to decode (`codec/stream.h`, #1265), raised to full scale; the header says the TL that takes the raise back | our own |
| `satvideo encode <video> <out.svid> [--size WxH] [--fps N[/D]] [--format p8\|rgb555] [--rate KB] [--jobs N]`, `satvideo decode\|info\|fuzz <file.svid>` | any video ffmpeg reads as a video file for libcodec (`codec/video.h`, #50): fitted into a 4:3 screen, 320x224 at 15 frames a second in 256 colours at 170 KB a second unless it says otherwise (it warns when the picture and the sound leave a 2x drive less than 5 % of its 117.9 sectors a second, #985), its sound in QOA frames beside the pictures of its time; the same frames give the same bytes on every platform and with any number of threads (`--jobs`, one a core by default, #987). `decode` gives the frames and each one's hash, `fuzz` decodes damaged copies with guards around the frames; `saturn_video_file` runs `encode` (`video/`) | our own codec, made for the SH-2's integer unit and the VDP2; QOA's reference encoder, Dominic Szablewski, MIT (`third_party/qoa`) |
| `satasset --disc <any of the above but strings and qoa>` | the same conversion as a file for the disc (#913): `<out.c>` is the file, the C's arrays one after another in the SH-2's bytes, and the header has each array's place and size and a function that gives it from where the file was read; `saturn_asset_file` runs it (`asset/disc.c`) | |
| `satasset --reload <a picture's format or font>` | the same C and header, with arrays the program can write again and `<symbol>_reload` for the PC link's server, and the bytes `janus reload` sends in `<out>.bin` (#28); `saturn_add_asset(... RELOAD)` runs it. `--reload`'s and `--disc`'s headers have `<SYMBOL>_LAYOUT`, a CRC-32 of the rest of the header (`asset/disc.c`) | |
| `satdsp asm <in.dsp> <out.c> <out.h> <symbol>` | an SCU DSP program, in the SCU User's Manual's mnemonics (one command a line, an operation command's ALU operation and bus transfers together; labels, names, expressions, `ORG`, `DW`), as the 32-bit words `scu_dsp_program_load` takes: `<symbol>[<SYMBOL>_WORDS]`, and each label's address as `<SYMBOL>_<LABEL>`, what the DSP's program counter is set to (labels that would give the same macro, or the header's own, are refused, #370); `saturn_add_dsp_program` runs it. `satdsp bin <in.dsp> <out.bin>` writes the words alone, `satdsp list <in.dsp>` each command's address and word beside its line, and `satdsp dis <in.bin>` disassembles a program's words into text that assembles back into them (#49, `dsp/dsp_asm.c`, whose header has the language; `dsp/dsp_dis.c`, which `emu/` compiles too; `dsp/dsp_isa.h`, every field and code with its page) | Sega's DSP assembler (not used, not read): our own, written from the SCU User's Manual's command pages (ST-97-R5-072694, chapter 4) |
| `satscsp asm <in.scsp> <out.c> <out.h> <symbol>` | a program of the SCSP's DSP, a step a line, as the parts of `scsp_dsp_program_t`; `saturn_add_scsp_program` runs it; `satscsp list <in.scsp>` each step's words, COEF, MADRS and the counts (#1240, `scsp_dsp/README.md` has the language and the checks) | Sega's DSP tools (not used, not read): our own, from the SCSP User's Manual's registers and the native emulator |
| `janus new <folder> [--title <text>]` | a project from the installed template, with the presets that point at this Janus | |
| `janus --version` | the tool's version and the SDK's it came with, `janus 0.4.1, Janus SDK 0.1.0`: the SDK's is `sdk/CMakeLists.txt`'s `project(janus VERSION ...)`, the version the package is named by (#737) | |
| `janus release [<project folder>] [--config <emulator.ini>] [--out <folder>] [--saroo <name>] [--no-build]` | a project's release disc: built, checked against what the console asks of a disc, run to the project's expected frame, and written with the folder for a SAROO (#440, [its page](../sdk/docs/guides/release.md)) | |
| `janus release --disc <cue>`, `janus release --list` | the same requirements on any disc, writing nothing; the list, with the source of each | |
| `janus update [--check] [--version <x.y.z>] [--from <package> [--sha256 <sum>]] [--url <address>]` | a newer release beside this one, made the current one (#43, below) | |
| `janus rollback`, `janus use <x.y.z>`, `janus versions` | the version before, an installed one, the list | |
| `janus migrate [<project folder>] [--from <x.y.z>] [--dry-run]` | a project onto this version: what changed between the two, from `share/janus/CHANGELOG.md`, against its sources | |
| `janus pin [<x.y.z>] [<project folder>]` | the version a project is built with (`janus-version.txt`), and this computer's files pointed at it | |
| `janus reload [<project folder>] [--preset <name> \| --build <folder>] [--program <name>] --port <port> [--speed <bits/s>] [--wait <seconds>] [--once]` | a running program's assets, converted and sent over the serial line as their files change (#28, `docs/pc-link.md`); `--port` is a serial port or `tcp:<port>` for the emulator's, and `SSUSB_SERIAL_PORT` and `SSUSB_SERIAL_SPEED` stand for `--port` and `--speed`; `--once` sends them all and ends (`janus/reload.c`, `janus/link.c`, `janus/port.c`). It prints the program's log meanwhile (#1080) | |
| `janus log --port <port> [--speed <bits/s>] [--wait <seconds>] [--once]` | the log and stdout of a program with the PC link's server open (#1080), as text, until it is stopped; `--once` prints what there is | |
| `janus run --mcp --port <port> [--speed <bits/s>] [--wait <seconds>] [--files <folder>]` | an MCP server on stdin and stdout for the program a real console runs, with the names and the answers of the emulator's tools (#900, `docs/pc-link.md`, section 9; `janus/console.c`). `screenshot` composes the console's frame on the PC, in the modes section 9 lists (#1090, `janus/picture.c`). The files it is asked to read or write are inside the project's folder, or `--files` | |
| `janus add <library> [<project folder>]` | one of Janus's optional libraries into the project's `saturn_add_disc(... LIBRARIES ...)` | |
| `satsym build <program.elf> <table> [--root <dir>]` | the symbol table a program carries for its crash screen (#25): its functions, their source lines and how to unwind them, from the ELF's symbols and DWARF, with the functions inlined at each address (`.debug_info`, #398); `verify` checks a table against its ELF and `lookup` reads one the way the console does. `satsym embed <program.elf> <program.bin> [--root <dir>]` puts the table in the program's binary, after the program: `saturn_add_disc`'s `CRASH_SYMBOLS` runs it. The binary starts at the program's code, not at low work RAM's or an overlay's, which the binary leaves out, and the table names no function of an overlay's: they share one region's addresses (#905) | |
| `satsym size <program.elf> [--assets <list>] [--budget <memory>=<bytes>[K\|M]]... [--top <n>] [--diff <older.elf>] [--tsv] [--quiet]` | what a program takes of each memory (#692): the work RAMs by section, function, variable and source file, from the ELF, its DWARF and the link map beside it, every byte of them; the VRAMs, the colour RAM, sound RAM and the disc from the list of assets and files `saturn.cmake` writes (`<name>.size.txt`); fails when a budget is passed, naming the five biggest; `--diff` says what changed from an older build. The `<name>_size` target and `saturn_budget` run it (`sym/size.c`) | |
| `satsym program <program.elf> <program.bin> <out.PRG>` | a program as another one of its disc starts it (#1138): the binary without its longest run of zeros, behind a header that says where it loads and starts and its CRC (`sdk/janus/libjanus/kernel/sys/program/program_file.h`). `saturn_add_disc`'s `PROGRAMS` runs it | |
| `satsym order <program.map> <trace>... --out <file> [--slave <trace>]... [--overlay <NAME> <file>]... [--master-weight <n>] [--slave-weight <n>] [--functions <n>] [--steps <n>] [--starts <n>]` | the order of a program's functions that misses the SH-2's cache least (#703), each CPU's traces in a cache of its own, and an overlay's functions in a file of their own: it simulates the 4 KB of cache over traces of what the program read, with the functions at other addresses, and writes the best order it finds as ld's section ordering file, for `saturn_add_disc`'s `FUNCTION_ORDER`. `sdk/tests/function_order.py` makes the traces and runs it. The same traces give the same file; three traces of a field take some 80 s (`sym/order.c`) | |
| `satmodel [options] <model> [satasset mesh's options]` | the model editor (#1049): a model beside what the Saturn draws of it, in a window or to PNG files, over `satasset mesh`'s own conversion; built with `-DSATURN_MODEL_EDITOR=ON` ([`model/README.md`](model/README.md)) | chevoz's VDP1 draws it (GPL v2 or later, `emu/`); SDL 3 (zlib) and Dear ImGui (MIT), `emu/third_party` |
| `satpack rle\|lz77\|huffman\|prs\|lz4\|lzsa2 <in> <out>`, `satpack file <in> <out>` | a file compressed for the disc in one of the formats #34 measures, the stream alone (no header); `file` writes the packed file `fs_load()` reads, the stream in the one format `sdk/janus/libbcl/fs_pack.h` names behind its 16-byte header, as `saturn_add_disc`'s `COMPRESSED` runs it; `satpack overlay <image> <build-id note> <out>` fills an overlay's 32-byte header (`sdk/janus/libjanus/kernel/mm/overlay_file.h`, #905), which the link wrote with its magic, version and index, with the CRC-8 of the rest, the file's size and the program's build id from its `.note.gnu.build-id`, as `OVERLAY_REGION` runs it; every stream is decoded back with libbcl's decoder, the one the SH-2 runs, compiled here as it is, and one that doesn't give the input back, or writes past it, is refused (`pack/satpack.c`; `file`'s packing is `pack/pack_file.c`, which the disc maker compiles too, installed with libbcl's and LZ4's files in `share/janus/pack`, #1101) | libbcl's `sdk/janus/tools/bcl` programs, which only make built (moved to `pack/bcl`); LZ4 1.10.0's HC compressor (BSD-2-Clause, `third_party/lz4`), LZSA 1.4.1's compressor (zlib, its match finder CC0, libdivsufsort MIT, `third_party/lzsa`) |

**A sample at the lowest rate that keeps it** (#974). Sound RAM is 512 KB, and a sample is often recorded at a rate its
content doesn't use. `satasset pcm` and `satasset song` take:

- `--rate auto`: the lowest of the sample's rate, a half and a quarter of it that loses less than `--loss <dB>`
  (default -34). The loss is the energy that rate can't hold beside the whole sample's: the sample taken down and up
  again by the tool's resampler, and what didn't come back. `--rate <hz>`: the most the rate may be, whatever it loses.
- `--silence <dB>`: a sample that plays once ends at the last sample that isn't under this level, in dB under full scale.
  Default -60 with `--rate`; alone, it only cuts. A looped sample isn't cut: it ends at its loop's end.
- `--loop <first>` (`pcm`): the first sample of the loop the program plays, up to the last one. Without it the loop is the
  WAV's own (its `smpl` chunk's); a song's are the SoundFont's. A loop keeps its pitch: as many turns of it as make a whole
  number of samples at the new rate, or the sample stays at its rate.

With none of them the samples are the source's as they are. With any, a line on stdout says each sample's rate in and
out, what it lost, what the lower rates it didn't take would have, and its bytes before and after, for the author to judge
and listen:

```
satasset: engine.wav: pcm, 5512.5 Hz (from 22050 Hz), -43.0 dB lost, 11026 bytes (from 44100)
satasset: crowd.wav: pcm, 22050 Hz kept (5512.5 Hz: -1.2 dB lost; 11025 Hz: -2.9 dB lost), 44100 bytes (from 44100)
```

`SOURCE_DATE_EPOCH` fixes the image's dates, so two builds of the same game give the same image.

The image itself is built by `disc/satdisc_iso.c` (`satdisc_iso.h`), apart from the command line (#70): it writes
the sectors to a file or hands them to a sink, so the emulator (`emu/`) builds the same image in memory from a disc
folder. It stays MIT; `emu/` compiles it as it is. The audio tracks' files and the cue are functions there too
(`satdisc_track_file`, `satdisc_cue_file`; `satdisc track` and `satdisc cue` call them), and so is the image of a
disc's kit (`satdisc_kit_image`, #918): the install puts `satdisc_iso.c` and `satdisc_iso.h` in `share/janus/disc`
for a game's disc maker, a program of the PC that compiles them in (`sdk/README.md`, `PLAYER_FILES`). `disc/check_disc.py`
reads a disc back, cue, tracks and files, and compares it with the folder it was made from.

`maker/` is that disc maker, for any game made of a ROM (#1099): its window, its console, the ROM's check and the disc's
making, in sources a game compiles with its own declaration ([`maker/README.md`](maker/README.md)).

Paths may hold any letter (#1094). On Windows `satdisc` and `janus` take them on any version; the other tools and a game's
disc maker make their code page UTF-8 (`utf8.manifest`), which Windows 10 1903 and later honours.

## Building

```
cmake -S tools -B build/tools
cmake --build build/tools --config Release
```

The SDK finds them through `SATURN_HOST_TOOLS` (a CMake variable or an environment variable).

The build writes `host_tools.sources` beside them (#736, `cmake/sources_stamp.cmake`): every file the tools were
compiled from, `sdk/janus`'s included, with its SHA-256, and the SDK version `janus --version` prints. The SDK's
configure, in this repository, checks it against its own tree and stops, naming the files that differ, when the tools
were built from another tree or before a change to their sources: a worktree pointed at another tree's tools ran an
older satasset that took a `.bdf` font for "unknown image type". Build the tools again and configure again.
`emu/` writes the same stamp for the headless, `chevoz_headless.sources`, which the SDK's frame checks warn about
(#748). Outside the repository (an installed Janus) there is nothing to check against.

## Installing

Into the same folder as the SDK ([`../sdk/README.md`](../sdk/README.md)), after the build:

```
cmake --install build/tools --config Release --prefix <folder>
```

`janus` finds the template from where it sits: `<folder>/bin/janus` reads `<folder>/share/janus/template`.

## The updater

`janus update` (`janus/update.c`, #43) keeps the versions side by side in the folder the packages are unpacked in:

```
janus-0.2.0-linux-x64/      a package, as it was unpacked: never changed
janus-0.3.0-linux-x64/
janus-current/current.txt   the current one's folder name, and the one before: this is what an update changes
janus-current/bin/          on the PATH: a launcher for each program, which runs the current version's
janus-current/part/         an update under way
```

Each step leaves something that works: the package is downloaded and checked, its entries' names are checked before any is
unpacked, it is unpacked in `part/`, every file is checked against its MANIFEST.json, its `janus` is run, the folder is
moved to its place, and one rename of `current.txt` makes it the current one. A launcher is written once and never replaced,
since Windows doesn't let a program that is running be written. The names in `current.txt` have no path, so the
folder can be moved. The download and the unpacking are the package's own `cmake`'s.

A release holds, beside its packages, what `janus update` reads:
[`package/release_info.py`](package/README.md#what-janus-update-reads-43) writes it. `--url` or `JANUS_UPDATE_URL` names a mirror of
the releases with the same layout: `latest/download/janus-release.json` and `download/v<version>/<file>`, by https, file, or
http on this computer. The SHA-256 finds a download that is cut, damaged or changed on its way; it comes from the
same release as the package, so it says nothing against someone who can write in the release.

Only a package can be updated: a Janus installed from the repository has no MANIFEST.json, and is updated by building
it again.

## Tests

With Python 3 (`py` on Windows, `python3` elsewhere):

```
python3 tools/tests/satdisc_test.py <satdisc>
python3 tools/tests/disc_maker_test.py [--sdl <SDL 3's source>]
python3 tools/tests/satasset_test.py <satasset>
python3 tools/tests/satdsp_test.py <satdsp>
python3 tools/tests/satvideo_jobs.py <satvideo> [--against <another satvideo>]
python3 tools/tests/host_names_test.py <tools build folder>
python3 tools/tests/janus_test.py <janus>
python3 tools/tests/reload_test.py <janus> <satasset>
python3 tools/tests/console_files_test.py <janus>
python3 tools/tests/release_test.py <janus>
python3 tools/tests/sources_stamp_test.py [<tools build folder>]
python3 tools/tests/satsym_order.py <satsym>
python3 tools/tests/mesh_decisions_test.py <satasset>
python3 tools/tests/satmodel_test.py <satmodel> <satasset>
python3 tools/tests/satsym_test.py <satsym> <toolchain prefix, e.g. .../bin/sh2eb-elf-> [<elf>...]
```

`satsym_order.py` checks `satsym order` on a map and a trace it makes, whose misses are known by arithmetic: five
functions on the same lines of the cache, which miss every time round apart and once together.

`satsym_test.py` compares satsym, at every address of every function, with binutils' `addr2line` and
`readelf` from the SH-2 toolchain, and skips (exit 77) without it. The functions inlined at each address (#398),
`lookup`'s last column, are compared with `addr2line -f -i`'s frames; its control zeroes the table's inline rows.
On a program of the SDK (an LTO link) the Windows build of binutils 2.44's `addr2line` is not a reference: on
hello it gives other frames than its Linux build at 66 of 23,084 addresses, and another set again when the same
addresses are asked in another order; its Linux build and `llvm-symbolizer` agree with satsym at all of them,
and on Linux `satsym_test.py` passes on hello.

`release_test.py` gives `janus release --disc` discs it writes field by field: some that keep every requirement, and for
each requirement the ones that break it alone, which have to fail on its line and on no other (#440). It also compares the
table of [the release's page](../sdk/docs/guides/release.md) with `janus release --list`. It needs no BIOS: what the console's
own does with such discs is `sdk/tests/release.py --boot`.

`satvideo_jobs.py` encodes clips it makes with 1 to 61 threads and compares the files byte for byte (#987). The sample's
8 s of video took 31.1 s with one thread, 10.3 with 4, 6.3 with 8 and 5.9 with 32 (a PC of 32 logical cores, 24-12-2026).

`host_names_test.py` runs satasset, satdsp, satscsp, satpack, satsym and satvideo in a folder named in Japanese and in a plain one, and
compares what they write (#1094).

`update` is janus's updater on releases made there, with a server on 127.0.0.1 (#43), and `janus_test.py`. It takes some
three minutes: an update is cut at each of its fifty steps. `sdk/tests/ci_checks.py` runs it, as below, with
`dwarf_line`.

`dwarf_line` is satsym's `path_absolute` on names that end where the readable memory ends (#916): a byte read past one
stops it on any system. Its control is the function as it was before #916. `sdk/tests/ci_checks.py` runs it with the
SDK's ctest projects.

```
cmake -S tools/tests/dwarf_line -B build/dwarf_line
cmake --build build/dwarf_line --config Release
ctest --test-dir build/dwarf_line -C Release --output-on-failure
```
