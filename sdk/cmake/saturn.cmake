# Name:         saturn.cmake
# Description:  saturn_add_disc(): a Saturn program and its bootable disc image, as libjanus's make
#               files make them (build.pre.mk, build.post.bin.mk, build.post.iso-cue.mk, make-ip),
#               with no shell, and it links a program's files as they are, as libjanus's
#               BUILTIN_ASSETS (bin2o) links them; saturn_add_program(): the same program stopped at
#               its binary, as build.post.bin.mk stops; both take a program's own specs and linker
#               script (SH_SPECS); saturn_add_asset(): a source asset the build converts into the program;
#               saturn_add_dsp_program(): an SCU DSP program the build assembles into the program (#49);
#               saturn_add_scsp_program(): an SCSP DSP one (#1240);
#               saturn_target_compile(): an outside library's targets compiled as a program's sources (#500);
#               saturn_add_overlay(): a program's code overlay, read from the disc into its region (#905);
#               PROGRAMS: a disc with several programs, one started by another (#1138);
#               PLAYER_FILES: a disc a player's tool finishes, and its kit (#918);
#               saturn_add_model_cost(): a disc that measures a model (#1048);
#               saturn_budget(): the most a program may take of each memory, and its <name>_size target (#692).
# Version:      0.58.0
# Created:      17-11-2026
# Modified:     31-12-2026 (0.58.0: saturn_pcm_file, #1265); 31-12-2026 (0.57.0: the path of an overlay's file, saturn_overlay_file, #1267); 30-12-2026 (0.56.0: saturn_add_scsp_program, #1240); 30-12-2026 (0.55.0: an overlay waits for what makes the project's own headers, #1232); 30-12-2026 (0.54.0: an overlays' program has the same build id, and a test's assert of the repository the same __FILE__, at any path, #1228); 30-12-2026 (0.53.0: a mesh's textured faces with a character drawn for each, BAKE, BAKE_BEND and BAKE_DENSITY, #699); 29-12-2026 (0.52.0: an overlay that defines C++'s global operator new or delete doesn't link, #1219); 29-12-2026 (0.51.0: an overlay that defines what runs before a load doesn't link, #1218); 29-12-2026 (0.50.0: an overlay waits for the headers of its program's assets, #1217); 29-12-2026 (0.49.0: saturn_add_overlay's FUNCTION_ORDER, #703); 29-12-2026 (0.48.0: IP_CODE, an IP.BIN with none of libyaul's pieces, cheviman/saturn-bios#3); 29-12-2026 (0.47.0: FORMAT bones and its words, #1196); 29-12-2026 (0.46.0: the Saturn's buttons, saturn_add_button_art, #1191); 29-12-2026 (0.45.0: an overlay with its own gamemath, #1172); 29-12-2026 (0.44.1: an overlay of C or C++ and assembly, #1167); 29-12-2026 (0.44.0: ASSERTS, the libraries without their asserts' words or without the asserts, #1149); 29-12-2026 (0.43.0: an overlay's LIBRARIES, #1155); 28-12-2026 (0.42.0: PROGRAMS, a disc with several programs, and saturn_add_program's stacks, #1138); 28-12-2026 (0.41.0: a program with several overlay regions, #1119); 28-12-2026 (0.40.0: PLAYER_FILES takes packed files, and PLAYER_TRACKS, #1101); 27-12-2026 (0.39.1: libnet's headers go before the system's, #47); 27-12-2026 (0.39.0: saturn_add_asset's RELOAD, #28); 27-12-2026 (0.38.0: a mesh's costs and its budget, MAX_FACES and MAX_MS, #1050); 26-12-2026 (0.37.0: a mesh seen from a fixed side, VIEW and FIXED, and saturn_add_model_cost, #1048); 26-12-2026 (0.36.0: a mesh animated by its points, FRAMES and ANIMATION, #1047); 26-12-2026 (0.35.0: overlays in C++, #1058); 25-12-2026 (0.34.1: a disc's files are copied by a list, #1053); 24-12-2026 (0.34.0: INTEGER_PRINTF, #1031; the crash symbols' reader only with them, #1033); 24-12-2026 (0.33.1: layer2d links after mic3d, #700); 24-12-2026 (0.33.0: FUNCTION_ORDER, #703); 24-12-2026 (0.32.0: a mesh's levels of detail, LEVEL_FACES and LEVEL_ERROR, #1015); 24-12-2026 (0.31.0: a mesh lit by a list of lamps, LAMPS, #957; in fewer commands, OPTIMIZE, OPTIMIZE_MATERIAL and WARP, #699; its colour modes, COLORS and COLORS_MATERIAL, #704); 24-12-2026 (0.30.0: saturn_add_asset takes Tiled's, LDtk's and Aseprite's files, #691, and Japanese text's options, #696); 24-12-2026 (0.29.0: a tracker's module as a song, VOICES, #707); 24-12-2026 (0.28.1: a program on libsgl links libcodec after it, whose film.h plays its movies, #936); 24-12-2026 (0.28.0: saturn_budget and <name>_size, #692); 24-12-2026 (0.27.0: saturn_asset_file, #913); 24-12-2026 (0.26.0: DISC_ORDER, #912); 22-12-2026 (0.25.0: saturn_video_file, a video the build encodes, and a sound's use, USE, #50); 22-12-2026 (0.24.1: paths keep a Windows short name, #20); 22-12-2026 (0.24.0: a sample's rate, RATE, LOSS, SILENCE and LOOP of pcm and song, #974); 21-12-2026 (0.23.0: a program's own headers come before its libraries', #669; 0.22.1: saturn_add_asset in saturn_asset.cmake, #27; 0.22.0: the overlays' files' FADs beside their table, #908; 0.21.0: PLAYER_FILES and the <name>_kit target, #918; 0.20.0: code overlays, saturn_add_overlay and OVERLAY_REGION, #905); 18-12-2026 (0.19.0: a mesh's sort types, SORT and SORT_MATERIAL, #894); 12-12-2026 (0.18.0: a font from a BDF or TTF/OTF file, SIZE, LEVELS and THRESHOLD, #695; 0.17.0: PROFILE, the profiling zones, #693; 0.16.0: a program on libsgl links libmic3d after it, whose model_draw draws its models, #586)
# Author:       Sebastian Toyos

# Needs three things, set by whoever includes it: in the repository sdk/CMakeLists.txt (after
# libjanus.cmake), in an installed Janus its JanusConfig.cmake.
#   SATURN_JANUS_STAGE   libjanus as it installs itself: lib/ (libjanus.a, janus-crt0.o..., specs, ldscripts/)
#                        and include/
#   SATURN_IP_SX         libjanus's ip.sx
#   SATURN_IP_DIR        the folder whose blobs/ holds the IP.BIN's security and area codes
#
# With no janus_stage target (an installed Janus), the stage is already there to link against.
#
#   saturn_add_disc(<name>
#   	SOURCES <files>...                # required
#   	[FILES <files>...]                # more files for the disc's root
#   	[FOLDERS <folders>...]            # folders put in the disc's root by their names, all they hold (#195)
#   	[COMPRESSED <files>...]           # files packed for fs_load() (satpack file), in the root by their names (#34)
#   	[AUDIO_TRACKS <files>...]         # the audio tracks, 2 on, in this order (#177)
#   	[ISO9660_FULL_NAMES]              # full ISO 9660 names in the primary volume, not Level 1 (#248)
#   	[PROGRAMS <NAME> <program>...]    # programs another one starts, <NAME>.PRG in the root (#1138)
#   	[DISC_ORDER <files>...]           # the files the game reads, in the order it reads them (#912)
#   	[PLAYER_FILES <names>...]         # FILES and COMPRESSED a player's tool adds, left out of the kit, <name>_kit (#918)
#   	[PLAYER_TRACKS <names|numbers>...]    # AUDIO_TRACKS a player's tool adds, left out of the kit (#1101)
#   	[BUILTIN_ASSETS <file> <symbol>...]   # files linked as they are, between <symbol> and <symbol>_end (#89)
#   	[LIBRARIES <names>...]            # Janus's optional libraries: tga bcl mic3d fiber menu layer2d codec,
#   	                                  # meter (#29), task (#570), net (#47), and game2d, which brings layer2d in (#46)
#   	[SPECS <files>...]                # in place of janus.specs and janus-main.specs (#90)
#   	[LINKER_SCRIPT <file>]            # the program's own linker script (#90)
#   	[LOW_WORK_RAM]                    # the program has sections in low work RAM: their loader (#502)
#   	[LOW_WORK_RAM_SECTIONS <patterns>...]   # input sections put in low work RAM, by ld's patterns (#502)
#   	[OVERLAY_REGION HIGH|LOW <size>]  # where saturn_add_overlay's overlays are loaded (#905)
#   	[LOG_LEVEL error|warn|info|debug|trace]   # the log lines kept (#26); default: debug in Debug, else warn
#   	[CRASH_SYMBOLS ON|OFF]            # a crash shows functions and lines (#25); default: ON in Debug, else OFF
#   	[FUNCTION_ORDER <file>]           # the functions in the order satsym order wrote (#703)
#   	[PROFILE]                         # the profiling zones are in the program (<sys/profile.h>, #693)
#   	[INTEGER_PRINTF]                  # printf and scanf with no floating point, 7 to 9 KB less (#1031)
#   	[ASSERTS WORDS|QUIET|NONE]        # the libraries' asserts: with their words, without them, or none (#1149)
#   	[IP_TITLE <text>]                 # default: <name>
#   	[IP_PRODUCT_ID <id>]              # 1-10 printable ASCII characters; default: JANUS (#167)
#   	[IP_AREAS JTUBKAEL]               # the region: the area symbols, each once; the codes follow (#39)
#   	[IP_VERSION V1.000] [IP_RELEASE_DATE 19940101] [IP_PERIPHERALS JAMKST]
#   	[IP_MASTER_STACK_ADDR 0x06004000] [IP_SLAVE_STACK_ADDR 0x06001E00]   # each stack's top
#   	[IP_MASTER_STACK_SIZE 0x2200] [IP_SLAVE_STACK_SIZE 0x1000]           # its bytes below the top (#194)
#   	[IP_1ST_READ_ADDR 0x06004000] [IP_1ST_READ_SIZE 0]
#   	[IP_CODE SEGA|OWN])               # default: SATURN_IP_CODE, or SEGA (cheviman/saturn-bios#3)
#
# IP_CODE OWN makes the IP.BIN with none of libyaul's pieces (the security code, the area codes and the start-up code,
# which are Sega's): ours take their places. A console's BIOS refuses that disc; it is for a BIOS that doesn't ask for
# them, saturn-bios. SATURN_IP_CODE set before the discs (-DSATURN_IP_CODE=OWN) is the default of all of a project's.
#
# The IP defaults are those of libyaul's example template (libyaul-examples/_template/Makefile),
# but the product ID's: libyaul's ip.sx fixes T-99901G, a real disc's (Real Bout Garou Densetsu's
# demo), which the native's table of games (emu/src/cart/cart.cpp, CART_GAMES) gives the 1 MB RAM
# cart, so every disc ran with a cartridge an empty slot doesn't have (#167). JANUS is no game's:
# not in CART_GAMES, and unlike every retail ID (T-nnnnnX, MK-nnnnn, GS-nnnn, digits) it has no digit.
# Writes <name>.elf, <name>.bin, <name>.map, <name>.iso and <name>.cue in the current binary folder.
#
# An audio track's file is its audio from the track's first sample (INDEX 01): 16-bit stereo samples at
# 44,100 Hz, little-endian, left first, as a CD's audio sector holds them, alone or in a WAV of that format
# (#494; a WAV of another one stops the build). satdisc track adds the 2-second pregap of silence and pads the last sector,
# into <name>-NN.bin beside the cue, which names them (#177, #1116: a path with a folder in it, Mednafen refuses).
#
# DISC_ORDER (#912) puts those files' sectors one after another, after the program's, in the order given, and the rest
# after them, folder by folder and by name, as all are without it. On a console's drive a seek costs as much as some 15
# sectors (113 ms against 7.7, #34), so a load that reads its files one after another should find them so. Each is its
# path on the disc ("TITLE.BIN", "MAP/LEVEL1.BIN", "MUSIC.OVL"), or the file as FILES or COMPRESSED names it, such as
# saturn_qoa_file's variable. satdisc refuses one that isn't a file of the disc, or comes twice. The directories' records
# don't change, so the program stays the root's first file, which the BIOS reads. The disc folder has no sectors: a disc
# booted from it in the emulator doesn't show the order.
#
# PROGRAMS (#1138) are for a game that is more than one program, each with all of high work RAM while it runs, the menus and
# the levels for one: <sys/program.h>'s program_exec("LEVEL.PRG") reads another from the disc and starts it in the place of
# the running one. Each is a NAME, 1-8 of A-Z, 0-9 and _ (the disc's file names, ISO 9660 level 1), and a program of the
# same folder, declared before with saturn_add_program(); satsym program writes it as <NAME>.PRG in the root, its binary
# without its longest run of zeros. The disc's own program may be one of them too, by the disc's name, for another to start
# it again: the BIOS reads A.BIN. A program's overlays go in the root with it, as its LWRAM.BIN does; two programs with an
# overlay of the same name, or two with LOW_WORK_RAM, stop the configure, since each reads its files by those names.
#
#   	saturn_add_program(level SOURCES level.c)
#   	saturn_add_disc(menus SOURCES menus.c PROGRAMS LEVEL level MENUS menus)
#
# PLAYER_FILES (#918) are for a game whose disc can't ship whole: a port of an arcade game carries none of the ROM's
# data, so some of its files are made on the player's computer, from the player's own ROM set, by a tool the game
# ships (its disc maker). They are FILES or COMPRESSED, named by their names on the disc; the disc needs them as it needs
# any file, and the target <name>_kit writes the rest of the image step without them, into <name>.kit beside the disc.
# PLAYER_TRACKS (#1101) are the AUDIO_TRACKS made of the player's data, each by its file's name or by its track number
# on the disc (2 on, as the program plays it); PLAYER_FILES or PLAYER_TRACKS make the kit:
#   cd/          the disc folder without them, IP.BIN in its root, as the disc folder is (#70)
#   audio/       the AUDIO_TRACKS as they are, NN.raw in the tracks' order, but the player's
#   image.txt    what else the image step takes: the primary volume's names (ISO9660_FULL_NAMES), the files'
#                order (DISC_ORDER), the player's files and the tracks, and each file of the kit with its size and
#                CRC-32, so one that is missing or cut is named (#1103); tools/disc/satdisc_iso.h says its lines
#                (SATDISC_KIT_NAME)
# The kit builds with none of the player's files present, and no ROM set is needed to make it (a CI job, a release).
# The maker puts them in cd/ (or a copy of it) and calls satdisc_kit_image(), from the sources the package installs
# in share/janus/disc (find_package(Janus COMPONENTS disc) names the folder, SATURN_DISC_SOURCES): the image, its
# tracks and its cue are then the ones this build writes, byte for byte with the same SOURCE_DATE_EPOCH
# (sdk/tests/disc_kit.py). A kit line those sources don't know stops the maker, so a kit of a newer Janus isn't
# turned into another image by an older maker's sources. <name>_kit is not in ALL; <name>_disc still builds the disc,
# with the player's files where FILES says.
#
# The C side declares `extern const uint8_t <symbol>[]` and `<symbol>_end[]`. A relative file is
# relative to the program's folder and is given to ld as written, because ld names its own
# `_binary_<path>_start`, `_end` and `_size` symbols after the path (as bin2o run by make, from the
# program's folder).
#
#   saturn_add_program(<name>
#   	SOURCES <files>...                # required
#   	[BUILTIN_ASSETS <file> <symbol>...] [LIBRARIES <names>...]
#   	[SPECS <files>...] [LINKER_SCRIPT <file>] [LOW_WORK_RAM] [LOW_WORK_RAM_SECTIONS <patterns>...]
#   	[OVERLAY_REGION HIGH|LOW <size>] [LOG_LEVEL error|warn|info|debug|trace] [CRASH_SYMBOLS ON|OFF] [PROFILE]
#   	[FUNCTION_ORDER <file>] [INTEGER_PRINTF] [ASSERTS WORDS|QUIET|NONE]
#   	[IP_MASTER_STACK_ADDR 0x06004000] [IP_SLAVE_STACK_ADDR 0x06001E00]
#   	[IP_MASTER_STACK_SIZE 0x2200] [IP_SLAVE_STACK_SIZE 0x1000])
#
# The program alone, as build.post.bin.mk builds it: writes <name>.elf, <name>.map and <name>.bin in the
# current binary folder, and makes the target <name>_bin that builds them; no IP.BIN and no disc. Its stacks are
# saturn_add_disc's, with the same four keywords and the same defaults (#1138), so it links with nothing of the caller's and
# has the stacks of the disc that starts it. A program that gives the stacks' four symbols itself, in target_link_options
# after this call as it had to before (#194, #235), still has its own: ld takes the last -Wl,--defsym of a symbol.
#
# SPECS are build.post.bin.mk's SH_SPECS: they replace janus.specs and janus-main.specs on the program's
# compile and link, and janus-main-c++.specs still follows them when a source is C++ (SH_CXX_SPECS). A file
# that exists relative to the program's folder is passed by its full path; any other name goes to gcc as
# written, which looks for it in the stage's lib/ (-B), so `SPECS janus.specs my-main.specs` keeps Janus's
# compile. A program with its own specs doesn't get libjanus's Release (or Debug) flags either
# (docs/decisions.md): its specs say how it compiles, as SH_SPECS do in make, where a program has no other.
#
# LINKER_SCRIPT is the script the program links with. With SPECS, the specs name it (`-T ./<file>`, as
# libyaul-examples' and libyaul-gdbstub's specs do), and LINKER_SCRIPT puts its folder first in ld's search,
# so that name, and the files the script INCLUDEs, resolve there. With no SPECS, it replaces janus.specs'
# `-T ldscripts/janus.x`. Either way, changing the script, or a specs file, links the program again.
#
# LOW_WORK_RAM (#502) is for a program larger than high work RAM, which the IP.BIN's loader fills with one file
# from 06004000H: part of it goes to low work RAM, the second MB at 00200000H, which nothing of Janus uses. Code and
# data get there two ways. In the source, with the sections janus.x places there: .lwram.text.<name>, .lwram.rodata,
# .lwram.data and .lwram.bss (zeroed), through __attribute__((section(".lwram.text.my_function"))) and the like.
# Or by name with LOW_WORK_RAM_SECTIONS, ld's input section patterns, e.g. `.text.*xmtrx* .rodata.*xmtrx*`: with
# janus.specs' -ffunction-sections and -fdata-sections every function and variable is a section named after it
# (LTO keeps the names), so a library's code goes there unchanged. A pattern that starts with .bss (or .sbss, COMMON)
# names zeroed data, which goes with .lwram.bss and not into LWRAM.BIN (#532): `.bss.*buffers*`. One that could name
# both, as `*buffers*` could, stops the configure. Either way the program's binary leaves those
# sections out and the build writes the loaded ones as LWRAM.BIN, which saturn_add_disc puts in the disc's root
# (saturn_add_program leaves it beside the .bin, <name>.lwram/LWRAM.BIN); libjanus reads it back and zeroes
# .lwram.bss before the program's constructors, so main, C++'s static objects and the constructors of priority 101
# and up find them there; user_early_init runs before. A program with sections there and without LOW_WORK_RAM
# doesn't link (janus.x says why), nor one whose stack in low work RAM holds them: a stack there goes above them.
# lwram_malloc's heap starts after them. Low work RAM's bus is 16 bits wide and slower than high work RAM's
# (docs/decisions.md, #117) and the SCU's DMA doesn't reach it (#110): hot code, and what a DMA moves, stay in high
# work RAM. LOW_WORK_RAM_SECTIONS links the program with its own copy of janus.x, the patterns in its .lwram.sections,
# so it doesn't go with LINKER_SCRIPT or SPECS: such a program names those sections in its own script, as janus.x does.
#
#   saturn_add_overlay(<program> <NAME>
#   	SOURCES <files>...                # C, C++ or assembly; before saturn_add_disc or saturn_add_program (#905)
#   	[LIBRARIES <names>...]            # Janus's libraries that go in the overlay, its own copy of them (#1155),
#   	                                  # and gamemath, of libjanus (#1172)
#   	[REGION <region>]                 # the region it goes in, in a program with more than one (#1119)
#   	[FUNCTION_ORDER <file>])          # its functions in the order satsym order wrote for it (#703)
#
# An overlay (#905) is code and data a program reads from its disc when it needs them, into one region every overlay of
# the program shares: <mm/overlay.h>'s overlay_load("NAME") reads it, or overlay_load_start() while the program goes on
# (#908), and one is in the region at a time. NAME is 1-8 of A-Z, 0-9 and _ (the disc's file names, ISO 9660 level 1),
# 255 overlays a program at most; the program then takes OVERLAY_REGION HIGH|LOW <size>, the region's bytes (a multiple
# of 4), which the link places: HIGH after the program, the heap after it; LOW after the program's sections in low work
# RAM, lwram_malloc's heap after it. An overlay's sources compile as the program's do, with what the program target
# has. What includes a header that a call makes for the program (saturn_add_asset, saturn_add_button_art,
# saturn_add_dsp_program, saturn_asset_file) compiles after it, and again when its asset changes (#1217).
# A header of the project's own, made by an add_custom_command (#1232): list it among the program's sources (SOURCES or
# target_sources, before or after this call), with the command in the program's folder; or make it in a target of the
# project's and add_dependencies(<program> <target>) in the program's folder, which is what one made in another folder
# takes. The overlays then compile after it, and again when it changes. One that is neither isn't waited for: a clean
# build may stop with "No such file or directory". So an overlay's objects can't be what such a header is made from.
# An overlay doesn't define what runs before it is loaded, main and user_init among them: the link stops (#1218), as it
# does for C++'s global operator new and delete (#1219).
# All of them are linked with the program, at the region, in one link: an overlay calls the resident code and
# reads its data as any code does, and the link stops when one is bigger than the region or refers to another overlay
# (NOCROSSREFS). The program's binary leaves them out, and each one is written as <NAME>.OVL, its header with the
# program's build id and a CRC-8 of the rest (kernel/mm/overlay_file.h), which saturn_add_disc puts in the disc's root
# (saturn_add_program leaves them in <name>.overlays/). In C++ (#1058) an overlay has its own copy of every inline
# function, template and virtual table it uses, and the resident code its own: saturn_overlay_cxx.cmake, which says why
# and stops the build if anything is left to share. <mm/overlay.h> says what an overlay in C++ can't have.
# OVERLAY_REGION links the program with its own copy of janus.x, so it doesn't go with LINKER_SCRIPT or SPECS.
#
# saturn_overlay_file(<program> <NAME> <variable>) (#1267) sets <variable> to the path of an overlay's file, <NAME>.OVL,
# for a program that keeps the overlay in a file of its own and loads it with overlay_load_begin() (<mm/overlay.h>). Call
# it in the program's folder, after the overlay's saturn_add_overlay. An add_custom_command of the program's that DEPENDS
# on the path makes its file once the link has written the overlay, after the program's assets:
#
#   saturn_add_overlay(game ZONE1 SOURCES zone1.c)
#   saturn_overlay_file(game ZONE1 zone1_overlay)
#   find_program(SATPACK satpack HINTS "${SATURN_HOST_TOOLS}" REQUIRED)
#   add_custom_command(OUTPUT level1.bin
#   	COMMAND "${SATPACK}" lz4 "${zone1_overlay}" level1.bin
#   	DEPENDS "${zone1_overlay}" "${SATPACK}" VERBATIM)
#   saturn_add_disc(game SOURCES main.c FILES "${CMAKE_CURRENT_BINARY_DIR}/level1.bin"
#   	LIBRARIES bcl OVERLAY_REGION HIGH 0x40000)
#
# Nothing the program links or includes may be made from the path, a header with where the overlay starts in the file
# among them: the link writes the overlay, so the build stops on the cycle. The program reads that from its file. Such a
# file is on the disc and not in the program, so it doesn't change the build id the overlay is checked against. The disc
# keeps <NAME>.OVL in its root too, for overlay_load().
#
# LIBRARIES (#1155) puts Janus's optional libraries in the overlay, for one that nothing else uses: the program's
# LIBRARIES but sgl, which is the program's, with what each brings (game2d brings layer2d, the overlay's own copy even
# when the program has it). The members of their archives that the overlay's sources need are linked in it, with their
# .data and .bss, and what nothing in the overlay uses is left out. That copy is the overlay's: the library's names are local to it
# (saturn_overlay_libraries.cmake), so the program and other overlays may have the same library, and they share no state.
# Its state starts again each time the overlay is read. The resident code doesn't call it: it calls the overlay's
# functions. What a library calls and the overlay doesn't name, libjanus and the program's LIBRARIES, is the resident
# program's. The copy is the archive's machine code, with no LTO, so it isn't what the same calls make in a program. A
# weak default that a program replaces by defining the name (libcodec's stream buffers) is replaced, for the overlay's
# copy, in the overlay's sources, not in the resident code.
# LIBRARIES gamemath (#1172) puts in the overlay its own copy of libjanus's gamemath too (fix16 and its tables, math3d,
# the colours' and the integers' arithmetic): what the overlay's sources and libraries call of it, where the resident
# program doesn't need it itself. Where the resident code calls it, or two overlays do, there is one, resident, and
# every caller uses that one; the program's build prints which of its names moved and which stayed. It moves by
# archive member: a resident call of one function of a file of gamemath keeps the whole file's names resident for the
# overlays (the unused ones are still left out). The rest of libjanus stays resident, gamemath being the module with
# no state: the interrupt vectors and cpu_divu_ovfi_set(), the allocator and the sync are the program's alone.
# What a library keeps in cache-through data (liblayer2d's draw list on the slave, libmeter) can't be in an overlay, and
# the link stops.
#
# Before another overlay is loaded over one with a library, the program undoes what the library left pointing into the
# region, or running from it:
#   - libmic3d: where the program raised the DIVU's level (#1198), mic3d_init() sets the master's DIVU overflow
#     handler, and a mesh drawn split sets the slave's, each cleared by cpu_divu_ovfi_clear() on that CPU (the slave's from a job of CPU_JOB_SLAVE). A copy that
#     draws split sets its own at each job (#1168); uncleared, the slave's points into the region until then, and an
#     overflow there would jump to what was loaded over it. Its command tables are the
#     VDP1's until vdp1_sync_wait() returns. After a load, the slave's cache is purged before it draws split again
#     (<mm/overlay.h>).
#   - libcodec: what plays is closed or stopped, which takes its hooks off the CD block; scsp_sound_init_hook_set(NULL)
#     once a stream or a video has been open.
#   - libgame2d: vdp1_sync_render_set() and vdp_sync_vblank_in_after_set() with NULL, after the last frame.
#   - libnet: net_sci_close() or net_modem_close().
#   - Any: the callbacks and jobs the program itself gave from the overlay, and a DMA from its memory.
#
# A program may have several regions (#1119), each with its own overlay in: OVERLAY_REGION then takes a name before each
# one's RAM and size, `OVERLAY_REGION ZONES HIGH 0x18000 STAGE LOW 0x18000`, and each overlay says its own, REGION ZONES.
# A name is of A-Z, 0-9 and _, and not HIGH or LOW. Those of one RAM follow each other in the order given, and the heap
# comes after the last. NOCROSSREFS holds within a region: an overlay may call one of another region, and the program
# answers for both being in.
#
# LOG_LEVEL is the threshold of the program's own log lines (<sys/log.h>, #26): the ones below it, more detailed, are
# not in the program at all. `debug` when the build is Debug and `warn` when it isn't, unless it is given, whatever
# specs the program has. libjanus's lines have their own (LIBJANUS_LOG_LEVEL, libjanus.cmake).
#
# ASSERTS says what a failed assert of Janus's libraries does in this program (#1149), and needs no other install of
# Janus: the libraries are there built the three ways (libjanus.cmake). WORDS, the default: the screen and the SCI say
# the expression, the file, the line and the function. QUIET, for a program made to be played: every condition is still
# checked and the program still stops on the crash's screen, whose PR is in the function that asserted, with "?" for the
# words and the file. NONE: the libraries' asserts and libmic3d's DEBUG checks are out, as LIBJANUS_DEBUG_RELEASE=0
# builds them, and what a refused condition would have stopped goes on. What checks a file of the disc is still checked
# in NONE, and stops with no words: cdfs (the CD's volume and directories), libgame2d's loadMusic and loadSound, and the
# file of the sections in low work RAM. The program's own asserts are its own: as before, they are there
# when it defines DEBUG.
#
# PROFILE defines JANUS_PROFILE for the program's sources, which puts <sys/profile.h>'s zones in it (#693): each zone's
# start and end, a longword store each, which chevoz_headless --zones writes as a Perfetto trace. Without it the macros
# are nothing, and the program is byte for byte the one without them (sdk/tests/profile_zones.py). Only the program's
# own sources: a library's zones would need the library built with it.
#
# INTEGER_PRINTF (#1031) links picolibc's integer printf and scanf, the whole family (snprintf, dbgio_printf, the log's
# lines), in the place of the ones with floating point: 7 to 9 KB less of high work RAM in a program that prints. %f, %e and
# %g then print *float*, and scanf reads none. libjanus prints whole numbers and texts alone, so its console, its perf
# meter and its crash screen show the same.
#
# FUNCTION_ORDER (#703) is a file of satsym order's: the functions a frame runs, in the order that misses the SH-2's
# cache least, which sdk/tests/function_order.py makes from traces of the program built without it. ld puts them after
# .text's own start and the rest after them (--section-ordering-file, binutils 2.43 and later; the ones it doesn't name
# go as they would). The same instructions at other addresses: what the program computes doesn't change. Without the
# keyword the link's command is the one it was.
# An overlay's functions have their own file, saturn_add_overlay's FUNCTION_ORDER (satsym order --overlay, or
# function_order.py --overlay): its lines go in the overlay's section, before the rest of its .text, and the program's
# FUNCTION_ORDER orders only .text. Without it the overlay's section is as it was.
#
# CRASH_SYMBOLS puts the program's functions and source lines after it in its binary (satsym embed, #25), so that the
# crash screen names them. They are in high work RAM while the program runs, and the heap starts after them: some
# 80 bytes for each 100 of code. The table goes at ___end, after .bss, so a binary with it holds .bss as zeros, which
# the BIOS reads from the disc; one without it doesn't (janus.x, #1112).
# ON by default when the build is Debug, but not for a program with SPECS or a LINKER_SCRIPT of its own, which may not be linked with libjanus. In Release a game that has the memory asks for it.
# Debug is each configuration's, under a generator with several too. satsym is run by the build: without it a program
# that asks for CRASH_SYMBOLS ON stops the configure, and one with the default configures and stops when its Debug
# .bin is built.
# A program whose symbols would take it past its heap's end doesn't build, and the error gives both sizes (#410).
#
#   saturn_target_compile(<target>...)    # an outside library's own targets, compiled as a program's sources (#500)
#
# A library that brings its own CMake (add_subdirectory of its checkout: libGimbal, sh4zam, cglm) makes its targets
# with the toolchain alone, so they would compile with none of what a program's sources get. This gives each target
# saturn_add_disc's compile for a program with no SPECS of its own: Janus's compile options and its Release or Debug
# flags (SATURN_PROGRAM_COMPILE_OPTIONS, SATURN_PROGRAM_JANUS_FLAGS, below), janus.specs and janus-assert.specs (NDEBUG
# unless DEBUG), the stage's include folders and definitions (saturn_program's), and the stage built before the target
# compiles. Not the log's threshold, which is a program's (LOG_LEVEL): a library's own log lines take <sys/log.h>'s
# default. The include folders, definitions and the order are taken from saturn_program as properties, PRIVATE, and
# not by linking it: a library that installs and exports its target (cglm) can't name saturn_program in its link,
# since the export would need saturn_program in it too, and a library's CMake may link with either signature, which
# CMake doesn't let one target mix (libGimbal the plain one, sh4zam the keyword one). The discs link saturn_program
# themselves. The stage's include/ stays a system folder, as a program's: the library's warnings about Janus's headers
# stay out. Call it after the library's add_subdirectory, with the targets that compile (not INTERFACE ones).
#
#   saturn_add_asset(<name> <source>      # a program saturn_add_disc or saturn_add_program made, and the asset's file
#   	FORMAT rgb555|pal4|pal8|tile4|tile8|sprite4|sprite8|sprite16|mesh|bones|pcm|font|strings|song|qoa|objects|grid|animation
#   	                                  # what satasset turns it into (tools/asset/satasset.c, model.c, pcm.c, po.c,
#   	                                  # song.c, qoa.c, editor_out.c, bones_mesh.c)
#   	[NAME <symbol>]                   # default: the file's name without its extension
#   	[CELL 8|16] [NO_FLIP]             # tile4, tile8: the tile's side; equal tiles only, never flipped
#   	[FRAME <w>x<h>]                   # sprite*: the sheet's frames (default: the whole sheet)
#   	[PLANE 1x1|2x1|2x2]               # tile4, tile8: the map must fit in a plane of that many pages of 512x512 dots
#   	                                  # (default: any size; libgame2d streams a map larger than its plane)
#   	[MAPS <name> <picture>...]        # tile4, tile8: more pictures over the same tile set (#1077), each a map
#   	                                  # <symbol>_<name>_map, for TILE_MAP_ASSET_NAMED
#   	[MAP_LAYERS <name> <layer>...]    # LAYER and LEVEL of a map of MAPS
#   	[MAP_LEVELS <name> <level>...]
#   	[LAYER <name>]                    # a .tmj, .tmx or .ldtk (#691): that layer, visible or not (default: the visible
#   	                                  # ones, as the editor draws them; objects: every object layer)
#   	[LEVEL <name>]                    # a .ldtk with several levels: which one
#   	[HZ 50|60]                        # animation: the frames a second its steps are counted in (default 60)
#   	[CHARS <chars.txt>]               # font, strings: the font's characters, in its sheet's order (#38)
#   	[GLYPH <w>x<h>] [WIDTHS]          # font: the glyph's size, w a multiple of 8 up to 248, h up to 255 (a sheet's
#   	                                  # default 8x8, a font file's the smallest that holds it); each glyph's width
#   	[SIZE <dots>] [LEVELS 2|16]       # font from a TTF/OTF: dots to the em, required; levels of coverage (16)
#   	[THRESHOLD <1-255>]               # font from a TTF/OTF at LEVELS 2: the coverage from which a dot is on (128)
#   	[LANGUAGES <file.po>...]          # strings: the other languages; the source is the first one's PO file
#   	[SOUNDFONT <file.sf2>]            # song: the .mid's instruments (#107); a tracker's module has its own
#   	[VOICES <1-32>]                   # song from a module: the slots the game leaves the music, 32 without it (#707)
#   	[USE menu|game|voice|effect]      # a sound: what it is for. It gives FORMAT (which may then be left out), RATE
#   	                                  # and CHANNELS; RATE and CHANNELS given win (#50, the table below)
#   	[RATE <hz>] [CHANNELS 1|2]        # qoa: the most its rate and its channels may be (default 44100 and 2)
#   	[CHANNELS 1]                      # pcm: any sound, mixed to one channel of 16 bits (the WAV pcm takes as it is,
#   	                                  # mono and 8 or 16 bits, stays as it is)
#   	[RATE <hz>|auto] [LOSS <dB>]      # pcm, song: the most a sample's rate may be, or the lowest of it, a half and a
#   	                                  # quarter that loses less than LOSS, under 0 (default -34) (#974)
#   	[SILENCE <dB>]                    # pcm, song: the end of a sample that plays once, cut under this level, in dB
#   	                                  # under full scale (default -60 with RATE; without the two nothing is cut)
#   	[LOOP <first>]                    # pcm, with RATE or SILENCE: the first sample of the loop the program plays, up
#   	                                  # to the last (default the WAV's own loop, its smpl chunk's)
#   	[SORT <type>]                     # mesh: every face's sort type, a libmic3d sort_type_t name: SORT_TYPE_MIN
#   	                                  # (its nearest corner), SORT_TYPE_MAX (its farthest), SORT_TYPE_CENTER (the
#   	                                  # default, corners A and C) or SORT_TYPE_BFR (render.c sorts it as CENTER)
#   	[SORT_MATERIAL <material> <type>...] # mesh: the faces of a material (usemtl, a glTF material's name) with
#   	                                  # their own sort type, over SORT's; a material the model hasn't fails (#894)
#   	[COLORS rgb|16|256]               # mesh: the textures' colour mode (#704): 16 bits a dot, the default; 4 and a
#   	                                  # lookup table; 8 and a colour bank, whose faces can't be lit
#   	[COLORS_MATERIAL <material> <mode>...] # mesh: a material's textures in their own colour mode, over COLORS'
#   	[OPTIMIZE none|pair|merge]        # mesh: how far it goes into fewer VDP1 commands (#699): a command a face of the
#   	                                  # file, triangles paired into quads, or, the default, flat quads of one plane
#   	                                  # merged too
#   	[OPTIMIZE_MATERIAL <material> <level>...] # mesh: a material's own level, over OPTIMIZE's
#   	[WARP <pixels>]                   # mesh, bones: how far two textured triangles may move their picture in one quad, 0.5
#   	[BAKE]                            # mesh: a character drawn for each textured face that can't be cut from its picture,
#   	                                  # a triangle's too, which are refused without it (#699)
#   	[BAKE_BEND <degrees>]             # mesh: with BAKE, how bent two textured triangles may be and be one quad, 20
#   	[BAKE_DENSITY <dots>]             # mesh: with BAKE, the most dots a unit of the model has in a drawn character; the
#   	                                  # picture's own if not given
#   	[LAMPS <file>]                    # mesh: the light of a list of lamps, with the model's own shadows, in its faces'
#   	                                  # Gouraud tables (#957; tools/asset/lamps.c says the file); the lamps
#   	                                  # that name a group change while the program runs (#1010, lamp_group_set)
#   	[OCCLUSION <distance>]            # mesh: with LAMPS, their ambient darkened on each corner by how much of the model
#   	                                  # stands round it within that distance, in the model's units (#1247)
#   	[LIGHT_TABLES <count>]            # mesh: the light of textured faces of 16 colours multiplied into their lookup
#   	                                  # tables, <count> of them at most, 32 bytes of VDP1 VRAM each (#1245)
#   	[LEVEL_FACES <count>...]          # mesh: its levels of detail (#1015), each of that many faces at most, fewer than
#   	                                  # the one before; a count the model can't get to fails, saying the fewest it can
#   	[LEVEL_ERROR <dots>]              # mesh: how far a level may be off the model, in dots of the screen, at the size
#   	                                  # it takes its place, 1; more changes them nearer
#   	[FRAMES <file>...]                # mesh: a model animated by its points (#1047): <file> is its first frame and
#   	                                  # each of these the next, with the same triangles; one that hasn't them fails
#   	[ANIMATION <name>]                # mesh: the frames from the animation of that name of a glTF or a .dae, a frame a key.
#   	                                  # bones: again for more, those animations alone (default: all of them)
#   	[ANIMATION_FRAMES <count>]        # mesh: that many of them, evenly from its first key to its last
#   	[FRAME_BITS 8|16]                 # mesh: the numbers of a frame, 16; 8 is half the bytes, with the points moved by
#   	                                  # half a 255th of the model's size at most, which the build's output says
#   	[FRAME_NORMALS all|points|faces|none] # mesh: which normals a frame has, all: the points' are for
#   	                                  # RENDER_FLAGS_LIGHTING, the faces' for RENDER_FLAGS_FLAT_LIGHTING
#   	[VIEW <file>]                     # mesh: where the model is seen from (#1048): distance, height, turn, field of
#   	                                  # view and lights, a line each (tools/asset/mesh_view.c)
#   	[FIXED]                           # mesh, with VIEW: from that side alone, the faces that show, in their order and
#   	                                  # lit, in const mesh_fixed_t <symbol>_fixed
#   	[MAX_FACES <count>]               # mesh: the most faces a frame may draw (#1050), or the model may have without
#   	                                  # VIEW: with more the build fails, and says which frame
#   	[MAX_MS <ms>]                     # mesh, with VIEW: the most the VDP1, or the master SH-2, may take with a frame,
#   	                                  # by satasset's estimate
#   	[SCALE <units>]                   # bones: units of the screen to one of the model's (default 1)
#   	[RATE <frames>] [STEP <n>]        # bones: the frames of an animation a second (30), one kept in every <n> (1)
#   	[DARKEST <shade>] [LOST <part>]   # bones: the first shade of the ramps (8); the part of its weight a point may
#   	                                  # lose by going with one joint before it is counted (0.25)
#   	[SHAPE_MATERIAL <material> <0-31>...] # bones: a material's faces are that shape (satasset's --shape)
#   	[RELOAD])                         # a picture's format or font: janus reload can change it while the program runs
#   	                                  # (#28, docs/pc-link.md): its arrays aren't const, and its header has
#   	                                  # <symbol>_reload, for pc_link_assets_set()
#
# A mesh whose source has a <file>.decisions beside it is converted with what that says of its faces and points (#1049;
# tools/model/README.md has the format).
#
# bones (#1173) takes a glTF 2.0 or a .dae (#1088) with a skin and gives the bones_mesh_t of mic3d/bones.h and its tables (the program
# links mic3d), with the words marked for it above and no other: one of another format is refused by name.
# tools/asset/bones_mesh.c says the file; the buffers and pictures the model names are dependencies too.
#
# The program includes "<symbol>.h": <SYMBOL>_WIDTH, <SYMBOL>_HEIGHT and const uint16_t <symbol>[];
# with pal4 and pal8 (#83), <SYMBOL>_BPP, <SYMBOL>_COLORS, the indices in const uint8_t <symbol>[] and
# the bank's colours in const uint16_t <symbol>_palette[]. tile4 and tile8 (#129) give the tiles in
# const uint8_t <symbol>[<SYMBOL>_TILES * <SYMBOL>_TILE_SIZE], the map's two-word pattern names in
# const uint32_t <symbol>_map[] and every bank in <symbol>_palette[<SYMBOL>_PALETTES * <SYMBOL>_COLORS];
# with MAPS, a tile that is in several of the pictures is in the set once, and each other picture's pattern names are
# <symbol>_<name>_map[], with <SYMBOL>_<NAME>_WIDTH, _HEIGHT, _MAP_WIDTH and _MAP_HEIGHT;
# sprite4, sprite8 and sprite16 the frames, <SYMBOL>_FRAME_SIZE bytes each, and the bank (docs/decisions.md).
# A map or a sprite can be the editor's own file (#691): a Tiled map (.tmj, .tmx), an LDtk project (.ldtk) or an Aseprite
# sprite (.ase, .aseprite) is a picture to every format above, the tiles' flips in the pattern names, the sprite's frames
# one under another and FRAME its canvas; an indexed sprite keeps its palette's order in sprite4 and sprite8. Its tables
# have formats of their own, with a NAME each: objects gives Tiled's object layers or LDtk's entities, custom properties
# among their fields, in const <symbol>_object_t <symbol>[<SYMBOL>_COUNT], with <SYMBOL>_TYPE_, _LAYER_ and _OBJECT_
# numbers; grid gives an LDtk IntGrid layer, or a Tiled tile layer's tile numbers and one more, 0 for none, in
# const uint8_t <symbol>[<SYMBOL>_HEIGHT][<SYMBOL>_WIDTH], cells of <SYMBOL>_CELL dots, the names in <SYMBOL>_VALUE_;
# animation gives an Aseprite sprite's tags as libgame2d's const Animation <symbol>[<SYMBOL>_COUNT], each tag's place in
# <SYMBOL>_<TAG>, their steps the file's milliseconds in frames (LIBRARIES game2d). The tile sets, pictures and level
# files they name are dependencies too.
# mesh (#85) takes a Wavefront OBJ model, a glTF 2.0 (#141) or a COLLADA one (.dae, #1047) and gives libmic3d's mesh: const mesh_t <symbol>, which
# render_mesh_xform draws, and its <symbol>_points, _normals (when the model has them), _polygons,
# _polygon_normals (each face's, for RENDER_FLAGS_FLAT_LIGHTING, #618) and _attributes, <SYMBOL>_POINTS and
# <SYMBOL>_POLYGONS (tools/asset/model.c); the program links mic3d. With LEVEL_FACES it gives const mesh_levels_t
# <symbol>_levels too, for render_levels_xform, and tlist_mesh_place takes <SYMBOL>_LEVELS_POLYGONS attributes.
# With FRAMES or ANIMATION <symbol> is a const mesh_frames_t, of <SYMBOL>_FRAMES frames, which render_frame_xform and
# render_between_xform draw, each worked out in <SYMBOL>_VECTORS fix16_vec3_t of the program's memory.
# The build says what the model is estimated to cost, and writes it in <symbol>.costs.json beside the header (sdk/README.md).
# With FIXED it gives const mesh_fixed_t <symbol>_fixed too, for render_fixed_xform and render_frame_fixed_xform.
# pcm (#84) takes a mono 8- or 16-bit WAV, or with CHANNELS 1 any sound (converted to 16 bits, 44100 Hz at most),
# and gives the samples as the SCSP reads them from sound RAM, in
# const uint8_t or uint16_t <symbol>[<SYMBOL>_SAMPLES], with <SYMBOL>_RATE, _BITS, and the _OCT and _FNS that
# play them at their rate (tools/asset/pcm.c; the pcm sample copies and plays two). RATE auto (#974) writes them at the
# lowest rate that keeps them, with the _OCT and _FNS that play them at the pitch they had, and <SYMBOL>_LOOP_START when
# the sample loops; the build's output says each one's rate, what it lost and its bytes, before and after.
# font (#38) takes a sheet of glyphs, a BDF bitmap font or a TrueType/OpenType font (#695, rasterized at SIZE by
# stb_truetype), and its characters file (CHARS), and gives the glyphs in
# const uint8_t <symbol>[<SYMBOL>_GLYPHS * <SYMBOL>_GLYPH_SIZE], their bank in <symbol>_palette, the code points
# ascending in <symbol>_chars with each one's glyph in <symbol>_char_glyphs, and with WIDTHS <symbol>_widths;
# liblayer2d's text.h draws it. A font file's glyphs sit on its baseline, <SYMBOL>_BASELINE rows from a glyph's top,
# the pen <SYMBOL>_ORIGIN_X dots into the glyph, and WIDTHS gives each glyph's advance as the file does; a character
# the font file lacks fails the build, naming it. strings (#38) takes the first language's PO file as the source and the others in
# LANGUAGES, each msgid a string's name, and gives const char *const <symbol>[<SYMBOL>_LANGUAGES][<SYMBOL>_STRINGS],
# <SYMBOL>_LANG_<NAME> for each language (en.po is EN) and <SYMBOL>_STR_<KEY> for each string; a string with a
# character CHARS lacks fails the build, naming it (docs/decisions.md). Name the strings yourself: "strings.h"
# would hide the C library's <strings.h>.
# A Japanese game's font (#696) holds only the characters its strings use: saturn_string_characters() (saturn_text.cmake)
# writes them as a characters file for CHARS, or for ONLY with a sheet, whose CHARS says what the sheet draws. CACHE
# <glyphs> in font lets a font past VDP1 VRAM through, with <SYMBOL>_CACHE_GLYPHS, for liblayer2d's text_cache.h; in
# strings it refuses a string with more different characters than that, naming it. A PO file's header says its charset,
# UTF-8 or Shift_JIS; ENCODING shift_jis is the characters file's.
# song (#107) takes a Standard MIDI File and its instruments in a SoundFont 2 (SOUNDFONT), after
# saturn_add_sound_driver(<name>), and gives the song image Janus's sound driver plays (scsp/song.h) in
# const uint8_t <symbol>[<SYMBOL>_SIZE], with <SYMBOL>_VOICES, _TRACKS and _LENGTH (samples at 44,100 Hz); the program
# loads it with scsp_sound_song_load() and plays it with scsp_sound_song_play(). RATE auto does with each of the
# instruments' samples what pcm's does, its notes at the pitch they had (#974). satasset warns, and the build goes
# on, when the song needs more than 32 voices at once or doesn't fit in the sound RAM the driver leaves.
# song takes a tracker's module too (#707): a MOD, an XM, an S3M or an IT, told by what is in the file, with its own
# samples and no SOUNDFONT, and gives the same image, played and stopped the same way; its tracks are the module's
# channels. An effect the song format doesn't carry, a channel with no slot left in VOICES and a sample a slot can't play
# stop the build, each naming its pattern, row and channel, or its sample (sdk/README.md lists the effects).
#
#   saturn_add_model_cost(<name> <model> VIEW <file> [<saturn_add_asset's words for a mesh>...])
#
# A disc that measures the model (#1048, #1050; sdk/cost/model_cost.c): each frame from the place of the view where it takes
# the VDP1 longest, drawn by the master SH-2 alone, by both, and from its list with FIXED. It shows the milliseconds of
# each chip, a page after another, and sdk/tests/model_cost.py reads them on the emulator beside satasset's own estimate.
#
#   saturn_add_button_art(<name>          # the Saturn's buttons as pictures (#1191), for prompts and a controls page
#   	[STYLES fill|outline...]          # white with its letter in ink, or a ring with it in white: each a sprite4 sheet,
#   	                                  # button_art_<style>, a frame a picture, and button_art_<style>_start, START
#   	                                  # twice as wide
#   	[SIZE 16|24|32]                   # of a picture, in dots (default 16)
#   	[PAD])                            # the pad, 280x184, in button_art_pad, and its lit pieces, button_art_pad_keys and
#   	                                  # button_art_pad_shoulders
#
# The program includes "button_art.h" too: each picture's number (BUTTON_ART_A), the button it shows (button_art_inputs[])
# and where each lit piece goes on the pad (button_art_pieces[]). art/buttons/README.md shows them all.
#
# USE (#50) picks a sound's setting from what it is for (docs/decisions.md has the measurements):
#   menu     FORMAT qoa, 44100 Hz stereo: menu music
#   game     FORMAT qoa, 39600 Hz stereo (256 kbps): music while the game runs
#   voice    FORMAT qoa, 32000 Hz mono
#   effect   FORMAT pcm, mono, at the source's own rate, 44100 Hz at most: PCM in sound RAM, played by a slot. A loop
#            of the source's (a WAV's smpl chunk) comes through the conversion, with <SYMBOL>_LOOP_START (#986)
# There is no cutscene: a video's sound is the video codec's.
# qoa (#50) takes any sound, a WAV or whatever ffmpeg reads (MP3, Ogg, FLAC, the sound of an MP4), and links the QOA
# file it encodes into the program, between the symbols <symbol> and <symbol>_end, with <SYMBOL>_RATE, _CHANNELS,
# _SAMPLES, _SIZE, _OCT and _FNS (tools/asset/qoa.c): libcodec decodes it (LIBRARIES codec, codec/qoa.h). It is
# resampled down to RATE, 44,100 Hz (the SCSP's own) unless it says less, and mixed down to CHANNELS.
# The source is a dependency of the conversion, so changing it and building converts it again (#33); a
# model's material files too, which only satasset knows from the OBJ: it writes them in a depfile (#85).
#
#   saturn_asset_file(<variable> <source> # the same conversion as a file for the disc (#913), for what a level or a
#   	NAME <file>                       # mode loads when it needs it: <variable> gets the file's path, for
#   	FORMAT <format>                   # saturn_add_disc's FILES or COMPRESSED, whose name on the disc is <file>. From
#   	[SYMBOL <symbol>]                 # the same folder. FORMAT, or USE effect, and the rest of saturn_add_asset's
#   	[...])                            # words, but strings and qoa. SYMBOL: the source's name without its extension.
#
# The file is the C arrays of saturn_add_asset one after another, each on 4 bytes, in the SH-2's own bytes, so it is read
# straight to where it goes: the pixels first, then the map and the palette; a mesh's characters last. A program whose
# disc has it includes "<symbol>.h", which has the same sizes and counts, for each array <SYMBOL>_<ARRAY>_OFFSET and _SIZE
# (DATA the main one: LOGO_DATA_OFFSET, LOGO_PALETTE_OFFSET), <SYMBOL>_FILE_SIZE, and a function of each array's name
# that gives it from where the file was read: logo(file), logo_palette(file). A mesh's crate(file) is its mesh_t, over
# the file, and crate_levels(file, &room) its levels of detail, whose meshes go in the program's crate_levels_t.
# COMPRESSED is for the file whole, with fs_load(). satasset doesn't measure a song against the sound driver here, as
# saturn_add_asset does: scsp_sound_song_load() refuses one that doesn't fit.
#
#   saturn_qoa_file(<variable> <sound>    # a sound to play from the disc (codec/stream.h, #17): <variable> gets
#   	NAME <file>                       # the QOA file's path, for saturn_add_disc's FILES, whose name on the disc
#   	[USE menu|game|voice]             # is <file>. USE, RATE and CHANNELS as FORMAT qoa's. From the same folder.
#   	[RATE <hz>] [CHANNELS 1|2])
#   saturn_pcm_file(<variable> <sound>    # a sound to play from the disc with nothing to decode (codec/stream.h's pcm,
#   	NAME <file>                       # #1265): <variable> gets the file's path, for saturn_add_disc's FILES. BITS,
#   	[BITS 8|16] [RATE <hz>]           # 8 unless said; RATE at most and CHANNELS as the source has them unless said.
#   	[CHANNELS 1|2])
#   saturn_video_file(<variable> <movie>  # a video to play from the disc (codec/video.h, #50), from any file
#   	NAME <file>                       # ffmpeg reads, ffmpeg being on PATH: <variable> gets the video file's
#   	[SIZE <w>x<h>] [FPS <n>[/<d>]]    # path, for saturn_add_disc's FILES, whose name on the disc is <file>.
#   	[FORMAT p8|rgb555] [RATE <KB>]    # What isn't given is satvideo's default: 320x224, 15 frames a second,
#   	[SOUND_RATE <hz>] [CHANNELS 1|2]  # 256 colours, 170 KB a second of picture, its sound in QOA at 44,100 Hz in
#   	[NO_SOUND] [KEY <frames>]         # stereo. KEY: the most frames from one key frame to the next, 60. FILTER:
#   	[FILTER <ffmpeg filter>])         # an ffmpeg video filter run before the picture is scaled. From the same
#                                        # folder.
#   saturn_add_dsp_program(<name> <source.dsp>   # a program saturn_add_disc or saturn_add_program made, and
#   	[NAME <symbol>])                  # the SCU DSP program's source; default: the file's name without its extension
#
# satdsp assembles the source (tools/dsp/dsp_asm.h has the language: the SCU User's Manual's mnemonics) and the
# program includes "<symbol>.h": const uint32_t <symbol>[<SYMBOL>_WORDS], which scu_dsp_program_load takes, and each
# label's address as <SYMBOL>_<LABEL>, what scu_dsp_program_pc_set and a job's cpu_job_dsp_t.pc are given (#49). An
# error in the source fails the build, naming the file and the line; changing the source assembles it again.
#
#   saturn_add_scsp_program(<name> <source.scsp>  # a program saturn_add_disc or saturn_add_program made, and
#   	[NAME <symbol>])                  # the SCSP DSP program's source; default: the file's name without its extension
#
# satscsp assembles the source (tools/scsp_dsp/README.md has the language and what it refuses) and the program
# includes "<symbol>.h": <symbol>_coef, _madrs and _steps, their counts, <SYMBOL>_RBL, the index of each named
# coefficient and address, and <SYMBOL>_PROGRAM, a scsp_dsp_program_t's initializer for scsp_dsp_program_load (#1240):
#   static const scsp_dsp_program_t echo = ECHO_PROGRAM;
# An error in the source fails the build, naming the file and the line; changing the source assembles it again.
#
#   saturn_budget(<name>                  # a program saturn_add_disc or saturn_add_program made, and the most it may
#   	<memory> <size>[K|M]...)          # take of each memory: a build over one fails, naming the memory, its budget
#                                        # and the five biggest things in it (#692). K is 1024 bytes and M 1024 K.
#
# The memories: HIGH_WORK_RAM and LOW_WORK_RAM, from the program's first byte there to its last, .bss and the overlays'
# region too (not the crash screen's symbols, which are after it); VDP1_VRAM, VDP2_VRAM, COLOR_RAM and SOUND_RAM, the
# arrays of saturn_add_asset's and saturn_asset_file's assets, each in the memory its format is for (tools/sym/size.c's
# ASSET_ARRAYS: a sprite in the VDP1's, its palette in the colour RAM), and the sound driver; DISC, the files of the
# disc's data track. What a program makes in those memories as it runs is not counted: only it knows.
#
# `cmake --build <build> --target <name>_size` writes the same count whole, with or without budgets: each memory by
# section, function, variable, asset and source file, and the stacks and heaps left (tools/sym/size.c, satsym size).

include_guard(GLOBAL)

foreach(_var IN ITEMS SATURN_JANUS_STAGE SATURN_IP_SX SATURN_IP_DIR)
	if(NOT ${_var})
		message(FATAL_ERROR "saturn.cmake: ${_var} is not set")
	endif()
endforeach()

# What each configuration builds of libjanus (#433): its archives and start objects, which follow the configuration's
# flags. In this repository's build under a generator with several configurations, libjanus.cmake gives each one its
# folder, lib/<config>, and the link looks there before lib/, where the specs and scripts are. An installed Janus
# holds the one configuration it was built in, in its lib/, as does a build with one configuration. A global
# property, as the ones below (#99).
if(NOT SATURN_JANUS_STAGE_BUILT)
	set(SATURN_JANUS_STAGE_BUILT "${SATURN_JANUS_STAGE}/lib")
endif()
set_property(GLOBAL PROPERTY SATURN_JANUS_STAGE_BUILT "${SATURN_JANUS_STAGE_BUILT}")

# Where a program's .bin, .map and disc go (#433). Under a generator with several configurations CMake puts each
# configuration's .elf in <folder>/<config>, and what is made from it goes beside it, so that a Debug and a Release
# build of one program don't write over each other's. With one configuration it is the program's folder, as before.
function(_saturn_config_folder out_var)
	get_property(_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
	if(_multi)
		set(${out_var} "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>" PARENT_SCOPE)
	else()
		set(${out_var} "${CMAKE_CURRENT_BINARY_DIR}" PARENT_SCOPE)
	endif()
endfunction()

include(${CMAKE_CURRENT_LIST_DIR}/janus_flags.cmake)
# The 68000's programs (saturn_add_m68k_program, saturn_embed_m68k_program), in a file of their own.
include(${CMAKE_CURRENT_LIST_DIR}/saturn_m68k.cmake)

if(CMAKE_HOST_WIN32)
	set(_saturn_host_exe ".exe")
else()
	set(_saturn_host_exe "")
endif()
set(SATURN_AS "${SATURN_TOOLCHAIN}/bin/sh2eb-elf-as${_saturn_host_exe}")
set(SATURN_LD "${SATURN_TOOLCHAIN}/bin/sh2eb-elf-ld${_saturn_host_exe}")

# A function sees the variables of the folder that calls it, not those of the folder that included this
# file. A project that adds sdk/ with add_subdirectory calls saturn_add_disc from a folder of its own, where
# these are empty (#99): they go in global properties, which every folder sees, and saturn_add_disc
# reads them back under the same names. SATURN_JANUS_STAGE, SATURN_TOOLCHAIN and SATURN_HOST_TOOLS are cache
# variables, global already; this file's own folder is CMAKE_CURRENT_FUNCTION_LIST_DIR.
foreach(_var IN ITEMS SATURN_IP_SX SATURN_IP_DIR SATURN_AS SATURN_LD)
	set_property(GLOBAL PROPERTY ${_var} "${${_var}}")
endforeach()

# What build.pre.mk gives a program's compile: SH_CFLAGS (-std=c11 -Wbad-function-cast and its own
# SH_CFLAGS_shared, below: not the library's env.mk list) and SH_CXXFLAGS (-std=c++17, the C++ list and
# the same shared list). janus.specs at compile adds -m2 -mb -flto -ffunction-sections and the rest, and
# the assembler's --isa=sh2 --big; -B is where gcc looks for the specs files. build.pre.mk sets no -O, so
# there a program's own flags are the only ones. Here a program that sets none keeps libjanus's Release (or
# Debug) flags, as it had before #100, so its binary doesn't change; one that sets its own gets them after
# all of these (SATURN_PROGRAM_COMPILE_OPTIONS, below), so its own -O is the one in effect.
# janus-main.specs only changes the link, so it goes on the link line (saturn_add_disc).
set(SATURN_PROGRAM_FLAGS
	-W
	-Wall
	-Wduplicated-branches
	-Wduplicated-cond
	-Wextra
	-Winit-self
	-Wmissing-include-dirs
	-Wno-format
	-Wno-main
	-Wnull-dereference
	-Wshadow
	-Wstrict-aliasing
	-Wunused
	-Wunused-parameter
	-save-temps=obj)
set(SATURN_PROGRAM_FLAGS_CXX
	-std=c++17
	-fno-exceptions
	-fno-rtti
	-fno-unwind-tables
	-fno-asynchronous-unwind-tables
	-fno-threadsafe-statics
	-fno-use-cxa-atexit)
# Not on saturn_program's interface: CMake writes a dependency's interface options after the target's own,
# so there a program's -Os came before Janus's -O2, and the last -O wins (#100). saturn_add_disc puts these
# on the program as its first own options, and what the program adds after that call comes after them. A
# global property, as the three above (#99). libjanus's own flags are a property of their own: a program with
# its own SPECS doesn't get them (#90), and one without gets them where it always had them.
# -D_DEFAULT_SOURCE goes with -std: -std=c11 and -std=c++17 define __STRICT_ANSI__, under which picolibc's
# headers hide what isn't ISO C (strdup, strlcpy...), which libyaul's headers gave a program (#48).
# -idirafter the toolchain's include folder is for clangd, not GCC (#48): the C library's headers are picolibc's
# there now, not Janus's in its stage or install, and clangd, parsing as i386, knows no folder of GCC's.
# GCC already searches it and drops the copy (gcc -v: the same search list in C and C++), and CMake leaves a
# compile option on the line where it takes an implicit include folder off it (Janus installed into the
# toolchain's own folder: its -isystem was gone, and with it janus.h, for clangd).
set_property(GLOBAL PROPERTY SATURN_PROGRAM_COMPILE_OPTIONS
	-D_DEFAULT_SOURCE
	"-idirafter${SATURN_TOOLCHAIN}/sh2eb-elf/include"
	"$<$<COMPILE_LANGUAGE:C,ASM>:-std=c11;-Wbad-function-cast>"
	"$<$<COMPILE_LANGUAGE:CXX>:${SATURN_PROGRAM_FLAGS_CXX}>"
	${SATURN_PROGRAM_FLAGS})
# In the repository an assert of a test's or a sample's own names its file from sdk/, as libjanus's do (#103,
# libjanus.cmake), so its programs don't depend on where the tree sits (#1228). Not in an installed Janus (its
# JanusConfig.cmake is beside this file): a game's asserts keep the path they had. A game outside sdk/ that adds it with
# add_subdirectory() keeps it too, since only paths under sdk/ are mapped.
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/JanusConfig.cmake")
	cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH _saturn_sdk_dir)
	set_property(GLOBAL APPEND PROPERTY SATURN_PROGRAM_COMPILE_OPTIONS "-fmacro-prefix-map=${_saturn_sdk_dir}/=")
endif()
set_property(GLOBAL PROPERTY SATURN_PROGRAM_JANUS_FLAGS
	"$<IF:$<CONFIG:Debug>,${LIBJANUS_FLAGS_DEBUG},${LIBJANUS_FLAGS_RELEASE}>")
if(NOT TARGET saturn_program)
	add_library(saturn_program INTERFACE)
	if(TARGET janus_stage)
		add_dependencies(saturn_program janus_stage)
	endif()
	# The stage's include/ stands for the compiler's own include folder, where libjanus installs janus.h
	# and its libc; include/janus/ is what build.janus.mk adds for a program (JANUS_CFLAGS_shared, as -I),
	# since janus.h includes its headers by their bare names (<bios.h>).
	target_include_directories(saturn_program SYSTEM INTERFACE "${SATURN_JANUS_STAGE}/include")
	target_include_directories(saturn_program INTERFACE "${SATURN_JANUS_STAGE}/include/janus")
	# build.pre.mk's SH_LDFLAGS. A configuration's own folder first (#433), when it has one: gcc takes the start
	# files from the first -B folder that holds them, and ld libjanus.a from the first -L.
	if(NOT SATURN_JANUS_STAGE_BUILT STREQUAL "${SATURN_JANUS_STAGE}/lib")
		target_link_options(saturn_program INTERFACE "-B${SATURN_JANUS_STAGE_BUILT}" "-L${SATURN_JANUS_STAGE_BUILT}")
	endif()
	target_link_options(saturn_program INTERFACE
		"-B${SATURN_JANUS_STAGE}/lib"
		"-L${SATURN_JANUS_STAGE}/lib"
		-static
		-Wl,--gc-sections)
endif()

# A file linked into <program> as it is, between <symbol> and <symbol>_end: libjanus's BUILTIN_ASSETS (#89),
# bin2o's three steps, with the toolchain's own programs, because the build runs no shell on any of Windows,
# Linux and macOS. bin2o assembles a section header, links the file with ld --format binary through a linker
# script that names the symbol, and sets the section's flags with objcopy. A function of its own so that a
# file can also go into a program after saturn_add_disc made it (saturn_embed_m68k_program, #104). <caller>
# names the public function in the errors.
function(_saturn_builtin_asset caller program file symbol)
	# bin2o's fixed values (sdk/janus/tools/bin2o/bin2o), set here and not at this file's top (#99).
	set(_bin2o_aflags --fatal-warnings --isa=sh2 --big --reduce-memory-overheads) # bin2o's AFLAGS
	set(_bin2o_arch elf32-sh) # bin2o's ARCH
	set(_bin2o_section rodata) # bin2o's DATA_SECTION
	set(_bin2o_section_flags alloc,load,data,readonly) # bin2o's objcopy flags
	get_property(SATURN_AS GLOBAL PROPERTY SATURN_AS)
	get_property(SATURN_LD GLOBAL PROPERTY SATURN_LD)

	# The object is a custom command's output and a source of the program, and CMake gives the command's rule
	# only to a target of the folder that adds it: so it is added from the program's own folder.
	get_target_property(_source_dir ${program} SOURCE_DIR)
	get_target_property(_binary_dir ${program} BINARY_DIR)
	if(NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL _source_dir)
		message(FATAL_ERROR "${caller}(${program}): called from ${CMAKE_CURRENT_SOURCE_DIR}, and '${program}' "
			"is made in ${_source_dir}: call it from the folder that makes the program")
	endif()
	if(NOT symbol MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
		message(FATAL_ERROR "${caller}(${program}): BUILTIN_ASSETS: '${symbol}' is not a C identifier")
	endif()
	get_target_property(_symbols ${program} SATURN_BUILTIN_SYMBOLS)
	if(_symbols AND symbol IN_LIST _symbols)
		message(FATAL_ERROR "${caller}(${program}): BUILTIN_ASSETS: '${symbol}' twice")
	endif()
	set_property(TARGET ${program} APPEND PROPERTY SATURN_BUILTIN_SYMBOLS "${symbol}")

	set(_builtin "${_binary_dir}/${program}.builtin")
	# .ALIGN 2 is SH gas's power of two, 4 bytes, so the section is 4-aligned and its size rounded up to 4, as
	# bin2o's. file(CONFIGURE) rewrites it only when it changes, so the objects aren't rebuilt at every configure.
	file(CONFIGURE OUTPUT "${_builtin}/align.s"
		CONTENT ".SECTION \".${_bin2o_section}\"\n.ALIGN 2\n" @ONLY)
	# cmake_path and not get_filename_component(... ABSOLUTE), here and in every path of this file that can be a build's
	# output: that one writes a Windows short name long (C:/Users/RUNNER~1 as C:/Users/runneradmin), and Ninja, which
	# compares the text, then finds no rule that makes the file (#20: a build under such a folder stopped).
	cmake_path(ABSOLUTE_PATH file BASE_DIRECTORY "${_source_dir}" NORMALIZE OUTPUT_VARIABLE _abs)
	# bin2o's own linker script text.
	file(CONFIGURE OUTPUT "${_builtin}/${symbol}.x"
		CONTENT "SECTIONS\n{\n  .${_bin2o_section} :\n  {\n     _${symbol} = .;\n     *(.data);\n     _${symbol}_end = .;\n  }\n}\n" @ONLY)
	add_custom_command(OUTPUT "${_builtin}/${symbol}.o"
		COMMAND "${SATURN_AS}" ${_bin2o_aflags} -o "${_builtin}/${symbol}.align.o" "${_builtin}/align.s"
		COMMAND "${SATURN_LD}" --no-warn-mismatch --format binary --oformat ${_bin2o_arch} "${file}"
			--format ${_bin2o_arch} "${_builtin}/${symbol}.align.o" -o "${_builtin}/${symbol}.r.o"
			-r -T "${_builtin}/${symbol}.x"
		COMMAND "${CMAKE_OBJCOPY}" --set-section-flags ".${_bin2o_section}=${_bin2o_section_flags}"
			"${_builtin}/${symbol}.r.o" "${_builtin}/${symbol}.o"
		# ld is given the file as written, from the program's folder, as make gives it to bin2o, so ld's own
		# _binary_ symbols get the same names.
		WORKING_DIRECTORY "${_source_dir}"
		DEPENDS "${_abs}" "${_builtin}/align.s" "${_builtin}/${symbol}.x"
		COMMENT "Builtin asset ${symbol} of ${program}"
		VERBATIM)
	set_source_files_properties("${_builtin}/${symbol}.o" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
	# build.post.bin.mk adds each object to SH_SRCS, the program's link.
	target_sources(${program} PRIVATE "${_builtin}/${symbol}.o")
endfunction()

# <out> gets one COMMAND of add_custom_command, `...`, that is run only in the configurations where <when> is 1:
# each argument is its own generator expression, so in the others all of them are empty, CMake drops the empty
# arguments, and a command left with none is no command. One argument per expression, because a path with a comma
# would split a $<IF:>.
function(_saturn_command_when when out)
	set(_command COMMAND)
	foreach(_arg IN LISTS ARGN)
		list(APPEND _command "$<${when}:${_arg}>")
	endforeach()
	set(${out} ${_command} PARENT_SCOPE)
endfunction()

# One line of the list satsym size reads (tools/sym/size.c, #692): a program's assets, disc's files and budgets, its
# fields separated by a tab. They are the target's property, which file(GENERATE) reads once every call is made.
function(_saturn_size_line program)
	list(JOIN ARGN "\t" _line)
	set_property(TARGET ${program} APPEND PROPERTY SATURN_SIZE_LINES "${_line}")
endfunction()

# The list, <name>.size.txt, and for a program whose memories have a budget, <command_var>, the COMMAND that checks them,
# and <depends_var>, what it reads: none in the others, whose build runs what it did. Where satsym isn't built there is
# no check, and saturn_budget refuses the budget.
function(_saturn_size_check name command_var depends_var)
	_saturn_config_folder(_config_out)
	set(_list "${_config_out}/${name}.size.txt")
	file(GENERATE OUTPUT "${_list}" CONTENT "$<JOIN:$<TARGET_PROPERTY:${name},SATURN_SIZE_LINES>,\n>\n"
		NEWLINE_STYLE UNIX)
	find_program(SATURN_SATSYM satsym HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	set(_command "")
	set(_depends "")
	if(SATURN_SATSYM)
		set(_when "$<BOOL:$<TARGET_PROPERTY:${name},SATURN_BUDGET>>")
		_saturn_command_when("${_when}" _command "${SATURN_SATSYM}" size "$<TARGET_FILE:${name}>" --assets "${_list}"
			--quiet)
		set(_depends "$<${_when}:${_list}>" "$<${_when}:${SATURN_SATSYM}>")
	endif()
	set(${command_var} ${_command} PARENT_SCOPE)
	set(${depends_var} ${_depends} PARENT_SCOPE)
endfunction()

# <name>_size: the whole report. What the program is made of, ARGN, is a file dependency.
function(_saturn_size_target name)
	if(NOT SATURN_SATSYM)
		return()
	endif()
	_saturn_config_folder(_config_out)
	add_custom_target(${name}_size
		COMMAND "${SATURN_SATSYM}" size "$<TARGET_FILE:${name}>" --assets "${_config_out}/${name}.size.txt"
		DEPENDS ${ARGN}
		COMMENT "Size of ${name}"
		VERBATIM)
endfunction()

function(saturn_budget name)
	if(NOT TARGET ${name})
		message(FATAL_ERROR "saturn_budget(${name}): no program '${name}'; call saturn_add_disc or saturn_add_program first")
	endif()
	if(NOT SATURN_SATSYM)
		message(FATAL_ERROR "saturn_budget(${name}): satsym not found: build the host tools first (tools/README.md) and "
			"configure with -DSATURN_HOST_TOOLS=<their build folder>")
	endif()
	set(_budgets ${ARGN})
	if(NOT _budgets)
		message(FATAL_ERROR "saturn_budget(${name}): it takes a memory and its size, HIGH_WORK_RAM 900K")
	endif()
	while(_budgets)
		list(POP_FRONT _budgets _memory _size)
		# satsym's own names (size.c's ZONES), checked here so that a wrong one stops the configure.
		if(NOT _memory MATCHES "^(HIGH_WORK_RAM|LOW_WORK_RAM|VDP1_VRAM|VDP2_VRAM|COLOR_RAM|SOUND_RAM|DISC)$")
			message(FATAL_ERROR "saturn_budget(${name}): '${_memory}' is none of HIGH_WORK_RAM, LOW_WORK_RAM, VDP1_VRAM, "
				"VDP2_VRAM, COLOR_RAM, SOUND_RAM and DISC")
		endif()
		if(NOT "${_size}" MATCHES "^[0-9]+[KM]?$")
			message(FATAL_ERROR "saturn_budget(${name}): ${_memory}'s size '${_size}' is no number of bytes, K or M")
		endif()
		get_target_property(_has ${name} SATURN_BUDGET)
		if(_has AND _memory IN_LIST _has)
			message(FATAL_ERROR "saturn_budget(${name}): ${_memory} twice")
		endif()
		set_property(TARGET ${name} APPEND PROPERTY SATURN_BUDGET ${_memory})
		_saturn_size_line(${name} budget "${_memory}=${_size}")
	endwhile()
endfunction()

# An overlay of <program>'s (#905): its sources, which the program's link puts in its overlays' region and the build
# writes as <NAME>.OVL. Declared before the program (saturn_add_disc or saturn_add_program), which reads them back
# from global properties, as the folder that calls this may not be the one that included saturn.cmake (#99).
function(saturn_add_overlay program overlay)
	cmake_parse_arguments(PARSE_ARGV 2 arg "" "REGION;FUNCTION_ORDER" "SOURCES;LIBRARIES")
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	if(TARGET ${program})
		message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): the program is made already: declare its "
			"overlays before its saturn_add_disc or saturn_add_program, whose link places them")
	endif()
	# The file's name on the disc is <overlay>.OVL, an ISO 9660 Level 1 name (8.3, A-Z 0-9 _), so the primary tree
	# holds it as it is, whatever ISO9660_FULL_NAMES says, and the loader finds it by that name in either tree.
	if(NOT overlay MATCHES "^[A-Z0-9_]+$")
		message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): an overlay's name is 1 to 8 of A-Z, 0-9 and _, "
			"its file's name on the disc (<name>.OVL)")
	endif()
	string(LENGTH "${overlay}" _length)
	if(_length GREATER 8)
		message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): an overlay's name is 1 to 8 of A-Z, 0-9 and _, "
			"its file's name on the disc (<name>.OVL)")
	endif()
	if(NOT arg_SOURCES)
		message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): SOURCES is required")
	endif()
	get_property(_overlays GLOBAL PROPERTY SATURN_OVERLAYS_${program})
	if(overlay IN_LIST _overlays)
		message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): declared twice")
	endif()
	# The header's index is a byte (overlay_file.h).
	list(LENGTH _overlays _count)
	if(_count GREATER_EQUAL 255)
		message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): a program has 255 overlays at most "
			"(the index in an overlay file's header is a byte)")
	endif()
	set(_sources "")
	foreach(_src IN LISTS arg_SOURCES)
		cmake_path(ABSOLUTE_PATH _src BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
		list(APPEND _sources "${_src}")
	endforeach()
	# Both are the program's (#1155): libjanus holds what there is one of in the machine, and the SGL face its start.
	foreach(_lib IN ITEMS janus sgl)
		if(_lib IN_LIST arg_LIBRARIES)
			message(FATAL_ERROR "saturn_add_overlay(${program} ${overlay}): LIBRARIES: ${_lib} is the program's, not an "
				"overlay's")
		endif()
	endforeach()
	set_property(GLOBAL PROPERTY SATURN_OVERLAY_${program}_${overlay}_LIBRARIES "${arg_LIBRARIES}")
	set_property(GLOBAL APPEND PROPERTY SATURN_OVERLAYS_${program} "${overlay}")
	set_property(GLOBAL PROPERTY SATURN_OVERLAY_${program}_${overlay}_SOURCES "${_sources}")
	set_property(GLOBAL PROPERTY SATURN_OVERLAY_${program}_${overlay}_REGION "${arg_REGION}")
	set(_order "")
	if(arg_FUNCTION_ORDER)
		cmake_path(ABSOLUTE_PATH arg_FUNCTION_ORDER BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE
			OUTPUT_VARIABLE _order)
	endif()
	set_property(GLOBAL PROPERTY SATURN_OVERLAY_${program}_${overlay}_ORDER "${_order}")
endfunction()

# The path of an overlay's file (#1267), which the program's binary command writes (_saturn_program).
function(saturn_overlay_file program overlay out_var)
	get_property(_overlays GLOBAL PROPERTY SATURN_OVERLAYS_${program})
	if(NOT overlay IN_LIST _overlays)
		message(FATAL_ERROR "saturn_overlay_file(${program} ${overlay}): no overlay of that name: declare it first with "
			"saturn_add_overlay(${program} ${overlay} SOURCES ...)")
	endif()
	_saturn_config_folder(_config_out)
	set(${out_var} "${_config_out}/${program}.overlays/${overlay}.OVL" PARENT_SCOPE)
endfunction()

# OVERLAY_REGION's regions (#905, #1119), checked: <region>_RAM, <region>_SIZE and <region>_OVERLAYS, the ones declared
# in it, for each region in <prefix>_REGIONS. A program's only region may have no name: it is "-" there.
function(_saturn_overlay_regions caller name overlays prefix)
	set(_args "${ARGN}")
	list(LENGTH _args _count)
	set(_usage "OVERLAY_REGION HIGH|LOW <size>, or a name before each one's when there are several: "
		"OVERLAY_REGION <NAME> HIGH|LOW <size> ...")
	string(CONCAT _usage ${_usage})
	if(_count EQUAL 2)
		list(PREPEND _args "-")
	elseif(_count EQUAL 0)
		message(FATAL_ERROR "${caller}(${name}): its overlays (${overlays}) need ${_usage}")
	else()
		math(EXPR _rest "${_count} % 3")
		if(NOT _rest EQUAL 0)
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION '${ARGN}': its overlays (${overlays}) need ${_usage}")
		endif()
	endif()
	set(_regions "")
	while(_args)
		list(POP_FRONT _args _region _ram _size)
		# The name is part of the link's symbols; HIGH and LOW are left out so that a name forgotten is an error.
		if(NOT _region STREQUAL "-" AND (NOT _region MATCHES "^[A-Z0-9_]+$" OR _region MATCHES "^(HIGH|LOW)$"))
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION: '${_region}' is no region's name: A-Z, 0-9 and _, and "
				"not HIGH or LOW")
		endif()
		if(_region IN_LIST _regions)
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION ${_region} is given twice")
		endif()
		if(NOT _ram MATCHES "^(HIGH|LOW)$")
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION ${_ram}: the region is in HIGH or LOW work RAM")
		endif()
		# A size the linker script reads as a number: decimal or 0x hexadecimal, a multiple of 4, as the region's end
		# is the heap's start (and ___end's, which satsym takes 4-aligned).
		if(NOT _size MATCHES "^(0[xX][0-9A-Fa-f]+|[1-9][0-9]*)$")
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION's size '${_size}' is no number")
		endif()
		# Through math(), which reads 0x: if()'s EQUAL doesn't, and would let 0x0 by.
		math(EXPR _bytes "${_size}")
		math(EXPR _rest "${_bytes} % 4")
		if(_bytes EQUAL 0 OR NOT _rest EQUAL 0)
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION's size ${_size} is not a multiple of 4 above 0")
		endif()
		list(APPEND _regions "${_region}")
		set(_overlays_${_region} "")
		set(${prefix}_${_region}_RAM "${_ram}" PARENT_SCOPE)
		set(${prefix}_${_region}_SIZE "${_size}" PARENT_SCOPE)
	endwhile()

	# Each overlay in its region: the only one, or the one it names.
	list(LENGTH _regions _count)
	foreach(_ovl IN LISTS overlays)
		get_property(_region GLOBAL PROPERTY SATURN_OVERLAY_${name}_${_ovl}_REGION)
		if(_region STREQUAL "" AND _count EQUAL 1)
			set(_region "${_regions}")
		elseif(_region STREQUAL "")
			message(FATAL_ERROR "${caller}(${name}): overlay ${_ovl} doesn't say which of the program's regions it goes in: "
				"saturn_add_overlay(${name} ${_ovl} SOURCES ... REGION <one of ${_regions}>)")
		elseif(_region STREQUAL "-" OR NOT _region IN_LIST _regions)
			message(FATAL_ERROR "${caller}(${name}): overlay ${_ovl} goes in REGION ${_region}, which OVERLAY_REGION "
				"'${ARGN}' doesn't have")
		endif()
		list(APPEND _overlays_${_region} "${_ovl}")
	endforeach()
	foreach(_region IN LISTS _regions)
		if(NOT _overlays_${_region})
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION ${_region} has no overlay: declare one with "
				"saturn_add_overlay(${name} <NAME> SOURCES ... REGION ${_region}) before this call")
		endif()
		set(${prefix}_${_region}_OVERLAYS "${_overlays_${_region}}" PARENT_SCOPE)
	endforeach()
	set(${prefix}_REGIONS "${_regions}" PARENT_SCOPE)
endfunction()

# The start of the link's symbols of a region, whose _start and _end follow: the one with no name has the names every
# program with overlays has (#905), which in a program with named regions are the first one's.
function(_saturn_overlay_symbol region out_var)
	if(region STREQUAL "-")
		set(${out_var} "janus_overlay_region" PARENT_SCOPE)
	else()
		set(${out_var} "janus_overlay_region_${region}" PARENT_SCOPE)
	endif()
endfunction()

# The program's overlays compile after what makes its headers. The headers of its calls (#1217): saturn_add_asset's
# (and so saturn_add_button_art's), saturn_add_dsp_program's, saturn_add_scsp_program's and, through saturn_add_disc,
# saturn_asset_file's, each of which notes its header in the program's SATURN_PROGRAM_HEADERS. And the project's own (#1232): the program's sources
# that an add_custom_command makes, and the targets its add_dependencies() names. All of them may come after
# saturn_add_disc, where the overlays' targets are made, so this runs when the program's folder ends (DEFER). The
# dependency is a target's, not a source's: it holds in Makefiles too, where each header is made once, before the
# overlays, and the program then finds it made. It waits for the project's targets itself, so that one that runs the
# same command doesn't run it at the same time. A changed input compiles the overlays that include the header again, by
# the compiler's list of what they read.
function(_saturn_overlay_headers program)
	get_target_property(_headers ${program} SATURN_PROGRAM_HEADERS)
	if(NOT _headers)
		set(_headers "")
	endif()
	# Any generated source, as a project may #include one of any name; not an object, which no compile reads. CMake
	# tells GENERATED of this folder's commands, in whatever order they and the sources were given; one from another
	# folder has a target there, which the program's add_dependencies() names. A generator expression is no file yet.
	get_target_property(_sources ${program} SOURCES)
	foreach(_src IN LISTS _sources)
		if(NOT _src MATCHES "\\$<|\\.(o|obj|a)$")
			get_property(_generated SOURCE "${_src}" PROPERTY GENERATED)
			if(_generated)
				list(APPEND _headers "${_src}")
			endif()
		endif()
	endforeach()
	list(REMOVE_DUPLICATES _headers)
	# The project's targets: all the program waits for but the overlays' own, which wait for this.
	get_target_property(_targets ${program} MANUALLY_ADDED_DEPENDENCIES)
	if(NOT _targets)
		set(_targets "")
	endif()
	get_property(_overlays GLOBAL PROPERTY SATURN_OVERLAYS_${program})
	list(REMOVE_ITEM _targets ${program}_overlay_roots)
	foreach(_ovl IN LISTS _overlays)
		list(REMOVE_ITEM _targets ${program}_overlay_${_ovl}_object)
	endforeach()
	if(NOT _headers AND NOT _targets)
		return()
	endif()
	add_custom_target(${program}_overlay_headers DEPENDS ${_headers})
	if(_targets)
		add_dependencies(${program}_overlay_headers ${_targets})
	endif()
	foreach(_ovl IN LISTS _overlays)
		add_dependencies(${program}_overlay_${_ovl} ${program}_overlay_headers)
	endforeach()
endfunction()

# What an overlay's sources can't define (#1218), in <file>: a linker script of ASSERTs that the ld -r of the overlay's
# sources reads after their objects, so DEFINED is true of what they define and of nothing else (a static name, or one
# only referred to, is not). The overlay is linked at the region with the program, so a definition there satisfies the
# program's reference, weak or not, and it would run, or be read, with nothing of it loaded:
# - main, user_init, user_early_init and sys_start: Janus's start calls or reads them (kernel/sys/init.c) before main,
#   which is what loads the first overlay. The crash was at the program's start, with no word at the link.
# - The names Janus's libraries define weak, for a program to give its own, and use on their own schedule, the waits
#   of overlay_load() among them (watch.h's hooks), or for the whole program: malloc's family, the file calls and
#   the standard streams.
# - C++'s replaceable operator new and delete (#1219), all 20 weak in libjanus (common/c++-runtime.cxx): one definition
#   of a global one is the whole program's, resident code and libraries included. A class's own are other names, an
#   overlay that only uses them refers to them and defines none, and no library an overlay takes has them: they link.
# Janus's own weak names that start with two underscores are the libraries' and no program's.
function(_saturn_overlay_check file program overlay)
	set(_who "saturn.cmake: overlay ${overlay} of ${program}:")
	set(_lines "/* Written by saturn.cmake for ${program}: what its overlay ${overlay} can't define (#1218). */\n")
	foreach(_name IN ITEMS main user_init user_early_init sys_start)
		string(APPEND _lines "ASSERT (!DEFINED (_${_name}), \"${_who} ${_name} is used before any overlay is loaded, so it "
			"goes in the program (#1218)\")\n")
	endforeach()
	foreach(_name IN ITEMS watch_wait_begin watch_wait_end watch_progress malloc free realloc calloc memalign
			posix_memalign aligned_alloc read write close stdin stdout stderr)
		string(APPEND _lines "ASSERT (!DEFINED (_${_name}), \"${_who} ${_name} replaces Janus's for the whole program, which "
			"uses it whatever overlay is loaded, or none, so it goes in the program (#1218)\")\n")
	endforeach()
	# The operators by the names GCC gives them here (nm on libjanus.a and libsupc++.a: std::size_t is unsigned int, j),
	# with SH's leading underscore. Each pair is what follows _Z<operator> in the name, and the parameters as written.
	set(_new_forms "j=std::size_t" "jRKSt9nothrow_t=std::size_t, const std::nothrow_t &"
		"jSt11align_val_t=std::size_t, std::align_val_t"
		"jSt11align_val_tRKSt9nothrow_t=std::size_t, std::align_val_t, const std::nothrow_t &")
	set(_delete_forms "Pv=void *" "Pvj=void *, std::size_t" "PvRKSt9nothrow_t=void *, const std::nothrow_t &"
		"PvSt11align_val_t=void *, std::align_val_t" "PvjSt11align_val_t=void *, std::size_t, std::align_val_t"
		"PvSt11align_val_tRKSt9nothrow_t=void *, std::align_val_t, const std::nothrow_t &")
	foreach(_operator IN ITEMS nw na dl da)
		set(_word new)
		set(_array "")
		if(_operator MATCHES "^d")
			set(_word delete)
		endif()
		if(_operator MATCHES "a$")
			set(_array "[]")
		endif()
		foreach(_form IN LISTS _${_word}_forms)
			string(REPLACE "=" ";" _form "${_form}")
			list(GET _form 0 _suffix)
			list(GET _form 1 _parameters)
			string(APPEND _lines "ASSERT (!DEFINED (__Z${_operator}${_suffix}), \"${_who} operator ${_word}${_array}"
				"(${_parameters}) replaces Janus's for the whole program, which uses it whatever overlay is loaded, or "
				"none, so it goes in the program (#1219)\")\n")
		endforeach()
	endforeach()
	# Rewritten only when it changes, so the overlay isn't linked again at every configure.
	file(CONFIGURE OUTPUT "${file}" CONTENT "${_lines}" @ONLY NEWLINE_STYLE UNIX)
endfunction()

# The program's copy of janus.x with its overlays (#905), in <script_var>: its regions (_saturn_overlay_regions', in
# <prefix>), an OVERLAY statement for each with one section for each of its overlays, each beginning with the header the
# link writes (overlay_file.h), their segments, the build id's note in the program's read-only data, and the checks.
function(_saturn_overlay_script caller name overlays prefix script_var)
	set(_script "${${script_var}}")
	# Each marker once, as LOW_WORK_RAM_SECTIONS' are: a janus.x without one is not the one these lines were written for.
	function(_saturn_overlay_replace what with)
		string(FIND "${_script}" "${what}" _first)
		string(FIND "${_script}" "${what}" _last REVERSE)
		if(_first EQUAL -1 OR NOT _first EQUAL _last)
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION: janus.x doesn't hold '${what}' once")
		endif()
		string(REPLACE "${what}" "${with}" _script "${_script}")
		set(_script "${_script}" PARENT_SCOPE)
	endfunction()

	set(_phdrs "")
	set(_rest "")
	set(_index 0)
	foreach(_ovl IN LISTS overlays)
		# FUNCTION_ORDER's lines (#703), satsym order's for this overlay: first in its .text, so the functions they name
		# go there in that order. The script is written at configure, so a changed file configures again.
		set(_order_lines "")
		get_property(_order GLOBAL PROPERTY SATURN_OVERLAY_${name}_${_ovl}_ORDER)
		if(_order)
			if(NOT EXISTS "${_order}")
				message(FATAL_ERROR "saturn_add_overlay(${name} ${_ovl}): FUNCTION_ORDER ${_order} isn't there: "
					"sdk/tests/function_order.py --overlay makes it from the program built without it")
			endif()
			set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_order}")
			file(STRINGS "${_order}" _lines)
			foreach(_line IN LISTS _lines)
				if(_line MATCHES "^ *\\*\\(\\.overlay\\.${_ovl}\\.text\\.[^ ()]+\\)$")
					string(APPEND _order_lines "    ${_line}\n")
				elseif(NOT _line MATCHES "^/\\*.*\\*/$" AND NOT _line STREQUAL "")
					message(FATAL_ERROR "saturn_add_overlay(${name} ${_ovl}): FUNCTION_ORDER ${_order} isn't an order of "
						"this overlay (satsym order --overlay ${_ovl} writes one): ${_line}")
				endif()
			endforeach()
		endif()
		string(APPEND _phdrs "overlay_${_ovl} PT_LOAD;\n  ")
		# The header's first 12 bytes: the magic, the version, the index, then the CRC, a zero and the size, which
		# satpack overlay writes, as it writes the 20 bytes of the build id after them.
		string(CONCAT _section_${_ovl}
			"    .overlay.${_ovl}\n"
			"    {\n"
			"      LONG (0x4A4F564C)\n"
			"      BYTE (1) BYTE (${_index}) BYTE (0) BYTE (0)\n"
			"      LONG (0)\n"
			"      LONG (0) LONG (0) LONG (0) LONG (0) LONG (0)\n"
			"${_order_lines}"
			"      *(.overlay.${_ovl}.text .overlay.${_ovl}.text.*)\n"
			"      *(.overlay.${_ovl}.rodata .overlay.${_ovl}.rodata.* .overlay.${_ovl}.rdata)\n"
			"      *(.overlay.${_ovl}.data .overlay.${_ovl}.data.* .overlay.${_ovl}.sdata .overlay.${_ovl}.sdata.*)\n"
			"      *(.overlay.${_ovl}.bss .overlay.${_ovl}.bss.* .overlay.${_ovl}.sbss .overlay.${_ovl}.sbss.*)\n"
			"      . = ALIGN (4);\n"
			"    } :overlay_${_ovl}\n")
		# Nothing refers to a constructor or to the unwinder's tables, so --gc-sections would drop them, and the link
		# that must stop would leave an object never made (#1058). KEEP by its name here, and not .overlay.*, which
		# would keep the overlay's unused functions too.
		foreach(_kept IN ITEMS .ctors .dtors .init_array .fini_array .eh_frame .gcc_except_table)
			string(APPEND _rest "     KEEP (*(.overlay.${_ovl}${_kept} .overlay.${_ovl}${_kept}.*))\n")
		endforeach()
		math(EXPR _index "${_index} + 1")
	endforeach()

	# The regions of each work RAM, in the place janus.x keeps for them: every region's symbols, then its overlays. Low
	# work RAM's place is before the other's in the script.
	list(GET ${prefix}_REGIONS 0 _first_region)
	foreach(_ram IN ITEMS LOW HIGH)
		if(_ram STREQUAL "LOW")
			set(_base "___lwram_bss_end")
		else()
			set(_base "___janus_overlay_program_end")
		endif()
		set(_given "")
		set(_places_${_ram} "")
		set(_end_${_ram} "")
		foreach(_region IN LISTS ${prefix}_REGIONS)
			if(NOT ${prefix}_${_region}_RAM STREQUAL _ram)
				continue()
			endif()
			_saturn_overlay_symbol(${_region} _symbol)
			set(_size "${${prefix}_${_region}_SIZE}")
			string(REPLACE "-" "" _named "${_region}")
			string(APPEND _given " ${_named} ${_ram} ${_size}")
			string(APPEND _places_${_ram}
				"  ___${_symbol}_start = ALIGN (${_base}, 16);\n"
				"  ___${_symbol}_end = ___${_symbol}_start + ${_size};\n")
			if(_region STREQUAL _first_region AND NOT _region STREQUAL "-")
				string(APPEND _places_${_ram}
					"  ___janus_overlay_region_start = ___${_symbol}_start;\n"
					"  ___janus_overlay_region_end = ___${_symbol}_end;\n")
			endif()
			set(_base "___${_symbol}_end")
			set(_end_${_ram} "${_base}")
		endforeach()
		if(_end_${_ram} STREQUAL "")
			continue()
		endif()
		set(_last_ram ${_ram})
		string(REGEX REPLACE " +" " " _given "${_given}")
		string(PREPEND _places_${_ram}
			"/* The program's overlays (saturn.cmake, OVERLAY_REGION${_given}, #905): one region, where every\n"
			"   * overlay is linked, and each one's section the file the build writes as <NAME>.OVL. Their load addresses\n"
			"   * follow the region, one overlay after another: nothing loads them there, as the program's binary leaves\n"
			"   * them out, but ld refuses two sections loaded at one address. NOCROSSREFS stops a link where an overlay\n"
			"   * refers to another. With several regions here (#1119) each has its OVERLAY statement, and the load\n"
			"   * addresses follow the last one's end. */\n")
		set(_load "${_end_${_ram}}")
		foreach(_region IN LISTS ${prefix}_REGIONS)
			if(NOT ${prefix}_${_region}_RAM STREQUAL _ram)
				continue()
			endif()
			_saturn_overlay_symbol(${_region} _symbol)
			string(APPEND _places_${_ram} "  OVERLAY ___${_symbol}_start : NOCROSSREFS AT (${_load})\n  {\n")
			set(_checks "")
			string(REPLACE "-" "" _named "${_region}")
			string(REGEX REPLACE "(.+)" " \\1" _named "${_named}")
			foreach(_ovl IN LISTS ${prefix}_${_region}_OVERLAYS)
				string(APPEND _places_${_ram} "${_section_${_ovl}}")
				string(APPEND _checks
					"  ___janus_overlay_${_ovl}_size = SIZEOF (.overlay.${_ovl});\n"
					"  ASSERT (SIZEOF (.overlay.${_ovl}) <= ${${prefix}_${_region}_SIZE},\n"
					"    \"saturn.cmake: overlay ${_ovl} is bigger than its program's OVERLAY_REGION${_named} (#905)\")\n")
				set(_load "LOADADDR (.overlay.${_ovl}) + SIZEOF (.overlay.${_ovl})")
			endforeach()
			string(APPEND _places_${_ram} "  }\n${_checks}")
		endforeach()
	endforeach()

	# After the last OVERLAY statement of the script, whichever RAM's: ld gives a section to the first pattern that names
	# it, and .overlay.* would take the other RAM's overlays.
	string(APPEND _places_${_last_ram}
		"\n"
		"  /* What an overlay holds that its section doesn't place (constructors, thread-local variables, cache-through\n"
		"   * data, the unwinder's tables): nothing would run it or find it at the load, so the link stops. */\n"
		"  .overlay.rest 0 (NOLOAD) :\n"
		"  {\n"
		"     ___janus_overlay_rest_start = .;\n"
		"${_rest}"
		"     *(.overlay.*)\n"
		"     ___janus_overlay_rest_end = .;\n"
		"  } :NONE\n"
		"  ASSERT (___janus_overlay_rest_end == ___janus_overlay_rest_start,\n"
		"    \"saturn.cmake: an overlay holds sections it can't: constructors or destructors, thread-local variables, "
		"cache-through data or the unwinder's tables (#905)\")\n")

	_saturn_overlay_replace("/* OVERLAY_PHDRS */" "${_phdrs}")
	_saturn_overlay_replace("/* OVERLAY_BUILD_ID */"
		".note.gnu.build-id :\n  {\n     ___janus_build_id = .;\n     KEEP (*(.note.gnu.build-id))\n  } :text")
	if(_end_LOW)
		string(CONCAT _low "${_places_LOW}"
			"  ASSERT (${_end_LOW} <= ___janus_lwram_start + ___janus_lwram_size,\n"
			"    \"saturn.cmake: the overlays' region runs past low work RAM's end (#905)\")")
		_saturn_overlay_replace("/* OVERLAY_REGION_LOW */" "${_low}")
		_saturn_overlay_replace("  ___lwram_end = ___lwram_bss_end;" "  ___lwram_end = ${_end_LOW};")
	endif()
	if(_end_HIGH)
		string(CONCAT _high
			"  ___janus_overlay_program_end = ___bss_end;\n\n"
			"  ${_places_HIGH}\n"
			"  ___end = ${_end_HIGH};")
		_saturn_overlay_replace("  ___end = ___bss_end;" "${_high}")
	endif()
	set(${script_var} "${_script}" PARENT_SCOPE)
endfunction()

# A program's LIBRARIES, or an overlay's (#1155), in <libs_var>: with what each stands on and in the link's order; and in
# <named_var> the ones the caller named itself, whose headers it includes.
function(_saturn_libraries_order libs_var named_var)
	set(_libs ${${libs_var}})
	# libgame2d stands on liblayer2d (#46), which a program that takes it needn't name; after it on the link line,
	# where ld looks for what it leaves undefined. So does libsgl: its list is liblayer2d's draw_list_work (#579) and
	# slDispSpriteHV's turn is sprite_turn_fine's (#577).
	# The ones the program named itself, whose headers it includes (below): a libsgl program doesn't include the
	# headers of the two libraries libsgl stands on (#669), a libgame2d one may (game2d.h, "With the middle layer").
	set(_named ${_libs})
	if("game2d" IN_LIST _libs)
		list(APPEND _named layer2d)
	endif()
	if(("game2d" IN_LIST _libs) OR ("sgl" IN_LIST _libs))
		list(REMOVE_ITEM _libs layer2d)
		list(APPEND _libs layer2d)
	endif()
	# libmic3d's texture sets stand on liblayer2d's texture_cache (#700), so a program that names both has layer2d after
	# mic3d whatever the order it names them in. One that uses no set needn't name layer2d.
	if(("mic3d" IN_LIST _libs) AND ("layer2d" IN_LIST _libs))
		list(REMOVE_ITEM _libs layer2d)
		list(APPEND _libs layer2d)
	endif()
	# libsgl's models are libmic3d's model_draw (#586): mic3d after sgl too. A program that draws no model links
	# none of it: model_draw.c is the only file of libmic3d's libsgl calls, and its own object in the archive.
	if("sgl" IN_LIST _libs)
		list(REMOVE_ITEM _libs mic3d)
		list(APPEND _libs mic3d)
		# And its movies are libcodec's film.h (#936), linked only where a CPK function is called.
		list(REMOVE_ITEM _libs codec)
		list(APPEND _libs codec)
	endif()

	set(${libs_var} "${_libs}" PARENT_SCOPE)
	set(${named_var} "${_named}" PARENT_SCOPE)
endfunction()

# Makes <target> wait for library <lib> and, when <named> has it, include its headers, as each one's build.<name>.mk
# gives them to a program: its folder include/<name> when the library installs its headers in one of its own (tga, bcl,
# mic3d). Not by -I, as those .mk give it, but by -idirafter, which GCC searches after every other folder: a header of
# the program's, types.h, config.h or text.h, in any folder it adds and in whatever order, is the one its #include finds,
# and not a library's of the same name (#669). <mic3d/types.h> names the library's whichever way. <who> names the caller
# in the error.
function(_saturn_library_add target who lib named asserts)
	if(asserts AND TARGET janus_${lib}_asserts_${asserts})
		add_dependencies(${target} janus_${lib}_asserts_${asserts})
	elseif(TARGET janus_${lib})
		add_dependencies(${target} janus_${lib})
	elseif(NOT EXISTS "${SATURN_JANUS_STAGE}/lib/lib${lib}.a")
		message(FATAL_ERROR "${who}: Janus has no library '${lib}' (no lib${lib}.a in ${SATURN_JANUS_STAGE}/lib)")
	endif()
	if((lib IN_LIST named) AND (IS_DIRECTORY "${SATURN_JANUS_STAGE}/include/${lib}"))
		# libnet's <arpa/inet.h> is picolibc's name too, and has more (#47): its folder goes before the system's.
		if(lib STREQUAL "net")
			target_include_directories(${target} PRIVATE "${SATURN_JANUS_STAGE}/include/net")
		else()
			target_compile_options(${target} PRIVATE "-idirafter${SATURN_JANUS_STAGE}/include/${lib}")
		endif()
	endif()
endfunction()

# What saturn_add_disc and saturn_add_program share: the program, its files linked in, and its binary
# (build.pre.mk and build.post.bin.mk). <caller> names the public function in the errors; the rest are its
# arguments.
function(_saturn_program caller name)
	cmake_parse_arguments(PARSE_ARGV 2 arg "LOW_WORK_RAM;PROFILE;INTEGER_PRINTF" "ASSERTS;LINKER_SCRIPT;LOG_LEVEL;CRASH_SYMBOLS;FUNCTION_ORDER"
		"SOURCES;LIBRARIES;BUILTIN_ASSETS;SPECS;LOW_WORK_RAM_SECTIONS;OVERLAY_REGION")
	if(NOT arg_SOURCES)
		message(FATAL_ERROR "${caller}(${name}): SOURCES is required")
	endif()
	# The overlays (#905): saturn_add_overlay's, and their regions.
	get_property(_overlays GLOBAL PROPERTY SATURN_OVERLAYS_${name})
	if(_overlays OR arg_OVERLAY_REGION)
		if(NOT _overlays)
			message(FATAL_ERROR "${caller}(${name}): OVERLAY_REGION with no overlay: declare them with "
				"saturn_add_overlay(${name} <NAME> SOURCES ...) before this call")
		endif()
		_saturn_overlay_regions(${caller} ${name} "${_overlays}" _overlay ${arg_OVERLAY_REGION})
		if(arg_LINKER_SCRIPT OR arg_SPECS)
			message(FATAL_ERROR "${caller}(${name}): overlays place their region in janus.x's copy: a program with its own "
				"LINKER_SCRIPT or SPECS has no copy of janus.x to place them in")
		endif()
		# The table overlay_load() reads (overlay.h): each overlay's name, file and size, the link's symbol, and its
		# region's index (#1119). A word for each, where overlay.c keeps its file's first sector once it has found it
		# (#908). And the regions, where the link put them, whose other members are overlay.c's to fill.
		string(CONCAT _table
			"/* Written by saturn.cmake for ${name}: its overlays, the table overlay_load() reads (#905). */\n\n"
			"#include <stddef.h>\n#include <stdint.h>\n\n#include <mm/overlay.h>\n\n")
		foreach(_ovl IN LISTS _overlays)
			string(APPEND _table "extern const uint8_t __janus_overlay_${_ovl}_size[];\n")
		endforeach()
		set(_region_table "")
		foreach(_region IN LISTS _overlay_REGIONS)
			_saturn_overlay_symbol(${_region} _symbol)
			string(APPEND _table "extern uint8_t __${_symbol}_start[];\nextern uint8_t __${_symbol}_end[];\n")
			if(_region STREQUAL "-")
				set(_region_name "NULL")
			else()
				set(_region_name "\"${_region}\"")
			endif()
			string(APPEND _region_table
				"\t{ .name = ${_region_name}, .start = __${_symbol}_start, .end = __${_symbol}_end },\n")
		endforeach()
		string(APPEND _table "\nconst overlay_entry_t __janus_overlay_table[] = {\n")
		foreach(_ovl IN LISTS _overlays)
			set(_region_index 0)
			foreach(_region IN LISTS _overlay_REGIONS)
				if(_ovl IN_LIST _overlay_${_region}_OVERLAYS)
					break()
				endif()
				math(EXPR _region_index "${_region_index} + 1")
			endforeach()
			string(APPEND _table
				"\t{ \"${_ovl}\", \"${_ovl}.OVL\", __janus_overlay_${_ovl}_size, ${_region_index} },\n")
		endforeach()
		list(LENGTH _overlays _count)
		string(APPEND _table "};\n\nconst uint32_t __janus_overlay_count = ${_count};\n"
			"\nfad_t __janus_overlay_fads[${_count}];\n")
		list(LENGTH _overlay_REGIONS _count)
		string(APPEND _table "\noverlay_region_t __janus_overlay_regions[] = {\n${_region_table}};\n"
			"\nconst uint32_t __janus_overlay_region_count = ${_count};\n")
		set(_table_file "${CMAKE_CURRENT_BINARY_DIR}/${name}.overlays.c")
		file(CONFIGURE OUTPUT "${_table_file}" CONTENT "${_table}" @ONLY NEWLINE_STYLE UNIX)
		list(APPEND arg_SOURCES "${_table_file}")
	endif()
	list(LENGTH arg_BUILTIN_ASSETS _builtin_count)
	math(EXPR _builtin_odd "${_builtin_count} % 2")
	if(_builtin_odd)
		message(FATAL_ERROR "${caller}(${name}): BUILTIN_ASSETS takes pairs: <file> <symbol>")
	endif()
	_saturn_libraries_order(arg_LIBRARIES _named_libraries)

	set(_out "${CMAKE_CURRENT_BINARY_DIR}")
	_saturn_config_folder(_config_out)
	set(_bin "${_config_out}/${name}.bin")
	get_property(_built GLOBAL PROPERTY SATURN_JANUS_STAGE_BUILT)
	# The libraries' asserts (#1149): with their words as they are (WORDS, the default); each still checked and the
	# program stopped with an address and no words (QUIET); or out (NONE), but the checks of what comes from outside
	# the program. _lib_dir is where this program's archives are: the stage's folder of libraries, or the one of them
	# built that way (libjanus.cmake).
	set(_lib_dir "${_built}")
	set(_asserts "")
	if(DEFINED arg_ASSERTS AND NOT arg_ASSERTS STREQUAL "WORDS")
		if(NOT arg_ASSERTS MATCHES "^(QUIET|NONE)$")
			message(FATAL_ERROR "${caller}(${name}): ASSERTS is '${arg_ASSERTS}': WORDS, QUIET or NONE")
		endif()
		string(TOLOWER "${arg_ASSERTS}" _asserts)
		set(_lib_dir "${_built}/asserts-${_asserts}")
		if(NOT TARGET janus_asserts_${_asserts} AND NOT CMAKE_CONFIGURATION_TYPES
				AND NOT EXISTS "${_lib_dir}/libjanus.a")
			message(FATAL_ERROR "${caller}(${name}): ASSERTS ${arg_ASSERTS}: no libjanus.a in ${_lib_dir}")
		endif()
	endif()

	# a. The program. The specs in build.post.bin.mk's order: SH_SPECS (janus.specs, janus-main.specs, or the
	# program's own), then SH_CXX_SPECS; janus-main-c++.specs replaces the lib spec of the specs before it (the
	# group with -lstdc++ in it), so it has to come last, on the target and not through the interface.
	add_executable(${name} ${arg_SOURCES})
	# build.post.bin.mk's SH_SRCS_S: .sx is assembly through the C preprocessor, which gcc's driver handles,
	# and CMake's ASM takes .s and .S but not .sx, so the language is said (as libjanus.cmake does for its own).
	foreach(_src IN LISTS arg_SOURCES)
		if(_src MATCHES "\\.sx$")
			set_source_files_properties("${_src}" PROPERTIES LANGUAGE ASM)
		endif()
	endforeach()
	# Linked with gcc, C++ or not: build.post.bin.mk links every program with SH_LD, which build.pre.mk
	# sets to gcc. CMake would link a program with C++ sources with g++, which adds -lstdc++ and -lm after
	# everything (#98); libstdc++ goes in janus-main-c++.specs' group instead, with libjanus and picolibc,
	# which it calls (malloc, abort) and which call it back (#48). A C link of C++ sources still gets CMake's
	# CMAKE_CXX_IMPLICIT_LINK_LIBRARIES, empty here: the compiler checks build a static library
	# (sh2eb-elf.cmake), so CMake sees no link to read them from. sdk/tests/cxx_link.py fails if one shows up.
	set_target_properties(${name} PROPERTIES SUFFIX ".elf" LINKER_LANGUAGE C)
	target_link_libraries(${name} PRIVATE saturn_program)
	if(_asserts)
		# -B too: gcc searches a -B folder before every -L, the stage's lib/ among them (measured, #1149).
		target_link_options(${name} BEFORE PRIVATE "-B${_lib_dir}" "-L${_lib_dir}")
		if(TARGET janus_asserts_${_asserts})
			add_dependencies(${name} janus_asserts_${_asserts})
		endif()
	endif()

	# The program's own specs (#90): build.post.bin.mk passes SH_SPECS to every compile and to the link. A file
	# that exists goes by its full path, since the compile and the link don't run in the program's folder; any
	# other name is gcc's to find in the -B folders (the stage's lib/).
	set(_specs "")
	set(_spec_files "")
	foreach(_spec IN LISTS arg_SPECS)
		cmake_path(ABSOLUTE_PATH _spec BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _abs)
		if(EXISTS "${_abs}" AND NOT IS_DIRECTORY "${_abs}")
			set(_spec "${_abs}")
			list(APPEND _spec_files "${_abs}")
		elseif(EXISTS "${SATURN_JANUS_STAGE}/lib/${_spec}" AND NOT IS_DIRECTORY "${SATURN_JANUS_STAGE}/lib/${_spec}")
			# A name gcc finds in the -B folder, the stage's lib/ (`SPECS janus.specs ...`): the compile and the
			# link read that file, so it is theirs as a program's own is (#192).
			list(APPEND _spec_files "${SATURN_JANUS_STAGE}/lib/${_spec}")
		endif()
		list(APPEND _specs "-specs=${_spec}")
	endforeach()
	# Janus's compile options as the program's first own ones: what the caller adds to it after this call
	# comes after them on the compile line, so its own -O wins (#100). With its own specs, the specs are its
	# compile, as in make, and libjanus's flags stay out (docs/decisions.md). Either way janus-assert.specs comes
	# last: NDEBUG unless the program defines DEBUG, which keeps its asserts on and off as libyaul's assert.h did
	# (#48, the file says why).
	get_property(_options GLOBAL PROPERTY SATURN_PROGRAM_COMPILE_OPTIONS)
	set(_assert_specs "-specs=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/janus-assert.specs")
	if(arg_SPECS)
		target_compile_options(${name} PRIVATE "${_options}" "-B${SATURN_JANUS_STAGE}/lib" ${_specs} ${_assert_specs})
		if(_spec_files)
			# A changed specs file compiles the program again, and links it again.
			set_property(SOURCE ${arg_SOURCES} APPEND PROPERTY OBJECT_DEPENDS ${_spec_files})
			set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${_spec_files})
		endif()
	else()
		get_property(_janus_flags GLOBAL PROPERTY SATURN_PROGRAM_JANUS_FLAGS)
		target_compile_options(${name} PRIVATE "${_options}" "${_janus_flags}" "-B${SATURN_JANUS_STAGE}/lib"
			-specs=janus.specs ${_assert_specs})
		set(_specs -specs=janus.specs)
	endif()
	# The log's threshold (#26), with the program's own specs too: it isn't one of the flags they replace.
	janus_log_level_flag(_log_level "${caller}(${name}): LOG_LEVEL" "${arg_LOG_LEVEL}")
	target_compile_options(${name} PRIVATE "${_log_level}")
	# The profiling zones (<sys/profile.h>, #693): without PROFILE nothing defines JANUS_PROFILE, so the program's
	# compile line is the one it had before the option existed.
	if(arg_PROFILE)
		target_compile_definitions(${name} PRIVATE JANUS_PROFILE=1)
	endif()
	# picolibc's integer printf and scanf (#1031): its libc.a has every variant under a name of its own, and vfprintf and
	# vfscanf, which the rest of the family calls, are names for the one its build chose, the one with floating point.
	if(arg_INTEGER_PRINTF)
		target_link_options(${name} PRIVATE "-Wl,--defsym=_vfprintf=___i_vfprintf" "-Wl,--defsym=_vfscanf=___i_vfscanf")
	endif()

	# The specs the compile reads, which gcc finds as it finds the link's, so CMake sees neither (#192):
	# janus-assert.specs, and janus.specs (its cc1 and asm specs) when the program has no SPECS of its own, whose
	# files the lines above give. A changed one compiles the program again, and the link follows.
	set(_compile_specs "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/janus-assert.specs")
	if(NOT arg_SPECS)
		list(APPEND _compile_specs "${SATURN_JANUS_STAGE}/lib/janus.specs")
	endif()
	set_property(SOURCE ${arg_SOURCES} APPEND PROPERTY OBJECT_DEPENDS ${_compile_specs})

	# The program's own linker script (#90). gcc puts the link spec, and so its -T, ahead of every -L on ld's
	# command line, and ld looks for a -T script, and for what it INCLUDEs, in the current folder and then
	# only in the -L folders given before it (janus-stage.specs says the same of Janus's own scripts). A specs
	# file of the program's own puts the script's folder there: in front of the program's specs' link spec,
	# which names the script; with none, in place of janus.specs' -T ldscripts/janus.x.
	#
	# LOW_WORK_RAM_SECTIONS (#502) is a script of the program's own too: the stage's janus.x with the patterns in
	# its .lwram.sections, which comes before .text, so they take the input sections they name before .text's and
	# .rodata's patterns do, and the .bss ones in its .lwram.bss, ahead of .bss's (#532). A program with its own
	# LINKER_SCRIPT or SPECS names them in its own script.
	#
	# Overlays (#905) are such a script too: the region, the overlays' sections and their checks in its copy of janus.x
	# (_saturn_overlay_script), with LOW_WORK_RAM_SECTIONS' patterns when the program has both.
	set(_ld "")
	set(_janus_x "${SATURN_JANUS_STAGE}/lib/ldscripts/janus.x")
	set(_script "")
	set(_written_for "")
	if(arg_LOW_WORK_RAM_SECTIONS OR _overlays)
		file(READ "${_janus_x}" _script)
	endif()
	if(arg_LOW_WORK_RAM_SECTIONS)
		if(arg_LINKER_SCRIPT OR arg_SPECS)
			message(FATAL_ERROR "${caller}(${name}): LOW_WORK_RAM_SECTIONS puts sections in janus.x's .lwram.sections: "
				"a program with its own LINKER_SCRIPT or SPECS puts them in its own script")
		endif()
		# Each pattern goes to the loaded part (.lwram.sections, in LWRAM.BIN) or to the zeroed one (.lwram.bss, in
		# no file, #532) by the name it starts with: ld can't sort input sections by their type, and .data and .bss
		# have the same flags (SHF_ALLOC | SHF_WRITE), so a .bss section in the loaded part would be its zeros in
		# LWRAM.BIN, read from the disc. The names GCC and janus.x's .bss give zeroed sections are the zeroed ones;
		# a pattern that starts with one of them names only those. One whose text before its first wildcard could
		# still become one (`*foo*`, `.b*`) would name both, and stops here.
		set(_zeroed_names ".bss" ".sbss" ".lwram.bss" ".gnu.linkonce.b." ".gnu.linkonce.sb." "COMMON")
		set(_loaded_patterns "")
		set(_zeroed_patterns "")
		foreach(_pattern IN LISTS arg_LOW_WORK_RAM_SECTIONS)
			if(_pattern MATCHES "[ 	()\"]")
				message(FATAL_ERROR "${caller}(${name}): LOW_WORK_RAM_SECTIONS: '${_pattern}' is not one input "
					"section pattern (no spaces, parentheses or quotes)")
			endif()
			# The text before the first of ld's wildcards (*, ? and [), all of it when there is none.
			string(LENGTH "${_pattern}" _literal_length)
			set(_wildcard OFF)
			foreach(_char IN ITEMS "*" "?" "[")
				string(FIND "${_pattern}" "${_char}" _at)
				if(NOT _at EQUAL -1)
					set(_wildcard ON)
					if(_at LESS _literal_length)
						set(_literal_length ${_at})
					endif()
				endif()
			endforeach()
			string(SUBSTRING "${_pattern}" 0 ${_literal_length} _literal)
			set(_kind loaded)
			foreach(_zeroed IN LISTS _zeroed_names)
				string(FIND "${_literal}" "${_zeroed}" _at)
				string(FIND "${_zeroed}" "${_literal}" _within)
				if(_at EQUAL 0)
					set(_kind zeroed)
					break()
				elseif(_wildcard AND _within EQUAL 0)
					set(_kind both)
				endif()
			endforeach()
			if(_kind STREQUAL "both")
				message(FATAL_ERROR "${caller}(${name}): LOW_WORK_RAM_SECTIONS: '${_pattern}' may name zeroed "
					"sections and loaded ones: start it with the sections' name (.text, .rodata, .data or .bss), "
					"so the .bss goes where it is zeroed and not into LWRAM.BIN")
			endif()
			list(APPEND _${_kind}_patterns "${_pattern}")
		endforeach()
		foreach(_kind IN ITEMS loaded zeroed)
			if(_kind STREQUAL "loaded")
				set(_marker "/* LOW_WORK_RAM_SECTIONS */")
			else()
				set(_marker "/* LOW_WORK_RAM_SECTIONS_BSS */")
			endif()
			string(FIND "${_script}" "${_marker}" _first)
			string(FIND "${_script}" "${_marker}" _last REVERSE)
			if(_first EQUAL -1 OR NOT _first EQUAL _last)
				message(FATAL_ERROR "${caller}(${name}): LOW_WORK_RAM_SECTIONS: ${_janus_x} doesn't hold "
					"'${_marker}' once")
			endif()
			set(_placed "")
			if(NOT "${_${_kind}_patterns}" STREQUAL "")
				string(JOIN " " _patterns ${_${_kind}_patterns})
				set(_placed "*(${_patterns})")
				# The loaded part's end rounded to 4, as .lwram's is: ___lwram_image_end is then where the file the
				# build writes ends, whichever of the two sections holds the last byte.
				if(_kind STREQUAL "loaded")
					string(APPEND _placed "\n     . = ALIGN (4);")
				endif()
			endif()
			string(REPLACE "${_marker}" "${_placed}" _script "${_script}")
		endforeach()
		set(_ld "${_out}/${name}.lwram.x")
		set(_written_for "its LOW_WORK_RAM_SECTIONS (#502)")
	endif()
	if(_overlays)
		_saturn_overlay_script(${caller} ${name} "${_overlays}" _overlay _script)
		set(_ld "${_out}/${name}.overlays.x")
		if(_written_for)
			string(APPEND _written_for " and ")
		endif()
		string(APPEND _written_for "its overlays (#905)")
	endif()
	if(arg_LOW_WORK_RAM_SECTIONS OR _overlays)
		set(_content "/* Written by saturn.cmake for ${name}: janus.x with ${_written_for}. */\n\n${_script}")
		set(_old "")
		if(EXISTS "${_ld}")
			file(READ "${_ld}" _old)
		endif()
		if(NOT _old STREQUAL _content)
			file(WRITE "${_ld}" "${_content}")
		endif()
		# A changed janus.x writes the copy again (in this repository libjanus.cmake copies it to the stage at
		# configure, before this reads it).
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_janus_x}")
	elseif(arg_LINKER_SCRIPT)
		cmake_path(ABSOLUTE_PATH arg_LINKER_SCRIPT BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _ld)
		if(NOT EXISTS "${_ld}" OR IS_DIRECTORY "${_ld}")
			message(FATAL_ERROR "${caller}(${name}): LINKER_SCRIPT: no file ${_ld}")
		endif()
	endif()
	if(_ld)
		get_filename_component(_ld_dir "${_ld}" DIRECTORY)
		# In gcc's spec language a space ends an argument and % starts a directive; a backslash makes the
		# character after it an ordinary one (gcc.cc's do_spec_1), so a folder with spaces stays one argument.
		foreach(_var IN ITEMS _ld _ld_dir)
			string(REPLACE "\\" "\\\\" _escaped "${${_var}}")
			string(REPLACE "%" "\\%" _escaped "${_escaped}")
			string(REPLACE " " "\\ " ${_var}_spec "${_escaped}")
		endforeach()
		if(arg_SPECS)
			set(_link "%rename link saturn_program_link\n\n*link:\n-L${_ld_dir_spec} %(saturn_program_link)\n")
		else()
			set(_link "*link:\n-L${_ld_dir_spec} -T ${_ld_spec}\n")
		endif()
		# Written as it is (file(CONFIGURE) would read an @NAME@ in the path as a variable), and only when it
		# changes, so the program isn't linked again at every configure.
		set(_ld_specs "${_out}/${name}.ld.specs")
		set(_content "# Written by saturn.cmake for ${name}: its linker script, ${_ld} (#90).\n\n${_link}")
		set(_old "")
		if(EXISTS "${_ld_specs}")
			file(READ "${_ld_specs}" _old)
		endif()
		if(NOT _old STREQUAL _content)
			file(WRITE "${_ld_specs}" "${_content}")
		endif()
		list(APPEND _specs "-specs=${_ld_specs}")
		#? A file the script INCLUDEs is no dependency of the link: changing it alone doesn't link again.
		#? ld's --dependency-file would name them; not used yet. Meanwhile a program names them in LINK_DEPENDS.
		set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${_ld}" "${_ld_specs}")
	endif()
	# janus-stage.specs wraps the link spec of the specs before it (it says why): Janus's scripts, which a
	# program's own may INCLUDE (ldscripts/janus-c++.x), resolve in the stage.
	list(APPEND _specs "-specs=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/janus-stage.specs")
	# A program on the SGL face (LIBRARIES sgl) starts as SGL's start does (#269): Janus's start with SGL's description
	# of it, libsgl.a's start.o, which keeps what SGL keeps from the BIOS (#583): sgl-main.specs in janus-main.specs'
	# place.
	if(NOT arg_SPECS)
		if("sgl" IN_LIST arg_LIBRARIES)
			list(APPEND _specs -specs=sgl-main.specs)
		else()
			list(APPEND _specs -specs=janus-main.specs)
		endif()
	endif()
	# build.post.bin.mk's SH_SRCS_CXX: .cxx, .cpp, .cc and .C, which CMake compiles as C++ too. MATCHES is
	# case-sensitive, so .c stays C.
	# An overlay's sources count too (#1058): what it calls of the C++ runtime is the program's.
	set(_overlay_sources "")
	foreach(_ovl IN LISTS _overlays)
		get_property(_sources GLOBAL PROPERTY SATURN_OVERLAY_${name}_${_ovl}_SOURCES)
		list(APPEND _overlay_sources ${_sources})
	endforeach()
	foreach(_src IN LISTS arg_SOURCES _overlay_sources)
		if(_src MATCHES "\\.(cxx|cpp|cc|C)$")
			list(APPEND _specs -specs=janus-main-c++.specs)
			break()
		endif()
	endforeach()
	target_link_options(${name} PRIVATE ${_specs} "-Wl,-Map,${_config_out}/${name}.map")
	# The functions in the order of a file satsym order wrote (#703), the rest after them as ld would have them. Without
	# it the link's command is as it was, so the program is the same bytes.
	if(arg_FUNCTION_ORDER)
		get_filename_component(_order "${arg_FUNCTION_ORDER}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
		if(NOT EXISTS "${_order}")
			message(FATAL_ERROR "${caller}(${name}): FUNCTION_ORDER ${_order} isn't there: "
				"sdk/tests/function_order.py makes it from the program built without it")
		endif()
		target_link_options(${name} PRIVATE "-Wl,--section-ordering-file=${_order}")
		set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${_order}")
	endif()

	# The stage's files the link reads (#139), as libjanus's specs name them: janus-main.specs' startfile
	# (janus-crt0%O, init%O) and lib (-ljanus); crti, crtbegin, crtend and crtn are the toolchain's. gcc finds them in the
	# -B and -L folders, so CMake sees none of them as an input of the link, and janus_stage only orders the
	# builds: a changed libjanus.a was built again and the programs kept the old one. As files, a newer one links
	# the program again, in this tree (where janus and janus_stage make them) and against an installed Janus
	# (where they are its sh2eb-elf/lib, and installing it again over the same prefix links again). Every
	# program gets all three: its own SPECS may still name them (SPECS janus.specs janus-main.specs) and CMake
	# can't read a specs file; a link more gives the same bytes, a link less leaves the program stale.
	set(_stage_files "")
	list(APPEND _stage_files "${_built}/janus-crt0.o" "${_built}/init.o" "${_lib_dir}/libjanus.a")
	# libsgl's specs and link check too (#269, #533), staged with libsgl (libjanus.cmake). Its start files are Janus's
	# since #583 (libsgl.a's start.o describes SGL's start): libsgl.a is the optional libraries' (below).
	if("sgl" IN_LIST arg_LIBRARIES)
		list(APPEND _stage_files "${SATURN_JANUS_STAGE}/lib/sgl-main.specs" "${SATURN_JANUS_STAGE}/lib/sgl.x"
			"${_built}/sgl-layout.o")
	endif()
	set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${_stage_files})
	# Janus's linker scripts too (#188): janus.specs' -T ldscripts/janus.x and the fragments janus.x and a
	# program's own script INCLUDE. Without them a changed janus.x or janus-tls.x linked nothing again (measured:
	# every .elf older than the scripts after a build).
	set(_stage_scripts janus.x janus-c++.x janus-tls.x janus-tls-blocks.x janus-exit.x janus-eh.x janus-got.x)
	list(TRANSFORM _stage_scripts PREPEND "${SATURN_JANUS_STAGE}/lib/ldscripts/")
	set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${_stage_scripts})
	# And the specs the link reads (#192): janus.specs (its link spec names janus.x), janus-main.specs (the start
	# files and the libraries), janus-main-c++.specs (a C++ program's libraries), which gcc finds by name in the
	# -B folder, and janus-stage.specs, beside this file. Every program gets them all, as it gets the start files.
	set(_stage_specs janus.specs janus-main.specs janus-main-c++.specs)
	list(TRANSFORM _stage_specs PREPEND "${SATURN_JANUS_STAGE}/lib/")
	list(APPEND _stage_specs "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/janus-stage.specs")
	set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${_stage_specs})

	# The optional libraries (#71): their headers (_saturn_libraries_add), and the -l on the link line ahead of the
	# -ljanus janus-main.specs adds, which the libraries need.
	foreach(_lib IN LISTS arg_LIBRARIES)
		_saturn_library_add(${name} "${caller}(${name})" ${_lib} "${_named_libraries}" "${_asserts}")
		target_link_libraries(${name} PRIVATE "-l${_lib}")
		# A bare -l is no file to CMake either (#139): the archive is, so a changed one links again.
		set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${_lib_dir}/lib${_lib}.a")
	endforeach()

	# a2. The program's files linked as they are (#89).
	if(arg_BUILTIN_ASSETS)
		math(EXPR _builtin_last "${_builtin_count} - 1")
		foreach(_i RANGE 0 ${_builtin_last} 2)
			list(GET arg_BUILTIN_ASSETS ${_i} _file)
			math(EXPR _j "${_i} + 1")
			list(GET arg_BUILTIN_ASSETS ${_j} _symbol)
			_saturn_builtin_asset(${caller} ${name} "${_file}" "${_symbol}")
		endforeach()
	endif()

	# a3. Low work RAM (#502): LOW_WORK_RAM links libjanus's loader (kernel/mm/lwram_image.c), which janus.x
	# requires of a program with sections there. LOW_WORK_RAM_SECTIONS implies it (its script is above, with
	# LINKER_SCRIPT's).
	set(_lwram_image "")
	if(arg_LOW_WORK_RAM OR arg_LOW_WORK_RAM_SECTIONS)
		set(_lwram_image "${_config_out}/${name}.lwram/LWRAM.BIN")
		# janus.x's lwram segment holds code and data together (a pattern may name either), so ld warns that it is
		# writable and executable at every link. The SH-2 has no MMU: nothing reads a segment's flags.
		target_link_options(${name} PRIVATE "-Wl,--undefined=___lwram_image_load" "-Wl,--no-warn-rwx-segments")
	endif()

	# a4. The overlays (#905). Each one's sources compile as the program's do, with what the program target has (its
	# options, definitions and include folders, those the caller adds after this call too), into an object library;
	# ld -r makes them one object, and objcopy renames its sections .overlay.<NAME>.<section>, which the program's copy
	# of janus.x places in the overlay's section (_saturn_overlay_script). Picking them by name and not by their files'
	# names, as libyaul's overlay example does, holds whatever CMake names the objects. janus.specs compiles with -flto
	# -ffat-lto-objects, and its -flto comes after a -fno-lto of the program's: the objects carry the machine code too,
	# and their LTO sections go, so the program's link takes them as compiled and LTO moves nothing in or out of them.
	# With C++ sources (#1058) ld -r also opens the COMDAT groups, and saturn_overlay_cxx.cmake, which says why, makes
	# their weak names the overlay's own. With LIBRARIES (#1155) a second ld -r takes from their archives what the
	# sources' object needs, and saturn_overlay_libraries.cmake makes those names the overlay's own; -d places common
	# symbols, which would otherwise be the program's one, and --unique keeps apart sections of one name from two
	# members, so --gc-sections drops each by itself. With gamemath (#1172) libjanus's members of it are one more
	# archive, and their names weak (saturn_overlay_gamemath.cmake, and after the loop). With C or C++ and assembly
	# (#1167) the LTO sections go from each object before the first ld -r (saturn_overlay_mixed.cmake). One with none
	# of these is made as it always was.
	set(_overlay_outputs "")
	set(_overlay_commands "")
	set(_gamemath_overlays "")
	set(_gamemath_objects "")
	set(_gamemath_names "")
	if(_overlays)
		get_property(SATURN_LD GLOBAL PROPERTY SATURN_LD)
		find_program(SATURN_SATPACK satpack HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
		if(NOT SATURN_SATPACK)
			message(FATAL_ERROR "${caller}(${name}): its overlays' files are satpack's: build the host tools first "
				"(tools/README.md) and pass -DSATURN_HOST_TOOLS=<their build folder>")
		endif()
		set(_overlay_dir "${_config_out}/${name}.overlays")
		# The build id ties the program to its overlays' files: overlay_load() compares the one each file carries with
		# the program's own (overlay_file.h). ld writes its note, and saturn_build_id.cmake then makes it the SHA-1 of
		# the ELF without debug information and symbols, so the same sources give the same id at any path (#1228). Each
		# overlay's segment holds its code and data together, so ld warns that it is writable and executable, as with
		# LOW_WORK_RAM's: the SH-2 has no MMU, nothing reads a segment's flags.
		target_link_options(${name} PRIVATE "-Wl,--build-id=sha1" "-Wl,--no-warn-rwx-segments")
		set(_note "${_overlay_dir}/build-id.note")
		set(_build_id_script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_build_id.cmake")
		set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${_build_id_script}")
		add_custom_command(TARGET ${name} POST_BUILD
			COMMAND "${CMAKE_COMMAND}" "-DELF=$<TARGET_FILE:${name}>" "-DWORK=${_overlay_dir}" "-DOBJCOPY=${CMAKE_OBJCOPY}"
				"-DCC=${CMAKE_C_COMPILER}" -P "${_build_id_script}"
			VERBATIM)
		set(_overlay_commands
			COMMAND "${CMAKE_COMMAND}" -E make_directory "${_overlay_dir}"
			COMMAND "${CMAKE_OBJCOPY}" -O binary -j .note.gnu.build-id "$<TARGET_FILE:${name}>" "${_note}")
		foreach(_ovl IN LISTS _overlays)
			get_property(_sources GLOBAL PROPERTY SATURN_OVERLAY_${name}_${_ovl}_SOURCES)
			set(_target ${name}_overlay_${_ovl})
			add_library(${_target} OBJECT ${_sources})
			foreach(_src IN LISTS _sources)
				if(_src MATCHES "\\.sx$")
					set_source_files_properties("${_src}" PROPERTIES LANGUAGE ASM)
				endif()
			endforeach()
			target_link_libraries(${_target} PRIVATE saturn_program)
			target_compile_options(${_target} PRIVATE "$<TARGET_PROPERTY:${name},COMPILE_OPTIONS>")
			target_compile_definitions(${_target} PRIVATE "$<TARGET_PROPERTY:${name},COMPILE_DEFINITIONS>")
			target_include_directories(${_target} PRIVATE "$<TARGET_PROPERTY:${name},INCLUDE_DIRECTORIES>")
			# The overlay's own libraries (#1155), with what each brings.
			get_property(_libraries GLOBAL PROPERTY SATURN_OVERLAY_${name}_${_ovl}_LIBRARIES)
			# gamemath (#1172) is no archive of its own: the overlay's link takes libjanus's members.
			set(_gamemath OFF)
			if("gamemath" IN_LIST _libraries)
				set(_gamemath ON)
				list(REMOVE_ITEM _libraries gamemath)
			endif()
			_saturn_libraries_order(_libraries _named)
			set(_archives "")
			set(_library_targets "")
			foreach(_lib IN LISTS _libraries)
				_saturn_library_add(${_target} "saturn_add_overlay(${name} ${_ovl})" ${_lib} "${_named}" "${_asserts}")
				# The program's ASSERTS (#1149) is its overlays' too.
				list(APPEND _archives "${_lib_dir}/lib${_lib}.a")
				if(_asserts AND TARGET janus_${_lib}_asserts_${_asserts})
					list(APPEND _library_targets janus_${_lib}_asserts_${_asserts})
				elseif(TARGET janus_${_lib})
					list(APPEND _library_targets janus_${_lib})
				endif()
			endforeach()
			set_property(SOURCE ${_sources} APPEND PROPERTY OBJECT_DEPENDS ${_compile_specs} ${_spec_files})
			set(_object "${_overlay_dir}/${_ovl}.o")
			set(_groups "")
			set(_own "")
			set(_own_script "")
			if(_sources MATCHES "\\.(cxx|cpp|cc|C)(;|$)")
				# No exceptions (#1058): the unwinder reads its tables where the program's link put them, and an overlay
				# has none. After the program's options, so its -fexceptions doesn't count here, and with SHELL:, or
				# CMake would drop it as a repeat of the one among Janus's own options.
				target_compile_options(${_target} PRIVATE "SHELL:$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>")
				set(_groups --force-group-allocation)
				set(_own_script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_overlay_cxx.cmake")
				set(_keep "")
				if(_gamemath)
					set(_keep "-DKEEP=${_overlay_dir}/${_ovl}.gamemath.names")
				endif()
				set(_own COMMAND "${CMAKE_COMMAND}" "-DOBJECT=${_object}" "-DPROGRAM=${name}" "-DOVERLAY=${_ovl}"
					"-DNM=${CMAKE_NM}" "-DOBJDUMP=${CMAKE_OBJDUMP}" "-DOBJCOPY=${CMAKE_OBJCOPY}" ${_keep}
					-P "${_own_script}")
			endif()
			# The ld -r of the sources' objects into <_into>. With C or C++ and assembly, each object loses its LTO
			# sections first (saturn_overlay_mixed.cmake, #1167); any other overlay's command is as it was.
			set(_mixed_script "")
			set(_compiled OFF)
			set(_assembled OFF)
			foreach(_src IN LISTS _sources)
				if(_src MATCHES "\\.(s|S|sx)$")
					set(_assembled ON)
				elseif(_src MATCHES "\\.(c|cxx|cpp|cc|C)$")
					set(_compiled ON)
				endif()
			endforeach()
			if(_compiled AND _assembled)
				set(_mixed_script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_overlay_mixed.cmake")
			endif()
			# What the sources can't define (#1218): read by the ld -r of their objects, which a definition there stops.
			set(_check "${_out}/${name}.overlay_${_ovl}.check.ld")
			_saturn_overlay_check("${_check}" ${name} ${_ovl})
			set(_sources_object "${_overlay_dir}/${_ovl}.own.o")
			set(_into "${_object}")
			if(_libraries OR _gamemath)
				set(_into "${_sources_object}")
			endif()
			if(_mixed_script)
				set(_sources_link COMMAND "${CMAKE_COMMAND}" "-DOBJECT=${_into}" "-DDIR=${_overlay_dir}/${_ovl}.mixed"
					"-DLD=${SATURN_LD}" "-DOBJCOPY=${CMAKE_OBJCOPY}" "-DGROUPS=${_groups}" "-DCHECK=${_check}" -P "${_mixed_script}"
					-- "$<TARGET_OBJECTS:${_target}>")
			else()
				set(_sources_link COMMAND "${SATURN_LD}" -r ${_groups} -o "${_into}" "$<TARGET_OBJECTS:${_target}>"
					"${_check}")
			endif()
			set(_link ${_sources_link})
			set(_localize "")
			set(_localize_script "")
			if(_archives OR _gamemath)
				# The archives' members without their LTO sections, as machine code alone: ld -r of an object without
				# them and members with them stops on "failed to rename output with object-only section" (binutils 2.44).
				set(_strip "")
				set(_stripped "")
				foreach(_lib IN LISTS _libraries)
					set(_copy "${_overlay_dir}/${_ovl}.lib${_lib}.a")
					list(APPEND _strip COMMAND "${CMAKE_OBJCOPY}" "--remove-section=.gnu.lto_*"
						"--remove-section=.gnu.debuglto_*" "${_lib_dir}/lib${_lib}.a" "${_copy}")
					list(APPEND _stripped "${_copy}")
				endforeach()
				set(_weak "")
				if(_gamemath)
					set(_copy "${_overlay_dir}/${_ovl}.gamemath.a")
					set(_names "${_overlay_dir}/${_ovl}.gamemath.names")
					set(_gamemath_script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_overlay_gamemath.cmake")
					list(APPEND _strip COMMAND "${CMAKE_COMMAND}" -DMODE=copy "-DLIB=${_lib_dir}/libjanus.a" "-DOUT=${_copy}"
						"-DDIR=${_overlay_dir}/${_ovl}.gamemath" "-DNAMES=${_names}" "-DAR=${CMAKE_AR}" "-DNM=${CMAKE_NM}"
						"-DOBJCOPY=${CMAKE_OBJCOPY}" "-DOBJDUMP=${CMAKE_OBJDUMP}" -P "${_gamemath_script}")
					list(APPEND _stripped "${_copy}")
					set(_weak "-DWEAK=${_names}")
					list(APPEND _archives "${_gamemath_script}" "${_lib_dir}/libjanus.a")
					if(_asserts AND TARGET janus_asserts_${_asserts})
						list(APPEND _library_targets janus_asserts_${_asserts})
					elseif(TARGET janus_stage)
						list(APPEND _library_targets janus_stage)
					endif()
					list(APPEND _gamemath_overlays "${_ovl}")
					list(APPEND _gamemath_objects "${_object}")
					list(APPEND _gamemath_names "${_names}")
				endif()
				set(_link
					${_sources_link}
					COMMAND "${CMAKE_OBJCOPY}" "--remove-section=.gnu.lto_*" "--remove-section=.gnu.debuglto_*"
						"${_sources_object}"
					${_strip}
					COMMAND "${SATURN_LD}" -r -d --unique -o "${_object}" "${_sources_object}" --start-group ${_stripped}
						--end-group)
				set(_localize_script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_overlay_libraries.cmake")
				set(_localize COMMAND "${CMAKE_COMMAND}" "-DOBJECT=${_object}" "-DOWN=${_sources_object}"
					"-DPROGRAM=${name}" "-DOVERLAY=${_ovl}" "-DNM=${CMAKE_NM}" "-DOBJCOPY=${CMAKE_OBJCOPY}" ${_weak}
					-P "${_localize_script}")
			endif()
			add_custom_command(OUTPUT "${_object}"
				COMMAND "${CMAKE_COMMAND}" -E make_directory "${_overlay_dir}"
				${_link}
				COMMAND "${CMAKE_OBJCOPY}" "--remove-section=.gnu.lto_*" "--remove-section=.gnu.debuglto_*"
					"--prefix-alloc-sections=.overlay.${_ovl}" "${_object}"
				${_localize}
				${_own}
				DEPENDS ${_target} "$<TARGET_OBJECTS:${_target}>" "${_check}" ${_own_script} ${_localize_script} ${_mixed_script}
					${_archives}
					${_library_targets}
				COMMAND_EXPAND_LISTS
				COMMENT "Overlay ${_ovl} of ${name}"
				VERBATIM)
			add_custom_target(${_target}_object DEPENDS "${_object}")
			add_dependencies(${name} ${_target}_object)
			# One with gamemath goes after every library on the link's line (below).
			if(NOT _gamemath)
				target_link_libraries(${name} PRIVATE "${_object}")
			endif()
			set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${_object}")
			# The overlay's file: its section from the link, then satpack overlay writes in what only the finished link
			# knows (overlay_file.h).
			set(_image "${_overlay_dir}/${_ovl}.img")
			set(_file "${_overlay_dir}/${_ovl}.OVL")
			list(APPEND _overlay_outputs "${_file}")
			list(APPEND _overlay_commands
				COMMAND "${CMAKE_OBJCOPY}" -O binary -j ".overlay.${_ovl}" "$<TARGET_FILE:${name}>" "${_image}"
				COMMAND "${SATURN_SATPACK}" overlay "${_image}" "${_note}" "${_file}")
		endforeach()
		# Once the program's folder has given it all its headers (#1217, #1232, _saturn_overlay_headers).
		cmake_language(EVAL CODE "cmake_language(DEFER CALL _saturn_overlay_headers [[${name}]])")
		# The overlays with gamemath (#1172) have weak copies of it, which must give way to the resident code's. So the
		# resident code takes what it needs of the libraries first, as if they weren't there: their objects go after
		# every library, at the start of the endfile spec, where ld pulls no member for what a copy already defines.
		# What they refer to and no copy of theirs defines is asked for before, by ld's -u, and so is what two of them
		# have, or each would call into the other's: a file of -u written from their objects.
		if(_gamemath_objects)
			set(_gamemath_script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_overlay_gamemath.cmake")
			set(_roots "${_overlay_dir}/gamemath.roots")
			list(JOIN _gamemath_names "," _names_list)
			add_custom_command(OUTPUT "${_roots}"
				COMMAND "${CMAKE_COMMAND}" -DMODE=roots "-DROOTS=${_roots}" "-DNAMES=${_names_list}" "-DNM=${CMAKE_NM}"
					-P "${_gamemath_script}" -- ${_gamemath_objects}
				DEPENDS ${_gamemath_objects} "${_gamemath_script}"
				COMMENT "Overlays of ${name}: what gamemath's copies leave to the program"
				VERBATIM)
			add_custom_target(${name}_overlay_roots DEPENDS "${_roots}")
			# The objects are made by their own targets first.
			foreach(_ovl IN LISTS _gamemath_overlays)
				add_dependencies(${name}_overlay_roots ${name}_overlay_${_ovl}_object)
			endforeach()
			add_dependencies(${name} ${name}_overlay_roots)
			set(_endfile "")
			foreach(_object IN LISTS _gamemath_objects)
				string(REPLACE "\\" "\\\\" _escaped "${_object}")
				string(REPLACE "%" "\\%" _escaped "${_escaped}")
				string(REPLACE " " "\\ " _escaped "${_escaped}")
				string(APPEND _endfile "${_escaped} ")
			endforeach()
			set(_tail_specs "${_out}/${name}.overlay-tail.specs")
			string(CONCAT _content
				"# Written by saturn.cmake for ${name}: its overlays with gamemath, after the libraries (#1172).\n\n"
				"%rename endfile saturn_overlay_endfile\n\n*endfile:\n${_endfile}%(saturn_overlay_endfile)\n")
			set(_old "")
			if(EXISTS "${_tail_specs}")
				file(READ "${_tail_specs}" _old)
			endif()
			if(NOT _old STREQUAL _content)
				file(WRITE "${_tail_specs}" "${_content}")
			endif()
			# After janus-main.specs, whose endfile it wraps: the program's specs are on its link by now.
			target_link_options(${name} PRIVATE "-specs=${_tail_specs}" "-Wl,@${_roots}")
			set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${_tail_specs}" "${_roots}")
			list(JOIN _gamemath_overlays "," _overlay_list)
			list(JOIN _gamemath_objects "," _object_list)
			list(APPEND _overlay_commands
				COMMAND "${CMAKE_COMMAND}" -DMODE=report "-DELF=$<TARGET_FILE:${name}>" "-DOVERLAYS=${_overlay_list}"
					"-DNAMES=${_names_list}" "-DOBJECTS=${_object_list}" "-DPROGRAM=${name}" "-DNM=${CMAKE_NM}"
					-P "${_gamemath_script}")
		endif()
	endif()

	# b. The binary: the program's sections from the lowest address its linker script gives them; on a disc,
	# what the IP.BIN's loader reads to IP_1ST_READ_ADDR.
	# CRASH_SYMBOLS (#25): the names and lines of a crash, after the program. They take the heap's memory, so a
	# Release build has none unless the program asks. The default is the configuration's, asked as $<CONFIG:Debug>
	# as libjanus's flags and the log's threshold ask it: CMAKE_BUILD_TYPE is empty under a generator with several
	# configurations, whose Debug got no symbols, and one given there anyway named a configuration nothing built.
	set(_symbols_when "")
	if(NOT DEFINED arg_CRASH_SYMBOLS OR arg_CRASH_SYMBOLS STREQUAL "")
		if(NOT arg_SPECS AND NOT arg_LINKER_SCRIPT)
			set(_symbols_when "$<CONFIG:Debug>")
		endif()
	elseif(arg_CRASH_SYMBOLS)
		set(_symbols_when 1)
	endif()
	# The symbols' reader, which a program without them doesn't carry (jsym.h's JSYM_LINK_SYMBOL, #1033)
	if(NOT _symbols_when STREQUAL "")
		target_link_options(${name} PRIVATE "$<${_symbols_when}:-Wl,--undefined=_jsym_open>")
	endif()
	set(_symbols_command)
	set(_symbols_depends)
	set(_symbols_missing)
	if(NOT _symbols_when STREQUAL "")
		find_program(SATURN_SATSYM satsym HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
		set(_not_found "satsym not found: build the host tools first (tools/README.md) and configure with "
			"-DSATURN_HOST_TOOLS=their build folder")
		string(CONCAT _not_found ${_not_found})
		# A program that asks for the symbols stops here, as one that asks for something satdisc or satpack makes
		# does. The default doesn't: satsym is only run by the build, on the .bin, and which configuration that is
		# may not be known yet, so a configure without it goes on and the build of a Debug .bin is what stops.
		if(NOT SATURN_SATSYM AND arg_CRASH_SYMBOLS)
			message(FATAL_ERROR "${caller}(${name}): CRASH_SYMBOLS: ${_not_found}")
		endif()
		if(SATURN_SATSYM)
			# The heap's end, which the program and its symbols must not pass (#410, satsym embed --limit): the
			# end of high work RAM for Janus's heap (kernel/mm/internal.c: HWRAM(HWRAM_SIZE), 0x06000000 +
			# 0x100000, scu/map.h), the start of SGL's system area for a program on the SGL face
			# (libsgl/start.c's heap_end, #583: SGL_SYSTEM_START, libsgl/sgl_layout.h). Set here and not beside
			# SATURN_AS: a project that adds the sdk as a subdirectory calls this function from its own scope, where
			# that one's variables aren't. SGL's is the program's own symbol, sgl-layout.o's (#552), which satsym
			# reads from the ELF: an installed Janus has no header beside this file to read the number from.
			# //? Janus's end is still written here as a number.
			if("sgl" IN_LIST arg_LIBRARIES)
				set(_heap_end ___janus_sgl_system_start)
			else()
				set(_heap_end 0x06100000)
			endif()
			set(_embed "${SATURN_SATSYM}" embed "$<TARGET_FILE:${name}>" "${_bin}" --limit ${_heap_end})
			_saturn_command_when("${_symbols_when}" _symbols_command ${_embed})
			set(_symbols_depends "$<${_symbols_when}:${SATURN_SATSYM}>")
		else()
			# Ahead of objcopy, so no .bin without its symbols is left to be taken for one with them. No '>' in the
			# message: it would end the generator expression around it.
			_saturn_command_when("${_symbols_when}" _symbols_missing "${CMAKE_COMMAND}" -E echo
				"${caller}(${name}): CRASH_SYMBOLS, on by default in Debug: ${_not_found}, or pass CRASH_SYMBOLS OFF")
			_saturn_command_when("${_symbols_when}" _symbols_stop "${CMAKE_COMMAND}" -E false)
			list(APPEND _symbols_missing ${_symbols_stop})
		endif()
	endif()
	# With LOW_WORK_RAM (#502) the sections in low work RAM are left out of the binary, which would otherwise run
	# from 00200000H to the program's end in high work RAM, and the loaded ones are their own file, LWRAM.BIN, which
	# saturn_add_disc puts in the disc's root. Without it nothing is there (janus.x stops such a link), so the
	# command is as it was and the binary is the same.
	set(_lwram_outputs "")
	set(_lwram_commands "")
	set(_objcopy_remove "")
	if(_lwram_image)
		get_filename_component(_lwram_dir "${_lwram_image}" DIRECTORY)
		set(_lwram_outputs "${_lwram_image}")
		set(_objcopy_remove -R ".lwram*")
		set(_lwram_commands
			COMMAND "${CMAKE_COMMAND}" -E make_directory "${_lwram_dir}"
			COMMAND "${CMAKE_OBJCOPY}" -O binary -j ".lwram*" "$<TARGET_FILE:${name}>" "${_lwram_image}")
	endif()
	# The overlays (#905) are their own files too, <NAME>.OVL, which saturn_add_disc puts in the disc's root
	# (saturn_add_program leaves them in <name>.overlays/): their sections, loaded after the region, are left out of the
	# binary, which would otherwise run up to them.
	set(_overlay_depends "")
	if(_overlays)
		list(APPEND _objcopy_remove -R ".overlay.*")
		set(_overlay_depends "${SATURN_SATPACK}")
	endif()
	# A disc's budgets are checked once its files are made, by saturn_add_disc.
	set(_size_command "")
	set(_size_depends "")
	if(caller STREQUAL "saturn_add_program")
		_saturn_size_check(${name} _size_command _size_depends)
	endif()
	# For a disc's PROGRAMS (#1138): the folder that builds it, and its file for low work RAM.
	set_property(GLOBAL PROPERTY SATURN_PROGRAM_FOLDER_${name} "${CMAKE_CURRENT_BINARY_DIR}")
	set_property(GLOBAL PROPERTY SATURN_PROGRAM_LWRAM_${name} "${_lwram_image}")
	add_custom_command(OUTPUT "${_bin}" ${_lwram_outputs} ${_overlay_outputs}
		${_symbols_missing}
		COMMAND "${CMAKE_OBJCOPY}" -O binary ${_objcopy_remove} "$<TARGET_FILE:${name}>" "${_bin}"
		${_lwram_commands}
		${_overlay_commands}
		${_symbols_command}
		${_size_command}
		DEPENDS ${name} ${_symbols_depends} ${_overlay_depends} ${_size_depends}
		COMMENT "Binary ${name}.bin"
		VERBATIM)
endfunction()

# The stacks' tops are the IP.BIN's (ip.bin.mk's SH_DEFSYMS): janus-crt0.sx loads ___master_stack and the
# slave's entry ___slave_stack, and nothing else defines them. Four values, those of the IP_*_STACK_* keywords, an empty
# one its default.
# Each stack's end is its top less its size (#194): the stack guard watches the SATURN_STACK_GUARD_SIZE
# bytes from there (cpu/ubc.h's CPU_UBC_STACK_GUARD_SIZE), a block the user break controller's address
# mask can name only if it starts on a multiple of its size, so tops and sizes are multiples of it.
#
# The stacks a program gets when it names none (#194, docs/decisions.md). Sega's Technical Bulletin 35 leaves
# 0x06000E00-0x06001FFF of the system's area for stacks, and the IP's own 0x06002000-0x06003FFF is free
# once it has jumped to the program: 12,800 bytes from 0x06000E00 to the program at 0x06004000. The slave's
# 4,096 run down from 0x06001E00 to the bulletin's limit, the master's 8,704 from the program's start to
# the slave's top. A program that needs more moves a stack and says its size (the cJSON discs, tests/cjson).
#
# Sets, in the caller, <CPU>_STACK_ADDR for the IP.BIN, which has the tops too.
function(_saturn_stacks caller name master_addr master_size slave_addr slave_size)
	# cpu/ubc.h's CPU_UBC_STACK_GUARD_SIZE: the bytes at each stack's end that the stack guard watches.
	set(SATURN_STACK_GUARD_SIZE 0x100)
	set(_MASTER_ADDR 0x06004000)
	set(_MASTER_SIZE 0x2200)
	set(_SLAVE_ADDR 0x06001E00)
	set(_SLAVE_SIZE 0x1000)
	foreach(_cpu IN ITEMS MASTER SLAVE)
		string(TOLOWER "${_cpu}" _lower)
		foreach(_what IN ITEMS ADDR SIZE)
			string(TOLOWER "${_what}" _lower_what)
			if(NOT "${${_lower}_${_lower_what}}" STREQUAL "")
				set(_${_cpu}_${_what} "${${_lower}_${_lower_what}}")
			endif()
			math(EXPR _rest "${_${_cpu}_${_what}} % ${SATURN_STACK_GUARD_SIZE}")
			if(NOT _rest EQUAL 0)
				message(FATAL_ERROR "${caller}(${name}): IP_${_cpu}_STACK_${_what} is ${_${_cpu}_${_what}}, "
					"not a multiple of ${SATURN_STACK_GUARD_SIZE} (the stack guard's size, #194)")
			endif()
		endforeach()
		math(EXPR _guards "${_${_cpu}_SIZE} / ${SATURN_STACK_GUARD_SIZE}")
		if(_guards LESS 2)
			message(FATAL_ERROR "${caller}(${name}): IP_${_cpu}_STACK_SIZE is ${_${_cpu}_SIZE}: "
				"a stack holds its guard (${SATURN_STACK_GUARD_SIZE} bytes) and at least as much again")
		endif()
		math(EXPR _${_cpu}_end "${_${_cpu}_ADDR} - ${_${_cpu}_SIZE}" OUTPUT_FORMAT HEXADECIMAL)
		set(${_cpu}_STACK_ADDR "${_${_cpu}_ADDR}" PARENT_SCOPE)
	endforeach()
	target_link_options(${name} PRIVATE
		"-Wl,--defsym=___master_stack=${_MASTER_ADDR}"
		"-Wl,--defsym=___slave_stack=${_SLAVE_ADDR}"
		"-Wl,--defsym=___master_stack_end=${_MASTER_end}"
		"-Wl,--defsym=___slave_stack_end=${_SLAVE_end}")
endfunction()

# PROGRAMS (#1138): in out_files and out_names, the .PRG of each pair of the disc's, each made here, and the files its
# program reads from the root, but the disc's own program's, which saturn_add_disc puts there itself. names are those the
# root has already.
function(_saturn_programs name config_out names out_files out_names)
	set(_files "")
	set(_added "")
	find_program(SATURN_SATSYM satsym HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATSYM)
		message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS: satsym not found: build the host tools first (tools/README.md) "
			"and pass -DSATURN_HOST_TOOLS=<their build folder>")
	endif()
	list(LENGTH ARGN _count)
	math(EXPR _odd "${_count} % 2")
	if(_odd)
		message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS takes pairs, <NAME> <program>, and has ${_count} words")
	endif()
	set(_programs "")
	while(ARGN)
		list(POP_FRONT ARGN _prg _program)
		string(LENGTH "${_prg}" _length)
		if(NOT _prg MATCHES "^[A-Z0-9_]+$" OR _length GREATER 8)
			message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS: '${_prg}': a program's name on the disc is 1 to 8 of A-Z, 0-9 "
				"and _ (ISO 9660 level 1)")
		endif()
		get_property(_folder GLOBAL PROPERTY SATURN_PROGRAM_FOLDER_${_program})
		if(NOT _folder)
			message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS: no program '${_program}': saturn_add_program(${_program} ...) "
				"goes before this call")
		endif()
		# A custom command's output is another folder's only through Ninja.
		if(NOT _folder STREQUAL CMAKE_CURRENT_BINARY_DIR)
			message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS: '${_program}' is another folder's: declare it in the disc's")
		endif()
		if("${_prg}.PRG" IN_LIST names OR "${_prg}.PRG" IN_LIST _added)
			message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS: '${_prg}.PRG' twice in the disc's root")
		endif()
		set(_file "${config_out}/${name}.programs/${_prg}.PRG")
		add_custom_command(OUTPUT "${_file}"
			COMMAND "${CMAKE_COMMAND}" -E make_directory "${config_out}/${name}.programs"
			COMMAND "${SATURN_SATSYM}" program "$<TARGET_FILE:${_program}>" "${config_out}/${_program}.bin" "${_file}"
			DEPENDS "${config_out}/${_program}.bin" ${_program} "${SATURN_SATSYM}"
			COMMENT "${_prg}.PRG of ${name}"
			VERBATIM)
		list(APPEND _files "${_file}")
		list(APPEND _added "${_prg}.PRG")
		if(_program STREQUAL name OR _program IN_LIST _programs)
			continue()
		endif()
		list(APPEND _programs ${_program})
		get_property(_lwram GLOBAL PROPERTY SATURN_PROGRAM_LWRAM_${_program})
		if(_lwram)
			if("LWRAM.BIN" IN_LIST names OR "LWRAM.BIN" IN_LIST _added)
				message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS: '${_program}' has LOW_WORK_RAM, and the root has another "
					"program's LWRAM.BIN, or a file of that name: one program of a disc can have it")
			endif()
			list(APPEND _files "${_lwram}")
			list(APPEND _added "LWRAM.BIN")
		endif()
		get_property(_overlays GLOBAL PROPERTY SATURN_OVERLAYS_${_program})
		foreach(_ovl IN LISTS _overlays)
			if("${_ovl}.OVL" IN_LIST names OR "${_ovl}.OVL" IN_LIST _added)
				message(FATAL_ERROR "saturn_add_disc(${name}): PROGRAMS: '${_program}' has an overlay ${_ovl}, and the root has "
					"another program's of that name, or a file: name it otherwise")
			endif()
			list(APPEND _files "${config_out}/${_program}.overlays/${_ovl}.OVL")
			list(APPEND _added "${_ovl}.OVL")
		endforeach()
	endwhile()
	set(${out_files} "${_files}" PARENT_SCOPE)
	set(${out_names} "${_added}" PARENT_SCOPE)
endfunction()

function(saturn_add_program name)
	cmake_parse_arguments(PARSE_ARGV 1 arg "LOW_WORK_RAM;PROFILE;INTEGER_PRINTF"
		"ASSERTS;LINKER_SCRIPT;LOG_LEVEL;CRASH_SYMBOLS;FUNCTION_ORDER;IP_MASTER_STACK_ADDR;IP_SLAVE_STACK_ADDR;IP_MASTER_STACK_SIZE;IP_SLAVE_STACK_SIZE"
		"SOURCES;LIBRARIES;BUILTIN_ASSETS;SPECS;LOW_WORK_RAM_SECTIONS;OVERLAY_REGION")
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_program(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	set(_args SOURCES ${arg_SOURCES} LIBRARIES ${arg_LIBRARIES} BUILTIN_ASSETS ${arg_BUILTIN_ASSETS} SPECS ${arg_SPECS}
		LOW_WORK_RAM_SECTIONS ${arg_LOW_WORK_RAM_SECTIONS} OVERLAY_REGION ${arg_OVERLAY_REGION})
	if(arg_LOW_WORK_RAM)
		list(APPEND _args LOW_WORK_RAM)
	endif()
	if(arg_PROFILE)
		list(APPEND _args PROFILE)
	endif()
	if(arg_INTEGER_PRINTF)
		list(APPEND _args INTEGER_PRINTF)
	endif()
	# A one-value keyword with nothing after it is a warning (CMP0174), so LINKER_SCRIPT goes only when given.
	if(arg_LINKER_SCRIPT)
		list(APPEND _args LINKER_SCRIPT "${arg_LINKER_SCRIPT}")
	endif()
	if(arg_LOG_LEVEL)
		list(APPEND _args LOG_LEVEL "${arg_LOG_LEVEL}")
	endif()
	if(DEFINED arg_ASSERTS)
		list(APPEND _args ASSERTS "${arg_ASSERTS}")
	endif()
	if(NOT "${arg_CRASH_SYMBOLS}" STREQUAL "")
		list(APPEND _args CRASH_SYMBOLS "${arg_CRASH_SYMBOLS}")
	endif()
	if(arg_FUNCTION_ORDER)
		list(APPEND _args FUNCTION_ORDER "${arg_FUNCTION_ORDER}")
	endif()
	_saturn_program(saturn_add_program ${name} ${_args})
	_saturn_stacks(saturn_add_program ${name} "${arg_IP_MASTER_STACK_ADDR}" "${arg_IP_MASTER_STACK_SIZE}"
		"${arg_IP_SLAVE_STACK_ADDR}" "${arg_IP_SLAVE_STACK_SIZE}")
	# build.post.bin.mk's last step: the binary, and nothing after it.
	_saturn_config_folder(_config_out)
	add_custom_target(${name}_bin ALL DEPENDS "${_config_out}/${name}.bin")
	_saturn_size_target(${name} "${_config_out}/${name}.bin")
endfunction()

function(saturn_add_disc name)
	cmake_parse_arguments(PARSE_ARGV 1 arg "ISO9660_FULL_NAMES;LOW_WORK_RAM;PROFILE;INTEGER_PRINTF"
		"ASSERTS;LINKER_SCRIPT;LOG_LEVEL;CRASH_SYMBOLS;FUNCTION_ORDER;IP_TITLE;IP_PRODUCT_ID;IP_VERSION;IP_RELEASE_DATE;IP_AREAS;IP_PERIPHERALS;IP_MASTER_STACK_ADDR;IP_SLAVE_STACK_ADDR;IP_MASTER_STACK_SIZE;IP_SLAVE_STACK_SIZE;IP_1ST_READ_ADDR;IP_1ST_READ_SIZE;IP_CODE"
		"SOURCES;FILES;FOLDERS;COMPRESSED;LIBRARIES;BUILTIN_ASSETS;SPECS;AUDIO_TRACKS;LOW_WORK_RAM_SECTIONS;OVERLAY_REGION;PLAYER_FILES;PLAYER_TRACKS;DISC_ORDER;PROGRAMS")
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_disc(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	# fs_load(), which reads the COMPRESSED files, is libbcl's (#34): a disc that has them links it.
	if(arg_COMPRESSED AND NOT "bcl" IN_LIST arg_LIBRARIES)
		list(APPEND arg_LIBRARIES bcl)
	endif()
	foreach(_pair IN ITEMS "IP_TITLE=${name}" "IP_PRODUCT_ID=JANUS" "IP_VERSION=V1.000" "IP_RELEASE_DATE=19940101"
			"IP_AREAS=JTUBKAEL" "IP_PERIPHERALS=JAMKST" "IP_1ST_READ_ADDR=0x06004000" "IP_1ST_READ_SIZE=0")
		string(FIND "${_pair}" "=" _eq)
		string(SUBSTRING "${_pair}" 0 ${_eq} _key)
		math(EXPR _eq "${_eq} + 1")
		string(SUBSTRING "${_pair}" ${_eq} -1 _default)
		if(NOT DEFINED arg_${_key})
			set(arg_${_key} "${_default}")
		endif()
	endforeach()
	if(NOT DEFINED arg_IP_CODE)
		set(arg_IP_CODE SEGA)
		if(SATURN_IP_CODE)
			set(arg_IP_CODE "${SATURN_IP_CODE}")
		endif()
	endif()
	if(NOT arg_IP_CODE MATCHES "^(SEGA|OWN)$")
		message(FATAL_ERROR "saturn_add_disc(${name}): IP_CODE takes SEGA or OWN: ${arg_IP_CODE}")
	endif()
	# What the folder that included saturn.cmake set, which the caller's folder may not have (#99).
	foreach(_var IN ITEMS SATURN_IP_SX SATURN_IP_DIR SATURN_AS SATURN_LD)
		get_property(${_var} GLOBAL PROPERTY ${_var})
	endforeach()

	set(_out "${CMAKE_CURRENT_BINARY_DIR}")
	# The program's binary, its CD's files, the image and its cue, and the audio tracks the cue names beside it, are
	# each configuration's (#433); the IP.BIN and the packed and default files are the same in every one.
	_saturn_config_folder(_config_out)
	set(_bin "${_config_out}/${name}.bin")
	set(_ip_dir "${_out}/${name}.ip")
	set(_cd_dir "${_config_out}/${name}.cd")
	set(_kit_dir "${_config_out}/${name}.kit")
	set(_iso "${_config_out}/${name}.iso")
	set(_cue "${_config_out}/${name}.cue")

	# a, a2 and b: the program and its binary.
	set(_args SOURCES ${arg_SOURCES} LIBRARIES ${arg_LIBRARIES} BUILTIN_ASSETS ${arg_BUILTIN_ASSETS} SPECS ${arg_SPECS}
		LOW_WORK_RAM_SECTIONS ${arg_LOW_WORK_RAM_SECTIONS} OVERLAY_REGION ${arg_OVERLAY_REGION})
	if(arg_LOW_WORK_RAM)
		list(APPEND _args LOW_WORK_RAM)
	endif()
	if(arg_PROFILE)
		list(APPEND _args PROFILE)
	endif()
	if(arg_INTEGER_PRINTF)
		list(APPEND _args INTEGER_PRINTF)
	endif()
	# A one-value keyword with nothing after it is a warning (CMP0174), so LINKER_SCRIPT goes only when given.
	if(arg_LINKER_SCRIPT)
		list(APPEND _args LINKER_SCRIPT "${arg_LINKER_SCRIPT}")
	endif()
	if(arg_LOG_LEVEL)
		list(APPEND _args LOG_LEVEL "${arg_LOG_LEVEL}")
	endif()
	if(DEFINED arg_ASSERTS)
		list(APPEND _args ASSERTS "${arg_ASSERTS}")
	endif()
	if(NOT "${arg_CRASH_SYMBOLS}" STREQUAL "")
		list(APPEND _args CRASH_SYMBOLS "${arg_CRASH_SYMBOLS}")
	endif()
	if(arg_FUNCTION_ORDER)
		list(APPEND _args FUNCTION_ORDER "${arg_FUNCTION_ORDER}")
	endif()
	_saturn_program(saturn_add_disc ${name} ${_args})
	_saturn_stacks(saturn_add_disc ${name} "${arg_IP_MASTER_STACK_ADDR}" "${arg_IP_MASTER_STACK_SIZE}"
		"${arg_IP_SLAVE_STACK_ADDR}" "${arg_IP_SLAVE_STACK_SIZE}")

	# The headers of the files saturn_asset_file made (#913).
	_saturn_asset_headers(${name} ${arg_FILES} ${arg_COMPRESSED})

	# c. The IP.BIN: libjanus's ip.sx filled in as make-ip fills it, assembled and linked with ip.specs
	# (ip.x makes it a raw binary at 0x06002000). Its .incbin files (blobs/sys_*.bin) are found through
	# -I in SATURN_IP_DIR: in the repository the libyaul submodule, which Janus doesn't copy
	# (docs/decisions.md); in an installed Janus share/janus/ip, where libyaul's own install puts them.
	# ip.specs and the ip.x it names are the stage's, found through -B as a program's specs are: inputs of the
	# link CMake can't see, so they are named (#192).
	# IP_CODE OWN takes none of those files, so its assembler isn't told where they are (cheviman/saturn-bios#3).
	set(_ip_include "-I${SATURN_IP_DIR}")
	if(arg_IP_CODE STREQUAL "OWN")
		set(_ip_include "")
	endif()
	set(_ip_link_files "${SATURN_JANUS_STAGE}/lib/ip.specs" "${SATURN_JANUS_STAGE}/lib/ldscripts/ip.x")
	add_custom_command(OUTPUT "${_ip_dir}/IP.BIN"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_ip_dir}"
		COMMAND "${CMAKE_COMMAND}"
			"-DIP_SX_IN=${SATURN_IP_SX}"
			"-DIP_SX_OUT=${_ip_dir}/ip.sx"
			"-DFIRST_READ_BINARY=${_bin}"
			"-DIP_PRODUCT_ID=${arg_IP_PRODUCT_ID}"
			"-DIP_VERSION=${arg_IP_VERSION}"
			"-DIP_RELEASE_DATE=${arg_IP_RELEASE_DATE}"
			"-DIP_AREAS=${arg_IP_AREAS}"
			"-DIP_PERIPHERALS=${arg_IP_PERIPHERALS}"
			"-DIP_TITLE=${arg_IP_TITLE}"
			"-DIP_MASTER_STACK_ADDR=${MASTER_STACK_ADDR}"
			"-DIP_SLAVE_STACK_ADDR=${SLAVE_STACK_ADDR}"
			"-DIP_1ST_READ_ADDR=${arg_IP_1ST_READ_ADDR}"
			"-DIP_1ST_READ_SIZE=${arg_IP_1ST_READ_SIZE}"
			"-DIP_CODE=${arg_IP_CODE}"
			-P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_make_ip.cmake"
		COMMAND "${SATURN_AS}" --fatal-warnings ${_ip_include} -o "${_ip_dir}/ip.o" "${_ip_dir}/ip.sx"
		COMMAND "${CMAKE_C_COMPILER}" -nostdlib -m2 -mb -nostartfiles "-B${SATURN_JANUS_STAGE}/lib" -specs=ip.specs
			"-Wl,-Map,${_ip_dir}/IP.BIN.map" "${_ip_dir}/ip.o" -o "${_ip_dir}/IP.BIN"
		DEPENDS "${_bin}" "${SATURN_IP_SX}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_make_ip.cmake"
			${_ip_link_files}
		COMMENT "IP.BIN of ${name}"
		VERBATIM)

	# d. The disc's root (build.post.iso-cue.mk): the binary as A.BIN, the program's files, the IP.BIN, and ABS.TXT,
	# BIB.TXT and CPY.TXT holding "empty" when the program brings none (the PVD names them). Any name goes:
	# satdisc puts those that aren't 8.3 in a Joliet tree (#195), where the program's fopen finds them.
	set(_files "")
	set(_names "")
	foreach(_file IN LISTS arg_FILES)
		cmake_path(ABSOLUTE_PATH _file BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _file)
		get_filename_component(_fname "${_file}" NAME)
		list(APPEND _files "${_file}")
		list(APPEND _names "${_fname}")
	endforeach()
	# DISC_ORDER's files as FILES and COMPRESSED write them, each beside its name in the root (#912).
	set(_source_files ${_files})
	set(_source_names ${_names})
	# The program's sections in low work RAM (#502), the file libjanus's loader reads from the root by this name.
	if(arg_LOW_WORK_RAM OR arg_LOW_WORK_RAM_SECTIONS)
		if("LWRAM.BIN" IN_LIST _names)
			message(FATAL_ERROR "saturn_add_disc(${name}): LWRAM.BIN is the program's sections in low work RAM, "
				"written by the build with LOW_WORK_RAM: a program's file can't take its name in the root")
		endif()
		list(APPEND _files "${_config_out}/${name}.lwram/LWRAM.BIN")
		list(APPEND _names "LWRAM.BIN")
	endif()
	# The program's overlays (#905), each <NAME>.OVL, which overlay_load() reads from the root by that name.
	get_property(_overlays GLOBAL PROPERTY SATURN_OVERLAYS_${name})
	foreach(_ovl IN LISTS _overlays)
		if("${_ovl}.OVL" IN_LIST _names)
			message(FATAL_ERROR "saturn_add_disc(${name}): ${_ovl}.OVL is the program's overlay ${_ovl}, written by the "
				"build: a program's file can't take its name in the root")
		endif()
		list(APPEND _files "${_config_out}/${name}.overlays/${_ovl}.OVL")
		list(APPEND _names "${_ovl}.OVL")
	endforeach()
	# The programs another one starts (#1138), each <NAME>.PRG, and what each reads from the root.
	if(arg_PROGRAMS)
		_saturn_programs(${name} "${_config_out}" "${_names}" _program_files _program_names ${arg_PROGRAMS})
		list(APPEND _files ${_program_files})
		list(APPEND _names ${_program_names})
	endif()
	# The COMPRESSED files (#34): each packed by `satpack file` (its header and the stream in the one format
	# sdk/janus/libbcl/fs_pack.h names, FS_PACK_FORMAT) into the build's folder, and put in the root under the
	# source's own name, as FILES are; fs_load("<name>", ...) reads one back. The format is named there only, so
	# the build doesn't say it: changing it is fs_pack.h's line, and satpack and fs_load() follow it.
	if(arg_COMPRESSED)
		find_program(SATURN_SATPACK satpack HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
		if(NOT SATURN_SATPACK)
			message(FATAL_ERROR "satpack not found: build the host tools first (tools/README.md) and pass "
				"-DSATURN_HOST_TOOLS=<their build folder>")
		endif()
	endif()
	foreach(_file IN LISTS arg_COMPRESSED)
		cmake_path(ABSOLUTE_PATH _file BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _file)
		get_filename_component(_fname "${_file}" NAME)
		if(_fname IN_LIST _names)
			message(FATAL_ERROR "saturn_add_disc(${name}): COMPRESSED: '${_fname}' twice in the disc's root")
		endif()
		set(_packed "${_out}/${name}.packed/${_fname}")
		add_custom_command(OUTPUT "${_packed}"
			COMMAND "${CMAKE_COMMAND}" -E make_directory "${_out}/${name}.packed"
			COMMAND "${SATURN_SATPACK}" file "${_file}" "${_packed}"
			DEPENDS "${_file}" "${SATURN_SATPACK}"
			COMMENT "Packing ${_fname} for ${name}"
			VERBATIM)
		list(APPEND _files "${_packed}")
		list(APPEND _names "${_fname}")
		list(APPEND _source_files "${_file}")
		list(APPEND _source_names "${_fname}")
	endforeach()
	# The files a player's tool adds (#918) are FILES and COMPRESSED by their names in the root, the only files of the disc
	# that come from outside the build: what else the build writes (LWRAM.BIN, the overlays) is in the kit. A packed one
	# the player's tool packs too (#1101), and the kit says which it is.
	set(_player_files "")
	set(_player_lines "")
	foreach(_player IN LISTS arg_PLAYER_FILES)
		list(FIND _source_names "${_player}" _at)
		if(_at EQUAL -1)
			message(FATAL_ERROR "saturn_add_disc(${name}): PLAYER_FILES: '${_player}' is not the name of one of FILES or "
				"COMPRESSED, which are the files a player's tool adds to the disc's root")
		endif()
		list(GET _source_files ${_at} _player_file)
		set(_line "player ${_player}")
		foreach(_compressed IN LISTS arg_COMPRESSED)
			get_filename_component(_compressed "${_compressed}" NAME)
			if(_compressed STREQUAL _player)
				set(_player_file "${_out}/${name}.packed/${_player}")
				set(_line "player packed/${_player}")
			endif()
		endforeach()
		if(_player_file IN_LIST _player_files)
			message(FATAL_ERROR "saturn_add_disc(${name}): PLAYER_FILES: '${_player}' twice")
		endif()
		list(APPEND _player_files "${_player_file}")
		list(APPEND _player_lines "${_line}")
	endforeach()
	# The folders (#195): each goes in the root under its own name with everything in it, so a program reads
	# "<folder>/<path>" as it would on the PC from the folder that holds it. Their files are the copy's
	# dependencies, globbed again at each build so a file added there is seen.
	set(_folder_commands "")
	set(_kit_folder_commands "")
	set(_folder_files "")
	foreach(_folder IN LISTS arg_FOLDERS)
		get_filename_component(_folder "${_folder}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
		get_filename_component(_fname "${_folder}" NAME)
		if(NOT IS_DIRECTORY "${_folder}")
			message(FATAL_ERROR "saturn_add_disc(${name}): FOLDERS: ${_folder} is not a folder")
		endif()
		if(_fname IN_LIST _names)
			message(FATAL_ERROR "saturn_add_disc(${name}): FOLDERS: '${_fname}' twice in the disc's root")
		endif()
		list(APPEND _names "${_fname}")
		file(GLOB_RECURSE _in_folder CONFIGURE_DEPENDS "${_folder}/*")
		list(APPEND _folder_files ${_in_folder})
		list(APPEND _folder_commands COMMAND "${CMAKE_COMMAND}" -E copy_directory "${_folder}" "${_cd_dir}/${_fname}")
		list(APPEND _kit_folder_commands COMMAND "${CMAKE_COMMAND}" -E copy_directory "${_folder}" "${_kit_dir}/cd/${_fname}")
	endforeach()
	# The IP.BIN goes into the root too (#70), so the folder alone is the disc: the emulator boots it as it is, with
	# no image step. It is the system area's, not a file: satdisc and the emulator leave it out of the listing, so a
	# program's file can't take its name.
	if("IP.BIN" IN_LIST _names)
		message(FATAL_ERROR "saturn_add_disc(${name}): IP.BIN is the disc's system area, written by the build: "
			"a program's file or folder can't take its name in the root")
	endif()
	foreach(_txt IN ITEMS ABS.TXT BIB.TXT CPY.TXT)
		if(NOT _txt IN_LIST _names)
			set(_default "${_out}/${name}.default/${_txt}")
			# file(WRITE) turns the \n into CRLF on Windows (CMake 4.2.3, measured), so a disc built there
			# differed from Linux's in these three files; NEWLINE_STYLE UNIX gives the same 6 bytes on every
			# system (#314).
			file(CONFIGURE OUTPUT "${_default}" CONTENT "empty\n" NEWLINE_STYLE UNIX)
			list(APPEND _files "${_default}")
		endif()
	endforeach()
	# The root's files are copied by a list, not in the command (#1053): 349 of them in a long path went over the 32,767
	# characters Windows gives a command line. The list is of this configuration, as the paths in it are.
	set(_copy "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_copy.cmake")
	set(_files_list "${_config_out}/${name}.files.txt")
	list(JOIN _files "\n" _files_text)
	file(GENERATE OUTPUT "${_files_list}" CONTENT "${_files_text}\n" NEWLINE_STYLE UNIX)
	add_custom_command(OUTPUT "${_cd_dir}/A.BIN"
		COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_cd_dir}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_cd_dir}"
		COMMAND "${CMAKE_COMMAND}" -E copy "${_bin}" "${_cd_dir}/A.BIN"
		COMMAND "${CMAKE_COMMAND}" "-DLIST=${_files_list}" "-DTO=${_cd_dir}" -P "${_copy}"
		COMMAND "${CMAKE_COMMAND}" -E copy "${_ip_dir}/IP.BIN" "${_cd_dir}/IP.BIN"
		${_folder_commands}
		DEPENDS "${_bin}" "${_ip_dir}/IP.BIN" "${_files_list}" "${_copy}" ${_files} ${_folder_files}
		COMMENT "Disc folder of ${name}"
		VERBATIM)

	# e. The image and its cue, with the arguments of libjanus's make-iso and make-cue.
	find_program(SATURN_SATDISC satdisc HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATDISC)
		message(FATAL_ERROR "satdisc not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()
	# The audio tracks go beside the cue, <name>-NN.bin, NN 01 on in their order: the cue names them with no folder,
	# since Mednafen refuses a path with one in its settings as they come (#1116). Tracks 2 to 99 (a cue's TRACK 99).
	# saturn_tracks_clean.cmake takes away those of a build before, which may have had more.
	list(LENGTH arg_AUDIO_TRACKS _tracks)
	if(_tracks GREATER 98)
		message(FATAL_ERROR "saturn_add_disc(${name}): ${_tracks} audio tracks; a disc holds tracks 1 to 99, so 98 at most")
	endif()
	set(_clean "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/saturn_tracks_clean.cmake")
	set(_track_commands COMMAND "${CMAKE_COMMAND}" "-DDIR=${_config_out}" "-DNAME=${name}" -P "${_clean}")
	# The names that script removes, which a source in the build folder can't have.
	set(_track_names)
	foreach(_n RANGE 1 98)
		if(_n LESS 10)
			set(_n "0${_n}")
		endif()
		list(APPEND _track_names "${name}-${_n}.bin")
	endforeach()
	get_property(_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
	# The tracks the player's tool adds (PLAYER_TRACKS, #1101): each as its name or its number on the disc.
	set(_player_track_numbers "")
	foreach(_player IN LISTS arg_PLAYER_TRACKS)
		set(_found "")
		set(_number 1)
		foreach(_track IN LISTS arg_AUDIO_TRACKS)
			math(EXPR _number "${_number} + 1")
			get_filename_component(_fname "${_track}" NAME)
			if(_player STREQUAL _number OR _player STREQUAL _fname)
				list(APPEND _found ${_number})
			endif()
		endforeach()
		list(LENGTH _found _count)
		if(NOT _count EQUAL 1)
			message(FATAL_ERROR "saturn_add_disc(${name}): PLAYER_TRACKS: '${_player}' is not one of AUDIO_TRACKS, by its "
				"file's name or by its number on the disc (2 on): it names ${_count}")
		endif()
		if(_found IN_LIST _player_track_numbers)
			message(FATAL_ERROR "saturn_add_disc(${name}): PLAYER_TRACKS: '${_player}' twice")
		endif()
		list(APPEND _player_track_numbers ${_found})
	endforeach()
	set(_cue_tracks)
	set(_track_sources)
	set(_kit_track_sources)
	set(_kit_track_commands)
	set(_kit_tracks)
	set(_player_track_lines)
	set(_player_track_names)
	set(_n 1)
	foreach(_track IN LISTS arg_AUDIO_TRACKS)
		cmake_path(ABSOLUTE_PATH _track BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _track)
		if(_n LESS 10)
			set(_nn "0${_n}")
		else()
			set(_nn "${_n}")
		endif()
		get_filename_component(_source_name "${_track}" NAME)
		get_filename_component(_source_dir "${_track}" DIRECTORY)
		if(_multi_config)
			get_filename_component(_source_dir "${_source_dir}" DIRECTORY)
		endif()
		if(_source_dir STREQUAL CMAKE_CURRENT_BINARY_DIR AND _source_name IN_LIST _track_names)
			message(FATAL_ERROR "saturn_add_disc(${name}): the audio track ${_track} has the name of one of the disc's own "
				"track files (${name}-NN.bin), which the build writes there: name it otherwise")
		endif()
		list(APPEND _track_commands COMMAND "${SATURN_SATDISC}" track "${_track}" "${_config_out}/${name}-${_nn}.bin")
		list(APPEND _cue_tracks "${name}-${_nn}.bin")
		list(APPEND _track_sources "${_track}")
		# The kit takes the source as it is, and the maker writes its track (satdisc_track_file, #918). One of the
		# player's (#1101) it doesn't take: its line gives the name the maker's list knows it by.
		math(EXPR _number "${_n} + 1")
		if(_number IN_LIST _player_track_numbers)
			if(_source_name IN_LIST _player_track_names)
				message(FATAL_ERROR "saturn_add_disc(${name}): PLAYER_TRACKS: two of the player's tracks are called "
					"'${_source_name}'")
			endif()
			list(APPEND _player_track_names "${_source_name}")
			list(APPEND _player_track_lines "player audio/${_nn}.raw ${_source_name}")
		else()
			list(APPEND _kit_track_commands COMMAND "${CMAKE_COMMAND}" -E copy "${_track}" "${_kit_dir}/audio/${_nn}.raw")
			list(APPEND _kit_track_sources "${_track}")
		endif()
		list(APPEND _kit_tracks "${_nn}.raw")
		math(EXPR _n "${_n} + 1")
	endforeach()
	# ISO9660_FULL_NAMES (#248): the primary tree takes full ISO 9660 names (satdisc iso --full-names), as
	# SaturnRingLib's discs do; without it, Level 1. docs/decisions.md says what the console hasn't measured.
	set(_iso_names "")
	if(arg_ISO9660_FULL_NAMES)
		set(_iso_names "--full-names")
	endif()
	# DISC_ORDER (#912): a file as FILES or COMPRESSED names it is its name in the root; anything else is a path on the
	# disc, which satdisc looks for.
	set(_order "")
	set(_order_file "")
	set(_order_option "")
	foreach(_entry IN LISTS arg_DISC_ORDER)
		cmake_path(ABSOLUTE_PATH _entry BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _file)
		list(FIND _source_files "${_file}" _at)
		if(_at EQUAL -1)
			list(APPEND _order "${_entry}")
		else()
			list(GET _source_names ${_at} _fname)
			list(APPEND _order "${_fname}")
		endif()
	endforeach()
	if(_order)
		list(JOIN _order "\n" _order_text)
		set(_order_file "${_out}/${name}.default/order.txt")
		file(CONFIGURE OUTPUT "${_order_file}" CONTENT "@_order_text@\n" @ONLY NEWLINE_STYLE UNIX)
		set(_order_option --order "${_order_file}")
	endif()
	# The disc's files for its size (#692), by their names on it, each at its own path.
	_saturn_size_line(${name} disc A.BIN "${_cd_dir}/A.BIN")
	foreach(_file IN LISTS _files)
		get_filename_component(_fname "${_file}" NAME)
		_saturn_size_line(${name} disc "${_fname}" "${_cd_dir}/${_fname}")
	endforeach()
	foreach(_folder IN LISTS arg_FOLDERS)
		get_filename_component(_folder "${_folder}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
		get_filename_component(_parent "${_folder}" DIRECTORY)
		file(GLOB_RECURSE _in_folder RELATIVE "${_parent}" CONFIGURE_DEPENDS "${_folder}/*")
		foreach(_file IN LISTS _in_folder)
			_saturn_size_line(${name} disc "${_file}" "${_cd_dir}/${_file}")
		endforeach()
	endforeach()
	_saturn_size_check(${name} _size_command _size_depends)
	add_custom_command(OUTPUT "${_iso}" "${_cue}"
		COMMAND "${SATURN_SATDISC}" iso ${_iso_names} ${_order_option} "${_cd_dir}" "${_ip_dir}/IP.BIN" "${_config_out}" "${name}"
		${_track_commands}
		COMMAND "${SATURN_SATDISC}" cue "${_iso}" ${_cue_tracks}
		${_size_command}
		DEPENDS "${_cd_dir}/A.BIN" "${_ip_dir}/IP.BIN" "${SATURN_SATDISC}" "${_clean}" ${_track_sources} ${_order_file}
			${_size_depends}
		COMMENT "Disc image ${name}.iso"
		VERBATIM)
	add_custom_target(${name}_disc ALL DEPENDS "${_iso}" "${_cue}")
	_saturn_size_target(${name} "${_cd_dir}/A.BIN")

	# f. The kit (#918): step d's folder without the player's files, the tracks' sources, and image.txt, the rest of
	# step e's arguments, in the lines satdisc_iso.h gives (SATDISC_KIT_NAME): the format's version is its
	# SATDISC_KIT_VERSION, and the two change together. `satdisc kit` writes it from those lines and adds each file
	# of the kit with its size and CRC-32 (#1103). The lines are the same in every configuration, written at
	# configure with LF on every system (file(CONFIGURE), #314); a name is put in it whole (@ONLY over one variable
	# substitutes that variable once, so an '@' or a '$' in a name stays). The template ends the last line itself:
	# file(CONFIGURE) adds a newline to one that doesn't end in one (CMake 4.2.3, measured: "\n\n" at the end). It
	# goes last, so a kit with it is whole.
	if(arg_PLAYER_FILES OR arg_PLAYER_TRACKS)
		set(_kit_lines "satdisc-kit 2")
		if(arg_ISO9660_FULL_NAMES)
			list(APPEND _kit_lines "names full")
		else()
			list(APPEND _kit_lines "names level1")
		endif()
		foreach(_entry IN LISTS _order)
			list(APPEND _kit_lines "order ${_entry}")
		endforeach()
		list(APPEND _kit_lines ${_player_lines} ${_player_track_lines})
		foreach(_raw IN LISTS _kit_tracks)
			list(APPEND _kit_lines "track ${_raw}")
		endforeach()
		list(JOIN _kit_lines "\n" _kit_text)
		set(_kit_image "${_out}/${name}.default/image.txt")
		file(CONFIGURE OUTPUT "${_kit_image}" CONTENT "@_kit_text@\n" @ONLY NEWLINE_STYLE UNIX)
		set(_kit_files ${_files})
		list(REMOVE_ITEM _kit_files ${_player_files})
		set(_kit_copy "")
		if(_kit_files)
			set(_kit_list "${_config_out}/${name}.kit_files.txt")
			list(JOIN _kit_files "\n" _kit_files_text)
			file(GENERATE OUTPUT "${_kit_list}" CONTENT "${_kit_files_text}\n" NEWLINE_STYLE UNIX)
			set(_kit_copy COMMAND "${CMAKE_COMMAND}" "-DLIST=${_kit_list}" "-DTO=${_kit_dir}/cd" -P "${_copy}")
		endif()
		add_custom_command(OUTPUT "${_kit_dir}/image.txt"
			COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_kit_dir}"
			COMMAND "${CMAKE_COMMAND}" -E make_directory "${_kit_dir}/cd" "${_kit_dir}/audio"
			COMMAND "${CMAKE_COMMAND}" -E copy "${_bin}" "${_kit_dir}/cd/A.BIN"
			${_kit_copy}
			COMMAND "${CMAKE_COMMAND}" -E copy "${_ip_dir}/IP.BIN" "${_kit_dir}/cd/IP.BIN"
			${_kit_folder_commands}
			${_kit_track_commands}
			COMMAND "${SATURN_SATDISC}" kit "${_kit_dir}" "${_kit_image}"
			DEPENDS "${_bin}" "${_ip_dir}/IP.BIN" ${_kit_files} ${_folder_files} ${_kit_track_sources} "${_kit_image}"
				"${SATURN_SATDISC}"
			COMMENT "Disc kit of ${name}, without the player's files"
			VERBATIM)
		add_custom_target(${name}_kit DEPENDS "${_kit_dir}/image.txt")
	endif()
endfunction()

function(saturn_target_compile)
	if(NOT ARGN)
		message(FATAL_ERROR "saturn_target_compile: no target given")
	endif()
	get_property(_options GLOBAL PROPERTY SATURN_PROGRAM_COMPILE_OPTIONS)
	get_property(_janus_flags GLOBAL PROPERTY SATURN_PROGRAM_JANUS_FLAGS)
	foreach(_target IN LISTS ARGN)
		if(NOT TARGET ${_target})
			message(FATAL_ERROR "saturn_target_compile: no target ${_target}")
		endif()
		get_target_property(_type ${_target} TYPE)
		if(_type STREQUAL "INTERFACE_LIBRARY")
			message(FATAL_ERROR "saturn_target_compile: ${_target} is an INTERFACE library, which compiles nothing")
		endif()
		# _saturn_program's compile for a program with no SPECS, in its order.
		target_compile_options(${_target} PRIVATE "${_options}" "${_janus_flags}" "-B${SATURN_JANUS_STAGE}/lib"
			-specs=janus.specs "-specs=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/janus-assert.specs")
		target_include_directories(${_target} SYSTEM PRIVATE
			"$<TARGET_PROPERTY:saturn_program,INTERFACE_SYSTEM_INCLUDE_DIRECTORIES>")
		target_include_directories(${_target} PRIVATE "$<TARGET_PROPERTY:saturn_program,INTERFACE_INCLUDE_DIRECTORIES>")
		target_compile_definitions(${_target} PRIVATE "$<TARGET_PROPERTY:saturn_program,INTERFACE_COMPILE_DEFINITIONS>")
		add_dependencies(${_target} saturn_program)
	endforeach()
endfunction()

# saturn_add_asset(), above: a program of the PC takes it too (saturn_host.cmake, #27).
include(${CMAKE_CURRENT_LIST_DIR}/saturn_asset.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/saturn_text.cmake)

# The QOA file alone, in the build's folder (#17): satasset's C header goes beside it and isn't used, since the
# program reads the rate and the rest from the file.
function(saturn_qoa_file variable source)
	cmake_parse_arguments(PARSE_ARGV 2 arg "" "NAME;USE;RATE;CHANNELS" "")
	if(NOT arg_NAME OR arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_qoa_file(${source}): it takes NAME <file>, and USE, RATE and CHANNELS if wanted")
	endif()
	if(DEFINED arg_USE)
		_saturn_audio_use("saturn_qoa_file(${source})" "${arg_USE}" _use)
		if(NOT _use_format STREQUAL "qoa")
			message(FATAL_ERROR "saturn_qoa_file(${source}): USE ${arg_USE} is PCM in sound RAM, not a file to stream: "
				"saturn_add_asset(<program> <sound> USE ${arg_USE})")
		endif()
		if(NOT DEFINED arg_RATE)
			set(arg_RATE ${_use_rate})
		endif()
		if(NOT DEFINED arg_CHANNELS)
			set(arg_CHANNELS ${_use_channels})
		endif()
	endif()
	find_program(SATURN_SATASSET satasset HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATASSET)
		message(FATAL_ERROR "satasset not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()
	cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
	set(_options "")
	foreach(_option IN ITEMS RATE CHANNELS)
		if(arg_${_option})
			string(TOLOWER "--${_option}" _flag)
			list(APPEND _options "${_flag}" "${arg_${_option}}")
		endif()
	endforeach()
	set(_qoa_dir "${CMAKE_CURRENT_BINARY_DIR}/qoa")
	set(_qoa "${_qoa_dir}/${arg_NAME}")
	add_custom_command(OUTPUT "${_qoa}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_qoa_dir}"
		COMMAND "${SATURN_SATASSET}" qoa "${_src}" "${_qoa}" "${_qoa}.h" sound ${_options}
		DEPENDS "${_src}" "${SATURN_SATASSET}"
		COMMENT "Encoding ${arg_NAME}"
		VERBATIM)
	set(${variable} "${_qoa}" PARENT_SCOPE)
endfunction()

# The file of samples alone, as saturn_qoa_file() (#1265).
function(saturn_pcm_file variable source)
	cmake_parse_arguments(PARSE_ARGV 2 arg "" "NAME;BITS;RATE;CHANNELS" "")
	if(NOT arg_NAME OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
		message(FATAL_ERROR "saturn_pcm_file(${source}): it takes NAME <file>, and BITS, RATE and CHANNELS if wanted")
	endif()
	find_program(SATURN_SATASSET satasset HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATASSET)
		message(FATAL_ERROR "satasset not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()
	cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
	set(_options "")
	foreach(_option IN ITEMS BITS RATE CHANNELS)
		if(DEFINED arg_${_option})
			string(TOLOWER "--${_option}" _flag)
			list(APPEND _options "${_flag}" "${arg_${_option}}")
		endif()
	endforeach()
	set(_pcm_dir "${CMAKE_CURRENT_BINARY_DIR}/pcm")
	set(_pcm "${_pcm_dir}/${arg_NAME}")
	add_custom_command(OUTPUT "${_pcm}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_pcm_dir}"
		COMMAND "${SATURN_SATASSET}" pcmfile "${_src}" "${_pcm}" "${_pcm}.h" sound ${_options}
		DEPENDS "${_src}" "${SATURN_SATASSET}"
		COMMENT "Writing ${arg_NAME}"
		VERBATIM)
	set(${variable} "${_pcm}" PARENT_SCOPE)
endfunction()

# The video file, in the build's folder (#50): satvideo runs ffmpeg for the movie's frames and sound. An option not
# given is not passed, so satvideo's defaults are the only ones.
function(saturn_video_file variable source)
	set(_values RATE SIZE FPS FORMAT SOUND_RATE CHANNELS KEY FILTER)
	cmake_parse_arguments(PARSE_ARGV 2 arg "NO_SOUND" "NAME;${_values}" "")
	if(NOT arg_NAME OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
		message(FATAL_ERROR "saturn_video_file(${source}): it takes NAME <file>, and ${_values} and NO_SOUND if "
			"wanted")
	endif()
	find_program(SATURN_SATVIDEO satvideo HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATVIDEO)
		message(FATAL_ERROR "satvideo not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()
	# satvideo runs ffmpeg by its name: without it on PATH the build would stop at the movie with no word of why.
	find_program(SATURN_FFMPEG ffmpeg)
	if(NOT SATURN_FFMPEG)
		message(FATAL_ERROR "saturn_video_file(${source}): ffmpeg not found: install it and put it on PATH")
	endif()
	cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
	set(_options "")
	foreach(_option IN LISTS _values)
		if(DEFINED arg_${_option})
			string(TOLOWER "--${_option}" _flag)
			string(REPLACE "_" "-" _flag "${_flag}")
			list(APPEND _options "${_flag}" "${arg_${_option}}")
		endif()
	endforeach()
	if(arg_NO_SOUND)
		list(APPEND _options --no-sound)
	endif()
	set(_video_dir "${CMAKE_CURRENT_BINARY_DIR}/video")
	set(_video "${_video_dir}/${arg_NAME}")
	add_custom_command(OUTPUT "${_video}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_video_dir}"
		COMMAND "${SATURN_SATVIDEO}" encode "${_src}" "${_video}" ${_options}
		DEPENDS "${_src}" "${SATURN_SATVIDEO}"
		COMMENT "Encoding ${arg_NAME}"
		VERBATIM)
	set(${variable} "${_video}" PARENT_SCOPE)
endfunction()

function(saturn_add_dsp_program name source)
	cmake_parse_arguments(PARSE_ARGV 2 arg "" "NAME" "")
	if(NOT TARGET ${name})
		message(FATAL_ERROR "saturn_add_dsp_program(${name}): no program '${name}'; call saturn_add_disc or saturn_add_program first")
	endif()
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_dsp_program(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
	if(NOT arg_NAME)
		get_filename_component(arg_NAME "${_src}" NAME_WE)
	endif()
	if(NOT arg_NAME MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
		message(FATAL_ERROR "saturn_add_dsp_program(${name}): '${arg_NAME}' is not a C identifier; pass NAME")
	endif()

	find_program(SATURN_SATDSP satdsp HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATDSP)
		message(FATAL_ERROR "satdsp not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()

	# The generated files live in the program's own folder of the build, as its assets do.
	set(_dir "${CMAKE_CURRENT_BINARY_DIR}/${name}.assets")
	add_custom_command(OUTPUT "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dir}"
		COMMAND "${SATURN_SATDSP}" asm "${_src}" "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h" ${arg_NAME}
		DEPENDS "${_src}" "${SATURN_SATDSP}"
		COMMENT "SCU DSP program ${arg_NAME} of ${name}"
		VERBATIM)
	target_sources(${name} PRIVATE "${_dir}/${arg_NAME}.c")
	set_property(TARGET ${name} APPEND PROPERTY SATURN_PROGRAM_HEADERS "${_dir}/${arg_NAME}.h")
	target_include_directories(${name} PRIVATE "${_dir}")
endfunction()

function(saturn_add_scsp_program name source)
	cmake_parse_arguments(PARSE_ARGV 2 arg "" "NAME" "")
	if(NOT TARGET ${name})
		message(FATAL_ERROR "saturn_add_scsp_program(${name}): no program '${name}'; call saturn_add_disc or saturn_add_program first")
	endif()
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_scsp_program(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
	if(NOT arg_NAME)
		get_filename_component(arg_NAME "${_src}" NAME_WE)
	endif()
	if(NOT arg_NAME MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
		message(FATAL_ERROR "saturn_add_scsp_program(${name}): '${arg_NAME}' is not a C identifier; pass NAME")
	endif()

	find_program(SATURN_SATSCSP satscsp HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATSCSP)
		message(FATAL_ERROR "satscsp not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()

	# The generated files live in the program's own folder of the build, as its assets do.
	set(_dir "${CMAKE_CURRENT_BINARY_DIR}/${name}.assets")
	add_custom_command(OUTPUT "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dir}"
		COMMAND "${SATURN_SATSCSP}" asm "${_src}" "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h" ${arg_NAME}
		DEPENDS "${_src}" "${SATURN_SATSCSP}"
		COMMENT "SCSP DSP program ${arg_NAME} of ${name}"
		VERBATIM)
	target_sources(${name} PRIVATE "${_dir}/${arg_NAME}.c")
	set_property(TARGET ${name} APPEND PROPERTY SATURN_PROGRAM_HEADERS "${_dir}/${arg_NAME}.h")
	target_include_directories(${name} PRIVATE "${_dir}")
endfunction()
