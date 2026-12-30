/**
 *    Name:         model.c
 *    Description:  satasset's mesh format (#85): a Wavefront OBJ model, coloured by the materials of its MTL
 *                  files, into the mesh libmic3d draws: its points, polygons, one attribute and one normal a
 *                  polygon and, when the model has them, a normal a point; a face whose material has a picture
 *                  (map_Kd) is drawn with a VDP1 character cut from it (#140). A glTF 2.0 model (.gltf or .glb, #141)
 *                  goes into the same mesh through gltf.c, and a COLLADA one (.dae, #1047) through dae.c.
 *    Version:      0.20.0
 *    Created:      21-11-2026
 *    Modified:     29-12-2026 (0.20.0: a character drawn for each textured face that can't be cut from its picture, --bake, #699)
 *                  28-12-2026 (0.19.0: with --optimize none a model with decisions numbers its points as without, #1133)
 *                  28-12-2026 (0.18.0: the pictures' sizes, for the decision picture, #1083)
 *                  27-12-2026 (0.17.0: a sheet of pictures, --sheet, #1051)
 *                  27-12-2026 (0.16.0: what a model costs, --costs, --max-faces and --max-ms, #1050)
 *                  27-12-2026 (0.15.0: the decisions beside the model, --decisions and --no-decisions, #1049)
 *                  27-12-2026 (0.14.0: the conversion as a function that gives the mesh it made, model_run, #1049)
 *                  26-12-2026 (0.13.0: a model seen from a fixed side, --view and --fixed, #1048)
 *                  26-12-2026 (0.12.0: a model animated by its points, --frame and --animation, and COLLADA, #1047)
 *                  24-12-2026 (0.11.0: levels of detail, --level-faces and --level-error, #1015)
 *                  24-12-2026 (0.10.0: groups of lamps, whose light changes while the program runs, #1010)
 *                  24-12-2026 (0.9.0: a model's light in its faces' Gouraud tables, a glTF's COLOR_0 and --lamps, #957)
 *                  24-12-2026 (0.8.0: pairs of triangles, merged quads and the faces' order, --optimize; a textured
 *                  glTF, #699)
 *                  24-12-2026 (0.7.0: --colors and --colors-material, characters of 4 and 8 bits a dot, #704)
 *                  24-12-2026 (0.6.0: the mesh's bounding sphere, #870)
 *                  21-12-2026 (0.5.0: <symbol>_polygon_normals, each face's normal, #618, #869)
 *                  18-12-2026 (0.4.0: --sort and --sort-material, a mesh's and a material's sort type, #894)
 *    Author:       Sebastian Toyos
 *
 *    Usage: satasset mesh <input.obj|input.gltf|input.glb|input.dae> <output.c> <output.h> <symbol> [--depfile <path>]
 *                         [--sort <type>] [--sort-material <material> <type>]...
 *                         [--colors <mode>] [--colors-material <material> <mode>]...
 *                         [--optimize <level>] [--optimize-material <material> <level>]... [--warp <dots>]
 *                         [--bake] [--bake-bend <degrees>] [--bake-density <dots>] [--lamps <file>] [--occlusion <distance>] [--light-tables <count>]
 *                         [--level-faces <count>[,<count>]...] [--level-error <dots>]
 *                         [--frame <file>]... [--animation <name>] [--animation-frames <count>] [--frame-bits 8|16]
 *                         [--frame-normals all|points|faces|none] [--view <file>] [--fixed]
 *                         [--decisions <file> | --no-decisions]
 *                         [--costs <file>] [--max-faces <count>] [--max-ms <ms>] [--sheet <file>]
 *           --depfile writes the files the conversion read (the OBJ, its MTL files and their pictures) as a
 *           make rule for
 *           <output.c>, so the build converts again when a material changes (saturn_add_asset).
 *           --sort gives every face the sort type <type>, one of libmic3d's sort_type_t names (mic3d/types.h):
 *           SORT_TYPE_BFR, SORT_TYPE_MIN, SORT_TYPE_MAX or SORT_TYPE_CENTER; without it SORT_TYPE_CENTER (#894).
 *           --sort-material gives the faces of one material (an OBJ's usemtl, a glTF material's name) its own
 *           sort type over --sort's; once a material, and the model must have a material of that name, so a
 *           misspelt one fails rather than sorting nothing.
 *           --colors gives the textured faces' characters their colour mode (#704): rgb, 16 bits a dot, the default;
 *           16, 4 bits a dot and a lookup table; 256, 8 bits a dot and a colour bank. --colors-material gives one
 *           material's its own over --colors', as --sort-material does, so a model can mix the three.
 *           --optimize says how far the model goes into fewer VDP1 commands (#699, mesh_opt.c): merge, the default, pairs
 *           triangles into quads, merges flat quads of one plane and orders the faces; pair leaves the merging out; none
 *           writes the faces as the file has them. --optimize-material gives one material's its own: libmic3d sorts a face
 *           by one depth, so a floor that things stand on may want its squares apart. --warp is how many dots of its
 *           picture two textured triangles may move it by in one quad, 0.5 when not given.
 *           --bake draws a character for each textured face whose texture coordinates are no rectangle's (#699, mesh_bake.c),
 *           a triangle's too, in place of refusing the model; those that can be cut from the picture still are. Two textured
 *           triangles then pair whatever their coordinates when the fold between them is --bake-bend degrees at most, 20 when not
 *           given. A drawn character has the picture's own dots, or --bake-density of them a unit of the model at most, for a
 *           model that is seen from afar or doesn't fit in VDP1 VRAM; satasset says how many it has.
 *           --lamps lights the model from a list of lamps, with the shadows of its own faces (#957, lamps.c).
 *           --occlusion darkens the ambient of --lamps' list on each corner by how much of the model stands round it, up to
 *           <distance>, in the model's own units (#1247, lamps.c): the corners of a room and the foot of a column.
 *           --light-tables multiplies the light into the lookup tables of the textured faces of 16 colours that carry it,
 *           <count> tables of light at most (#1245): below.
 *           --level-faces makes the model's levels of detail (#1015), one a count, each of that many faces at most, fewer
 *           than the one before; --level-error is how many dots a level may be off the model on the screen where it takes
 *           its place, 1 when not given.
 *           --frame gives the model of one more frame of a model animated by its points (#1047): <input> is the first, and
 *           each --frame's file the next. --animation takes them from one glTF or COLLADA file instead, its animation of
 *           that name: a frame a different key of its channels, or --animation-frames of them, the first at its first key,
 *           the last at its last and the rest evenly between; what moves are the file's nodes, its morph targets and its bones (#1084). --frame-bits is how wide the numbers of a frame's points and normals are, 16 when not
 *           given, and --frame-normals which normals a frame has: the points', for RENDER_FLAGS_LIGHTING; the faces', for
 *           RENDER_FLAGS_FLAT_LIGHTING; both, when not given; or none, for a model that isn't lit while it runs.
 *           --decisions names the file of what a person decided of the model (#1049, mesh_decide.h), which is applied once
 *           the model is read, before its light, its pairs and its order; without it it is <input>.decisions, when there is
 *           one, and --no-decisions leaves that one out.
 *
 *    What it reads (OBJ, one statement a line, "#" to the end of the line a comment):
 *      v x y z          a vertex; exactly three numbers.
 *      vn x y z         a normal.
 *      vt u [v [w]]     a texture coordinate: u across the picture from its left, v up from its bottom
 *                       (0 when not given); w is read past.
 *      f c c c [c]      a face of three or four corners, each v, v/vt, v//vn or v/vt/vn, the indices from 1
 *                       or, negative, counted back from the last one read. Either every corner of the file
 *                       names a normal or none does.
 *      mtllib a [b ...] the material files, beside the OBJ unless the name is absolute.
 *      usemtl name      the material of the faces that follow.
 *      o, g, s          read past: one file is one mesh, and the normals come from vn, not smoothing groups.
 *    and from MTL files: newmtl name, Kd r g b (each 0..1), map_Kd file (a picture stb_image reads, beside the
 *    MTL unless the name is absolute, with no options); Ka, Ks, Ke, Ns, Ni, d, Tr, Tf and illum are read past,
 *    since the VDP1 has nothing that takes them. Any other statement is refused naming its line, so a model is
 *    never drawn with part of it silently gone.
 *
 *    A face of a material with map_Kd is textured (#140): the VDP1 draws it as a distorted sprite, which maps
 *    a whole character onto the four vertices, its upper left at A, upper right at B, lower right at C and
 *    lower left at D, flipped horizontally, vertically or both (ST-013-R3 7.6, p. 124). So the face has four
 *    corners, each with a vt, and the vt's are the corners of a rectangle of whole pixels (x = u * width,
 *    y = (1 - v) * height, each within MESH_TEXEL_SLACK of a whole number, u and v 0..1), going round it as a
 *    character's corners do in one of the four flips, from corner A or, turning the face's corners, from B,
 *    C or D (the first that fits, A first, and unflipped, H, V, HV). The rectangle is its character: RGB
 *    words (pixel.h), a multiple of 8 wide, at most 504x255 (CMDSIZE); one for each distinct rectangle of a
 *    picture. The VDP1 draws a triangle as a quad with C and D at one point, which squashes the character's whole
 *    bottom edge into it, so no triangle of a picture comes out as the picture has it: a textured triangle needs
 *    another to make a quad with (#699, mesh_opt.c), and is refused, saying why, when it has none, or with
 *    --optimize none, unless --bake draws it one. A textured face's Kd is not used: the RGB colour mode takes its colours from the character
 *    alone.
 *
 *    What it writes (the header declares, the C file defines; <SYMBOL> the symbol uppercased):
 *      <SYMBOL>_POINTS, <SYMBOL>_POLYGONS
 *      const fix16_vec3_t <symbol>_points[]     one a distinct (v) or (v, vn) the faces use, in the order the
 *                                               faces first use them;
 *      const fix16_vec3_t <symbol>_normals[]    only when the model has normals: the vn of each point,
 *                                               normalized;
 *      const polygon_t <symbol>_polygons[]      one a face, in the file's order with --optimize none, and otherwise in
 *                                               mesh_opt.c's, which keeps the materials'; points and characters
 *                                               are in the order these use them first;
 *      const fix16_vec3_t <symbol>_polygon_normals[]  one a face, for RENDER_FLAGS_FLAT_LIGHTING (#618): below;
 *      const attribute_t <symbol>_attributes[]  one a face: a VDP1 polygon in its material's colour, or a
 *                                               distorted sprite of its character;
 *      const mesh_t <symbol>                    the mesh render_mesh_xform takes, with the sphere round its points
 *                                               (bound, #870), by which it leaves out a mesh out of view: below;
 *    and only when a face is textured:
 *      <SYMBOL>_TEXTURES, <SYMBOL>_CHARACTERS_SIZE (bytes)
 *      const uint16_t <symbol>_characters[]     the characters in the order the faces first use them, each
 *                                               from a multiple of MESH_CHAR_ALIGN bytes;
 *      texture_t <symbol>_textures[]            one a character, the texture slot its faces name: its CMDSIZE
 *                                               and its vram_index counted from the start of
 *                                               <symbol>_characters in CMDSRCA's 8 bytes. The program copies
 *                                               the characters to VDP1 VRAM and adds TEXTURE_VRAM_INDEX of
 *                                               where it put them before tlist_set.
 *
 *    The characters' colour modes (#704). In the VDP1's two modes with a table a dot is an entry's number, and dot 0 is
 *    not drawn (SPD 0): it is the transparent code, so entry 0 is no colour of the picture's.
 *      16   colour mode 1 (ST-013-R3 p. 89): a character of 4 bits a dot, and a lookup table of 16 RGB words in VDP1 VRAM,
 *           20H bytes on a 20H boundary (5.2, p. 62), whose address over 8 is the face's CMDCOLR. A character with no transparent dot
 *           is drawn with SPD 1, so its table holds 16 colours and not 15. Characters of one picture share a table when
 *           their colours fit in it together; one with more colours than its table holds has a table of its own, of the
 *           colours colors.c finds nearest. The tables follow the characters in <symbol>_characters, and
 *           <SYMBOL>_LOOKUP_TABLES and <SYMBOL>_LOOKUP_TABLES_OFFSET (bytes) say how many and from where. What comes out
 *           is an RGB word, as an RGB character's, so these faces are shaded as those are.
 *      256  colour mode 4: a character of 8 bits a dot, whose entries are colour RAM's from the bank in CMDCOLR: one bank
 *           for the whole model, <symbol>_palette[<SYMBOL>_PALETTE_COLORS], entry 0 not drawn. What comes out is an entry's
 *           number, which the VDP2 looks up (vdp1_env_t's color_mode with RGB_PALETTE beside RGB faces), so Gouraud
 *           shading, whose results the manual doesn't guarantee on anything but RGB words (p. 92), is not for it: these
 *           faces are not lit.
 *    A face's CMDCOLR in those modes counts from the start of <symbol>_characters, or from bank 0, so the attributes of a
 *    model with either are not const: the program gives them, and the textures, their places with tlist_mesh_place.
 *
 *    The light a model carries (#957): a glTF's COLOR_0, a number a channel a corner, 0 none to 1 the material's colour as
 *    it is, times --lamps' when given. The numbers are taken as the file has them, as baseColorFactor's are: glTF calls
 *    both linear, and no curve is put on them. A face with other colours on its corners is Gouraud shaded, and
 *      <SYMBOL>_GOURAUDS
 *      const vdp1_gouraud_table_t <symbol>_gourauds[]   the tables, equal ones once, each a face's shading_slot. The
 *                                               program copies them to VDP1 VRAM and gives gst_set where, before it draws the
 *                                               mesh: no light is worked out while it runs.
 *    The VDP1 adds a table's entry less 16, a channel, to each dot, and stops at 0 and 31 (ST-013-R3 5.3, p. 64). So
 *      a face with no texture has on each corner exactly the colour word its light gives: its CMDCOLR is, a channel, the
 *           most of its corners less 15, or 0, and an entry what is left plus 16. The corners are 31 apart at most, which
 *           is what the entries reach. One whose corners come out the same has no table: it is of that colour;
 *      a textured face's dots can't be multiplied by its light: an entry is 16 + M (light - 1), M the mean of the dots
 *           drawn of its character. So its mean is right, its brighter dots come out brighter than they would be and its
 *           darker ones darker, the more the light is far from 1; and a dot can't go down more than 16 of 31: a corner
 *           that should is counted in what satasset says. A light of 1 on every corner needs no table;
 *      a face of 256 colours can't be shaded, and is refused when it carries light.
 *    With --light-tables a face of 16 colours that carries light is multiplied by it too (#1245). The mean of its four
 *    corners' light, 0 to 31 a channel, goes into a lookup table: its picture's, each colour c at c light / 31, rounded. An
 *    entry of its Gouraud table is then 16 + T light - L, T the mean of the dots drawn through its picture's table and L
 *    through the lit one, so it carries how far the corner is from the face's light and what the table's rounding lost.
 *      Faces of one picture's table and one light share a lit table, 32 bytes of VDP1 VRAM each. When they are more than
 *           <count>, the lights are fewer, the nearest ones colors.c finds, and the Gouraud tables carry more; a face whose
 *           light is nearest to 31, the picture's own table, takes none. satasset says how many tables there are.
 *    The lamps that change (#1010). A lamp of --lamps' file may name a group, and lamp_group_set gives a group its level
 *    while the program runs. The tables above are made with every lamp lit, so with every group at its most the model is the
 *    one that light alone gives. What a group gives a corner is what the light there loses without its lamps: with all the
 *    sum of the lamps kept to 1, and rest the same without the group's, 1 - rest / all of the corner's light, a channel. So
 *    at level 0 the light is that of the rest, whatever passed 1; a corner the rest light to 1 by themselves doesn't
 *    change; and between the two a level goes straight from one light to the other.
 *      A face's group changes the colours of its lookup table, so it is a face of 16 colours, and all its dots change by
 *           one light: the mean of what the group gives its four corners. The table is the picture's with each colour c at
 *           c (1 - light (1 - level)), and the Gouraud table stays.
 *      The faces of a group share MESH_GROUP_LIGHTS lights at most, the nearest ones colors.c finds, so a group has a table
 *           a light and a picture's table at most, however many its faces are, and lamp_group_set writes them all:
 *           <SYMBOL>_LAMPS_<GROUP>_TABLES, <SYMBOL>_LAMPS_<GROUP>_WORDS, 16 words a table
 *           const lamp_table_t <symbol>_lamps_<group>[]
 *      Each group's tables are of its own, after the pictures' in <symbol>_characters. satasset says how many there are and
 *           how far, of 31, the worst corner is from its own light at level 0, for the face's mean and the shared lights.
 *      A face with a lit table (--light-tables) has its group's tables darkened from that one, the group's light as a part
 *           of the face's: c light / 31 (1 - (gives / light) (1 - level)). A group then has a table a light of its own and a
 *           lit table, however many --light-tables made: lamp_group_set writes more words.
 *      A face that can't follow keeps the group's light as when it is lit, and satasset counts it: one with no lookup table,
 *           and one that another group's lamps light more, as a face has one table. A group that no face follows is
 *           refused.
 *
 *    The levels of detail (#1015). mesh_levels.c takes faces off the model and says which, and what a level keeps of it and
 *    gives up. Each level is a mesh of the same axes, and all of them share what they can, so a level costs its polygons,
 *    normals and attributes, and Gouraud tables of its own where its faces' light came out different:
 *      the points: a coarser level uses some of the finer one's, so they go in the order the coarsest uses them, then the next,
 *           and each mesh is of the first ones of <symbol>_points;
 *      the characters, lookup tables, textures and lamps, which are the model's: a level's face is one of its own;
 *      the arrays of faces, <symbol>_polygons, _polygon_normals and _attributes, one level after another, the finest first;
 *      <SYMBOL>_LEVELS                          how many, the model itself the first
 *      <SYMBOL>_LEVELS_POLYGONS                 the faces of them all, which the three arrays hold: tlist_mesh_place takes
 *                                               this count, while <SYMBOL>_POLYGONS is the finest's
 *      const mesh_levels_t <symbol>_levels      what render_levels_xform takes, its margin an eighth. A mesh for the disc
 *                                               has a function that builds it in the program's memory.
 *    A level takes its place at the size where what it is off the model, as mesh_levels.c measures it, comes to --level-error
 *    dots: 2 r error / off, r the radius of the model's sphere, by which render_levels_pick has the size. The last one is drawn
 *    however far. A count that can't be reached is refused, saying the fewest faces the model can be left with.
 *
 *           --view says where the model is seen from, in a file mesh_view.c describes. --fixed writes, for each frame, the faces
 *           that are seen from there, in the order they are drawn in and lit (#1048):
 *      const mesh_fixed_t <symbol>_fixed        what render_fixed_xform and render_frame_fixed_xform take
 *    The mesh is written whole all the same: the lists name its faces, and render_mesh_xform draws it from anywhere else.
 *    satasset prints each frame's faces, and the dots its list has other than the exact picture's.
 *
 *           What the model is estimated to cost is always printed (#1050; mesh_cost.c says from what): its memory and, with
 *           --view, each frame's commands, dots and times, from the place where the VDP1 takes longest. --costs writes the
 *           same as JSON. --max-faces, the commands of a frame, and --max-ms, the time of either chip in one, are a budget:
 *           over it nothing is written but the costs and the sheet, and satasset names the frame and its figures.
 *           --sheet, with --view, writes a PNG of pictures to compare (#1051; mesh_sheet.c): a row a frame, four at most, the one
 *           the VDP1 takes longest with among them, and a column for the model as its file has it, with its decisions
 *           (#1049), for it converted and drawn libmic3d's usual way and, with --fixed, for it drawn from its list.
 *    A model animated by its points (#1047). Every frame is a model with the same triangles: as many faces, of the same
 *    vertices of the file and materials, with the same texture coordinates and carried light. The first file that differs is
 *    refused, naming the face. What the model is made of but its points is the first frame's: the colours, the pictures, the
 *    faces' order.
 *      A point is one position in every frame, by value, however many vertices the files have for it: a tool gives a vertex
 *           to each normal and each texture coordinate. When the points' normals are written, two corners at one place with
 *           other normals in any frame, a hard edge's, are two points as they are in a still model; with --frame-normals faces
 *           or none they are one, and the light on a hard edge is the faces'.
 *      Two triangles are paired only when mesh_opt.c would pair them in every frame, and no faces are merged: a merge drops
 *           points on a line of the first frame that may bend in another.
 *      mesh_frames.c says how a number is written. What the C file has, in place of a still model's points, normals and mesh:
 *      <SYMBOL>_FRAMES
 *      <SYMBOL>_VECTORS                         the fix16_vec3_t of the program's memory a frame is worked out in
 *      const mesh_frames_t <symbol>             what render_frame_xform and render_between_xform take, with a sphere a frame
 *
 *    libmic3d gives a Gouraud face it cuts or turns on the screen's edge a table of light_gst_set's pool, so a program
 *    whose view can cut the model sets one.
 *
 *    A face's normal is (C - A) x (D - B) made one long, from the points as written (fix16): out of the side its
 *    corners go round counterclockwise seen from, as an OBJ's own vn points. For a flat face, a triangle (D is C)
 *    included, that is the plane's normal; for four corners out of one plane, the normal of the area they enclose,
 *    whichever corner comes first. The cross product is exact, and each component is rounded to the nearest fix16
 *    step (none falls on a half: a length that is a whole number, over its components' common factor, is odd).
 *    The model's vn is not used even when the four corners share one: it says how the points are lit, and may lean
 *    from the face. A face with no area (its corners on one line, or crossed so that its halves cancel) has no side
 *    and its normal is { 0, 0, 0 }, which no light reaches: it is drawn in the ambient light alone.
 *
 *    The mesh's sphere has its centre at the centre of the box round its points, each coordinate the least plus half
 *    the way to the most, rounded down, and its radius is the distance to the farthest point rounded up to a fix16
 *    step, and a step more, so a point on it is inside: libmic3d's mesh_bound_make, in whole numbers, so every
 *    platform writes the same. A mesh too big for its radius to fit fix16 has none ({ 0, 0, 0 } and 0).
 *
 *    A glTF 2.0 model (#141, gltf.c reads it): the triangles of its default scene, each corner's position and
 *    normal turned by its node's matrix, each triangle a face with corner D repeating C, as an OBJ triangle.
 *    A point is a distinct position and normal, by value, in the order the faces first use them: what an OBJ
 *    export of the same model gives, one v a position and one vn a normal, so the two make the same mesh. A
 *    material's baseColorFactor is its colour as an OBJ's Kd is, through the same 8 bits. A material with a
 *    baseColorTexture is textured as an OBJ's with map_Kd is (#699): glTF holds triangles only, so every one of its
 *    triangles must pair into a quad. Its picture is a file beside the model or in one of its buffers, and its
 *    baseColorFactor, which would multiply the picture, must be white. glTF's v counts down from the picture's top row.
 *
 *    Written from the statements above, as the OBJ and MTL files of the modelling tools write them, and from
 *    the Khronos glTF 2.0 specification; no other converter's code was read.
 */

#include <math.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "colors.h"
#include "dae.h"
#include "editor.h"
#include "gltf.h"
#include "lamps.h"
#include "mesh_bake.h"
#include "mesh_doc.h"
#include "mesh_frames.h"
#include "mesh_view.h"
#include "vdp1_quad.h"
#include "mesh_levels.h"
#include "mesh_opt.h"
#include "mesh_sheet.h"
#include "model.h"
#include "model_run.h"
#include "disc.h"
#include "pixel.h"
#include "symbol.h"
#include "stb_image.h"

// The coordinates go to fix16 through sums of products: the C file and satasset_test.py must round the
// same doubles, and a fused multiply-add (clang contracts by default on arm64) rounds once where the test
// rounds twice. -std=c11 keeps GCC from contracting; these keep clang and MSVC, each by its own pragma.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

// libmic3d's numbers are fix16 (gamemath's fix16_t): 16 integer bits with the sign, 16 fraction bits.
#define FIX16_ONE 65536.0
// The values a fix16 holds: -32768.0 up to just under 32768.0.
#define FIX16_LOWEST -32768.0
#define FIX16_LIMIT 32768.0

// polygon_t's indices are uint16_t (mic3d/types.h), so a mesh holds at most 65536 points. The program's
// own bound, libmic3d's CONFIG_MIC3D_POINTS_COUNT a render call, is checked where it is known: in the
// program's compile (the static_assert of the C file).
#define MESH_POINTS_MAX 65536
// A VDP1 polygon has four vertices (VDP1 User's Manual ST-013-R3, 7.7 Polygon Draw Command, p. 126).
#define MESH_CORNERS 4
// A triangle is a polygon with two vertices at the same coordinates (ST-013-R3 p. 127): corner D repeats C.
#define MESH_TRIANGLE 3

// Each face's flags (mic3d/types.h): sorted by the centre of its A-C diagonal unless --sort or --sort-material
// says otherwise, as libmic3d's own default (SORT_TYPE_BFR falls to it, render.c's _pipeline_depth_calculate),
// and single sided, so the back face cull takes the faces turned away.
#define MESH_PLANE_TYPE "PLANE_TYPE_SINGLE"
// libmic3d's sort types (mic3d/types.h sort_type_t), by the names the C file writes, in the enum's order (#894):
// render.c sorts a face by the centre of corners A and C (CENTER, and BFR, which falls to it), the nearest of its
// corners (MIN) or the farthest (MAX). A face's sort is an index into this table.
// The names in sort_type_t's order, whose values a mesh for the disc carries (write_disc).
// --sheet's: its rows at most, the dots left round the model, and the most of the screen a picture shows.
#define SHEET_ROWS 4
#define SHEET_ROOM 6
#define SHEET_MOST_X (MESH_VIEW_WIDTH / 2)
#define SHEET_MOST_Y 120
// The sort lists sdk/cost/model_cost.c draws with
#define SHEET_SORT_LISTS 256
static const char *const mesh_sort_types[] = { "SORT_TYPE_BFR", "SORT_TYPE_MIN", "SORT_TYPE_MAX", "SORT_TYPE_CENTER" };
#define MESH_SORT_TYPES ((int)(sizeof(mesh_sort_types) / sizeof(mesh_sort_types[0])))
// The sort type of a face that neither --sort nor --sort-material names: the format's before #894.
#define MESH_SORT_DEFAULT 3

// A mesh for the disc (#913): polygon_t's flags as a word, flags_t's fields from its bit 15 down (mic3d/types.h): 11
// bits unused, the sort type's 3, the plane type's 1 (PLANE_TYPE_SINGLE is 0) and the texture's 1; and the bytes of the
// types written, which the header checks.
#define MESH_FLAGS_SORT_SHIFT 2
#define MESH_FLAGS_PLANE_SINGLE 0
#define MESH_FLAGS_TEXTURE 1
#define MESH_POLYGON_BYTES 12
#define MESH_ATTRIBUTE_BYTES 12
#define MESH_TEXTURE_BYTES 4
#define MESH_LAMP_TABLE_BYTES 36
// mesh_fixed_face_t's and mesh_fixed_list_t's bytes.
#define MESH_FIXED_FACE_BYTES 4
#define MESH_FIXED_LIST_BYTES 8

// CMDCTRL (ST-013-R3, appendix CMDCTRL p. 143, and Table 6.1 p. 71): JP bits 14-12 = 001 jump assign, the
// link libmic3d's sort writes into CMDLINK; Comm bits 3-0 = 0100 the polygon draw command.
#define MESH_CTRL_JUMP_ASSIGN 0x1000
#define MESH_CTRL_POLYGON 0x0004
#define MESH_CTRL (MESH_CTRL_JUMP_ASSIGN | MESH_CTRL_POLYGON)
// CMDPMOD of a polygon (ST-013-R3 p. 126): bits 7-6 (ECD, SPD) are 11 in the command's figure, the colour
// mode bits 5-3 are 000 (manual p. 89: non-textures use colour mode 000B), and the colour calculation
// bits 2-0 are 000, replace.
//? #109's scene (sdk/tests/mic3d/scene.h) gives its polygons colour mode 5 (0x00E8) and passes on
//? htmlsaturn; the manual says 000 for a non-textured command, and the hardware's answer to 5 is not
//? known. The manual's value is taken (docs/decisions.md).
#define MESH_PMOD_ECD 0x0080
#define MESH_PMOD_SPD 0x0040
#define MESH_PMOD (MESH_PMOD_ECD | MESH_PMOD_SPD)

// CMDCOLR of a polygon is its colour; an RGB code has its MSB set (ST-013-R3, Color Mode, Mode 5, p. 91),
// then blue, green and red from bit 14 down, five bits each (Janus's rgb1555_t, as satasset.c's pixels).
#define MESH_RGB_MSB 0x8000
#define MESH_BLUE_SHIFT 10
#define MESH_GREEN_SHIFT 5
#define MESH_RED_SHIFT 0
// A material's Kd (0..1) goes to 8 bits a channel and then drops 3, the same step a PNG's pixel takes in
// satasset.c, so a colour picked in a tool comes out the same in a model and in a picture.
#define MESH_CHANNEL_MAX 255.0
#define MESH_CHANNEL_DROP 3
// A face with no material: the file names no colour, so white is this tool's choice, so the model shows.
#define MESH_DEFAULT_COLOR 0xFFFF

// A textured face (#140) is a distorted sprite: Comm bits 3-0 = 0010 (Table 6.1 p. 71), with the
// character's flips in Dir bits 5-4, bit 4 horizontal and bit 5 vertical (VDP1_CMDT_CHAR_FLIP_H and _V of
// Janus's vdp1/cmdt.h, the bits libmic3d's _pipeline_polygon_orient turns).
#define MESH_CTRL_DISTORTED 0x0002
#define MESH_CTRL_FLIP_H 0x0010
#define MESH_CTRL_FLIP_V 0x0020
// CMDPMOD of a textured face: ECD 1, as the polygon's; SPD 0, so the RGB mode's transparent code, the word
// 0x0000 that pixel.h gives a pixel under ALPHA_OPAQUE, is not drawn and the face shows what is behind it
// (the code is #119's measurement, docs/decisions.md); colour mode bits 5-3 = 101, RGB, 16 bits a dot
// (Mode 5, p. 91); colour calculation 000, replace.
#define MESH_PMOD_RGB 0x0028
// CMDCOLR of a textured face: the RGB mode reads neither a colour bank nor a lookup table, so 0, as #109's
// textured quad has it (sdk/tests/mic3d/scene.h).
#define MESH_COLR_TEXTURED 0x0000
// The colour modes with a table (#704), CMDPMOD bits 5-3 (ST-013-R3 p. 89): 001 lookup table, 100 colour bank of 256.
#define MESH_PMOD_LOOKUP 0x0008
#define MESH_PMOD_BANK 0x0020
// Gouraud shading, CMDPMOD's colour calculation bits 2-0 = 100 (ST-013-R3 p. 92), and its tables: four entries
// of 5 bits a channel, 16 adding nothing (5.3, p. 64, Table 5.3), 8 bytes on an 8-byte boundary (6.8, p. 106). Bit 15 is
// set, as libmic3d sets it.
#define MESH_PMOD_GOURAUD 0x0004
#define MESH_GOURAUD_NONE 16
#define MESH_GOURAUD_BYTES 8
// A command table (VDP1 User's Manual ST-013-R3 5.1, p. 47), and fix16_vec3_t.
#define MESH_COMMAND_BYTES 32
#define MESH_VECTOR_BYTES 12
#define MESH_CHANNEL_MOST 31
// A lookup table is 16 words, on a 20H boundary as a character is (5.2, p. 62; CMDCOLR, p. 101).
#define MESH_LOOKUP_COLORS 16
#define MESH_BANK_COLORS 256
#define MESH_SIZE_WIDTH_SHIFT 8
// CMDSRCA is the character's address / 8 (p. 124), and a character starts on 20H bytes (6.5, p. 103):
// each is padded to the next with transparent words, which no face reads.
#define MESH_SRCA_UNIT 8
#define MESH_CHAR_ALIGN 0x20
// A character's word is two bytes: a dot in the RGB mode, two in the colour bank's 8 bits a dot, four in the lookup
// table's 4, the left one in the high bits.
#define MESH_CHAR_WORD 2
#define MESH_WORD_BITS 16
// A texture coordinate within this much of a pixel's edge is on it: the rounding of the six decimals a
// tool writes (1e-6 of a 4096-pixel picture is 0.004 of a pixel). Farther, it falls inside a pixel, where a
// character can't start or end. This tool's choice.
#define MESH_TEXEL_SLACK (1.0 / 64.0)
// A picture's side: satasset.c's sanity bound (MAX_SIDE); no Saturn VRAM holds more.
#define MESH_PICTURE_SIDE_MAX 4096
// VDP1 VRAM is 512 KB (ST-013-R3, Figure 2.1 Address Map, p. 18): characters that take more can't all be
// there at once, and a texture's vram_index (CMDSRCA's 16 bits of 8 bytes) reaches no further.
#define MESH_VDP1_VRAM_SIZE 0x80000
// The corners of a character, numbered as the unflipped distorted sprite's vertices A to D take them.
#define MESH_CHAR_UPPER_LEFT 0
#define MESH_CHAR_UPPER_RIGHT 1
#define MESH_CHAR_LOWER_RIGHT 2
#define MESH_CHAR_LOWER_LEFT 3
// The four flips a character is drawn with, tried in this order: none, H, V, HV.
#define MESH_FLIPS 4
// The characters' words on each line of the C file, as satasset.c's arrays (VALUES_PER_LINE).
#define MESH_VALUES_PER_LINE 8

// A line, a token and a name: sanity bounds of this tool, not of the format.
#define MESH_TOKENS_MAX 64
#define MESH_PATH_MAX 4096

// The light on a corner: 8 bits a channel, red in the low ones, all set for the material's colour as it is.
#define MESH_LIGHT_BITS 8
#define MESH_LIGHT_FULL 0xFFFFFFu

// The most lights the faces of a group of lamps share (#1010). A choice: with 8 a lamp's light goes down in steps of 4 of
// 31, and a group writes 128 words a picture's table.
#define MESH_GROUP_LIGHTS 8
// --light-tables: as many as VDP1 VRAM's 512 KB hold of 32 bytes, and the colour word of the light 31.
#define MESH_LIGHT_TABLES_MOST 16384
#define MESH_RGB_WHITE 0xFFFF

// mesh_levels_t's count is 1 to 254 (mic3d/types.h), the model itself the first level, and a size is a uint16_t.
#define MESH_LEVELS_MAX 254
#define MESH_LEVEL_DOTS_MAX 65535
// How far a level may be off the model where it takes its place, in dots (--level-error), and the margin its size has to go
// over to give it back, in 256ths, an eighth (mesh_levels_t). Both are choices.
#define MESH_LEVEL_ERROR 1.0
#define MESH_LEVEL_MARGIN 32

// Which normals a frame has (--frame-normals): the points', for RENDER_FLAGS_LIGHTING, and the faces', for
// RENDER_FLAGS_FLAT_LIGHTING.
#define MESH_FRAME_NORMALS_NONE 0
#define MESH_FRAME_NORMALS_POINTS 1
#define MESH_FRAME_NORMALS_FACES 2
#define MESH_FRAME_NORMALS_ALL 3
// The width of the disc that measures the model, whose field of view keeps --view's screen as far; and libmic3d's last far
// level.
#define MESH_VIEW_WIDTH 352.0
#define MESH_VIEW_FAR_LEVEL_MAX 3
// How much wider than --view's the range a mesh_fixed_t tells is, for the console's arithmetic: of the distance and the
// height, a part of the farthest, and of the turn in degrees.
#define MESH_FIXED_SLACK (1.0 / 256.0)
#define MESH_FIXED_SLACK_TURN 0.35
// The most frames: mesh_frames_t's count is a uint16_t.
#define MESH_FRAMES_MAX 65535
// How far one frame's texture coordinate may be from another's and be the same: a tool's sixth decimal.
#define MESH_FRAME_COORD 0.00001
#define MESH_RADIANS (3.14159265358979323846 / 180.0)

typedef struct {
	double x, y, z;
} Vec3;

typedef struct {
	double u, v;
} Vec2;

typedef struct {
	char *name;
	uint16_t color;
	double rgb[3];        // the same before it was a word
	int picture;          // its map_Kd among the model's pictures, -1 none
} Material;

// A map_Kd's picture, one RGB word a pixel (pixel.h), rows from the top.
typedef struct {
	char *path;
	int w, h;
	uint16_t *words;
	unsigned char *rgba;  // as it was read, for a caller that shows it (model_run.h), NULL otherwise
	int baked;            // the picture its baked characters are in, one under another, -1 none
} Picture;

// A character: a rectangle of a picture, and where its words start in <symbol>_characters.
// Its colour mode is an index into mesh_colors; the ones with a table have their dots' entries, and the lookup table's
// number.
typedef struct {
	int picture;
	int colors;
	int x, y, w, h;
	int offset;           // in words
	uint8_t *dots;
	int table;
	int transparent;      // it has a dot of the transparent code
} Character;

// A lookup table: how many of its entries are taken, and the characters it is for.
typedef struct {
	uint16_t words[MESH_LOOKUP_COLORS];
	int count;
	int picture;
	int transparent;      // entry 0 is the transparent code
	int exact;            // every colour of its characters is in it, so another's may go in what is left
	int of;               // a group's: the picture's table it darkens
	uint16_t light;       // and what the group gives it, a colour word
} LookupTable;

// The colour modes, by their names on the command line and in the order of mesh_colors: bits a dot and CMDPMOD's mode.
typedef struct {
	const char *name;
	int bits;
	uint16_t pmod;
} Colors;

// A group of lamps: its name, its tables among the model's, and what satasset says of it.
typedef struct {
	char name[LAMP_GROUP_NAME];
	int first, count;
	int faces;            // the faces that follow it
	int kept;             // the ones that can't
	double off;           // how far the worst corner is from its light at level 0, of 31
} Group;

#define MESH_COLORS_RGB 0
#define MESH_COLORS_LOOKUP 1
#define MESH_COLORS_BANK 2
static const Colors mesh_colors[] = {
	{ "rgb", 16, MESH_PMOD_RGB }, { "16", 4, MESH_PMOD_LOOKUP }, { "256", 8, MESH_PMOD_BANK }
};
#define MESH_COLORS_MODES ((int)(sizeof(mesh_colors) / sizeof(mesh_colors[0])))

// A point of the mesh: the OBJ vertex and normal it is made of (the normal -1 when the model has none),
// and the next point made from the same vertex.
typedef struct {
	int v;
	int vn;
	int next;
	int joint;            // of a skin asked for (#1173)
	double lost;
} Point;

// A rectangle of whole dots of a picture, how many corners its face is turned by to go round it as a character does, and
// the flip that draws it so.
typedef struct {
	int x, y, w, h;
	int turn, flip;
} Rectangle;

// A character drawn for a face (--bake): the picture it is in, and where.
typedef struct {
	int picture;
	Rectangle at;
} Bake;

// A face: its points, A to D, the command table fields it is drawn with, and its sort type.
typedef struct {
	uint16_t corners[MESH_CORNERS];
	uint16_t ctrl, pmod, colr;
	int textured;
	int slot;             // its character, when textured
	int sort;             // in mesh_sort_types
	int count;            // the corners the model gives it, 3 or 4
	int material;         // -1 none
	int vts[MESH_CORNERS];
	int vertices[MESH_CORNERS];    // of the file, as it is read: what tells one frame's triangles from another's
	uint32_t shade[MESH_CORNERS];  // the light on each corner, 0xBBGGRR; after faces_light a polygon's are colour words
	uint16_t lit;         // --light-tables: the light its table is multiplied by, a colour word; 0 its picture's own
	int lit_table;        // and that table
	int gouraud;          // its table, -1 none
	int source;           // its line in the OBJ, or its triangle in the glTF's scene
	int finest;           // a level's: the face of the model it is
	int part;             // its place in the model's ring of parts, when there is one
	int fixed;            // MeshOptFace's fixed and limit, by the decisions
	double limit;
	int problem;          // a preview's: ModelRunFace's
	int why;
} Face;

// A level of detail: its faces among the model's, how many of the first points they use, and what is written of it.
typedef struct {
	int first, count;
	int points;
	double off;           // how far it is from the model, in the model's units
	int dots;
	int32_t bound[4];
} Level;

// What an option gives one material, --sort-material a sort type (#894) and --colors-material a colour mode (#704), and
// whether the model has a material of that name.
typedef struct {
	const char *material;
	int value;            // in mesh_sort_types, or in mesh_colors
	int found;
} MaterialOption;

typedef struct {
	const char *option;   // its name on the command line
	MaterialOption *items;
	int count;
} MaterialOptions;

// The numbers of a model animated by its points (#1047), a frame after another: its points, their normals and the faces'
// (NULL when --frame-normals leaves them out), three each, and the sphere round each frame.
typedef struct {
	MeshFramesScale scale;
	int16_t *points;
	int16_t *normals;
	int16_t *faces;
	int32_t (*bounds)[4];
	int32_t off;          // how far a coordinate comes back from the file's, at most
} Frames;

// A frame's list (#1048): its faces, and what each has in CMDCOLR.
typedef struct {
	MeshViewList list;
	uint16_t *colors;
} FixedList;

typedef struct {
	Vec3 *v;
	int v_count, v_cap;
	Vec3 *vn;
	int vn_count, vn_cap;
	Vec2 *vt;
	int vt_count, vt_cap;
	int *first;           // each vertex's first point, -1 none
	int first_cap;
	Point *points;
	int point_count, point_cap;
	Face *faces;
	int face_count, face_cap;
	Material *materials;
	int material_count, material_cap;
	Picture *pictures;
	int picture_count, picture_cap;
	Character *chars;
	int char_count, char_cap;
	int char_words;       // the words of every character, padding included
	int normals;          // -1 not known yet, 0 no corner names a normal, 1 every one does
	char **deps;          // the files read, the OBJ first
	int dep_count, dep_cap;
	int sort;             // the faces' sort type, --sort's or MESH_SORT_DEFAULT
	MaterialOptions sort_materials;
	int colors;           // the characters' colour mode, --colors'
	MaterialOptions colors_materials;
	int optimize;         // a MESH_OPT_ level, --optimize's
	MaterialOptions optimize_materials;
	double warp;
	double bake;          // --bake-bend's sine with --bake, less than 0 without it
	double bake_density;  // --bake-density's, 0 none
	Bake *bakes;
	int bake_count, bake_cap;
	LookupTable *tables;
	int table_count, table_cap;
	uint16_t palette[MESH_BANK_COLORS];
	int palette_count;    // entry 0 included; 0 when no character is of 256 colours
	uint16_t (*gourauds)[MESH_CORNERS];
	int gouraud_count, gouraud_cap;
	Group groups[LAMP_GROUPS_MAX];
	int group_count;
	Level levels[MESH_LEVELS_MAX];   // the model itself the first, once levels_make has made them
	int level_count;      // 0 without --level-faces
	int vertex_count;     // the file's, whether a face uses them or not
	int frame_count;      // of a model animated by its points (#1047), 0 for a still one
	Vec3 *frame_v;        // then each frame's v and vn, the first's too, a frame after another
	Vec3 *frame_vn;
	int frame_normals;    // MESH_FRAME_NORMALS_*, --frame-normals'
	int frame_bytes;      // of a number, --frame-bits'
	int frame_unjoined;   // the first frame's points before those that are one in every frame were joined
	Frames frames;
	int decided;          // decisions change it once it is read (#1049)
	int *doc_v;           // then the decided model's vertex each of v is, NULL when they are the same
	int preview;          // model_run.h's: a face the VDP1 can't draw is marked and the conversion goes on
	int *ring;            // the faces each one is made of, as mesh_opt.h says, for a caller that asks; or NULL
	int ring_count;
	FixedList *fixed;     // --fixed's lists, one a frame, or NULL
	int fixed_count;
	double fixed_range[2][2];    // of the distance and the height, with their slack
	double fixed_turn[2];        // degrees, with its
	MeshViewCost *views;         // --view's: what each frame costs the VDP1 from the place where it is most, or NULL
	MeshViewCost *views_fixed;   // and its list there
	MeshView view;
	int32_t view_bound[4];       // a still model's sphere
	MeshCost cost;               // what all of it costs (#1050)
	Face *read;                  // with --sheet, the faces as the file has them, vertices their places in v
	int read_count;
	// A skin's mesh (#1173): the joint of each of v's, v_count of them.
	int skin;
	int *v_joint;
	int v_joint_cap;
} Model;

// Where an error is: the file and its line, for every message.
typedef struct {
	const char *path;
	int line;
} Where;

// The end of the program, or of model_run's conversion.
static void
die_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	if (editor_escape) {
		longjmp(*editor_escape, 1);
	}
	exit(1);
}

// Makes room for one more element of size bytes in a growing array.
static void
grow(void **items, int *cap, int count, size_t size)
{
	if (count < *cap) {
		return;
	}
	int next = *cap ? *cap * 2 : 16;
	void *p = realloc(*items, (size_t)next * size);
	if (!p) {
		die_memory();
	}
	*items = p;
	*cap = next;
}

static char *
copy_string(const char *s)
{
	size_t n = strlen(s) + 1;
	char *p = (char *)malloc(n);
	if (!p) {
		die_memory();
	}
	memcpy(p, s, n);
	return p;
}

static int
fail(const Where *at, const char *why)
{
	fprintf(stderr, "satasset: %s:%d: %s\n", at->path, at->line, why);
	return 1;
}

// A sort type's index in mesh_sort_types from its name, -1 when it is none of them.
static int
sort_type_of(const char *name)
{
	for (int i = 0; i < MESH_SORT_TYPES; i++) {
		if (strcmp(mesh_sort_types[i], name) == 0) {
			return i;
		}
	}
	return -1;
}

// A colour mode's index in mesh_colors from its name, -1 when it is none of them.
static int
colors_of(const char *name)
{
	for (int i = 0; i < MESH_COLORS_MODES; i++) {
		if (strcmp(mesh_colors[i].name, name) == 0) {
			return i;
		}
	}
	return -1;
}

// How far --optimize goes, by its names on the command line, in the order of MESH_OPT_'s levels.
static int
optimize_of(const char *name)
{
	static const char *const levels[] = { "none", "pair", "merge" };
	for (int i = MESH_OPT_NONE; i <= MESH_OPT_MERGE; i++) {
		if (strcmp(levels[i], name) == 0) {
			return i;
		}
	}
	return -1;
}

// The model has a material of this name: an option that names it has found it.
static void
material_found(Model *m, const char *name)
{
	MaterialOptions *const all[] = { &m->sort_materials, &m->colors_materials, &m->optimize_materials };
	for (size_t k = 0; k < sizeof(all) / sizeof(all[0]); k++) {
		for (int i = 0; i < all[k]->count; i++) {
			if (strcmp(all[k]->items[i].material, name) == 0) {
				all[k]->items[i].found = 1;
			}
		}
	}
}

// What a face of the material named name (NULL when it has none) takes: the material's option, or the mesh's.
static int
material_option(const MaterialOptions *options, const char *name, int whole)
{
	for (int i = 0; name && i < options->count; i++) {
		if (strcmp(options->items[i].material, name) == 0) {
			return options->items[i].value;
		}
	}
	return whole;
}

static int
sort_of(const Model *m, const char *name)
{
	return material_option(&m->sort_materials, name, m->sort);
}

// The whole file, NUL-terminated; NULL when it cannot be read.
static char *
read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	size_t cap = 4096;
	size_t n = 0;
	char *text = (char *)malloc(cap);
	if (!text) {
		die_memory();
	}
	size_t got;
	while ((got = fread(text + n, 1, cap - n - 1, f)) > 0) {
		n += got;
		if (n + 1 == cap) {
			cap *= 2;
			char *p = (char *)realloc(text, cap);
			if (!p) {
				die_memory();
			}
			text = p;
		}
	}
	int bad = ferror(f);
	fclose(f);
	if (bad) {
		free(text);
		return NULL;
	}
	text[n] = '\0';
	return text;
}

// Cuts the next line off *cursor (LF or CRLF), drops its comment and splits it at spaces and tabs.
// Returns the token count, -1 at the end of the text, -2 for a line of more than MESH_TOKENS_MAX tokens.
static int
next_line(char **cursor, char **tokens)
{
	char *line = *cursor;
	if (*line == '\0') {
		return -1;
	}
	char *end = strchr(line, '\n');
	if (end) {
		*end = '\0';
		*cursor = end + 1;
	} else {
		*cursor = line + strlen(line);
	}
	char *hash = strchr(line, '#');
	if (hash) {
		*hash = '\0';
	}
	int count = 0;
	char *p = line;
	for (;;) {
		while (*p == ' ' || *p == '\t' || *p == '\r') {
			p++;
		}
		if (*p == '\0') {
			return count;
		}
		if (count == MESH_TOKENS_MAX) {
			return -2;
		}
		tokens[count++] = p;
		while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r') {
			p++;
		}
		if (*p != '\0') {
			*p++ = '\0';
		}
	}
}

// A finite decimal number and nothing else.
static int
parse_number(const char *s, double *out)
{
	char *end;
	double v = strtod(s, &end);
	if (end == s || *end != '\0' || !isfinite(v)) {
		return 1;
	}
	*out = v;
	return 0;
}

static int
parse_vec3(const Where *at, char **tokens, int count, Vec3 *out)
{
	if (count != 4) {
		return fail(at, "a vertex or normal is three numbers");
	}
	if (parse_number(tokens[1], &out->x) || parse_number(tokens[2], &out->y) || parse_number(tokens[3], &out->z)) {
		return fail(at, "not a number");
	}
	return 0;
}

// An OBJ index: from 1, or negative counting back from the last of count read; 0-based, -1 when out of range.
static int
parse_index(const char *s, int count)
{
	char *end;
	long i = strtol(s, &end, 10);
	if (end == s || *end != '\0') {
		return -1;
	}
	if (i > 0 && i <= count) {
		return (int)i - 1;
	}
	// Compared as i >= -count, not -i <= count: negating LONG_MIN is undefined.
	if (i < 0 && i >= -(long)count) {
		return count + (int)i;
	}
	return -1;
}

// The point a corner is: the one already made from its vertex and normal, or a new one.
static int
point_of(Model *m, int v, int vn)
{
	for (int p = m->first[v]; p >= 0; p = m->points[p].next) {
		if (m->points[p].vn == vn) {
			return p;
		}
	}
	grow((void **)&m->points, &m->point_cap, m->point_count, sizeof(Point));
	Point *pt = &m->points[m->point_count];
	pt->v = v;
	pt->vn = vn;
	pt->next = m->first[v];
	pt->joint = -1;
	pt->lost = 0.0;
	m->first[v] = m->point_count;
	return m->point_count++;
}

// One corner, v, v/vt, v//vn or v/vt/vn, into its point and its texture coordinate (-1 none).
static int
parse_corner(Model *m, const Where *at, char *s, int *point, int *vt)
{
	char *slash = strchr(s, '/');
	char *vt_text = NULL;
	char *vn_text = NULL;
	if (slash) {
		*slash = '\0';
		vt_text = slash + 1;
		char *second = strchr(vt_text, '/');
		if (second) {
			*second = '\0';
			vn_text = second + 1;
		}
	}
	int v = parse_index(s, m->v_count);
	if (v < 0) {
		return fail(at, "a corner names a vertex that is not there");
	}
	// Only v//vn leaves a part empty: v/, v/vt/ and v// are none of the four forms.
	if ((vt_text && !vn_text && *vt_text == '\0') || (vn_text && *vn_text == '\0')) {
		return fail(at, "a corner is v, v/vt, v//vn or v/vt/vn");
	}
	*vt = -1;
	if (vt_text && *vt_text != '\0') {
		*vt = parse_index(vt_text, m->vt_count);
		if (*vt < 0) {
			return fail(at, "a corner names a texture coordinate that is not there");
		}
	}
	int vn = -1;
	if (vn_text && *vn_text != '\0') {
		vn = parse_index(vn_text, m->vn_count);
		if (vn < 0) {
			return fail(at, "a corner names a normal that is not there");
		}
	}
	int has = vn >= 0;
	if (m->normals >= 0 && m->normals != has) {
		return fail(at, "some corners name a normal and some do not: libmic3d takes a normal for every point or none");
	}
	m->normals = has;
	int p = point_of(m, v, vn);
	if (p >= MESH_POINTS_MAX) {
		return fail(at, "more points than polygon_t's 16-bit indices reach");
	}
	*point = p;
	return 0;
}

// No light on it: its material's colour everywhere.
static void
face_unlit(Face *face)
{
	for (int k = 0; k < MESH_CORNERS; k++) {
		face->shade[k] = MESH_LIGHT_FULL;
	}
	face->gouraud = -1;
}

// The character of a rectangle of a picture in a colour mode: the one a face already cut from it, or a new one after the
// last.
static int
character_of(Model *m, int picture, int colors, int x, int y, int w, int h)
{
	for (int i = 0; i < m->char_count; i++) {
		const Character *c = &m->chars[i];
		if (c->picture == picture && c->colors == colors && c->x == x && c->y == y && c->w == w && c->h == h) {
			return i;
		}
	}
	grow((void **)&m->chars, &m->char_cap, m->char_count, sizeof(Character));
	Character *c = &m->chars[m->char_count];
	memset(c, 0, sizeof(*c));
	c->picture = picture;
	c->colors = colors;
	c->x = x;
	c->y = y;
	c->w = w;
	c->h = h;
	c->offset = m->char_words;
	// A width is a multiple of 8 dots, so a row of 4 bits a dot is whole words too.
	int bytes = w * h * mesh_colors[colors].bits / 8;
	bytes = (bytes + MESH_CHAR_ALIGN - 1) / MESH_CHAR_ALIGN * MESH_CHAR_ALIGN;
	m->char_words += bytes / MESH_CHAR_WORD;
	return m->char_count++;
}

// A textured face's four texture coordinates into the rectangle of whole pixels they are the corners of, the turn of its
// corners and the flip that draw the rectangle as the coordinates have it. With no at, only whether they are one.
static int
texture_rectangle(const Model *m, const Where *at, const int *vts, int picture, Rectangle *r)
{
	// The corner of the character each vertex shows, A to D, under each flip (CMDCTRL Dir).
	static const int shows[MESH_FLIPS][MESH_CORNERS] = {
		{ MESH_CHAR_UPPER_LEFT, MESH_CHAR_UPPER_RIGHT, MESH_CHAR_LOWER_RIGHT, MESH_CHAR_LOWER_LEFT },
		{ MESH_CHAR_UPPER_RIGHT, MESH_CHAR_UPPER_LEFT, MESH_CHAR_LOWER_LEFT, MESH_CHAR_LOWER_RIGHT },
		{ MESH_CHAR_LOWER_LEFT, MESH_CHAR_LOWER_RIGHT, MESH_CHAR_UPPER_RIGHT, MESH_CHAR_UPPER_LEFT },
		{ MESH_CHAR_LOWER_RIGHT, MESH_CHAR_LOWER_LEFT, MESH_CHAR_UPPER_LEFT, MESH_CHAR_UPPER_RIGHT }
	};
	const Picture *pic = &m->pictures[picture];
	int x[MESH_CORNERS], y[MESH_CORNERS];
	for (int i = 0; i < MESH_CORNERS; i++) {
		const Vec2 *t = &m->vt[vts[i]];
		if (t->u < 0.0 || t->u > 1.0 || t->v < 0.0 || t->v > 1.0) {
			return at ? fail(at, "a texture coordinate is outside its picture (0 to 1): the VDP1 does not repeat a character") : 1;
		}
		// OBJ's v counts up from the picture's bottom row, a picture's rows down from its top.
		double px = t->u * pic->w;
		double py = (1.0 - t->v) * pic->h;
		x[i] = (int)floor(px + 0.5);
		y[i] = (int)floor(py + 0.5);
		if (fabs(px - x[i]) > MESH_TEXEL_SLACK || fabs(py - y[i]) > MESH_TEXEL_SLACK) {
			return at ? fail(at, "a texture coordinate falls inside a pixel: a character starts and ends on a pixel's edge") : 1;
		}
	}
	int x0 = x[0], x1 = x[0], y0 = y[0], y1 = y[0];
	for (int i = 1; i < MESH_CORNERS; i++) {
		x0 = x[i] < x0 ? x[i] : x0;
		x1 = x[i] > x1 ? x[i] : x1;
		y0 = y[i] < y0 ? y[i] : y0;
		y1 = y[i] > y1 ? y[i] : y1;
	}
	// Each corner's place in the rectangle, numbered as a character's corners; -1 off its corners.
	int at_corner[MESH_CORNERS];
	for (int i = 0; i < MESH_CORNERS; i++) {
		at_corner[i] = -1;
		if (x[i] == x0 && y[i] == y0) {
			at_corner[i] = MESH_CHAR_UPPER_LEFT;
		} else if (x[i] == x1 && y[i] == y0) {
			at_corner[i] = MESH_CHAR_UPPER_RIGHT;
		} else if (x[i] == x1 && y[i] == y1) {
			at_corner[i] = MESH_CHAR_LOWER_RIGHT;
		} else if (x[i] == x0 && y[i] == y1) {
			at_corner[i] = MESH_CHAR_LOWER_LEFT;
		}
	}
	int turn = -1;
	for (int s = 0; turn < 0 && x1 > x0 && y1 > y0 && s < MESH_CORNERS; s++) {
		for (int f = 0; turn < 0 && f < MESH_FLIPS; f++) {
			int fits = 1;
			for (int i = 0; i < MESH_CORNERS; i++) {
				fits = fits && at_corner[(i + s) % MESH_CORNERS] == shows[f][i];
			}
			if (fits) {
				turn = s;
				r->flip = f;
			}
		}
	}
	if (turn < 0) {
		return at ? fail(at, "the texture coordinates map no rectangle the VDP1 draws: they must be a rectangle's corners going round it as a character's do (A upper left, B upper right, C lower right, D lower left), flipped or turned") : 1;
	}
	int w = x1 - x0, h = y1 - y0;
	if (w % MESH_CHAR_WIDTH_STEP != 0 || w > MESH_CHAR_WIDTH_MAX || h > MESH_CHAR_HEIGHT_MAX) {
		if (at) {
			fprintf(stderr, "satasset: %s:%d: the texture's rectangle is %dx%d pixels: CMDSIZE takes a width that is a multiple of %d up to %d, and a height up to %d\n",
				at->path, at->line, w, h, MESH_CHAR_WIDTH_STEP, MESH_CHAR_WIDTH_MAX, MESH_CHAR_HEIGHT_MAX);
		}
		return 1;
	}
	r->x = x0;
	r->y = y0;
	r->w = w;
	r->h = h;
	r->turn = turn;
	return 0;
}

// A textured face as the sprite of its rectangle: its corners turned, its command table fields and its character.
static void
texture_face(Model *m, Face *face, int picture, int colors, const Rectangle *r)
{
	static const uint16_t flips[MESH_FLIPS] = {
		0, MESH_CTRL_FLIP_H, MESH_CTRL_FLIP_V, MESH_CTRL_FLIP_H | MESH_CTRL_FLIP_V
	};
	// Turning the corners keeps the face's winding, so the back face cull still takes it as it did.
	uint16_t corners[MESH_CORNERS];
	uint32_t shade[MESH_CORNERS];
	int vertices[MESH_CORNERS];
	for (int i = 0; i < MESH_CORNERS; i++) {
		corners[i] = face->corners[(i + r->turn) % MESH_CORNERS];
		vertices[i] = face->vertices[(i + r->turn) % MESH_CORNERS];
		shade[i] = face->shade[(i + r->turn) % MESH_CORNERS];
	}
	memcpy(face->corners, corners, sizeof(corners));
	memcpy(face->vertices, vertices, sizeof(vertices));
	memcpy(face->shade, shade, sizeof(shade));
	face->ctrl = (uint16_t)(MESH_CTRL_JUMP_ASSIGN | MESH_CTRL_DISTORTED | flips[r->flip]);
	face->pmod = (uint16_t)(MESH_PMOD_ECD | mesh_colors[colors].pmod);
	face->colr = MESH_COLR_TEXTURED;
	face->textured = 1;
	face->slot = character_of(m, picture, colors, r->x, r->y, r->w, r->h);
}

// How far a face of the material (-1 none) is optimized.
static int
optimize_level(const Model *m, int material)
{
	return material_option(&m->optimize_materials, material >= 0 ? m->materials[material].name : NULL, m->optimize);
}

// Whether a textured face the VDP1 can't draw is told, or its character drawn, once the faces are what they will be, and not
// as it is read.
static int
textures_later(const Model *m)
{
	return m->preview || m->decided || m->bake >= 0.0;
}

// Whether --optimize or --optimize-material lets any face be changed. Then the points are numbered again once the faces are
// what they will be; otherwise they keep the file's order, though a character's turn takes a face's corners round another way.
static int
changes_asked(const Model *m)
{
	int any = m->optimize > MESH_OPT_NONE;
	for (int i = 0; i < m->optimize_materials.count; i++) {
		any = any || m->optimize_materials.items[i].value > MESH_OPT_NONE;
	}
	return any;
}

// Whether the faces go through mesh_optimize, which gives them their characters: when they may be changed, and when the
// pictures wait for faces that are only known then (#1133: that alone numbers no point anew).
static int
optimizes(const Model *m)
{
	return textures_later(m) || changes_asked(m);
}

// A face's fields from its corners' count and its material: a polygon in its colour, or, when its material has a picture,
// the character its texture coordinates name. A triangle of a picture is left for mesh_optimize to pair.
static int
face_fields(Model *m, const Where *at, Face *face)
{
	const Material *material = face->material >= 0 ? &m->materials[face->material] : NULL;
	if (face->count == MESH_TRIANGLE) {
		face->corners[3] = face->corners[2];
	}
	face->ctrl = MESH_CTRL;
	face->pmod = MESH_PMOD;
	face->colr = material ? material->color : MESH_DEFAULT_COLOR;
	face->textured = 0;
	face->slot = 0;
	face->sort = sort_of(m, material ? material->name : NULL);
	if (!material || material->picture < 0) {
		return 0;
	}
	if (face->count == MESH_TRIANGLE) {
		if (optimize_level(m, face->material) == MESH_OPT_NONE && !textures_later(m)) {
			return fail(at, "a textured face has four corners: the VDP1 draws a triangle as a quad with C and D at one point, which squashes the character's bottom edge into it");
		}
		return 0;
	}
	Rectangle r;
	if (textures_later(m)) {
		return 0;
	}
	if (texture_rectangle(m, at, face->vts, material->picture, &r)) {
		return 1;
	}
	if (!optimizes(m)) {
		texture_face(m, face, material->picture, material_option(&m->colors_materials, material->name, m->colors), &r);
	}
	return 0;
}

// A face of the material (-1 none) into its points and its command table fields.
static int
parse_face(Model *m, const Where *at, char **tokens, int count, int material)
{
	int corners = count - 1;
	if (corners < MESH_TRIANGLE || corners > MESH_CORNERS) {
		return fail(at, "a face has three or four corners: the VDP1 draws quadrangles (split it in the modelling tool)");
	}
	grow((void **)&m->faces, &m->face_cap, m->face_count, sizeof(Face));
	Face *face = &m->faces[m->face_count];
	memset(face, 0, sizeof(*face));
	face_unlit(face);
	face->count = corners;
	face->material = material;
	face->source = at->line;
	int coordinates = 1;
	for (int i = 0; i < corners; i++) {
		int p;
		if (parse_corner(m, at, tokens[1 + i], &p, &face->vts[i])) {
			return 1;
		}
		face->corners[i] = (uint16_t)p;
		face->vertices[i] = m->points[p].v;
		coordinates = coordinates && face->vts[i] >= 0;
	}
	// A triangle's own refusal goes first when nothing pairs it.
	int pairs = corners == MESH_TRIANGLE && (optimize_level(m, material) != MESH_OPT_NONE || textures_later(m));
	if (material >= 0 && m->materials[material].picture >= 0 && !coordinates && (corners == MESH_CORNERS || pairs)) {
		return fail(at, "a face of a material with map_Kd names a texture coordinate on every corner");
	}
	if (face_fields(m, at, face)) {
		return 1;
	}
	m->face_count++;
	return 0;
}

// Red, green and blue, each 0..1, into the polygon's RGB code: an OBJ's Kd and a glTF's baseColorFactor alike.
static uint16_t
color_word(const double *rgb)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	uint16_t word = MESH_RGB_MSB;
	for (int i = 0; i < 3; i++) {
		int channel = (int)floor(rgb[i] * MESH_CHANNEL_MAX + 0.5);
		word |= (uint16_t)((channel >> MESH_CHANNEL_DROP) << shifts[i]);
	}
	return word;
}

// A material's Kd into the polygon's RGB code.
static int
parse_color(const Where *at, char **tokens, int count, uint16_t *color, double *rgb)
{
	if (count != 4) {
		return fail(at, "Kd is three numbers");
	}
	for (int i = 0; i < 3; i++) {
		if (parse_number(tokens[1 + i], &rgb[i])) {
			return fail(at, "not a number");
		}
		if (rgb[i] < 0.0 || rgb[i] > 1.0) {
			return fail(at, "a Kd channel is 0 to 1");
		}
	}
	*color = color_word(rgb);
	return 0;
}

static void
add_dep(Model *m, const char *path)
{
	grow((void **)&m->deps, &m->dep_cap, m->dep_count, sizeof(char *));
	m->deps[m->dep_count++] = copy_string(path);
}

// A map_Kd's picture into RGB words, once however many materials name it; *picture its index. A glTF's may be bytes of its
// buffers, data, and path is then only its name.
static int
read_picture(Model *m, const Where *at, const char *path, const unsigned char *data, size_t size, int *picture)
{
	for (int i = 0; i < m->picture_count; i++) {
		if (strcmp(m->pictures[i].path, path) == 0) {
			*picture = i;
			return 0;
		}
	}
	int w, h, ch;
	unsigned char *pixels = data ? stbi_load_from_memory(data, (int)size, &w, &h, &ch, RGBA_CHANNELS)
		: stbi_load(path, &w, &h, &ch, RGBA_CHANNELS);
	if (!pixels) {
		fprintf(stderr, "satasset: %s:%d: %s: %s\n", at->path, at->line, path, stbi_failure_reason());
		return 1;
	}
	if (w > MESH_PICTURE_SIDE_MAX || h > MESH_PICTURE_SIDE_MAX) {
		stbi_image_free(pixels);
		fprintf(stderr, "satasset: %s:%d: %s: larger than %d pixels a side\n", at->path, at->line, path, MESH_PICTURE_SIDE_MAX);
		return 1;
	}
	if (!data) {
		add_dep(m, path);
	}
	grow((void **)&m->pictures, &m->picture_cap, m->picture_count, sizeof(Picture));
	Picture *pic = &m->pictures[m->picture_count];
	pic->path = copy_string(path);
	pic->w = w;
	pic->h = h;
	pic->words = (uint16_t *)malloc((size_t)w * (size_t)h * sizeof(uint16_t));
	if (!pic->words) {
		die_memory();
	}
	for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
		pic->words[i] = rgb1555_word(pixels[i * RGBA_CHANNELS + 0], pixels[i * RGBA_CHANNELS + 1],
			pixels[i * RGBA_CHANNELS + 2], pixels[i * RGBA_CHANNELS + 3]);
	}
	pic->rgba = NULL;
	pic->baked = -1;
	if (m->preview) {
		size_t bytes = (size_t)w * (size_t)h * RGBA_CHANNELS;
		pic->rgba = (unsigned char *)malloc(bytes);
		if (!pic->rgba) {
			die_memory();
		}
		memcpy(pic->rgba, pixels, bytes);
	}
	stbi_image_free(pixels);
	*picture = m->picture_count++;
	return 0;
}

// The MTL statements the VDP1 has nothing for.
static int
mtl_ignored(const char *s)
{
	static const char *const ignored[] = { "Ka", "Ks", "Ke", "Ns", "Ni", "d", "Tr", "Tf", "illum" };
	for (size_t i = 0; i < sizeof(ignored) / sizeof(ignored[0]); i++) {
		if (strcmp(s, ignored[i]) == 0) {
			return 1;
		}
	}
	return 0;
}

static int mtl_path(const char *obj, const char *name, char *out);
static void model_free(Model *m);
static int character_end(const Model *m, int i);

static int
read_mtl(Model *m, const char *path)
{
	Where at = { path, 0 };
	char *text = read_file(path);
	if (!text) {
		fprintf(stderr, "satasset: %s: cannot read\n", path);
		return 1;
	}
	add_dep(m, path);
	char *cursor = text;
	char *tokens[MESH_TOKENS_MAX];
	Material *current = NULL;
	int count;
	int failed = 0;
	while (!failed && (count = next_line(&cursor, tokens)) != -1) {
		at.line++;
		if (count == -2) {
			failed = fail(&at, "too many fields on the line");
		} else if (count == 0 || mtl_ignored(tokens[0])) {
			continue;
		} else if (strcmp(tokens[0], "newmtl") == 0) {
			if (count != 2) {
				failed = fail(&at, "newmtl takes one name");
				break;
			}
			grow((void **)&m->materials, &m->material_cap, m->material_count, sizeof(Material));
			current = &m->materials[m->material_count++];
			current->name = copy_string(tokens[1]);
			current->color = MESH_DEFAULT_COLOR;
			current->rgb[0] = current->rgb[1] = current->rgb[2] = 1.0;
			current->picture = -1;
			material_found(m, current->name);
		} else if (strcmp(tokens[0], "Kd") == 0) {
			if (!current) {
				failed = fail(&at, "Kd before any newmtl");
			} else {
				failed = parse_color(&at, tokens, count, &current->color, current->rgb);
			}
		} else if (strcmp(tokens[0], "map_Kd") == 0) {
			char picture[MESH_PATH_MAX];
			if (!current) {
				failed = fail(&at, "map_Kd before any newmtl");
			} else if (count != 2 || tokens[1][0] == '-') {
				failed = fail(&at, "map_Kd takes one file name and no options: the VDP1 draws a character as it is");
			} else if (mtl_path(path, tokens[1], picture)) {
				failed = fail(&at, "the picture's path is too long");
			} else {
				failed = read_picture(m, &at, picture, NULL, 0, &current->picture);
			}
		} else {
			fprintf(stderr, "satasset: %s:%d: '%s' is not a statement this converter reads\n", path, at.line, tokens[0]);
			failed = 1;
		}
	}
	free(text);
	return failed;
}

// The path of a file a model's file names (an OBJ's MTL, an MTL's picture): beside it unless absolute.
static int
mtl_path(const char *obj, const char *name, char *out)
{
	int absolute = name[0] == '/' || name[0] == '\\' || (name[0] != '\0' && name[1] == ':');
	size_t dir = 0;
	if (!absolute) {
		for (size_t i = 0; obj[i] != '\0'; i++) {
			if (obj[i] == '/' || obj[i] == '\\') {
				dir = i + 1;
			}
		}
	}
	if (dir + strlen(name) + 1 > MESH_PATH_MAX) {
		return 1;
	}
	memcpy(out, obj, dir);
	strcpy(out + dir, name);
	return 0;
}

static int
read_obj(Model *m, const char *path)
{
	Where at = { path, 0 };
	char *text = read_file(path);
	if (!text) {
		fprintf(stderr, "satasset: %s: cannot read\n", path);
		return 1;
	}
	add_dep(m, path);
	char *cursor = text;
	char *tokens[MESH_TOKENS_MAX];
	int material = -1;
	int count;
	int failed = 0;
	while (!failed && (count = next_line(&cursor, tokens)) != -1) {
		at.line++;
		if (count == -2) {
			failed = fail(&at, "too many fields on the line");
		} else if (count == 0 || strcmp(tokens[0], "o") == 0 || strcmp(tokens[0], "g") == 0
			|| strcmp(tokens[0], "s") == 0) {
			continue;
		} else if (strcmp(tokens[0], "vt") == 0) {
			grow((void **)&m->vt, &m->vt_cap, m->vt_count, sizeof(Vec2));
			Vec2 *t = &m->vt[m->vt_count++];
			double w;
			t->v = 0.0;
			if (count < 2 || count > 4 || parse_number(tokens[1], &t->u) || (count > 2 && parse_number(tokens[2], &t->v))
				|| (count > 3 && parse_number(tokens[3], &w))) {
				failed = fail(&at, "vt is one to three numbers");
			}
		} else if (strcmp(tokens[0], "v") == 0) {
			grow((void **)&m->v, &m->v_cap, m->v_count, sizeof(Vec3));
			grow((void **)&m->first, &m->first_cap, m->v_count, sizeof(int));
			m->first[m->v_count] = -1;
			failed = parse_vec3(&at, tokens, count, &m->v[m->v_count++]);
		} else if (strcmp(tokens[0], "vn") == 0) {
			grow((void **)&m->vn, &m->vn_cap, m->vn_count, sizeof(Vec3));
			failed = parse_vec3(&at, tokens, count, &m->vn[m->vn_count++]);
		} else if (strcmp(tokens[0], "f") == 0) {
			failed = parse_face(m, &at, tokens, count, material);
		} else if (strcmp(tokens[0], "mtllib") == 0) {
			if (count < 2) {
				failed = fail(&at, "mtllib names a file");
			}
			for (int i = 1; !failed && i < count; i++) {
				char mtl[MESH_PATH_MAX];
				if (mtl_path(path, tokens[i], mtl)) {
					failed = fail(&at, "the material file's path is too long");
				} else {
					failed = read_mtl(m, mtl);
				}
			}
		} else if (strcmp(tokens[0], "usemtl") == 0) {
			if (count != 2) {
				failed = fail(&at, "usemtl takes one name");
				break;
			}
			int found = -1;
			for (int i = 0; i < m->material_count; i++) {
				if (strcmp(m->materials[i].name, tokens[1]) == 0) {
					found = i;
				}
			}
			if (found < 0) {
				fprintf(stderr, "satasset: %s:%d: no material '%s' in the mtllib files read before it\n", path, at.line, tokens[1]);
				failed = 1;
			} else {
				material = found;
			}
		} else {
			fprintf(stderr, "satasset: %s:%d: '%s' is not a statement this converter reads\n", path, at.line, tokens[0]);
			failed = 1;
		}
	}
	free(text);
	if (!failed && m->face_count == 0) {
		fprintf(stderr, "satasset: %s: no faces\n", path);
		failed = 1;
	}
	m->vertex_count = m->v_count;
	return failed;
}

// A character's dots as RGB words, its rows one after another.
static uint16_t *
character_dots(const Model *m, const Character *c)
{
	const Picture *pic = &m->pictures[c->picture];
	uint16_t *dots = (uint16_t *)malloc((size_t)c->w * (size_t)c->h * sizeof(uint16_t));
	if (!dots) {
		die_memory();
	}
	for (int y = 0; y < c->h; y++) {
		memcpy(&dots[(size_t)y * (size_t)c->w], &pic->words[(size_t)(c->y + y) * (size_t)pic->w + (size_t)c->x],
			(size_t)c->w * sizeof(uint16_t));
	}
	return dots;
}

// Each of a character's dots as its entry in a table, whose entry 0 is the transparent code when the table has one.
static void
character_entries(Character *c, const uint16_t *dots, const uint16_t *table, int count, int transparent)
{
	size_t n = (size_t)c->w * (size_t)c->h;
	c->dots = (uint8_t *)malloc(n);
	if (!c->dots) {
		die_memory();
	}
	for (size_t i = 0; i < n; i++) {
		c->dots[i] = (dots[i] & RGB1555_ALPHA) == 0 ? 0
			: (uint8_t)(transparent + colors_nearest(&table[transparent], count - transparent, dots[i]));
	}
}

// The lookup table of a character, by its colours: one of its picture's that has them or room for them, or a new one.
static int
lookup_table_of(Model *m, const Character *c, const uint16_t *dots)
{
	size_t n = (size_t)c->w * (size_t)c->h;
	int most = MESH_LOOKUP_COLORS - c->transparent;
	uint16_t found[MESH_LOOKUP_COLORS];
	int count = colors_distinct(dots, n, found, most);
	int exact = count >= 0;
	if (!exact) {
		count = colors_reduce(dots, n, found, most);
		if (count < 0) {
			die_memory();
		}
	}
	for (int t = 0; t < m->table_count; t++) {
		LookupTable *table = &m->tables[t];
		if (table->picture != c->picture || table->transparent != c->transparent || table->exact != exact) {
			continue;
		}
		if (!exact) {
			if (table->count == count + c->transparent
				&& memcmp(&table->words[c->transparent], found, (size_t)count * sizeof(uint16_t)) == 0) {
				return t;
			}
			continue;
		}
		uint16_t added[MESH_LOOKUP_COLORS];
		int more = 0;
		for (int i = 0; i < count; i++) {
			int at = table->transparent;
			while (at < table->count && table->words[at] != found[i]) {
				at++;
			}
			if (at == table->count) {
				added[more++] = found[i];
			}
		}
		if (table->count + more <= MESH_LOOKUP_COLORS) {
			memcpy(&table->words[table->count], added, (size_t)more * sizeof(uint16_t));
			table->count += more;
			return t;
		}
	}
	grow((void **)&m->tables, &m->table_cap, m->table_count, sizeof(LookupTable));
	LookupTable *table = &m->tables[m->table_count];
	memset(table, 0, sizeof(*table));
	table->picture = c->picture;
	table->transparent = c->transparent;
	table->exact = exact;
	memcpy(&table->words[c->transparent], found, (size_t)count * sizeof(uint16_t));
	table->count = c->transparent + count;
	return m->table_count++;
}

// Every character of 16 and 256 colours into its table's entries, and the faces' CMDCOLR and SPD (#704). Once the faces
// are all read: a table is its characters', and the bank every one's.
static void
characters_colors(Model *m)
{
	uint16_t *bank = NULL;
	size_t bank_count = 0;
	for (int i = 0; i < m->char_count; i++) {
		Character *c = &m->chars[i];
		if (c->colors == MESH_COLORS_RGB) {
			continue;
		}
		size_t n = (size_t)c->w * (size_t)c->h;
		uint16_t *dots = character_dots(m, c);
		for (size_t k = 0; k < n; k++) {
			c->transparent = c->transparent || (dots[k] & RGB1555_ALPHA) == 0;
		}
		if (c->colors == MESH_COLORS_LOOKUP) {
			c->table = lookup_table_of(m, c, dots);
		} else {
			uint16_t *more = (uint16_t *)realloc(bank, (bank_count + n) * sizeof(uint16_t));
			if (!more) {
				die_memory();
			}
			bank = more;
			memcpy(&bank[bank_count], dots, n * sizeof(uint16_t));
			bank_count += n;
		}
		free(dots);
	}
	if (bank_count > 0) {
		// The VDP2 draws no sprite pixel of entry 0, whatever the VDP1's SPD, so it is no colour's.
		m->palette[0] = RGB1555_TRANS;
		int count = colors_reduce(bank, bank_count, &m->palette[1], MESH_BANK_COLORS - 1);
		if (count < 0) {
			die_memory();
		}
		m->palette_count = 1 + count;
	}
	free(bank);
	for (int i = 0; i < m->char_count; i++) {
		Character *c = &m->chars[i];
		if (c->colors == MESH_COLORS_RGB) {
			continue;
		}
		uint16_t *dots = character_dots(m, c);
		if (c->colors == MESH_COLORS_LOOKUP) {
			const LookupTable *table = &m->tables[c->table];
			character_entries(c, dots, table->words, table->count, table->transparent);
		} else {
			character_entries(c, dots, m->palette, m->palette_count, 1);
		}
		free(dots);
	}
	for (int i = 0; i < m->face_count; i++) {
		Face *face = &m->faces[i];
		if (!face->textured || m->chars[face->slot].colors != MESH_COLORS_LOOKUP) {
			continue;
		}
		const Character *c = &m->chars[face->slot];
		face->colr = (uint16_t)((m->char_words + c->table * MESH_LOOKUP_COLORS) * MESH_CHAR_WORD / MESH_SRCA_UNIT);
		if (!c->transparent) {
			face->pmod |= MESH_PMOD_SPD;
		}
	}
}

// The words of <symbol>_characters: every character's, and the lookup tables after them.
static int
characters_words(const Model *m)
{
	return m->char_words + m->table_count * MESH_LOOKUP_COLORS;
}

// Whether the program gives the attributes their places (tlist_mesh_place).
static int
attributes_placed(const Model *m)
{
	return m->table_count > 0 || m->palette_count > 0;
}

// The index of a vector in list (a model's v or vn): the one with the same three doubles, or a new one after the
// last; count and cap are the list's. A linear search: a model satasset takes has at most 65536 points.
static int
vec3_of(Vec3 **list, int *count, int *cap, const double *xyz)
{
	for (int i = 0; i < *count; i++) {
		const Vec3 *e = &(*list)[i];
		if (e->x == xyz[0] && e->y == xyz[1] && e->z == xyz[2]) {
			return i;
		}
	}
	grow((void **)list, cap, *count, sizeof(Vec3));
	Vec3 *e = &(*list)[*count];
	e->x = xyz[0];
	e->y = xyz[1];
	e->z = xyz[2];
	return (*count)++;
}

// As vec3_of for a skin's vertex (#1173): one place of two joints is two, as each goes with its own.
static int
skin_vertex_of(Model *m, const double *xyz, int joint)
{
	for (int i = 0; i < m->v_count; i++) {
		const Vec3 *e = &m->v[i];
		if (m->v_joint[i] == joint && e->x == xyz[0] && e->y == xyz[1] && e->z == xyz[2]) {
			return i;
		}
	}
	grow((void **)&m->v, &m->v_cap, m->v_count, sizeof(Vec3));
	grow((void **)&m->v_joint, &m->v_joint_cap, m->v_count, sizeof(int));
	Vec3 *e = &m->v[m->v_count];
	e->x = xyz[0];
	e->y = xyz[1];
	e->z = xyz[2];
	m->v_joint[m->v_count] = joint;
	return m->v_count++;
}

// A light's three channels, 0 to 1, into a face's shade.
static uint32_t
light_of(const double *rgb)
{
	uint32_t light = 0;
	for (int k = 0; k < 3; k++) {
		light |= (uint32_t)floor(rgb[k] * MESH_CHANNEL_MAX + 0.5) << (k * MESH_LIGHT_BITS);
	}
	return light;
}

// A shade's channel k, 0 to 1.
static double
light_channel(uint32_t light, int k)
{
	return (double)(light >> (k * MESH_LIGHT_BITS) & 0xFF) / MESH_CHANNEL_MAX;
}

// A glTF model (#141), or a COLLADA one (#1047), which dae.c gives as gltf.c does: the triangles into the points and faces
// an OBJ's give, those of a moment of an animation when there is a pose. Each corner's position is a
// v and its normal a vn, each by value, so a point is a distinct (position, normal) as an OBJ export's (v, vn)
// is; corner D repeats C, as parse_face does for an OBJ triangle.
static int
read_scene(Model *m, const char *path, int dae, GltfPose *pose)
{
	Gltf g;
	int failed = dae ? dae_read(path, pose, &g) : gltf_read(path, pose, &g);
	for (int i = 0; i < g.dep_count; i++) {
		add_dep(m, g.deps[i]);
	}
	Where at = { path, 0 };
	for (int i = 0; i < g.material_count; i++) {
		grow((void **)&m->materials, &m->material_cap, m->material_count, sizeof(Material));
		Material *material = &m->materials[m->material_count++];
		material->name = copy_string(g.materials[i].name);
		material->color = color_word(g.materials[i].rgb);
		memcpy(material->rgb, g.materials[i].rgb, sizeof(material->rgb));
		material->picture = -1;
		material_found(m, material->name);
	}
	for (int i = 0; !failed && i < g.material_count; i++) {
		const GltfMaterial *material = &g.materials[i];
		if (material->textured && (optimize_level(m, i) != MESH_OPT_NONE || textures_later(m))) {
			char name[64];
			snprintf(name, sizeof(name), "image %d", material->image);
			if (material->refused) {
				fprintf(stderr, "satasset: %s: material %d (%s): %s\n", path, i, material->name, material->refused);
				failed = 1;
			} else {
				failed = read_picture(m, &at, material->picture ? material->picture : name,
					material->picture ? NULL : material->data, material->size, &m->materials[i].picture);
			}
		} else if (material->textured) {
			fprintf(stderr, "satasset: %s: material %d (%s) has a %s: the scene is read as triangles, and the VDP1 draws a character on a quad, which squashes it onto a triangle\n",
				path, i, g.materials[i].name, dae ? "texture" : "baseColorTexture");
			failed = 1;
		}
	}
	m->normals = m->skin ? 0 : g.normals;
	m->vertex_count = g.vertex_count;
	for (int t = 0; !failed && t < g.triangle_count; t++) {
		const GltfTriangle *tri = &g.triangles[t];
		grow((void **)&m->faces, &m->face_cap, m->face_count, sizeof(Face));
		Face *face = &m->faces[m->face_count];
		memset(face, 0, sizeof(*face));
		face_unlit(face);
		face->count = MESH_TRIANGLE;
		face->material = tri->material;
		face->source = t;
		for (int k = 0; !failed && k < MESH_TRIANGLE; k++) {
			if (m->skin && tri->corners[k].joint < 0) {
				failed = fail(&at, "a triangle has a point no joint moves, and a mesh of bones moves every point by one of its joints");
				break;
			}
			int v = m->skin ? skin_vertex_of(m, tri->corners[k].bound, tri->corners[k].joint)
				: vec3_of(&m->v, &m->v_count, &m->v_cap, tri->corners[k].pos);
			int vn = g.normals && !m->skin ? vec3_of(&m->vn, &m->vn_count, &m->vn_cap, tri->corners[k].normal) : -1;
			// first holds a point a vertex, -1 none: as read_obj keeps it beside each v.
			while (m->first_cap < m->v_count) {
				int old = m->first_cap;
				grow((void **)&m->first, &m->first_cap, old, sizeof(int));
				for (int i = old; i < m->first_cap; i++) {
					m->first[i] = -1;
				}
			}
			int p = point_of(m, v, vn);
			if (p >= MESH_POINTS_MAX) {
				failed = fail(&at, "more points than polygon_t's 16-bit indices reach");
			}
			if (m->skin) {
				m->points[p].joint = tri->corners[k].joint;
				m->points[p].lost = tri->corners[k].lost > m->points[p].lost ? tri->corners[k].lost : m->points[p].lost;
			}
			face->corners[k] = (uint16_t)p;
			face->vertices[k] = tri->corners[k].vertex;
			face->shade[k] = light_of(tri->corners[k].color);
			// An OBJ's v goes up from the picture's bottom row, a glTF's down from its top.
			grow((void **)&m->vt, &m->vt_cap, m->vt_count, sizeof(Vec2));
			face->vts[k] = m->vt_count;
			m->vt[m->vt_count].u = tri->corners[k].uv[0];
			m->vt[m->vt_count++].v = 1.0 - tri->corners[k].uv[1];
		}
		face->shade[MESH_TRIANGLE] = face->shade[MESH_TRIANGLE - 1];
		failed = failed || face_fields(m, &at, face);
		m->face_count++;
	}
	gltf_free(&g);
	return failed;
}

// What a model's file is, by its name's end in any case: .gltf and .glb, .dae, and anything else is read as OBJ.
typedef enum {
	KIND_OBJ,
	KIND_GLTF,
	KIND_DAE
} Kind;

static Kind
kind_of(const char *path)
{
	static const struct {
		const char *end;
		Kind kind;
	} ends[] = { { ".gltf", KIND_GLTF }, { ".glb", KIND_GLTF } };
	if (dae_named(path)) {
		return KIND_DAE;
	}
	size_t n = strlen(path);
	for (size_t e = 0; e < sizeof(ends) / sizeof(ends[0]); e++) {
		size_t k = strlen(ends[e].end);
		int same = n >= k;
		for (size_t i = 0; same && i < k; i++) {
			char c = path[n - k + i];
			c = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
			same = c == ends[e].end[i];
		}
		if (same) {
			return ends[e].kind;
		}
	}
	return KIND_OBJ;
}

static int
model_read(Model *m, const char *path, GltfPose *pose)
{
	Kind kind = kind_of(path);
	return kind == KIND_OBJ ? read_obj(m, path) : read_scene(m, path, kind == KIND_DAE, pose);
}

// mesh_opt.c's question of a quad: whether its texture coordinates are a rectangle a character can be cut from.
static int
rectangle_fits(const void *context, const MeshOptFace *quad)
{
	const Model *m = (const Model *)context;
	Rectangle r;
	return texture_rectangle(m, NULL, quad->coords, m->materials[quad->material].picture, &r) == 0;
}

// A textured triangle no other made a quad with: where it is and why.
static int
unpaired(const Model *m, const char *path, int scene, const MeshOptFace *face, double warp)
{
	const char *name = m->materials[face->material].name;
	if (scene) {
		fprintf(stderr, "satasset: %s: triangle %d of the scene, of the textured material '%s', ", path, face->source, name);
	} else {
		fprintf(stderr, "satasset: %s:%d: a triangle of the textured material '%s' ", path, face->source, name);
	}
	switch (face->reason) {
	case MESH_OPT_ALONE:
		fprintf(stderr, "shares no edge with another of its material");
		break;
	case MESH_OPT_BENT:
		fprintf(stderr, "is in no plane with a neighbour of its material");
		break;
	case MESH_OPT_CONCAVE:
		fprintf(stderr, "makes no convex quad with a neighbour of its material");
		break;
	case MESH_OPT_LIT:
		fprintf(stderr, "has other colours than its neighbours on the edges they share");
		break;
	case MESH_OPT_NO_RECTANGLE:
		fprintf(stderr, "makes no quad whose texture coordinates are a rectangle of whole pixels CMDSIZE takes (a width that is a multiple of %d up to %d, a height up to %d)",
			MESH_CHAR_WIDTH_STEP, MESH_CHAR_WIDTH_MAX, MESH_CHAR_HEIGHT_MAX);
		break;
	case MESH_OPT_WARPED:
		fprintf(stderr, "makes a quad that would move its picture by %.2f pixels, more than --warp's %g", face->warp, warp);
		break;
	case MESH_OPT_TAKEN:
		fprintf(stderr, "is left alone, its neighbours in quads of their own");
		break;
	case MESH_OPT_FIXED:
		fprintf(stderr, "is kept as it is by the model's decisions");
		break;
	}
	fprintf(stderr, ": the VDP1 draws a character on a quad, and squashes it onto a triangle\n");
	return 1;
}

// The model's own faces, which come before its levels'.
static int
finest_count(const Model *m)
{
	return m->level_count > 0 ? m->levels[0].count : m->face_count;
}

// The model's triangles, what a lamp's light is stopped by; free gives them back.
static LampWall *
model_walls(const Model *m, int *wall_count)
{
	int face_count = finest_count(m);
	LampWall *walls = (LampWall *)malloc(((size_t)face_count * 2 + 1) * sizeof(LampWall));
	if (!walls) {
		die_memory();
	}
	*wall_count = 0;
	for (int f = 0; f < face_count; f++) {
		const Face *face = &m->faces[f];
		for (int t = 0; t < face->count - 2; t++) {
			LampWall *wall = &walls[(*wall_count)++];
			wall->face = f;
			for (int k = 0; k < 3; k++) {
				const Vec3 *v = &m->v[m->points[face->corners[k == 0 ? 0 : t + k]].v];
				wall->corners[k][0] = v->x;
				wall->corners[k][1] = v->y;
				wall->corners[k][2] = v->z;
			}
		}
	}
	return walls;
}

// The light of the lamps, but for the ones of the group without, on each corner of face f, by the corner's normal, or
// its face's when the model has none.
static void
face_lamps(const Model *m, const Lamps *lamps, const LampWall *walls, int wall_count, int f, int without,
	double light[MESH_CORNERS][3])
{
	const Face *face = &m->faces[f];
	double at[MESH_CORNERS][3];
	double centre[3] = { 0.0, 0.0, 0.0 };
	for (int k = 0; k < MESH_CORNERS; k++) {
		const Vec3 *v = &m->v[m->points[face->corners[k]].v];
		at[k][0] = v->x;
		at[k][1] = v->y;
		at[k][2] = v->z;
		for (int c = 0; k < face->count && c < 3; c++) {
			centre[c] += at[k][c] / face->count;
		}
	}
	// (C - A) x (D - B), the area's normal: the face's, whatever its corners.
	double p[3], q[3];
	for (int c = 0; c < 3; c++) {
		p[c] = at[2][c] - at[0][c];
		q[c] = at[3][c] - at[1][c];
	}
	const double flat[3] = { p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0] };
	for (int k = 0; k < MESH_CORNERS; k++) {
		double normal[3] = { flat[0], flat[1], flat[2] };
		if (m->normals == 1) {
			const Vec3 *n = &m->vn[m->points[face->corners[k]].vn];
			normal[0] = n->x;
			normal[1] = n->y;
			normal[2] = n->z;
		}
		double length = sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
		for (int c = 0; c < 3 && length > 0.0; c++) {
			normal[c] /= length;
		}
		if (lamps_light(lamps, walls, wall_count, f, at[k], centre, normal, flat, without, light[k])) {
			die_memory();
		}
	}
}

// The light of --lamps' list on each corner of each face, times what the corner has.
static void
faces_lamps(Model *m, const Lamps *lamps)
{
	int wall_count;
	LampWall *walls = model_walls(m, &wall_count);
	for (int f = 0; f < m->face_count; f++) {
		Face *face = &m->faces[f];
		double light[MESH_CORNERS][3];
		face_lamps(m, lamps, walls, wall_count, f, LAMP_NO_GROUP, light);
		for (int k = 0; k < MESH_CORNERS; k++) {
			for (int c = 0; c < 3; c++) {
				light[k][c] *= light_channel(face->shade[k], c);
			}
			face->shade[k] = light_of(light[k]);
		}
	}
	free(walls);
}

// The faces of no picture have on each corner the colour word their light gives, which is what mesh_opt.c compares and
// faces_shade makes tables of.
static void
faces_light(Model *m)
{
	static const double white[3] = { 1.0, 1.0, 1.0 };
	for (int f = 0; f < m->face_count; f++) {
		Face *face = &m->faces[f];
		const Material *material = face->material >= 0 ? &m->materials[face->material] : NULL;
		if (material && material->picture >= 0) {
			continue;
		}
		for (int k = 0; k < MESH_CORNERS; k++) {
			double rgb[3];
			for (int c = 0; c < 3; c++) {
				rgb[c] = (material ? material->rgb : white)[c] * light_channel(face->shade[k], c);
			}
			face->shade[k] = color_word(rgb);
		}
	}
}

// The mean of the dots drawn of a character, a channel, 0 to 31.
static void
character_mean(const Model *m, const Character *c, double *mean)
{
	const uint16_t *words = m->pictures[c->picture].words;
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	long sum[3] = { 0, 0, 0 };
	long drawn = 0;
	for (int y = 0; y < c->h; y++) {
		for (int x = 0; x < c->w; x++) {
			uint16_t word = words[(size_t)(c->y + y) * (size_t)m->pictures[c->picture].w + (size_t)(c->x + x)];
			if ((word & RGB1555_ALPHA) == 0) {
				continue;
			}
			drawn++;
			for (int k = 0; k < 3; k++) {
				sum[k] += word >> shifts[k] & MESH_CHANNEL_MOST;
			}
		}
	}
	for (int k = 0; k < 3; k++) {
		mean[k] = drawn > 0 ? (double)sum[k] / (double)drawn : 0.0;
	}
}

// The number of a table of the model, an equal one's when there is one.
static int
gouraud_of(Model *m, const uint16_t *entries)
{
	for (int i = 0; i < m->gouraud_count; i++) {
		if (memcmp(m->gourauds[i], entries, sizeof(m->gourauds[i])) == 0) {
			return i;
		}
	}
	grow((void **)&m->gourauds, &m->gouraud_cap, m->gouraud_count, sizeof(m->gourauds[0]));
	memcpy(m->gourauds[m->gouraud_count], entries, sizeof(m->gourauds[0]));
	return m->gouraud_count++;
}

// The mean of the colours drawn of a character through a table, a channel, 0 to 31.
static void
table_mean(const Character *c, const uint16_t *table, double *mean)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	long sum[3] = { 0, 0, 0 };
	long drawn = 0;
	for (int i = 0; i < c->w * c->h; i++) {
		if (c->transparent && c->dots[i] == 0) {
			continue;
		}
		drawn++;
		for (int k = 0; k < 3; k++) {
			sum[k] += table[c->dots[i]] >> shifts[k] & MESH_CHANNEL_MOST;
		}
	}
	for (int k = 0; k < 3; k++) {
		mean[k] = drawn > 0 ? (double)sum[k] / (double)drawn : 0.0;
	}
}

// The mean of a face's four corners' light as a colour word.
static uint16_t
light_word(const Face *face)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	uint16_t word = MESH_RGB_MSB;
	for (int c = 0; c < 3; c++) {
		double mean = 0.0;
		for (int k = 0; k < MESH_CORNERS; k++) {
			mean += light_channel(face->shade[k], c) / MESH_CORNERS;
		}
		word |= (uint16_t)((int)floor(mean * MESH_CHANNEL_MOST + 0.5) << shifts[c]);
	}
	return word;
}

// The light of each face's lit table (--light-tables): its own, or the nearest of as many as make limit tables at most,
// 31 among them. words[n] are the faces' own, tables[n] their picture's table; chosen[n] gets the lights. Returns the
// tables they make.
static int
lights_chosen(const uint16_t *words, const int *tables, int n, int limit, uint16_t *chosen)
{
	uint16_t *distinct = (uint16_t *)malloc(((size_t)n + 1) * sizeof(uint16_t));
	uint16_t *lights = (uint16_t *)malloc(((size_t)n + 2) * sizeof(uint16_t));
	int *first = (int *)malloc(((size_t)n + 1) * sizeof(int));
	if (!distinct || !lights || !first) {
		die_memory();
	}
	int many = colors_distinct(words, (size_t)n, distinct, n);
	int pairs = 0;
	for (int k = many; k >= 0; k--) {
		int count = k;
		if (k == many) {
			memcpy(lights, distinct, (size_t)k * sizeof(uint16_t));
		} else if (k > 0) {
			count = colors_reduce(words, (size_t)n, lights, k);
			if (count < 0) {
				die_memory();
			}
		}
		lights[count] = MESH_RGB_WHITE;
		pairs = 0;
		for (int f = 0; f < n && pairs <= limit; f++) {
			chosen[f] = lights[colors_nearest(lights, count + 1, words[f])];
			int same = chosen[f] == MESH_RGB_WHITE;
			for (int p = 0; !same && p < pairs; p++) {
				same = tables[first[p]] == tables[f] && chosen[first[p]] == chosen[f];
			}
			if (!same) {
				first[pairs++] = f;
			}
		}
		if (pairs <= limit) {
			break;
		}
	}
	free(distinct);
	free(lights);
	free(first);
	return pairs;
}

// --light-tables (#1245): once the pictures' tables are made, the lit ones of the faces that carry light, and their
// CMDCOLR. limit 0 without the option: no face has one.
static void
faces_lit_tables(Model *m, const char *path, int limit)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	uint16_t *words = (uint16_t *)malloc(((size_t)m->face_count + 1) * sizeof(uint16_t));
	uint16_t *chosen = (uint16_t *)malloc(((size_t)m->face_count + 1) * sizeof(uint16_t));
	int *tables = (int *)malloc(((size_t)m->face_count + 1) * sizeof(int));
	int *faces = (int *)malloc(((size_t)m->face_count + 1) * sizeof(int));
	if (!words || !chosen || !tables || !faces) {
		die_memory();
	}
	int n = 0;
	for (int f = 0; f < m->face_count; f++) {
		Face *face = &m->faces[f];
		face->lit = 0;
		if (limit == 0 || !face->textured || m->chars[face->slot].colors != MESH_COLORS_LOOKUP) {
			continue;
		}
		uint16_t word = light_word(face);
		if (word != MESH_RGB_WHITE) {
			faces[n] = f;
			words[n] = word;
			tables[n++] = m->chars[face->slot].table;
		}
	}
	int made = 0;
	int lit = 0;
	if (n > 0) {
		lights_chosen(words, tables, n, limit, chosen);
		int from = m->table_count;
		for (int i = 0; i < n; i++) {
			if (chosen[i] == MESH_RGB_WHITE) {
				continue;
			}
			int t = from;
			while (t < m->table_count && !(m->tables[t].of == tables[i] && m->tables[t].light == chosen[i])) {
				t++;
			}
			if (t == m->table_count) {
				grow((void **)&m->tables, &m->table_cap, m->table_count, sizeof(LookupTable));
				LookupTable *table = &m->tables[m->table_count++];
				*table = m->tables[tables[i]];
				table->of = tables[i];
				table->light = chosen[i];
				table->exact = 0;
				for (int e = table->transparent; e < table->count; e++) {
					uint16_t word = MESH_RGB_MSB;
					for (int c = 0; c < 3; c++) {
						int colour = table->words[e] >> shifts[c] & MESH_CHANNEL_MOST;
						int given = chosen[i] >> shifts[c] & MESH_CHANNEL_MOST;
						word |= (uint16_t)((2 * colour * given + MESH_CHANNEL_MOST) / (2 * MESH_CHANNEL_MOST) << shifts[c]);
					}
					table->words[e] = word;
				}
				made++;
			}
			Face *face = &m->faces[faces[i]];
			face->lit = chosen[i];
			face->lit_table = t;
			face->colr = (uint16_t)((m->char_words + t * MESH_LOOKUP_COLORS) * MESH_CHAR_WORD / MESH_SRCA_UNIT);
			lit++;
		}
	}
	if (limit > 0) {
		printf("satasset: %s: %d lookup tables with their faces' light, for %d of %d faces of 16 colours that carry it: %d bytes of VDP1 VRAM (%d tables at most)\n",
			path, made, lit, n, made * MESH_LOOKUP_COLORS * MESH_CHAR_WORD, limit);
	}
	free(words);
	free(chosen);
	free(tables);
	free(faces);
}

// The light into what the VDP1 draws: a polygon's colour, or its base and its table; a character's table. Says what it
// made, when it made some.
static int
faces_shade(Model *m, const char *path)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	int shaded = 0;
	int dark = 0;
	double *means = (double *)malloc(((size_t)m->char_count * 3 + 1) * sizeof(double));
	if (!means) {
		die_memory();
	}
	for (int i = 0; i < m->char_count; i++) {
		character_mean(m, &m->chars[i], &means[i * 3]);
	}
	int failed = 0;
	for (int f = 0; !failed && f < m->face_count; f++) {
		Face *face = &m->faces[f];
		uint16_t entries[MESH_CORNERS] = { MESH_RGB_MSB, MESH_RGB_MSB, MESH_RGB_MSB, MESH_RGB_MSB };
		uint16_t base = MESH_RGB_MSB;
		int none = 1;
		int short_of[MESH_CORNERS] = { 0, 0, 0, 0 };
		// A lit table's face: the means of its picture's table and of the lit one.
		double unlit[3], lit[3];
		if (face->lit) {
			const Character *c = &m->chars[face->slot];
			table_mean(c, m->tables[c->table].words, unlit);
			table_mean(c, m->tables[face->lit_table].words, lit);
		}
		for (int c = 0; c < 3; c++) {
			double want[MESH_CORNERS];
			if (face->textured) {
				for (int k = 0; k < MESH_CORNERS; k++) {
					want[k] = face->lit ? unlit[c] * light_channel(face->shade[k], c) - lit[c]
						: means[face->slot * 3 + c] * (light_channel(face->shade[k], c) - 1.0);
				}
			} else {
				int most = 0;
				for (int k = 0; k < MESH_CORNERS; k++) {
					int channel = (int)(face->shade[k] >> shifts[c]) & MESH_CHANNEL_MOST;
					most = channel > most ? channel : most;
				}
				int from = most - (MESH_CHANNEL_MOST - MESH_GOURAUD_NONE);
				from = from > 0 ? from : 0;
				base |= (uint16_t)(from << shifts[c]);
				for (int k = 0; k < MESH_CORNERS; k++) {
					want[k] = (double)((int)(face->shade[k] >> shifts[c]) & MESH_CHANNEL_MOST) - from;
				}
			}
			for (int k = 0; k < MESH_CORNERS; k++) {
				int entry = MESH_GOURAUD_NONE + (int)floor(want[k] + 0.5);
				if (entry < 0) {
					short_of[k] = 1;
					entry = 0;
				}
				none = none && entry == MESH_GOURAUD_NONE;
				entries[k] |= (uint16_t)(entry << shifts[c]);
			}
		}
		int same = face->shade[0] == face->shade[1] && face->shade[0] == face->shade[2] && face->shade[0] == face->shade[3];
		if (!face->textured && same) {
			face->colr = (uint16_t)face->shade[0];
			continue;
		}
		if (face->textured && none) {
			continue;
		}
		if (face->textured && m->chars[face->slot].colors == MESH_COLORS_BANK) {
			fprintf(stderr, "satasset: %s: the material '%s' of 256 colours carries light: the VDP1 shades RGB words alone (--colors-material %s rgb or 16)\n",
				path, m->materials[face->material].name, m->materials[face->material].name);
			failed = 1;
			continue;
		}
		if (!face->textured) {
			face->colr = base;
		}
		dark += short_of[0] + short_of[1] + short_of[2] + short_of[3];
		face->pmod |= MESH_PMOD_GOURAUD;
		face->gouraud = gouraud_of(m, entries);
		shaded++;
	}
	free(means);
	if (!failed && shaded > 0) {
		printf("satasset: %s: %d Gouraud tables for %d faces that carry light", path, m->gouraud_count, shaded);
		if (dark > 0) {
			printf("; %d corners would be darker than a table can make a picture", dark);
		}
		printf("\n");
	}
	return failed;
}

// A face's part of the light of a group: a corner's, a channel, 0 to 1, times what the corner has.
typedef struct {
	int group;            // the one the face follows, LAMP_NO_GROUP none
	double gives[MESH_CORNERS][3];
} FaceGroup;

// The group that lights face f the most, of the ones whose light on it is a step of 31 or more; the others' is kept.
static void
face_group(Model *m, const Lamps *lamps, const LampWall *walls, int wall_count, int f, FaceGroup *out)
{
	const Face *face = &m->faces[f];
	int follows = face->textured && m->chars[face->slot].colors == MESH_COLORS_LOOKUP;
	double all[MESH_CORNERS][3];
	double most = 0.0;
	out->group = LAMP_NO_GROUP;
	face_lamps(m, lamps, walls, wall_count, f, LAMP_NO_GROUP, all);
	for (int g = 0; g < m->group_count; g++) {
		FaceGroup part;
		double sum = 0.0;
		int seen = 0;
		face_lamps(m, lamps, walls, wall_count, f, g, part.gives);
		for (int c = 0; c < 3; c++) {
			double mean = 0.0;
			for (int k = 0; k < MESH_CORNERS; k++) {
				// A polygon's shade is its colour word by now, and it follows no group: its light is counted whole.
				double light = face->textured ? light_channel(face->shade[k], c) : 1.0;
				part.gives[k][c] = all[k][c] > 0.0 ? light * (1.0 - part.gives[k][c] / all[k][c]) : 0.0;
				mean += part.gives[k][c] / MESH_CORNERS;
			}
			seen = seen || floor(mean * MESH_CHANNEL_MOST + 0.5) >= 1.0;
			sum += mean;
		}
		if (!seen) {
			continue;
		}
		if (follows && sum > most) {
			if (out->group != LAMP_NO_GROUP) {
				m->groups[out->group].kept++;
			}
			most = sum;
			part.group = g;
			*out = part;
		} else {
			m->groups[g].kept++;
		}
	}
}

// What of the light of a face's table, 0 to 1 a channel, its group's light is taken from: all of it unless the table is lit.
static double
table_light(const Face *face, int c)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	return face->lit ? (double)(face->lit >> shifts[c] & MESH_CHANNEL_MOST) / MESH_CHANNEL_MOST : 1.0;
}

// The mean of what a face's group gives its corners, as a colour word: a part of the light its table has.
static uint16_t
group_word(const FaceGroup *part, const Face *face)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	uint16_t word = MESH_RGB_MSB;
	for (int c = 0; c < 3; c++) {
		double mean = 0.0;
		for (int k = 0; k < MESH_CORNERS; k++) {
			mean += part->gives[k][c] / MESH_CORNERS;
		}
		if (face->lit) {
			double has = table_light(face, c);
			mean = has > 0.0 && mean < has ? mean / has : has > 0.0 ? 1.0 : 0.0;
		}
		word |= (uint16_t)((int)floor(mean * MESH_CHANNEL_MOST + 0.5) << shifts[c]);
	}
	return word;
}

// The table of group g that darkens the picture's table of by light, a new one when it has none.
static int
group_table_of(Model *m, Group *group, int of, uint16_t light)
{
	for (int t = group->first; t < group->first + group->count; t++) {
		if (m->tables[t].of == of && m->tables[t].light == light) {
			return t;
		}
	}
	grow((void **)&m->tables, &m->table_cap, m->table_count, sizeof(LookupTable));
	LookupTable *table = &m->tables[m->table_count];
	*table = m->tables[of];
	table->of = of;
	table->light = light;
	group->count++;
	return m->table_count++;
}

// The lookup tables of the groups' faces, once the pictures' are made (characters_colors): the lights each group's
// share, and a table a light and a picture's table. Says what each group has.
static int
faces_groups(Model *m, const Lamps *lamps, const char *path)
{
	static const int shifts[3] = { MESH_RED_SHIFT, MESH_GREEN_SHIFT, MESH_BLUE_SHIFT };
	int wall_count;
	LampWall *walls = model_walls(m, &wall_count);
	FaceGroup *parts = (FaceGroup *)malloc((size_t)m->face_count * sizeof(FaceGroup));
	uint16_t *words = (uint16_t *)malloc((size_t)m->face_count * sizeof(uint16_t));
	if (!parts || !words) {
		die_memory();
	}
	// The levels' faces follow the group the model's own do, by the same light.
	int finest = finest_count(m);
	for (int f = 0; f < finest; f++) {
		face_group(m, lamps, walls, wall_count, f, &parts[f]);
	}
	for (int f = finest; f < m->face_count; f++) {
		parts[f] = parts[m->faces[f].finest];
	}
	int failed = 0;
	for (int g = 0; !failed && g < m->group_count; g++) {
		Group *group = &m->groups[g];
		int count = 0;
		for (int f = 0; f < finest; f++) {
			if (parts[f].group == g) {
				words[count++] = group_word(&parts[f], &m->faces[f]);
			}
		}
		if (count == 0) {
			fprintf(stderr, "satasset: %s: no face follows the lamps of the group '%s': none of 16 colours has more of its light than of another group's (--colors 16)\n",
				path, group->name);
			failed = 1;
			continue;
		}
		uint16_t lights[MESH_GROUP_LIGHTS];
		int light_count = colors_distinct(words, (size_t)count, lights, MESH_GROUP_LIGHTS);
		if (light_count < 0) {
			light_count = colors_reduce(words, (size_t)count, lights, MESH_GROUP_LIGHTS);
		}
		if (light_count < 0) {
			die_memory();
		}
		group->first = m->table_count;
		for (int f = 0; f < m->face_count; f++) {
			if (parts[f].group != g) {
				continue;
			}
			Face *face = &m->faces[f];
			const Character *character = &m->chars[face->slot];
			uint16_t light = lights[colors_nearest(lights, light_count, group_word(&parts[f], face))];
			double mean[3];
			character_mean(m, character, mean);
			for (int c = 0; c < 3; c++) {
				double given = (double)(light >> shifts[c] & MESH_CHANNEL_MOST) / MESH_CHANNEL_MOST;
				for (int k = 0; k < MESH_CORNERS; k++) {
					double off = fabs(parts[f].gives[k][c] - given * table_light(face, c)) * mean[c];
					group->off = off > group->off ? off : group->off;
				}
			}
			int table = group_table_of(m, group, face->lit ? face->lit_table : character->table, light);
			face->colr = (uint16_t)((m->char_words + table * MESH_LOOKUP_COLORS) * MESH_CHAR_WORD / MESH_SRCA_UNIT);
			group->faces += f < finest;
		}
		printf("satasset: %s: lamps '%s': %d words a change, %d lookup tables for %d faces; at level 0 a corner is %.1f of 31 from its light at worst",
			path, group->name, group->count * MESH_LOOKUP_COLORS, group->count, group->faces, group->off);
		if (group->kept > 0) {
			printf("; %d faces keep its light on: not of 16 colours, or another group lights them more", group->kept);
		}
		printf("\n");
	}
	free(words);
	free(parts);
	free(walls);
	return failed;
}

// The points the faces use, numbered in the order they first use them, as the readers number them; with levels of detail,
// in the order the coarsest uses them and then the next, so each has its own first.
static void
points_renumber(Model *m)
{
	int *number = (int *)malloc(((size_t)m->point_count + 1) * sizeof(int));
	Point *points = (Point *)malloc(((size_t)m->point_count + 1) * sizeof(Point));
	if (!number || !points) {
		die_memory();
	}
	for (int i = 0; i < m->point_count; i++) {
		number[i] = -1;
	}
	int count = 0;
	Level whole = { 0, m->face_count, 0, 0.0, 0, { 0, 0, 0, 0 } };
	int levels = m->level_count > 0 ? m->level_count : 1;
	for (int l = levels - 1; l >= 0; l--) {
		Level *level = m->level_count > 0 ? &m->levels[l] : &whole;
		for (int f = level->first; f < level->first + level->count; f++) {
			for (int k = 0; k < MESH_CORNERS; k++) {
				int p = m->faces[f].corners[k];
				if (number[p] < 0) {
					number[p] = count;
					points[count++] = m->points[p];
				}
				m->faces[f].corners[k] = (uint16_t)number[p];
			}
		}
		level->points = count;
	}
	free(number);
	free(m->points);
	m->points = points;
	m->point_cap = m->point_count + 1;
	m->point_count = count;
}

// The points as mesh_opt.c and mesh_levels.c take them, in memory the caller frees; normals NULL when the model has none.
static MeshOptPoints
points_doubles(const Model *m, double **positions, double **normals)
{
	int frames = m->frame_count > 0 ? m->frame_count : 1;
	*positions = (double *)malloc((size_t)m->point_count * 3 * (size_t)frames * sizeof(double));
	*normals = m->normals == 1 ? (double *)malloc((size_t)m->point_count * 3 * sizeof(double)) : NULL;
	if (!*positions || (m->normals == 1 && !*normals)) {
		die_memory();
	}
	for (int f = 0; f < frames; f++) {
		const Vec3 *all = f > 0 ? m->frame_v + (size_t)f * (size_t)m->v_count : m->v;
		double *to = *positions + (size_t)f * (size_t)m->point_count * 3;
		for (int i = 0; i < m->point_count; i++) {
			const Vec3 *v = &all[m->points[i].v];
			to[i * 3] = v->x;
			to[i * 3 + 1] = v->y;
			to[i * 3 + 2] = v->z;
		}
	}
	for (int i = 0; *normals && i < m->point_count; i++) {
		const Vec3 *n = &m->vn[m->points[i].vn];
		(*normals)[i * 3] = n->x;
		(*normals)[i * 3 + 1] = n->y;
		(*normals)[i * 3 + 2] = n->z;
	}
	MeshOptPoints points = { *positions, *normals, m->point_count, m->vt_count > 0 ? &m->vt[0].u : NULL,
		*positions + (size_t)m->point_count * 3, frames - 1 };
	return points;
}

// The place of a character drawn for a face of a picture: another's that has the same dots, or a new one under the last. The
// characters are in one picture, as the ones cut from it are, so they share its lookup tables.
static Rectangle
bake_place(Model *m, int picture, const uint16_t *dots, int w, int h)
{
	int baked = m->pictures[picture].baked;
	if (baked < 0) {
		char name[32];
		grow((void **)&m->pictures, &m->picture_cap, m->picture_count, sizeof(Picture));
		baked = m->picture_count++;
		snprintf(name, sizeof(name), "picture %d, baked", picture);
		m->pictures[baked] = (Picture){ copy_string(name), MESH_CHAR_WIDTH_MAX, 0, NULL, NULL, -1 };
		m->pictures[picture].baked = baked;
	}
	Picture *to = &m->pictures[baked];
	size_t row = (size_t)w * sizeof(uint16_t);
	for (int i = 0; i < m->bake_count; i++) {
		const Bake *other = &m->bakes[i];
		int same = other->picture == baked && other->at.w == w && other->at.h == h;
		for (int y = 0; same && y < h; y++) {
			same = memcmp(&to->words[(size_t)(other->at.y + y) * (size_t)to->w], &dots[(size_t)y * (size_t)w], row) == 0;
		}
		if (same) {
			return other->at;
		}
	}
	uint16_t *words = (uint16_t *)realloc(to->words, (size_t)(to->h + h) * (size_t)to->w * sizeof(uint16_t));
	if (!words) {
		die_memory();
	}
	to->words = words;
	memset(&words[(size_t)to->h * (size_t)to->w], 0, (size_t)h * (size_t)to->w * sizeof(uint16_t));
	for (int y = 0; y < h; y++) {
		memcpy(&words[(size_t)(to->h + y) * (size_t)to->w], &dots[(size_t)y * (size_t)w], row);
	}
	Rectangle at = { 0, to->h, w, h, 0, 0 };
	to->h += h;
	return at;
}

// Draws a textured face its character (mesh_bake.c), and turns its corners to go round it. 1 when its texture coordinates
// are outside the picture.
static int
face_bake(Model *m, const char *path, const MeshOptPoints *points, MeshOptFace *face)
{
	int picture = m->materials[face->material].picture;
	int corners = face->count;
	if (!face->baked) {
		// A triangle, or a quad of the file: the two triangles the diagonal A C makes.
		static const int halves[2][MESH_BAKE_HALF] = { { 0, 1, 2 }, { 0, 2, 3 } };
		for (int h = 0; h < corners - 2; h++) {
			for (int i = 0; i < MESH_BAKE_HALF; i++) {
				face->halves[h][i] = halves[h][i];
				face->half_coords[h][i] = face->coords[halves[h][i]];
			}
		}
	}
	MeshBakeFace bake;
	memset(&bake, 0, sizeof(bake));
	bake.half_count = corners - 2;
	for (int h = 0; h < bake.half_count; h++) {
		for (int i = 0; i < MESH_BAKE_HALF; i++) {
			const Vec2 *t = &m->vt[face->half_coords[h][i]];
			if (!(t->u >= 0.0 && t->u <= 1.0 && t->v >= 0.0 && t->v <= 1.0)) {
				Where at = { path, face->source };
				return fail(&at, "a texture coordinate is outside its picture (0 to 1): --bake doesn't repeat a picture");
			}
			bake.halves[h][i] = face->halves[h][i];
			bake.dots[h][i][0] = t->u * m->pictures[picture].w;
			bake.dots[h][i][1] = (1.0 - t->v) * m->pictures[picture].h;
		}
	}
	for (int k = 0; k < MESH_CORNERS; k++) {
		int at = face->corners[k < corners ? k : corners - 1];
		int next = face->corners[k + 1 < corners ? k + 1 : k + 1 == MESH_CORNERS ? 0 : corners - 1];
		memcpy(bake.corners[k], points->positions + at * 3, sizeof(bake.corners[k]));
		for (int f = 0; f <= points->frame_count; f++) {
			const double *p = f > 0 ? points->frames + (size_t)(f - 1) * (size_t)points->count * 3 : points->positions;
			double x = p[next * 3] - p[at * 3], y = p[next * 3 + 1] - p[at * 3 + 1], z = p[next * 3 + 2] - p[at * 3 + 2];
			double length = sqrt(x * x + y * y + z * z);
			bake.lengths[k] = length > bake.lengths[k] ? length : bake.lengths[k];
		}
	}
	int turn, w, h;
	mesh_bake_size(&bake, m->bake_density, &turn, &w, &h);
	mesh_bake_turn(&bake, turn);
	MeshOptFace old = *face;
	for (int k = 0; k < corners; k++) {
		face->corners[k] = old.corners[(k + turn) % corners];
		face->coords[k] = old.coords[(k + turn) % corners];
		face->colors[k] = old.colors[(k + turn) % corners];
	}
	for (int k = corners; k < MESH_CORNERS; k++) {
		face->colors[k] = face->colors[corners - 1];
	}
	uint16_t *dots = (uint16_t *)malloc((size_t)w * (size_t)h * sizeof(uint16_t));
	if (!dots) {
		die_memory();
	}
	mesh_bake_dots(&bake, m->pictures[picture].words, m->pictures[picture].w, m->pictures[picture].h, w, h, dots);
	Rectangle at = bake_place(m, picture, dots, w, h);
	free(dots);
	grow((void **)&m->bakes, &m->bake_cap, m->bake_count, sizeof(Bake));
	m->bakes[m->bake_count++] = (Bake){ m->pictures[picture].baked, at };
	face->bake = m->bake_count;
	return 0;
}

// What --bake drew: how many characters, in how much memory, and how many dots the model's unit has in them.
static void
bakes_report(const Model *m, const char *path, const MeshOptPoints *points, const MeshOptFace *faces, int count)
{
	long bytes = 0;
	int drawn = 0, alone = 0;
	double dots = 0.0, area = 0.0;
	for (int i = 0; i < m->char_count; i++) {
		int own = 0;
		for (int b = 0; !own && b < m->bake_count; b++) {
			own = m->bakes[b].picture == m->chars[i].picture;
		}
		drawn += own;
		bytes += own ? (long)(character_end(m, i) - m->chars[i].offset) * MESH_CHAR_WORD : 0;
	}
	for (int f = 0; f < count; f++) {
		if (faces[f].bake == 0) {
			continue;
		}
		const Rectangle *at = &m->bakes[faces[f].bake - 1].at;
		alone += faces[f].count == MESH_TRIANGLE;
		// The two halves of a triangle's character are as many dots, and one of them is of the model.
		dots += (double)at->w * at->h / (faces[f].count == MESH_TRIANGLE ? 2.0 : 1.0);
		for (int t = 1; t + 1 < faces[f].count; t++) {
			double e[2][3], n[3];
			for (int k = 0; k < 2; k++) {
				for (int c = 0; c < 3; c++) {
					e[k][c] = points->positions[faces[f].corners[t + k] * 3 + c] - points->positions[faces[f].corners[0] * 3 + c];
				}
			}
			for (int c = 0; c < 3; c++) {
				n[c] = e[0][(c + 1) % 3] * e[1][(c + 2) % 3] - e[0][(c + 2) % 3] * e[1][(c + 1) % 3];
			}
			area += sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2.0;
		}
	}
	printf("satasset: %s: %d characters drawn for %d faces, %d of them triangles: %ld bytes, %.3g dots a unit\n", path, drawn,
		m->bake_count, alone, bytes, area > 0.0 ? sqrt(dots / area) : 0.0);
}

// Whether a textured face can't be drawn, once the triangles are paired: one of them left alone, or a quad whose texture
// coordinates are no character's. Says so, and 1; a preview marks the face instead, and --bake draws it a character.
static int
texture_problem(Model *m, const char *path, const MeshOptPoints *points, MeshOptFace *face)
{
	int alone = face->count == MESH_TRIANGLE;
	int picture = m->materials[face->material].picture;
	Rectangle r;
	if (!alone && !face->baked && texture_rectangle(m, NULL, face->coords, picture, &r) == 0) {
		return 0;
	}
	if (m->bake >= 0.0) {
		int failed = face_bake(m, path, points, face);
		face->problem = failed && m->preview;
		return failed && !m->preview;
	}
	if (m->preview) {
		face->problem = 1;
		return 0;
	}
	Where at = { path, face->source };
	return alone ? unpaired(m, path, kind_of(path) != KIND_OBJ, face, m->warp)
		: texture_rectangle(m, &at, face->coords, picture, &r);
}

// The model's faces in fewer commands (#699): mesh_opt.c's pairs, merges and order, and then the points and characters as
// those faces use them. What it saved goes to stdout.
static int
mesh_optimize(Model *m, const char *path)
{
	double *positions, *normals;
	MeshOptPoints points = points_doubles(m, &positions, &normals);
	MeshOptFace *faces = (MeshOptFace *)calloc((size_t)m->face_count, sizeof(MeshOptFace));
	if (!faces) {
		die_memory();
	}
	for (int f = 0; f < m->face_count; f++) {
		const Face *face = &m->faces[f];
		int picture = face->material >= 0 ? m->materials[face->material].picture : -1;
		faces[f].count = face->count;
		faces[f].material = face->material;
		faces[f].level = optimize_level(m, face->material);
		// A merge drops points that are on a line in the first frame, and may not be in the next.
		if (m->frame_count > 0 && faces[f].level > MESH_OPT_PAIR) {
			faces[f].level = MESH_OPT_PAIR;
		}
		faces[f].source = face->source;
		faces[f].fixed = face->fixed;
		faces[f].limit = m->decided ? face->limit : -1.0;
		for (int k = 0; k < face->count; k++) {
			faces[f].corners[k] = face->corners[k];
			faces[f].coords[k] = face->vts[k];
		}
		memcpy(faces[f].colors, face->shade, sizeof(faces[f].colors));
		if (picture >= 0) {
			faces[f].textured = 1;
			faces[f].size[0] = m->pictures[picture].w;
			faces[f].size[1] = m->pictures[picture].h;
		}
	}
	int count = m->face_count;
	for (int f = 0; m->ring && f < count; f++) {
		m->ring[f] = f;
		faces[f].part = f;
		faces[f].ring = m->ring;
	}
	int pairs = mesh_opt_pair(&points, faces, &count, m->warp, m->bake, rectangle_fits, m);
	if (pairs < 0) {
		die_memory();
	}
	int failed = 0;
	for (int f = 0; !failed && f < count; f++) {
		failed = faces[f].textured && texture_problem(m, path, &points, &faces[f]);
	}
	int merged = failed ? 0 : mesh_opt_merge(&points, faces, &count);
	if (merged < 0) {
		die_memory();
	}
	// Twice: the order needs each face's character, and the characters go in the order the faces first use them.
	for (int pass = 0; !failed && pass < 2; pass++) {
		m->char_count = 0;
		m->char_words = 0;
		for (int f = 0; f < count; f++) {
			Face *face = &m->faces[f];
			memset(face, 0, sizeof(*face));
			face->count = faces[f].count;
			face->material = faces[f].material;
			for (int k = 0; k < face->count; k++) {
				face->corners[k] = (uint16_t)faces[f].corners[k];
				face->vts[k] = faces[f].coords[k];
			}
			memcpy(face->shade, faces[f].colors, sizeof(face->shade));
			face->gouraud = -1;
			face->part = faces[f].part;
			face->problem = faces[f].problem;
			face->why = faces[f].count == MESH_TRIANGLE ? (int)faces[f].reason : MODEL_RUN_NO_RECTANGLE;
			(void)face_fields(m, NULL, face);
			// A preview's face with a problem is a polygon of its material's colour: there is no character for it.
			if (!faces[f].textured || faces[f].problem) {
				continue;
			}
			const Material *material = &m->materials[face->material];
			const Bake *bake = faces[f].bake > 0 ? &m->bakes[faces[f].bake - 1] : NULL;
			Rectangle r;
			if (bake) {
				r = bake->at;
			} else {
				(void)texture_rectangle(m, NULL, face->vts, material->picture, &r);
			}
			texture_face(m, face, bake ? bake->picture : material->picture, material_option(&m->colors_materials, material->name, m->colors), &r);
			for (int k = 0; k < MESH_CORNERS; k++) {
				faces[f].corners[k] = face->corners[k];
				faces[f].coords[k] = face->vts[(k + r.turn) % MESH_CORNERS];
				faces[f].colors[k] = face->shade[k];
			}
			faces[f].slot = face->slot;
		}
		if (pass == 0 && mesh_opt_order(&points, faces, count)) {
			die_memory();
		}
	}
	if (!failed) {
		printf("satasset: %s: %d VDP1 commands from %d faces: %d pairs of triangles, %d faces merged into others\n",
			path, count, m->face_count, pairs, merged);
		if (m->bake_count > 0) {
			bakes_report(m, path, &points, faces, count);
		}
		m->face_count = count;
		if (changes_asked(m)) {
			points_renumber(m);
		}
	}
	free(positions);
	free(normals);
	free(faces);
	return failed;
}

// A coordinate into fix16, rounded to the nearest step, halves away from zero; 1 when fix16 cannot hold it.
static int
to_fix16(double v, int32_t *out)
{
	if (!(v >= FIX16_LOWEST && v < FIX16_LIMIT)) {
		return 1;
	}
	double s = v * FIX16_ONE;
	double r = s < 0.0 ? -floor(-s + 0.5) : floor(s + 0.5);
	// Just under 32768.0 can round up to it, one past what fix16 holds.
	if (r >= FIX16_LIMIT * FIX16_ONE) {
		return 1;
	}
	*out = (int32_t)r;
	return 0;
}

// Whether every point is where fix16 can have it: points_fix16 says which isn't.
static int
points_held(const Model *m)
{
	int32_t fix;
	int held = 1;
	for (int i = 0; held && i < m->point_count; i++) {
		const Vec3 *v = &m->v[m->points[i].v];
		held = !to_fix16(v->x, &fix) && !to_fix16(v->y, &fix) && !to_fix16(v->z, &fix);
	}
	return held;
}

// The levels of detail (#1015), counts' faces at most each: their faces after the model's, as mesh_levels.c leaves them,
// each with what the face of the model it is has but its corners and their light.
static int
levels_make(Model *m, const char *path, const int *counts, int count)
{
	int finest = m->face_count;
	if (count == 0 || !points_held(m)) {
		return 0;
	}
	if (finest > MESH_LEVELS_FACES) {
		fprintf(stderr, "satasset: %s: --level-faces: the model has %d faces, and levels are made of %d at most\n", path, finest,
			MESH_LEVELS_FACES);
		return 1;
	}
	double *positions, *normals;
	MeshOptPoints points = points_doubles(m, &positions, &normals);
	MeshOptFace *faces = (MeshOptFace *)calloc((size_t)finest + 1, sizeof(MeshOptFace));
	if (!faces) {
		die_memory();
	}
	for (int f = 0; f < finest; f++) {
		const Face *face = &m->faces[f];
		faces[f].count = face->count;
		faces[f].material = face->material;
		faces[f].textured = face->textured;
		faces[f].slot = face->slot;
		for (int k = 0; k < MESH_CORNERS; k++) {
			faces[f].corners[k] = face->corners[k];
			faces[f].colors[k] = face->shade[k];
		}
	}
	MeshLevels *run = mesh_levels_new(&points, faces, finest);
	if (!run) {
		die_memory();
	}
	m->levels[0].count = finest;
	int failed = 0;
	int before = finest;
	for (int l = 0; !failed && l < count; l++) {
		if (counts[l] >= before) {
			fprintf(stderr, l == 0 ? "satasset: %s: --level-faces: a level of %d faces of a model that has %d\n"
				: "satasset: %s: --level-faces: a level of %d faces, and the one before it came out with %d: the faces of a row go together\n",
				path, counts[l], before);
			failed = 1;
			continue;
		}
		int left = mesh_levels_reduce(run, counts[l]);
		if (left < 0) {
			die_memory();
		}
		if (left > counts[l] || left == 0) {
			fprintf(stderr, "satasset: %s: --level-faces: a level of %d faces can't be reached: %d is the fewest the model can be left with, its pictures whole and its faces the way they look\n",
				path, counts[l], left);
			failed = 1;
			continue;
		}
		mesh_levels_faces(run, faces);
		Level *level = &m->levels[l + 1];
		level->first = m->face_count;
		level->count = left;
		double off = mesh_levels_error(run);
		level->off = off > m->levels[l].off ? off : m->levels[l].off;
		for (int i = 0; i < left; i++) {
			grow((void **)&m->faces, &m->face_cap, m->face_count, sizeof(Face));
			Face *face = &m->faces[m->face_count++];
			*face = m->faces[faces[i].source];
			face->finest = faces[i].source;
			face->count = faces[i].count;
			for (int k = 0; k < MESH_CORNERS; k++) {
				face->corners[k] = (uint16_t)faces[i].corners[k];
				face->shade[k] = faces[i].colors[k];
			}
		}
		before = left;
	}
	if (!failed) {
		m->level_count = count + 1;
		points_renumber(m);
	}
	mesh_levels_free(run);
	free(positions);
	free(normals);
	free(faces);
	return failed;
}

// The size each level is drawn down to: where the next one's distance from the model is error dots. Says what each is.
static int
levels_sizes(Model *m, const char *path, double error)
{
	if (m->level_count == 0) {
		return 0;
	}
	double across = 2.0 * m->levels[0].bound[3] / FIX16_ONE;
	if (!(across > 0.0)) {
		fprintf(stderr, "satasset: %s: --level-faces: the model is too large for a sphere round it, by which a level is chosen\n", path);
		return 1;
	}
	for (int l = 0; l < m->level_count; l++) {
		Level *level = &m->levels[l];
		int after = m->level_count - 1 - l;
		if (after > 0) {
			double dots = level[1].off > 0.0 ? floor(across * error / level[1].off) : MESH_LEVEL_DOTS_MAX;
			// Each less than the one before, with room for the ones to come.
			int most = l > 0 ? level[-1].dots - 1 : MESH_LEVEL_DOTS_MAX;
			level->dots = dots < most ? (int)dots : most;
			level->dots = level->dots > after ? level->dots : after;
		}
		if (l > 0) {
			printf("satasset: %s: level %d: %d faces, %d points, %g off the model, under %d dots across\n", path, l, level->count,
				level->points, level->off, level[-1].dots);
		}
	}
	return 0;
}

// Every point's vertex, and normal, in fix16. The normals are normalized: libmic3d's light takes the dot
// product of a point's normal with each row of the light's intensity matrix as that channel's intensity
// (light.c), so a normal longer than one would light the point brighter than the light.
static int
points_fix16(const Model *m, const char *path, int32_t *points, int32_t *normals)
{
	for (int i = 0; i < m->point_count; i++) {
		const Vec3 *v = &m->v[m->points[i].v];
		int32_t *p = &points[i * 3];
		if (to_fix16(v->x, &p[0]) || to_fix16(v->y, &p[1]) || to_fix16(v->z, &p[2])) {
			fprintf(stderr, "satasset: %s: vertex %d is outside what fix16 holds (%g to under %g)\n", path,
				m->points[i].v + 1, FIX16_LOWEST, FIX16_LIMIT);
			return 1;
		}
		if (!normals) {
			continue;
		}
		const Vec3 *n = &m->vn[m->points[i].vn];
		double length = sqrt(n->x * n->x + n->y * n->y + n->z * n->z);
		int32_t *q = &normals[i * 3];
		if (!(length > 0.0) || to_fix16(n->x / length, &q[0]) || to_fix16(n->y / length, &q[1])
			|| to_fix16(n->z / length, &q[2])) {
			fprintf(stderr, "satasset: %s: normal %d has no direction\n", path, m->points[i].vn + 1);
			return 1;
		}
	}
	return 0;
}

// a * b - c * d, exact before its one rounding to a double. The four are differences of two fix16, up to 33 bits, so
// their products pass 64: a and c go in 16-bit halves, whose products with b and d stay under 50 bits.
static double
cross_component(int64_t a, int64_t b, int64_t c, int64_t d)
{
	int64_t a_low = a & 0xFFFF;
	int64_t c_low = c & 0xFFFF;
	int64_t high = (a - a_low) / 0x10000 * b - (c - c_low) / 0x10000 * d;
	int64_t low = a_low * b - c_low * d;
	int64_t rest = low & 0xFFFF;
	high += (low - rest) / 0x10000;
	return (double)high * 65536.0 + (double)rest;
}

// Every face's normal, (C - A) x (D - B) of its points in fix16, one long (the header says why these four corners).
static void
polygon_normals_fix16(const Model *m, const int32_t *points, int32_t *normals)
{
	for (int i = 0; i < m->face_count; i++) {
		const uint16_t *c = m->faces[i].corners;
		int64_t ac[3];
		int64_t bd[3];
		for (int k = 0; k < 3; k++) {
			ac[k] = (int64_t)points[c[2] * 3 + k] - points[c[0] * 3 + k];
			bd[k] = (int64_t)points[c[3] * 3 + k] - points[c[1] * 3 + k];
		}
		double x = cross_component(ac[1], bd[2], ac[2], bd[1]);
		double y = cross_component(ac[2], bd[0], ac[0], bd[2]);
		double z = cross_component(ac[0], bd[1], ac[1], bd[0]);
		double length = sqrt(x * x + y * y + z * z);
		int32_t *n = &normals[i * 3];
		n[0] = n[1] = n[2] = 0;
		if (length > 0.0) {
			// Each is within -1 to 1, which to_fix16 always holds.
			(void)to_fix16(x / length, &n[0]);
			(void)to_fix16(y / length, &n[1]);
			(void)to_fix16(z / length, &n[2]);
		}
	}
}

// The least whole number whose square is value or more.
static uint32_t
sqrt_ceil(uint64_t value)
{
	uint64_t root = 0;
	uint64_t rest = value;
	for (uint64_t bit = (uint64_t)1 << 62; bit != 0; bit >>= 2) {
		if (rest >= root + bit) {
			rest -= root + bit;
			root = (root >> 1) + bit;
		} else {
			root >>= 1;
		}
	}
	return rest != 0 && root != UINT32_MAX ? (uint32_t)root + 1 : (uint32_t)root;
}

// The sphere round the first count points, x, y, z and radius in fix16 (the header says which).
static void
bound_fix16(const int32_t *points, int count, int32_t *bound)
{
	bound[0] = bound[1] = bound[2] = bound[3] = 0;
	int32_t center[3];
	for (int k = 0; k < 3; k++) {
		int32_t least = points[k];
		int32_t most = points[k];
		for (int i = 1; i < count; i++) {
			int32_t v = points[i * 3 + k];
			least = v < least ? v : least;
			most = v > most ? v : most;
		}
		center[k] = (int32_t)(least + ((int64_t)most - least) / 2);
	}
	uint64_t farthest = 0;
	for (int i = 0; i < count; i++) {
		// At most 2^31 each way from the centre: the three squares' sum is under 2^64.
		uint64_t square = 0;
		for (int k = 0; k < 3; k++) {
			int64_t d = (int64_t)points[i * 3 + k] - center[k];
			square += (uint64_t)(d * d);
		}
		farthest = square > farthest ? square : farthest;
	}
	uint32_t radius = sqrt_ceil(farthest);
	if (radius < (uint32_t)INT32_MAX) {
		for (int k = 0; k < 3; k++) {
			bound[k] = center[k];
		}
		bound[3] = (int32_t)radius + 1;
	}
}

// Whether frame n, read from path, has the triangles of m, the first one, read from first: the same corners in the same
// order, of materials of the same names, with the same texture coordinates and the same light. Says of the first
// difference. A glTF's tool gives a vertex a number for each different position, normal and coordinate, so a frame where
// two come out equal has fewer and other numbers for the same triangles: with as many, other numbers are another mesh.
static int
frames_same(const Model *m, const char *first, const Model *n, const char *path)
{
	if (n->face_count != m->face_count) {
		fprintf(stderr, "satasset: %s: %d faces, and %s has %d: every frame of a model animated by its points has the same triangles\n",
			path, n->face_count, first, m->face_count);
		return 1;
	}
	if (n->normals != m->normals) {
		fprintf(stderr, "satasset: %s: it has %snormals, and %s has %s\n", path, n->normals == 1 ? "" : "no ", first,
			m->normals == 1 ? "them" : "none");
		return 1;
	}
	int numbered = kind_of(path) != KIND_GLTF || n->vertex_count == m->vertex_count;
	for (int f = 0; f < m->face_count; f++) {
		const Face *a = &m->faces[f];
		const Face *b = &n->faces[f];
		const char *name_a = a->material >= 0 ? m->materials[a->material].name : "";
		const char *name_b = b->material >= 0 ? n->materials[b->material].name : "";
		const char *what = a->count != b->count ? "number of corners" : strcmp(name_a, name_b) != 0 ? "material" : NULL;
		int textured = a->material >= 0 && m->materials[a->material].picture >= 0;
		// Two files can give one name to a material with a picture and to one without, whose faces' coordinates may be none.
		if (!what && textured != (b->material >= 0 && n->materials[b->material].picture >= 0)) {
			what = "picture or none";
		}
		for (int k = 0; !what && k < a->count; k++) {
			if (numbered && a->vertices[k] != b->vertices[k]) {
				what = "corners";
			} else if (a->shade[k] != b->shade[k]) {
				what = "light on its corners";
			} else if (textured && (a->vts[k] < 0 || b->vts[k] < 0)) {
				what = "set of texture coordinates";
			} else if (textured) {
				const Vec2 *s = &m->vt[a->vts[k]];
				const Vec2 *t = &n->vt[b->vts[k]];
				what = fabs(s->u - t->u) > MESH_FRAME_COORD || fabs(s->v - t->v) > MESH_FRAME_COORD ? "texture coordinates" : NULL;
			}
		}
		if (what) {
			fprintf(stderr, "satasset: %s: face %d has another %s than in %s: every frame of a model animated by its points has the same triangles\n",
				path, f + 1, what, first);
			return 1;
		}
	}
	return 0;
}

// What a frame gives a corner: its position, and its normal when the points' are written.
static void
corner_values(const Model *m, const Face *face, int k, int normals, double *out)
{
	const Point *p = &m->points[face->corners[k]];
	const Vec3 *v = &m->v[p->v];
	out[0] = v->x;
	out[1] = v->y;
	out[2] = v->z;
	if (normals) {
		const Vec3 *n = &m->vn[p->vn];
		out[3] = n->x;
		out[4] = n->y;
		out[5] = n->z;
	}
}

// The frames after the first, each a model of its own with m's options, and then m's points as those that are one in every
// frame. A hard edge's points have the same position and other normals: they stay apart when the points' normals are
// written, since each is lit by its own, and are one when they aren't. frames counts the first one too; pose is an
// animation's, or NULL and paths has each frame's file.
static int
frames_read(Model *m, const char *const *paths, int frames, GltfPose *pose)
{
	int normals = m->normals == 1 && (m->frame_normals & MESH_FRAME_NORMALS_POINTS);
	int each = normals ? 6 : 3;
	size_t width = (size_t)each * (size_t)frames;
	int corners = m->face_count * MESH_CORNERS;
	double *values = (double *)malloc((size_t)corners * width * sizeof(double));
	int *number = (int *)malloc((size_t)corners * sizeof(int));
	if (!values || !number) {
		die_memory();
	}
	int failed = 0;
	for (int f = 0; !failed && f < frames; f++) {
		const char *path = pose ? paths[0] : paths[f];
		Model other;
		memset(&other, 0, sizeof(other));
		const Model *n = m;
		if (f > 0) {
			other.normals = -1;
			other.sort = m->sort;
			other.sort_materials = m->sort_materials;
			other.colors = m->colors;
			other.colors_materials = m->colors_materials;
			other.optimize = m->optimize;
			other.optimize_materials = m->optimize_materials;
			other.preview = m->preview;
			other.decided = m->decided;
			other.bake = m->bake;
			n = &other;
			if (pose) {
				pose->frame = f;
			}
			failed = model_read(&other, path, pose) || frames_same(m, paths[0], &other, path);
			for (int d = 0; !pose && d < other.dep_count; d++) {
				add_dep(m, other.deps[d]);
			}
		}
		for (int c = 0; !failed && c < corners; c++) {
			corner_values(n, &n->faces[c / MESH_CORNERS], c % MESH_CORNERS, normals, values + (size_t)c * width + (size_t)f * (size_t)each);
		}
		if (f > 0) {
			model_free(&other);
		}
	}
	int points = failed ? 0 : mesh_frames_join(values, corners, (int)width, number);
	if (points < 0) {
		die_memory();
	}
	if (!failed && points > MESH_POINTS_MAX) {
		fprintf(stderr, "satasset: %s: more points than polygon_t's 16-bit indices reach\n", paths[0]);
		failed = 1;
	}
	if (!failed) {
		m->frame_unjoined = m->point_count;
		m->frame_count = frames;
		m->normals = normals;
		m->frame_v = (Vec3 *)malloc((size_t)frames * (size_t)points * sizeof(Vec3));
		m->frame_vn = normals ? (Vec3 *)malloc((size_t)frames * (size_t)points * sizeof(Vec3)) : NULL;
		free(m->points);
		m->points = (Point *)calloc((size_t)points, sizeof(Point));
		if (!m->frame_v || (normals && !m->frame_vn) || !m->points) {
			die_memory();
		}
		for (int c = 0; c < corners; c++) {
			int p = number[c];
			m->faces[c / MESH_CORNERS].corners[c % MESH_CORNERS] = (uint16_t)p;
			m->points[p].v = p;
			m->points[p].vn = normals ? p : -1;
			m->points[p].next = -1;
			for (int f = 0; f < frames; f++) {
				const double *own = values + (size_t)c * width + (size_t)f * (size_t)each;
				Vec3 *v = &m->frame_v[(size_t)f * (size_t)points + (size_t)p];
				v->x = own[0];
				v->y = own[1];
				v->z = own[2];
				if (normals) {
					Vec3 *vn = &m->frame_vn[(size_t)f * (size_t)points + (size_t)p];
					vn->x = own[3];
					vn->y = own[4];
					vn->z = own[5];
				}
			}
		}
		m->point_cap = m->point_count = points;
		// The first frame's are m's own from here on.
		free(m->v);
		free(m->vn);
		m->v = (Vec3 *)malloc((size_t)points * sizeof(Vec3));
		m->vn = normals ? (Vec3 *)malloc((size_t)points * sizeof(Vec3)) : NULL;
		if (!m->v || (normals && !m->vn)) {
			die_memory();
		}
		memcpy(m->v, m->frame_v, (size_t)points * sizeof(Vec3));
		if (normals) {
			memcpy(m->vn, m->frame_vn, (size_t)points * sizeof(Vec3));
		}
		m->v_cap = m->v_count = points;
		m->vn_cap = m->vn_count = normals ? points : 0;
	}
	free(values);
	free(number);
	return failed;
}

// Points m at frame f's positions and normals: what takes a model takes that frame of it.
static Model
frame_view(const Model *m, int f)
{
	Model view = *m;
	view.v = m->frame_v + (size_t)f * (size_t)m->v_count;
	view.vn = m->frame_vn ? m->frame_vn + (size_t)f * (size_t)m->v_count : NULL;
	return view;
}

static int16_t *
numbers_new(int frames, int vectors)
{
	int16_t *numbers = (int16_t *)malloc((size_t)frames * (size_t)vectors * 3 * sizeof(int16_t));
	if (!numbers) {
		die_memory();
	}
	return numbers;
}

// The frames' numbers: their points and normals in fix16 as a still model's, and then in frame_bytes each.
static int
frames_pack(Model *m, const char *const *paths, int files)
{
	int frames = m->frame_count, points = m->point_count, faces = m->face_count;
	Frames *out = &m->frames;
	size_t all = (size_t)points * 3;
	int32_t *vectors = (int32_t *)malloc((size_t)frames * all * sizeof(int32_t));
	int32_t *normals = m->normals == 1 ? (int32_t *)malloc(all * sizeof(int32_t)) : NULL;
	int32_t *polygon_normals = (int32_t *)malloc((size_t)faces * 3 * sizeof(int32_t));
	out->bounds = (int32_t (*)[4])malloc((size_t)frames * sizeof(*out->bounds));
	if (!vectors || (m->normals == 1 && !normals) || !polygon_normals || !out->bounds) {
		die_memory();
	}
	out->points = numbers_new(frames, points);
	out->normals = normals ? numbers_new(frames, points) : NULL;
	out->faces = m->frame_normals & MESH_FRAME_NORMALS_FACES ? numbers_new(frames, faces) : NULL;
	int failed = 0;
	for (int f = 0; !failed && f < frames; f++) {
		Model view = frame_view(m, f);
		int32_t *own = vectors + (size_t)f * all;
		failed = points_fix16(&view, paths[files > 1 ? f : 0], own, normals);
		for (int i = 0; !failed && normals && i < points * 3; i++) {
			out->normals[(size_t)f * all + (size_t)i] = (int16_t)mesh_frames_normal_pack(normals[i], m->frame_bytes);
		}
		if (!failed && out->faces) {
			polygon_normals_fix16(&view, own, polygon_normals);
			for (int i = 0; i < faces * 3; i++) {
				out->faces[((size_t)f * (size_t)faces) * 3 + (size_t)i] =
					(int16_t)mesh_frames_normal_pack(polygon_normals[i], m->frame_bytes);
			}
		}
	}
	if (!failed) {
		out->off = mesh_frames_scale(vectors, frames * points, m->frame_bytes, &out->scale);
		for (size_t i = 0; i < (size_t)frames * all; i++) {
			int k = (int)(i % 3);
			int number = mesh_frames_pack(&out->scale, k, vectors[i]);
			out->points[i] = (int16_t)number;
			// The sphere is round the points the console draws.
			vectors[i] = mesh_frames_unpack(&out->scale, k, number);
		}
		for (int f = 0; f < frames; f++) {
			bound_fix16(vectors + (size_t)f * all, points, out->bounds[f]);
		}
	}
	free(vectors);
	free(normals);
	free(polygon_normals);
	return failed;
}

// The vectors a frame takes in the program's memory while it is drawn: its points, and the normals it has.
static int
frame_vectors(const Model *m)
{
	return m->point_count * (m->normals == 1 ? 2 : 1) + (m->frames.faces ? m->face_count : 0);
}

// A frame of the model as mesh_view.c takes it: what each face is drawn with, once for all of them, and the frame's points.
static MeshViewFrame
view_frame_new(const Model *m)
{
	// With levels, the finest: the first of the faces
	int faces = finest_count(m);
	uint16_t (*corners)[MESH_VIEW_CORNERS] = malloc((size_t)faces * sizeof(*corners));
	int *widths = (int *)malloc((size_t)faces * sizeof(int));
	uint8_t *lookups = (uint8_t *)malloc((size_t)faces);
	uint8_t *gourauds = (uint8_t *)malloc((size_t)faces);
	if (!corners || !widths || !lookups || !gourauds) {
		die_memory();
	}
	for (int f = 0; f < faces; f++) {
		const Face *face = &m->faces[f];
		memcpy(corners[f], face->corners, sizeof(corners[f]));
		widths[f] = face->textured ? m->chars[face->slot].w : 0;
		lookups[f] = face->textured && m->chars[face->slot].colors == MESH_COLORS_LOOKUP;
		gourauds[f] = face->gouraud >= 0;
	}
	MeshViewFrame frame = { NULL, m->point_count, (const uint16_t (*)[MESH_VIEW_CORNERS])corners, widths, lookups, gourauds,
		faces };
	return frame;
}

static void
view_frame_free(MeshViewFrame *frame)
{
	free((void *)frame->corners);
	free((void *)frame->widths);
	free((void *)frame->lookups);
	free((void *)frame->gourauds);
}

// Frame f's points in fix16, as the console works them out: into own, of m's points.
static void
frame_points(const Model *m, int f, int32_t *own)
{
	const int16_t *numbers = m->frames.points + (size_t)f * (size_t)m->point_count * 3;
	for (int i = 0; i < m->point_count * 3; i++) {
		own[i] = mesh_frames_unpack(&m->frames.scale, i % 3, numbers[i]);
	}
}

// The model as it is seen from the view (#1048): a list a frame, and the range it is for. points are a still model's, or
// NULL when it is animated.
static int
fixed_make(Model *m, const char *path, const MeshView *view, const char *view_path, const int32_t *points)
{
	int frames = points ? 1 : m->frame_count;
	size_t all = (size_t)m->point_count * 3;
	int32_t *own = (int32_t *)malloc(all * sizeof(int32_t));
	int32_t *normals = (int32_t *)malloc((size_t)m->face_count * 3 * sizeof(int32_t));
	m->fixed = (FixedList *)calloc((size_t)frames, sizeof(FixedList));
	if (!own || !normals || !m->fixed) {
		die_memory();
	}
	MeshViewFrame frame = view_frame_new(m);
	frame.points = own;
	int failed = 0;
	long wrong = 0, picture = 0;
	for (int f = 0; !failed && f < frames; f++) {
		FixedList *fixed = &m->fixed[f];
		if (points) {
			memcpy(own, points, all * sizeof(int32_t));
		} else {
			frame_points(m, f, own);
		}
		m->fixed_count = f + 1;
		failed = mesh_view_list(view, view_path, &frame, &fixed->list);
		if (failed) {
			break;
		}
		if (fixed->list.count == 0) {
			fprintf(stderr, "satasset: %s: frame %d shows no face from %s's side\n", path, f, view_path);
			failed = 1;
			break;
		}
		Model of = m->frame_count > 0 ? frame_view(m, f) : *m;
		polygon_normals_fix16(&of, own, normals);
		fixed->colors = (uint16_t *)malloc((size_t)fixed->list.count * sizeof(uint16_t));
		if (!fixed->colors) {
			die_memory();
		}
		for (int i = 0; i < fixed->list.count; i++) {
			int face = fixed->list.faces[i];
			fixed->colors[i] = m->faces[face].textured ? m->faces[face].colr
				: mesh_view_shade(view, normals + (size_t)face * 3, m->faces[face].colr);
		}
		const MeshViewList *list = &fixed->list;
		printf("satasset: %s: frame %d from its side: %d faces of %d", path, f, list->count, m->face_count);
		if (list->rings > 0) {
			printf(", %d of them in rings, which no order draws right", list->rings);
		}
		printf(": %ld dots of %ld aren't the exact picture's, over %d places", list->wrong, list->picture, list->places);
		if (list->wrong > 0) {
			printf(", %ld at most, from distance %g, height %g and turn %g", list->worst.wrong, list->worst.distance,
				list->worst.height, list->worst.turn);
		}
		printf("\n");
		wrong += list->wrong;
		picture += list->picture;
	}
	if (!failed) {
		int faces = 0;
		for (int f = 0; f < frames; f++) {
			faces += m->fixed[f].list.count;
		}
		printf("satasset: %s: %d lists of %g faces, %d bytes: %.3f %% of the dots aren't the exact picture's\n", path, frames,
			(double)faces / frames, faces * MESH_FIXED_FACE_BYTES + frames * MESH_FIXED_LIST_BYTES,
			picture > 0 ? 100.0 * (double)wrong / (double)picture : 0.0);
		double most = view->distance[1] > fabs(view->height[1]) ? view->distance[1] : fabs(view->height[1]);
		double slack = most * MESH_FIXED_SLACK;
		for (int k = 0; k < 2; k++) {
			double way = k ? slack : -slack;
			m->fixed_range[0][k] = view->distance[k] + way;
			m->fixed_range[1][k] = view->height[k] + way;
			m->fixed_turn[k] = view->turn[k] + (k ? MESH_FIXED_SLACK_TURN : -MESH_FIXED_SLACK_TURN);
		}
		if (m->fixed_range[0][0] < 0.0) {
			m->fixed_range[0][0] = 0.0;
		}
		if (m->fixed_turn[1] - m->fixed_turn[0] > 360.0) {
			m->fixed_turn[1] = m->fixed_turn[0] + 360.0;
		}
	}
	view_frame_free(&frame);
	free(own);
	free(normals);
	return failed;
}

// What each frame costs to draw from the view: from the place where it takes the VDP1 longest.
static int
views_make(Model *m, const MeshView *view, const char *view_path, const int32_t *points)
{
	int frames = points ? 1 : m->frame_count;
	m->view = *view;
	m->views = (MeshViewCost *)calloc((size_t)frames, sizeof(MeshViewCost));
	m->views_fixed = (MeshViewCost *)calloc((size_t)frames, sizeof(MeshViewCost));
	int32_t *own = (int32_t *)malloc((size_t)m->point_count * 3 * sizeof(int32_t));
	if (!m->views || !m->views_fixed || !own) {
		die_memory();
	}
	MeshViewFrame frame = view_frame_new(m);
	frame.points = points ? points : own;
	int failed = 0;
	for (int f = 0; !failed && f < frames; f++) {
		if (!points) {
			frame_points(m, f, own);
		}
		failed = mesh_view_cost(view, view_path, &frame, &m->views[f], m->fixed ? &m->fixed[f].list : NULL, &m->views_fixed[f]);
	}
	view_frame_free(&frame);
	free(own);
	return failed;
}

// Says what the frames take.
static void
frames_report(const Model *m, const char *path)
{
	long points = (long)m->point_count * 3 * m->frame_bytes;
	long normals = m->normals == 1 ? points : 0;
	long faces = m->frames.faces ? (long)m->face_count * 3 * m->frame_bytes : 0;
	long bound = 4 * (long)sizeof(int32_t);
	long frame = points + normals + faces + bound;
	printf("satasset: %s: %d frames of %d points, %d before the ones equal in every frame were joined: %ld bytes a frame (points %ld, their normals %ld, the faces' normals %ld, the sphere %ld), %ld in all, and %ld of faces\n",
		path, m->frame_count, m->point_count, m->frame_unjoined, frame, points, normals, faces, bound, frame * m->frame_count,
		(long)m->face_count * (MESH_POLYGON_BYTES + MESH_ATTRIBUTE_BYTES));
	printf("satasset: %s: numbers of %d bits: a point comes back %g at most from the file's, and is worked out in %d vectors of the program's memory\n",
		path, m->frame_bytes * 8, m->frames.off / FIX16_ONE, frame_vectors(m));
}

static FILE *
open_or_fail(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		fprintf(stderr, "satasset: %s: cannot write\n", path);
	}
	return f;
}

static int
close_or_fail(FILE *f, const char *path)
{
	if (fclose(f) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", path);
		return 1;
	}
	return 0;
}

static const char *
base_name(const char *path)
{
	const char *base = path;
	for (const char *p = path; *p != '\0'; p++) {
		if (*p == '/' || *p == '\\') {
			base = p + 1;
		}
	}
	return base;
}

static void
print_vectors(FILE *f, const char *symbol, const char *upper, const char *what, const char *size,
	const int32_t *values, int count)
{
	fprintf(f, "const fix16_vec3_t %s_%s[%s_%s] __attribute__((aligned(4))) = {\n", symbol, what, upper, size);
	for (int i = 0; i < count; i++) {
		fprintf(f, "\t{ %ld, %ld, %ld },\n", (long)values[i * 3], (long)values[i * 3 + 1], (long)values[i * 3 + 2]);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
}

// The lookup tables' count and place, and the colour bank's size, for the header of either output.
static void
write_table_counts(const Model *m, FILE *f, const char *upper)
{
	if (m->table_count > 0) {
		fprintf(f, "#define %s_LOOKUP_TABLES %d\n", upper, m->table_count);
		fprintf(f, "#define %s_LOOKUP_TABLES_OFFSET %d\n", upper, m->char_words * MESH_CHAR_WORD);
	}
	if (m->palette_count > 0) {
		fprintf(f, "#define %s_PALETTE_COLORS %d\n", upper, m->palette_count);
	}
}

static void
write_gouraud_count(const Model *m, FILE *f, const char *upper)
{
	if (m->gouraud_count > 0) {
		fprintf(f, "#define %s_GOURAUDS %d\n", upper, m->gouraud_count);
	}
}

// A group's name in capitals, into name.
static const char *
group_upper(const Group *group, char *name)
{
	size_t length = strlen(group->name);
	for (size_t i = 0; i <= length; i++) {
		char c = group->name[i];
		name[i] = (char)(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
	}
	return name;
}

// The macros of the counts of faces, for the header of either output, and the name of the one the arrays of faces are of.
static void
write_polygons_counts(const Model *m, FILE *f, const char *upper)
{
	fprintf(f, "#define %s_POLYGONS %d\n", upper, finest_count(m));
	if (m->level_count > 0) {
		fprintf(f, "#define %s_LEVELS %d\n", upper, m->level_count);
		fprintf(f, "#define %s_LEVELS_POLYGONS %d\n", upper, m->face_count);
	}
}

// A model animated by its points: its frames, and the vectors of the program's memory one takes while it is drawn.
static void
write_frames_counts(const Model *m, FILE *f, const char *upper)
{
	if (m->frame_count > 0) {
		fprintf(f, "#define %s_FRAMES %d\n", upper, m->frame_count);
		fprintf(f, "#define %s_VECTORS %d\n", upper, frame_vectors(m));
	}
}

// The lists' fields but the lists themselves, as either output's initializer has them.
static void
print_fixed_range(const Model *m, FILE *f, const char *tab)
{
	static const char *const names[2] = { "distance", "height" };
	fprintf(f, "%s.count = %d,\n", tab, m->fixed_count);
	for (int k = 0; k < 2; k++) {
		fprintf(f, "%s.%s = { %ld, %ld },\n", tab, names[k], (long)floor(m->fixed_range[k][0] * FIX16_ONE),
			(long)ceil(m->fixed_range[k][1] * FIX16_ONE));
	}
	fprintf(f, "%s.turn = {", tab);
	for (int k = 0; k < 2; k++) {
		double turn = m->fixed_turn[k] / 180.0 * 3.14159265358979323846;
		fprintf(f, "%s { %ld, %ld }", k ? "," : "", (long)floor(sin(turn) * FIX16_ONE + 0.5), (long)floor(cos(turn) * FIX16_ONE + 0.5));
	}
	fprintf(f, " },\n");
	fprintf(f, "%s.wide = %s\n", tab, m->fixed_turn[1] - m->fixed_turn[0] >= 180.0 ? "true" : "false");
}

// The lists of a model seen from one side, in the C file.
static void
write_fixed(const Model *m, FILE *f, const char *symbol)
{
	if (!m->fixed) {
		return;
	}
	for (int i = 0; i < m->fixed_count; i++) {
		const FixedList *fixed = &m->fixed[i];
		fprintf(f, "\n");
		fprintf(f, "static const mesh_fixed_face_t %s_fixed_%d[%d] = {", symbol, i, fixed->list.count);
		for (int k = 0; k < fixed->list.count; k++) {
			fprintf(f, "%s{ %d, 0x%04X },", k % MESH_VALUES_PER_LINE == 0 ? "\n\t" : " ", fixed->list.faces[k],
				(unsigned)fixed->colors[k]);
		}
		fprintf(f, "\n};\n");
	}
	fprintf(f, "\n");
	fprintf(f, "static const mesh_fixed_list_t %s_fixed_lists[%d] = {\n", symbol, m->fixed_count);
	for (int i = 0; i < m->fixed_count; i++) {
		fprintf(f, "\t{ .faces = %s_fixed_%d, .count = %d },\n", symbol, i, m->fixed[i].list.count);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
	fprintf(f, "const mesh_fixed_t %s_fixed = {\n", symbol);
	fprintf(f, "\t.lists = %s_fixed_lists,\n", symbol);
	print_fixed_range(m, f, "\t");
	fprintf(f, "};\n");
}

// And over a file of the disc: the faces of all the lists are one array of it, and the lists the program's, as they are
// made of pointers.
static void
disc_fixed(const Model *m)
{
	if (!m->fixed) {
		return;
	}
	disc_array("fixed_faces", "mesh_fixed_face_t", 0);
	for (int i = 0; i < m->fixed_count; i++) {
		for (int k = 0; k < m->fixed[i].list.count; k++) {
			disc_value((uint32_t)m->fixed[i].list.faces[k], 2);
			disc_value(m->fixed[i].colors[k], 2);
		}
	}
}

static void
declare_fixed(const Model *m, FILE *f, const char *symbol, const char *upper)
{
	if (!m->fixed) {
		return;
	}
	fprintf(f, "\n");
	fprintf(f, "/* The model's lists for the side it is seen from, over the file, for render_fixed_xform and\n");
	fprintf(f, " * render_frame_fixed_xform: they go in lists, which stays while the model is drawn. */\n");
	fprintf(f, "#define %s_FIXED_LISTS %d\n", upper, m->fixed_count);
	fprintf(f, "static_assert(sizeof(mesh_fixed_face_t) == %d);\n", MESH_FIXED_FACE_BYTES);
	fprintf(f, "static inline mesh_fixed_t %s_fixed(const void *file, mesh_fixed_list_t *lists) {\n", symbol);
	fprintf(f, "\tstatic const uint16_t counts[%s_FIXED_LISTS] = {", upper);
	for (int i = 0; i < m->fixed_count; i++) {
		fprintf(f, "%s%d,", i % MESH_VALUES_PER_LINE == 0 ? "\n\t\t" : " ", m->fixed[i].list.count);
	}
	fprintf(f, "\n\t};\n");
	fprintf(f, "\tconst mesh_fixed_face_t *faces = %s_fixed_faces(file);\n", symbol);
	fprintf(f, "\tfor (uint32_t i = 0; i < %s_FIXED_LISTS; i++) {\n", upper);
	fprintf(f, "\t\tlists[i].faces = faces;\n");
	fprintf(f, "\t\tlists[i].count = counts[i];\n");
	fprintf(f, "\t\tfaces += counts[i];\n");
	fprintf(f, "\t}\n");
	fprintf(f, "\tconst mesh_fixed_t fixed = {\n");
	fprintf(f, "\t\t.lists = lists,\n");
	print_fixed_range(m, f, "\t\t");
	fprintf(f, "\t};\n");
	fprintf(f, "\treturn fixed;\n");
	fprintf(f, "}\n");
}

// libmic3d's far plane for the view: the screen's distance times 2 to the level, 0 to 3 (render.c, _far_update), the least that
// holds every frame.
static int
far_level(const Model *m)
{
	int frames = m->frame_count > 0 ? m->frame_count : 1;
	double far = 0.0;
	for (int i = 0; i < frames; i++) {
		const MeshViewCost *cost = &m->views[i];
		const int32_t *bound = m->frame_count > 0 ? m->frames.bounds[i] : m->view_bound;
		double away = 0.0;
		for (int k = 0; k < 3; k++) {
			double d = bound[k] / FIX16_ONE - cost->eye[k];
			away += d * d;
		}
		away = sqrt(away) + bound[3] / FIX16_ONE;
		far = away > far ? away : far;
	}
	int level = 0;
	while (level < MESH_VIEW_FAR_LEVEL_MAX && m->view.screen * (1 << level) < far) {
		level++;
	}
	return level;
}

// With --view, what the disc that measures the model takes from here (sdk/cost/model_cost.c).
static void
write_view(const Model *m, FILE *f, const char *symbol, const char *upper)
{
	if (!m->views) {
		return;
	}
	int frames = m->frame_count > 0 ? m->frame_count : 1;
	int level = far_level(m);
	fprintf(f, "\n");
	fprintf(f, "#ifdef SATASSET_VIEW\n");
	fprintf(f, "/* The view, for the disc that measures the model: each frame's eye and the point it looks at, in fix16, where\n");
	fprintf(f, " * it takes the VDP1 longest; and the commands, the dots walked and the cycles there, drawn the usual way and\n");
	fprintf(f, " * from its list (0 without one). */\n");
	fprintf(f, "#define %s_VIEW_FRAMES %d\n", upper, frames);
	fprintf(f, "#define %s_VIEW_FIXED %d\n", upper, m->fixed ? 1 : 0);
	fprintf(f, "#define %s_VIEW_ANGLE %d\n", upper,
		(int)floor(atan(MESH_VIEW_WIDTH / 2.0 / m->view.screen) / 3.14159265358979323846 * 65536.0 + 0.5));
	fprintf(f, "#define %s_VIEW_FAR_LEVEL %d\n", upper, level);
	fprintf(f, "#define %s_VIEW_LIGHTS %d\n", upper, m->view.light_count);
	fprintf(f, "static const int32_t %s_view_lights[%s_VIEW_LIGHTS + 1][6] = {\n", symbol, upper);
	for (int i = 0; i < m->view.light_count; i++) {
		const MeshViewLight *light = &m->view.lights[i];
		fprintf(f, "\t{ %ld, %ld, %ld, %d, %d, %d },\n", (long)light->dir[0], (long)light->dir[1], (long)light->dir[2],
			light->color[0], light->color[1], light->color[2]);
	}
	fprintf(f, "\t{ 0 }\n};\n");
	fprintf(f, "static const int32_t %s_view_places[%s_VIEW_FRAMES][6] = {\n", symbol, upper);
	for (int i = 0; i < frames; i++) {
		fprintf(f, "\t{");
		for (int k = 0; k < 6; k++) {
			double value = k < 3 ? m->views[i].eye[k] : m->views[i].target[k - 3];
			fprintf(f, "%s %ld", k ? "," : "", (long)floor(value * FIX16_ONE + 0.5));
		}
		fprintf(f, " },\n");
	}
	fprintf(f, "};\n");
	fprintf(f, "static const uint32_t %s_view_costs[%s_VIEW_FRAMES][2][3] = {\n", symbol, upper);
	for (int i = 0; i < frames; i++) {
		fprintf(f, "\t{");
		for (int k = 0; k < 2; k++) {
			const MeshViewCost *cost = k ? &m->views_fixed[i] : &m->views[i];
			fprintf(f, "%s { %d, %ld, %ld }", k ? "," : "", cost->faces, cost->dots, (long)(cost->time / VDP1_QUAD_CYCLE));
		}
		fprintf(f, " },\n");
	}
	fprintf(f, "};\n");
	fprintf(f, "#endif\n");
}

static const char *
polygons_size(const Model *m)
{
	return m->level_count > 0 ? "LEVELS_POLYGONS" : "POLYGONS";
}

// The counts of each group of lamps, for the header of either output.
static void
write_groups_counts(const Model *m, FILE *f, const char *upper)
{
	for (int g = 0; g < m->group_count; g++) {
		const Group *group = &m->groups[g];
		char name[LAMP_GROUP_NAME];
		(void)group_upper(group, name);
		fprintf(f, "#define %s_LAMPS_%s_TABLES %d\n", upper, name, group->count);
		fprintf(f, "#define %s_LAMPS_%s_WORDS %d\n", upper, name, group->count * MESH_LOOKUP_COLORS);
	}
}

static int
write_header(const Model *m, const char *out_h, const char *in_base, const char *symbol, const char *upper)
{
	FILE *f = open_or_fail(out_h);
	if (!f) {
		return 1;
	}
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n", in_base, MODEL_FORMAT);
	fprintf(f, "#ifndef SATASSET_%s_H\n", upper);
	fprintf(f, "#define SATASSET_%s_H\n", upper);
	fprintf(f, "\n");
	fprintf(f, "#include <mic3d.h>\n");
	fprintf(f, "\n");
	fprintf(f, "#define %s_POINTS %d\n", upper, m->point_count);
	write_polygons_counts(m, f, upper);
	write_frames_counts(m, f, upper);
	fprintf(f, "\n");
	if (m->frame_count == 0) {
		fprintf(f, "extern const fix16_vec3_t %s_points[%s_POINTS];\n", symbol, upper);
		if (m->normals == 1) {
			fprintf(f, "extern const fix16_vec3_t %s_normals[%s_POINTS];\n", symbol, upper);
		}
	}
	fprintf(f, "extern const polygon_t %s_polygons[%s_%s];\n", symbol, upper, polygons_size(m));
	if (m->frame_count == 0) {
		fprintf(f, "extern const fix16_vec3_t %s_polygon_normals[%s_%s];\n", symbol, upper, polygons_size(m));
	}
	fprintf(f, "extern %sattribute_t %s_attributes[%s_%s];\n", attributes_placed(m) ? "" : "const ", symbol, upper, polygons_size(m));
	if (m->frame_count > 0) {
		fprintf(f, "\n");
		fprintf(f, "/* The model animated by its points, for render_frame_xform and render_between_xform, which work a frame out in\n");
		fprintf(f, " * %s_VECTORS vectors of the program's memory. */\n", upper);
	}
	fprintf(f, "extern const %s %s;\n", m->frame_count > 0 ? "mesh_frames_t" : "mesh_t", symbol);
	if (m->level_count > 0) {
		fprintf(f, "\n");
		fprintf(f, "/* The model's levels of detail, for render_levels_xform. The arrays above hold the faces of them all, the finest\n");
		fprintf(f, " * first, so tlist_mesh_place takes %s_LEVELS_POLYGONS attributes. */\n", upper);
		fprintf(f, "extern const mesh_levels_t %s_levels;\n", symbol);
	}
	if (m->fixed) {
		fprintf(f, "\n");
		fprintf(f, "/* The faces that are seen from the side the model is seen from, back to front and lit, a list a frame: for\n");
		fprintf(f, " * %s. mesh_fixed_camera_test says whether the camera is there. */\n",
			m->frame_count > 0 ? "render_frame_fixed_xform" : "render_fixed_xform");
		fprintf(f, "extern const mesh_fixed_t %s_fixed;\n", symbol);
	}
	write_view(m, f, symbol, upper);
	if (m->gouraud_count > 0) {
		fprintf(f, "\n");
		fprintf(f, "/* The light the faces carry: the program copies the tables to VDP1 VRAM and gives gst_set where, before it draws\n");
		fprintf(f, " * the mesh. A face libmic3d cuts or turns on the screen's edge takes one more, of light_gst_set's pool. */\n");
		write_gouraud_count(m, f, upper);
		fprintf(f, "extern const vdp1_gouraud_table_t %s_gourauds[%s_GOURAUDS];\n", symbol, upper);
	}
	if (m->char_count > 0) {
		fprintf(f, "\n");
		if (attributes_placed(m)) {
			fprintf(f, "/* The characters of the textured faces, then the lookup tables of those of 16 colours, and their textures:\n");
			fprintf(f, " * each vram_index, and the CMDCOLR of a face with a lookup table, counts from the start of %s_characters,\n", symbol);
			fprintf(f, " * so the program copies them to VDP1 VRAM and gives tlist_mesh_place where it put them before tlist_set. */\n");
		} else {
			fprintf(f, "/* The characters of the textured faces, and their textures: each vram_index counts from the start of\n");
			fprintf(f, " * %s_characters, so the program copies them to VDP1 VRAM and adds TEXTURE_VRAM_INDEX of where it\n", symbol);
			fprintf(f, " * put them before tlist_set. */\n");
		}
		fprintf(f, "#define %s_TEXTURES %d\n", upper, m->char_count);
		fprintf(f, "#define %s_CHARACTERS_SIZE %d\n", upper, characters_words(m) * MESH_CHAR_WORD);
		write_table_counts(m, f, upper);
		fprintf(f, "\n");
		fprintf(f, "extern const uint16_t %s_characters[%s_CHARACTERS_SIZE / 2];\n", symbol, upper);
		fprintf(f, "extern texture_t %s_textures[%s_TEXTURES];\n", symbol, upper);
		if (m->group_count > 0) {
			fprintf(f, "\n");
			fprintf(f, "/* The lamps whose light changes, a group each: lamp_group_set gives one its level, and writes these words of the\n");
			fprintf(f, " * lookup tables, however many the faces it lights are. */\n");
			write_groups_counts(m, f, upper);
			for (int g = 0; g < m->group_count; g++) {
				char name[LAMP_GROUP_NAME];
				fprintf(f, "extern const lamp_table_t %s_lamps_%s[%s_LAMPS_%s_TABLES];\n", symbol, m->groups[g].name,
					upper, group_upper(&m->groups[g], name));
			}
		}
		if (m->palette_count > 0) {
			fprintf(f, "\n");
			fprintf(f, "/* The colour bank of the faces of 256 colours, for colour RAM: tlist_mesh_place takes the bank's CMDCOLR. */\n");
			fprintf(f, "extern const uint16_t %s_palette[%s_PALETTE_COLORS];\n", symbol, upper);
		}
	}
	fprintf(f, "\n");
	fprintf(f, "#endif\n");
	return close_or_fail(f, out_h);
}

// Word k of the characters, one of character i's: its rectangle's rows of picture words, or of entries of its table with
// the left dot in the high bits, then the transparent code to the next character's MESH_CHAR_ALIGN bytes.
static uint16_t
character_word(const Model *m, int i, int k)
{
	const Character *c = &m->chars[i];
	const Picture *pic = &m->pictures[c->picture];
	int bits = mesh_colors[c->colors].bits;
	int in_word = MESH_WORD_BITS / bits;
	int dot = (k - c->offset) * in_word;
	if (dot >= c->w * c->h) {
		return RGB1555_TRANS;
	}
	if (c->colors != MESH_COLORS_RGB) {
		uint16_t word = 0;
		for (int d = 0; d < in_word; d++) {
			word = (uint16_t)(word << bits | (dot + d < c->w * c->h ? c->dots[dot + d] : 0));
		}
		return word;
	}
	return pic->words[(size_t)(c->y + dot / c->w) * (size_t)pic->w + (size_t)(c->x + dot % c->w)];
}

// Word k of the lookup tables, counted from the first one's.
static uint16_t
lookup_word(const Model *m, int k)
{
	return m->tables[k / MESH_LOOKUP_COLORS].words[k % MESH_LOOKUP_COLORS];
}

// Where character i's words end: at the next one's.
static int
character_end(const Model *m, int i)
{
	return i + 1 < m->char_count ? m->chars[i + 1].offset : m->char_words;
}

// Character i's texture_t, its place counted from the first character.
static void
character_texture(const Model *m, int i, unsigned *index, unsigned *size)
{
	const Character *c = &m->chars[i];
	*index = (unsigned)(c->offset * MESH_CHAR_WORD / MESH_SRCA_UNIT);
	*size = (unsigned)((c->w / MESH_CHAR_WIDTH_STEP) << MESH_SIZE_WIDTH_SHIFT | c->h);
}

// Table t's place, counted from the first character, in CMDCOLR's 8 bytes.
static unsigned
table_index(const Model *m, int t)
{
	return (unsigned)((m->char_words + t * MESH_LOOKUP_COLORS) * MESH_CHAR_WORD / MESH_SRCA_UNIT);
}

static void
disc_vectors(const char *suffix, const int32_t *values, int count)
{
	disc_array(suffix, "fix16_vec3_t", 0);
	for (int i = 0; i < count * 3; i++) {
		disc_value((uint32_t)values[i], 4);
	}
}

// The levels of a mesh for the disc: the memory their meshes take, and the function that builds them there.
static void
declare_levels(const Model *m, FILE *f, const char *symbol, const char *upper)
{
	fprintf(f, "\n");
	fprintf(f, "/* The model's levels of detail over the file, for render_levels_xform: the meshes and their sizes go in levels,\n");
	fprintf(f, " * which stays while they are drawn. The arrays of faces hold them all, the finest first, so tlist_mesh_place\n");
	fprintf(f, " * takes %s_LEVELS_POLYGONS attributes. */\n", upper);
	fprintf(f, "typedef struct {\n");
	fprintf(f, "\tmesh_t meshes[%s_LEVELS];\n", upper);
	fprintf(f, "\tmesh_level_t steps[%s_LEVELS];\n", upper);
	fprintf(f, "} %s_levels_t;\n", symbol);
	fprintf(f, "\n");
	fprintf(f, "static inline mesh_levels_t %s_levels(const void *file, %s_levels_t *levels) {\n", symbol, symbol);
	fprintf(f, "\tstatic const struct {\n");
	fprintf(f, "\t\tuint16_t first, polygons, points, dots;\n");
	fprintf(f, "\t\tmesh_bound_t bound;\n");
	fprintf(f, "\t} of[%s_LEVELS] = {\n", upper);
	for (int l = 0; l < m->level_count; l++) {
		const Level *level = &m->levels[l];
		fprintf(f, "\t\t{ %d, %d, %d, %d, { .center = { %ld, %ld, %ld }, .radius = %ld } },\n", level->first, level->count,
			level->points, level->dots, (long)level->bound[0], (long)level->bound[1], (long)level->bound[2],
			(long)level->bound[3]);
	}
	fprintf(f, "\t};\n");
	fprintf(f, "\tfor (uint32_t i = 0; i < %s_LEVELS; i++) {\n", upper);
	fprintf(f, "\t\tmesh_t * const mesh = &levels->meshes[i];\n");
	fprintf(f, "\t\t*mesh = %s(file);\n", symbol);
	fprintf(f, "\t\tmesh->points_count = of[i].points;\n");
	fprintf(f, "\t\tmesh->polygons += of[i].first;\n");
	fprintf(f, "\t\tmesh->polygon_normals += of[i].first;\n");
	fprintf(f, "\t\tmesh->attributes += of[i].first;\n");
	fprintf(f, "\t\tmesh->polygons_count = of[i].polygons;\n");
	fprintf(f, "\t\tmesh->bound = of[i].bound;\n");
	fprintf(f, "\t\tlevels->steps[i].mesh = mesh;\n");
	fprintf(f, "\t\tlevels->steps[i].dots = of[i].dots;\n");
	fprintf(f, "\t}\n");
	fprintf(f, "\tmesh_levels_t all;\n");
	fprintf(f, "\tall.levels = levels->steps;\n");
	fprintf(f, "\tall.count = %s_LEVELS;\n", upper);
	fprintf(f, "\tall.margin = %d;\n", MESH_LEVEL_MARGIN);
	fprintf(f, "\treturn all;\n");
	fprintf(f, "}\n");
}

static void
disc_numbers(const Model *m, const char *suffix, const int16_t *numbers, int count)
{
	disc_array(suffix, m->frame_bytes == 1 ? "int8_t" : "int16_t", 0);
	for (int i = 0; i < m->frame_count * count * 3; i++) {
		disc_value((uint32_t)numbers[i], m->frame_bytes);
	}
}

// The frames of a model animated by its points, write_frames's arrays.
static void
disc_frames(const Model *m)
{
	const Frames *frames = &m->frames;
	disc_numbers(m, "frame_points", frames->points, m->point_count);
	if (frames->normals) {
		disc_numbers(m, "frame_normals", frames->normals, m->point_count);
	}
	if (frames->faces) {
		disc_numbers(m, "frame_polygon_normals", frames->faces, m->face_count);
	}
	disc_array("frame_bounds", "mesh_bound_t", 0);
	for (int i = 0; i < m->frame_count * 4; i++) {
		disc_value((uint32_t)frames->bounds[i / 4][i % 4], 4);
	}
}

// The model over the file, write_frames_model's.
static void
declare_frames(const Model *m, FILE *f, const char *symbol, const char *upper)
{
	const Frames *frames = &m->frames;
	fprintf(f, "/* The model over the file, which stays where it is while the model is drawn%s: for\n",
		m->char_count > 0 ? ", its characters aside" : "");
	fprintf(f, " * render_frame_xform and render_between_xform, which work a frame out in %s_VECTORS vectors of the\n", upper);
	fprintf(f, " * program's memory. */\n");
	fprintf(f, "static inline mesh_frames_t %s(const void *file) {\n", symbol);
	fprintf(f, "\tconst mesh_frames_t frames = {\n");
	fprintf(f, "\t\t.mesh = { .points_count = %s_POINTS, .polygons = %s_polygons(file), .attributes = %s_attributes(file),\n",
		upper, symbol, symbol);
	fprintf(f, "\t\t\t.polygons_count = %s_POLYGONS },\n", upper);
	fprintf(f, "\t\t.points = %s_frame_points(file),\n", symbol);
	if (frames->normals) {
		fprintf(f, "\t\t.normals = %s_frame_normals(file),\n", symbol);
	}
	if (frames->faces) {
		fprintf(f, "\t\t.polygon_normals = %s_frame_polygon_normals(file),\n", symbol);
	}
	fprintf(f, "\t\t.bounds = %s_frame_bounds(file),\n", symbol);
	fprintf(f, "\t\t.offset = { %ld, %ld, %ld },\n", (long)frames->scale.offset[0], (long)frames->scale.offset[1],
		(long)frames->scale.offset[2]);
	fprintf(f, "\t\t.step = { %ld, %ld, %ld },\n", (long)frames->scale.step[0], (long)frames->scale.step[1],
		(long)frames->scale.step[2]);
	fprintf(f, "\t\t.count = %s_FRAMES,\n", upper);
	fprintf(f, "\t\t.bytes = %d\n", frames->scale.bytes);
	fprintf(f, "\t};\n");
	fprintf(f, "\treturn frames;\n");
	fprintf(f, "}\n");
}

// The mesh as a file for the disc (#913): write_source's arrays, the characters last, so a program can read what stays
// in work RAM and then the characters straight into VDP1 VRAM. The mesh_t is made of pointers, so the header has a
// function that builds it over the file where the program read it. The bytes are those of libmic3d's types on the SH-2
// (mic3d/types.h, whose sizes the header checks; sdk/tests/asset_disc compares them with the C file's compiled).
static void
disc_arrays(const Model *m, char (*lamps_names)[sizeof("lamps_") + LAMP_GROUP_NAME], const int32_t *points, const int32_t *normals,
	const int32_t *polygon_normals)
{
	if (m->frame_count > 0) {
		disc_frames(m);
	} else {
		disc_vectors("points", points, m->point_count);
		if (normals) {
			disc_vectors("normals", normals, m->point_count);
		}
	}
	disc_array("polygons", "polygon_t", 0);
	for (int i = 0; i < m->face_count; i++) {
		const Face *face = &m->faces[i];
		disc_value((uint32_t)(face->sort << MESH_FLAGS_SORT_SHIFT | MESH_FLAGS_PLANE_SINGLE |
			(face->textured ? MESH_FLAGS_TEXTURE : 0)), 2);
		disc_value(0, 2);      // indices_t is on 4 bytes
		for (int k = 0; k < MESH_CORNERS; k++) {
			disc_value(face->corners[k], 2);
		}
	}
	if (m->frame_count == 0) {
		disc_vectors("polygon_normals", polygon_normals, m->face_count);
	}
	disc_array("attributes", "attribute_t", attributes_placed(m));
	for (int i = 0; i < m->face_count; i++) {
		const Face *face = &m->faces[i];
		disc_value(face->ctrl, 2);
		disc_value(face->pmod, 2);
		disc_value(face->colr, 2);
		disc_value((uint32_t)face->slot, 2);
		disc_value((uint32_t)(face->gouraud > 0 ? face->gouraud : 0), 2);
		disc_value(0, 2);      // attribute_t's room to its 4 bytes
	}
	if (m->gouraud_count > 0) {
		disc_array("gourauds", "vdp1_gouraud_table_t", 0);
		for (int i = 0; i < m->gouraud_count * MESH_CORNERS; i++) {
			disc_value(m->gourauds[i / MESH_CORNERS][i % MESH_CORNERS], 2);
		}
	}
	for (int g = 0; g < m->group_count; g++) {
		const Group *group = &m->groups[g];
		snprintf(lamps_names[g], sizeof(lamps_names[g]), "lamps_%s", group->name);
		disc_array(lamps_names[g], "lamp_table_t", 0);
		for (int t = group->first; t < group->first + group->count; t++) {
			disc_value(table_index(m, t), 2);
			disc_value(m->tables[t].light, 2);
			for (int k = 0; k < MESH_LOOKUP_COLORS; k++) {
				disc_value(m->tables[t].words[k], 2);
			}
		}
	}
	if (m->char_count > 0) {
		disc_array("textures", "texture_t", 1);
		for (int i = 0; i < m->char_count; i++) {
			unsigned index, size;
			character_texture(m, i, &index, &size);
			disc_value(index, 2);
			disc_value(size, 2);
		}
		if (m->palette_count > 0) {
			disc_array("palette", "uint16_t", 0);
			for (int i = 0; i < m->palette_count; i++) {
				disc_value(m->palette[i], 2);
			}
		}
		disc_array("characters", "uint16_t", 0);
		for (int i = 0; i < m->char_count; i++) {
			for (int k = m->chars[i].offset; k < character_end(m, i); k++) {
				disc_value(character_word(m, i, k), MESH_CHAR_WORD);
			}
		}
		for (int k = 0; k < m->table_count * MESH_LOOKUP_COLORS; k++) {
			disc_value(lookup_word(m, k), MESH_CHAR_WORD);
		}
	}
	disc_fixed(m);
}

static int
write_disc(const Model *m, const char *out, const char *out_h, const char *in_base, const char *symbol,
	const char *upper, const int32_t *points, const int32_t *normals, const int32_t *polygon_normals,
	const int32_t *bound)
{
	// disc.c keeps the names until it writes the header.
	char lamps_names[LAMP_GROUPS_MAX][sizeof("lamps_") + LAMP_GROUP_NAME];
	disc_arrays(m, lamps_names, points, normals, polygon_normals);

	FILE *f = open_or_fail(out_h);
	if (!f) {
		return 1;
	}
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n", in_base, MODEL_FORMAT);
	fprintf(f, "#ifndef SATASSET_%s_H\n", upper);
	fprintf(f, "#define SATASSET_%s_H\n", upper);
	fprintf(f, "\n");
	fprintf(f, "#include <mic3d.h>\n");
	fprintf(f, "\n");
	fprintf(f, "#define %s_POINTS %d\n", upper, m->point_count);
	write_polygons_counts(m, f, upper);
	write_frames_counts(m, f, upper);
	if (m->char_count > 0) {
		fprintf(f, "#define %s_TEXTURES %d\n", upper, m->char_count);
		write_table_counts(m, f, upper);
	}
	write_gouraud_count(m, f, upper);
	write_groups_counts(m, f, upper);
	fprintf(f, "\n");
	fprintf(f, "/* More points than libmic3d transforms in a render call (CONFIG_MIC3D_POINTS_COUNT) fail here; so do types\n");
	fprintf(f, " * of other sizes than the file's. */\n");
	fprintf(f, "static_assert(%s_POINTS <= CONFIG_MIC3D_POINTS_COUNT);\n", upper);
	fprintf(f, "static_assert(sizeof(polygon_t) == %d && sizeof(attribute_t) == %d && sizeof(texture_t) == %d);\n",
		MESH_POLYGON_BYTES, MESH_ATTRIBUTE_BYTES, MESH_TEXTURE_BYTES);
	if (m->group_count > 0) {
		fprintf(f, "static_assert(sizeof(lamp_table_t) == %d);\n", MESH_LAMP_TABLE_BYTES);
	}
	fprintf(f, "\n");
	disc_declare(f, symbol, upper);
	fprintf(f, "\n");
	if (m->frame_count > 0) {
		declare_frames(m, f, symbol, upper);
	} else {
		fprintf(f, "/* The mesh over the file, which stays where it is while the mesh is drawn%s. */\n",
			m->char_count > 0 ? ", its characters aside" : "");
		fprintf(f, "static inline mesh_t %s(const void *file) {\n", symbol);
		fprintf(f, "\tmesh_t mesh;\n");
		fprintf(f, "\tmesh.points = %s_points(file);\n", symbol);
		fprintf(f, "\tmesh.points_count = %s_POINTS;\n", upper);
		if (normals) {
			fprintf(f, "\tmesh.normals = %s_normals(file);\n", symbol);
		} else {
			fprintf(f, "\tmesh.normals = NULL;\n");
		}
		fprintf(f, "\tmesh.polygons = %s_polygons(file);\n", symbol);
		fprintf(f, "\tmesh.polygon_normals = %s_polygon_normals(file);\n", symbol);
		fprintf(f, "\tmesh.attributes = %s_attributes(file);\n", symbol);
		fprintf(f, "\tmesh.polygons_count = %s_POLYGONS;\n", upper);
		for (int k = 0; k < 3; k++) {
			fprintf(f, "\tmesh.bound.center.%c = %ld;\n", "xyz"[k], (long)bound[k]);
		}
		fprintf(f, "\tmesh.bound.radius = %ld;\n", (long)bound[3]);
		fprintf(f, "\treturn mesh;\n");
		fprintf(f, "}\n");
	}
	if (m->level_count > 0) {
		declare_levels(m, f, symbol, upper);
	}
	declare_fixed(m, f, symbol, upper);
	write_view(m, f, symbol, upper);
	fprintf(f, "\n");
	fprintf(f, "#endif\n");
	return close_or_fail(f, out_h) || disc_write(out);
}

// The characters and the lookup tables after them, MESH_VALUES_PER_LINE words a line; the colour bank; the textures.
static void
write_characters(const Model *m, FILE *f, const char *symbol, const char *upper)
{
	fprintf(f, "\n");
	fprintf(f, "const uint16_t %s_characters[%s_CHARACTERS_SIZE / 2] __attribute__((aligned(4))) = {\n", symbol, upper);
	int n = 0;
	for (int i = 0; i < m->char_count; i++) {
		for (int k = m->chars[i].offset; k < character_end(m, i); k++, n++) {
			fprintf(f, "%s0x%04X", n % MESH_VALUES_PER_LINE == 0 ? (n > 0 ? ",\n\t" : "\t") : ", ",
				(unsigned)character_word(m, i, k));
		}
	}
	for (int k = 0; k < m->table_count * MESH_LOOKUP_COLORS; k++, n++) {
		fprintf(f, "%s0x%04X", n % MESH_VALUES_PER_LINE == 0 ? ",\n\t" : ", ", (unsigned)lookup_word(m, k));
	}
	fprintf(f, ",\n");
	fprintf(f, "};\n");
	if (m->palette_count > 0) {
		fprintf(f, "\n");
		fprintf(f, "const uint16_t %s_palette[%s_PALETTE_COLORS] __attribute__((aligned(4))) = {\n", symbol, upper);
		for (int i = 0; i < m->palette_count; i++) {
			fprintf(f, "%s0x%04X", i % MESH_VALUES_PER_LINE == 0 ? (i > 0 ? ",\n\t" : "\t") : ", ",
				(unsigned)m->palette[i]);
		}
		fprintf(f, ",\n");
		fprintf(f, "};\n");
	}
	fprintf(f, "\n");
	fprintf(f, "texture_t %s_textures[%s_TEXTURES] = {\n", symbol, upper);
	for (int i = 0; i < m->char_count; i++) {
		unsigned index, size;
		character_texture(m, i, &index, &size);
		fprintf(f, "\t{ .vram_index = 0x%04X, .size = 0x%04X },\n", index, size);
	}
	fprintf(f, "};\n");
}

// The levels' meshes, over the arrays of all of them, and the mesh_levels_t.
static void
write_levels(const Model *m, FILE *f, const char *symbol, const char *upper, int normals)
{
	fprintf(f, "\n");
	fprintf(f, "static const mesh_t %s_level_meshes[%s_LEVELS - 1] = {\n", symbol, upper);
	for (int l = 1; l < m->level_count; l++) {
		const Level *level = &m->levels[l];
		fprintf(f, "\t{\n");
		fprintf(f, "\t\t.points = %s_points,\n", symbol);
		fprintf(f, "\t\t.points_count = %d,\n", level->points);
		if (normals) {
			fprintf(f, "\t\t.normals = %s_normals,\n", symbol);
		} else {
			fprintf(f, "\t\t.normals = NULL,\n");
		}
		fprintf(f, "\t\t.polygons = &%s_polygons[%d],\n", symbol, level->first);
		fprintf(f, "\t\t.polygon_normals = &%s_polygon_normals[%d],\n", symbol, level->first);
		fprintf(f, "\t\t.attributes = &%s_attributes[%d],\n", symbol, level->first);
		fprintf(f, "\t\t.polygons_count = %d,\n", level->count);
		fprintf(f, "\t\t.bound = { .center = { %ld, %ld, %ld }, .radius = %ld },\n", (long)level->bound[0],
			(long)level->bound[1], (long)level->bound[2], (long)level->bound[3]);
		fprintf(f, "\t},\n");
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
	fprintf(f, "static const mesh_level_t %s_level_steps[%s_LEVELS] = {\n", symbol, upper);
	fprintf(f, "\t{ .mesh = &%s, .dots = %d },\n", symbol, m->levels[0].dots);
	for (int l = 1; l < m->level_count; l++) {
		fprintf(f, "\t{ .mesh = &%s_level_meshes[%d], .dots = %d },\n", symbol, l - 1, m->levels[l].dots);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
	fprintf(f, "const mesh_levels_t %s_levels = { .levels = %s_level_steps, .count = %s_LEVELS, .margin = %d };\n", symbol,
		symbol, upper, MESH_LEVEL_MARGIN);
}

// The numbers of the frames, count vectors each, in the type their bytes take.
static void
print_frames(const Model *m, FILE *f, const char *symbol, const char *upper, const char *what, const char *size,
	const int16_t *numbers, int count)
{
	fprintf(f, "static const int%d_t %s_frame_%s[%s_FRAMES][%s_%s][3] __attribute__((aligned(4))) = {\n", m->frame_bytes * 8,
		symbol, what, upper, upper, size);
	for (int frame = 0; frame < m->frame_count; frame++) {
		fprintf(f, "\t{ /* %d */\n", frame);
		for (int i = 0; i < count; i++, numbers += 3) {
			fprintf(f, "\t\t{ %d, %d, %d },\n", numbers[0], numbers[1], numbers[2]);
		}
		fprintf(f, "\t},\n");
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
}

// The arrays of a model animated by its points that come before its faces'.
static void
write_frames(const Model *m, FILE *f, const char *symbol, const char *upper)
{
	const Frames *frames = &m->frames;
	print_frames(m, f, symbol, upper, "points", "POINTS", frames->points, m->point_count);
	if (frames->normals) {
		print_frames(m, f, symbol, upper, "normals", "POINTS", frames->normals, m->point_count);
	}
	if (frames->faces) {
		print_frames(m, f, symbol, upper, "polygon_normals", "POLYGONS", frames->faces, m->face_count);
	}
	fprintf(f, "static const mesh_bound_t %s_frame_bounds[%s_FRAMES] = {\n", symbol, upper);
	for (int i = 0; i < m->frame_count; i++) {
		const int32_t *b = frames->bounds[i];
		fprintf(f, "\t{ .center = { %ld, %ld, %ld }, .radius = %ld },\n", (long)b[0], (long)b[1], (long)b[2], (long)b[3]);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
}

// And the model over them.
static void
write_frames_model(const Model *m, FILE *f, const char *symbol, const char *upper)
{
	const Frames *frames = &m->frames;
	const MeshFramesScale *scale = &frames->scale;
	fprintf(f, "const mesh_frames_t %s = {\n", symbol);
	fprintf(f, "\t.mesh = {\n");
	fprintf(f, "\t\t.points_count = %s_POINTS,\n", upper);
	fprintf(f, "\t\t.polygons = %s_polygons,\n", symbol);
	fprintf(f, "\t\t.attributes = %s_attributes,\n", symbol);
	fprintf(f, "\t\t.polygons_count = %s_POLYGONS\n", upper);
	fprintf(f, "\t},\n");
	fprintf(f, "\t.points = %s_frame_points,\n", symbol);
	if (frames->normals) {
		fprintf(f, "\t.normals = %s_frame_normals,\n", symbol);
	}
	if (frames->faces) {
		fprintf(f, "\t.polygon_normals = %s_frame_polygon_normals,\n", symbol);
	}
	fprintf(f, "\t.bounds = %s_frame_bounds,\n", symbol);
	fprintf(f, "\t.offset = { %ld, %ld, %ld },\n", (long)scale->offset[0], (long)scale->offset[1], (long)scale->offset[2]);
	fprintf(f, "\t.step = { %ld, %ld, %ld },\n", (long)scale->step[0], (long)scale->step[1], (long)scale->step[2]);
	fprintf(f, "\t.count = %s_FRAMES,\n", upper);
	fprintf(f, "\t.bytes = %d\n", scale->bytes);
	fprintf(f, "};\n");
}

static int
write_source(const Model *m, const char *out_c, const char *in_base, const char *h_base, const char *symbol,
	const char *upper, const int32_t *points, const int32_t *normals, const int32_t *polygon_normals,
	const int32_t *bound)
{
	FILE *f = open_or_fail(out_c);
	if (!f) {
		return 1;
	}
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n", in_base, MODEL_FORMAT);
	fprintf(f, "#include \"%s\"\n", h_base);
	fprintf(f, "\n");
	// Janus's static_assert takes the condition alone (assert.h, as libmic3d's types.h uses it), so the
	// reason goes on the line above, where the compiler's error points.
	fprintf(f, "/* More points than libmic3d transforms in a render call (CONFIG_MIC3D_POINTS_COUNT) fail here. */\n");
	fprintf(f, "static_assert(%s_POINTS <= CONFIG_MIC3D_POINTS_COUNT);\n", upper);
	fprintf(f, "\n");
	if (m->frame_count > 0) {
		write_frames(m, f, symbol, upper);
	} else {
		print_vectors(f, symbol, upper, "points", "POINTS", points, m->point_count);
		if (normals) {
			print_vectors(f, symbol, upper, "normals", "POINTS", normals, m->point_count);
		}
	}
	fprintf(f, "const polygon_t %s_polygons[%s_%s] __attribute__((aligned(4))) = {\n", symbol, upper, polygons_size(m));
	for (int i = 0; i < m->face_count; i++) {
		const uint16_t *c = m->faces[i].corners;
		fprintf(f, "\t{ .flags = { .sort_type = %s, .plane_type = %s, .use_texture = %s }, .indices = { .p = { %u, %u, %u, %u } } },\n",
			mesh_sort_types[m->faces[i].sort], MESH_PLANE_TYPE, m->faces[i].textured ? "true" : "false",
			(unsigned)c[0], (unsigned)c[1], (unsigned)c[2], (unsigned)c[3]);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
	if (m->frame_count == 0) {
		print_vectors(f, symbol, upper, "polygon_normals", polygons_size(m), polygon_normals, m->face_count);
	}
	fprintf(f, "%sattribute_t %s_attributes[%s_%s] __attribute__((aligned(4))) = {\n",
		attributes_placed(m) ? "" : "const ", symbol, upper, polygons_size(m));
	for (int i = 0; i < m->face_count; i++) {
		const Face *face = &m->faces[i];
		fprintf(f, "\t{ .control = { .raw = 0x%04X }, .draw_mode = { .raw = 0x%04X }, .palette_data = { .raw = 0x%04X }, .texture_slot = %d, .shading_slot = %d },\n",
			(unsigned)face->ctrl, (unsigned)face->pmod, (unsigned)face->colr, face->slot,
			face->gouraud > 0 ? face->gouraud : 0);
	}
	fprintf(f, "};\n");
	fprintf(f, "\n");
	if (m->frame_count > 0) {
		write_frames_model(m, f, symbol, upper);
	} else {
		fprintf(f, "const mesh_t %s = {\n", symbol);
		fprintf(f, "\t.points = %s_points,\n", symbol);
		fprintf(f, "\t.points_count = %s_POINTS,\n", upper);
		if (normals) {
			fprintf(f, "\t.normals = %s_normals,\n", symbol);
		} else {
			fprintf(f, "\t.normals = NULL,\n");
		}
		fprintf(f, "\t.polygons = %s_polygons,\n", symbol);
		fprintf(f, "\t.polygon_normals = %s_polygon_normals,\n", symbol);
		fprintf(f, "\t.attributes = %s_attributes,\n", symbol);
		fprintf(f, "\t.polygons_count = %s_POLYGONS,\n", upper);
		fprintf(f, "\t.bound = { .center = { %ld, %ld, %ld }, .radius = %ld },\n", (long)bound[0], (long)bound[1],
			(long)bound[2], (long)bound[3]);
		fprintf(f, "};\n");
	}
	if (m->level_count > 0) {
		write_levels(m, f, symbol, upper, normals != NULL);
	}
	write_fixed(m, f, symbol);
	if (m->gouraud_count > 0) {
		fprintf(f, "\n");
		fprintf(f, "const vdp1_gouraud_table_t %s_gourauds[%s_GOURAUDS] = {\n", symbol, upper);
		for (int i = 0; i < m->gouraud_count; i++) {
			const uint16_t *e = m->gourauds[i];
			fprintf(f, "\t{ .colors = { { .raw = 0x%04X }, { .raw = 0x%04X }, { .raw = 0x%04X }, { .raw = 0x%04X } } },\n",
				(unsigned)e[0], (unsigned)e[1], (unsigned)e[2], (unsigned)e[3]);
		}
		fprintf(f, "};\n");
	}
	if (m->char_count > 0) {
		write_characters(m, f, symbol, upper);
	}
	for (int g = 0; g < m->group_count; g++) {
		const Group *group = &m->groups[g];
		fprintf(f, "\n");
		fprintf(f, "const lamp_table_t %s_lamps_%s[%d] = {\n", symbol, group->name, group->count);
		for (int t = group->first; t < group->first + group->count; t++) {
			fprintf(f, "\t{ .vram_index = 0x%04X, .light = { .raw = 0x%04X }, .colors = {", table_index(m, t),
				(unsigned)m->tables[t].light);
			for (int k = 0; k < MESH_LOOKUP_COLORS; k++) {
				fprintf(f, "%s{ .raw = 0x%04X }", k % MESH_VALUES_PER_LINE == 0 ? (k > 0 ? ",\n\t\t" : "\n\t\t") : ", ",
					(unsigned)m->tables[t].words[k]);
			}
			fprintf(f, " } },\n");
		}
		fprintf(f, "};\n");
	}
	return close_or_fail(f, out_c);
}

// A path as a make rule takes it, which is how Ninja reads a depfile too: forward slashes, a space or a
// "#" kept in the name with a backslash (unescaped, they end the name or start a comment), "$" doubled.
void
model_dep_path(FILE *f, const char *path)
{
	for (const char *p = path; *p != '\0'; p++) {
		if (*p == '\\') {
			fputc('/', f);
		} else if (*p == ' ' || *p == '#') {
			fputc('\\', f);
			fputc(*p, f);
		} else if (*p == '$') {
			fputs("$$", f);
		} else {
			fputc(*p, f);
		}
	}
}

static int
write_depfile(const Model *m, const char *depfile, const char *out_c)
{
	FILE *f = open_or_fail(depfile);
	if (!f) {
		return 1;
	}
	model_dep_path(f, out_c);
	fputc(':', f);
	for (int i = 0; i < m->dep_count; i++) {
		fputc(' ', f);
		model_dep_path(f, m->deps[i]);
	}
	fputc('\n', f);
	return close_or_fail(f, depfile);
}

static void
model_free(Model *m)
{
	free(m->v);
	free(m->v_joint);
	free(m->vn);
	free(m->vt);
	for (int i = 0; i < m->picture_count; i++) {
		free(m->pictures[i].path);
		free(m->pictures[i].words);
		free(m->pictures[i].rgba);
	}
	free(m->pictures);
	free(m->bakes);
	for (int i = 0; i < m->char_count; i++) {
		free(m->chars[i].dots);
	}
	free(m->chars);
	free(m->tables);
	free(m->gourauds);
	free(m->first);
	free(m->points);
	free(m->faces);
	for (int i = 0; i < m->material_count; i++) {
		free(m->materials[i].name);
	}
	free(m->materials);
	for (int i = 0; i < m->dep_count; i++) {
		free(m->deps[i]);
	}
	free(m->deps);
	free(m->frame_v);
	free(m->frame_vn);
	free(m->frames.points);
	free(m->frames.normals);
	free(m->frames.faces);
	free(m->frames.bounds);
	free(m->ring);
	free(m->doc_v);
	for (int i = 0; i < m->fixed_count; i++) {
		free(m->fixed[i].list.faces);
		free(m->fixed[i].colors);
	}
	free(m->fixed);
	free(m->views);
	free(m->views_fixed);
	mesh_cost_free(&m->cost);
	free(m->read);
}

// Takes one material's value from an option; NULL, or why it can't: value is -1 for a name that is none of the option's.
static const char *
option_material(MaterialOptions *options, const char *material, int value, const char *no_value)
{
	for (int k = 0; k < options->count; k++) {
		if (strcmp(options->items[k].material, material) == 0) {
			return "names a material twice";
		}
	}
	if (material[0] == '\0') {
		return "names no material";
	}
	if (value < 0) {
		return no_value;
	}
	MaterialOption *item = &options->items[options->count++];
	item->material = material;
	item->value = value;
	return NULL;
}

// Counts of faces with commas between, each 1 or more and less than the one before; NULL, or why they aren't.
static const char *
option_counts(const char *s, int *counts, int *count)
{
	static const char *const why = "is a list of counts of faces, each 1 or more and less than the one before, with commas between";
	*count = 0;
	for (;;) {
		int value = 0;
		int digits = 0;
		for (; *s >= '0' && *s <= '9' && value <= MESH_POINTS_MAX; s++, digits++) {
			value = value * 10 + (*s - '0');
		}
		if (digits == 0 || value < 1 || value > MESH_POINTS_MAX || (*s != ',' && *s != '\0')
			|| (*count > 0 && value >= counts[*count - 1])) {
			return why;
		}
		// The model is a level too.
		if (*count == MESH_LEVELS_MAX - 1) {
			return "is of more levels than libmic3d's mesh_levels_t holds";
		}
		counts[(*count)++] = value;
		if (*s++ == '\0') {
			return NULL;
		}
	}
}

// Every material the options name is one of the model's: a misspelt one would do nothing.
static int
options_check(const MaterialOptions *options, const char *path)
{
	for (int i = 0; i < options->count; i++) {
		if (!options->items[i].found) {
			fprintf(stderr, "satasset: %s: %s names '%s', and the model has no material of that name\n", path,
				options->option, options->items[i].material);
			return 1;
		}
	}
	return 0;
}

// --frame-normals' value, -1 for a name that is none of its.
static int
frame_normals_of(const char *name)
{
	static const char *const names[] = { "none", "points", "faces", "all" };
	for (int i = MESH_FRAME_NORMALS_NONE; i <= MESH_FRAME_NORMALS_ALL; i++) {
		if (strcmp(names[i], name) == 0) {
			return i;
		}
	}
	return -1;
}

// What of a model animated by its points can't be asked for together, or without it: NULL, or why, and *option is the one it
// is about. detail and still are the last option given of the ones only an animated model has, and only a still one, or NULL.
static const char *
frame_options_check(const char **option, const char *input, int files, const char *animation, int animation_frames,
	const char *detail, const char *still)
{
	if (animation && files) {
		*option = "--animation";
		return "is one file's: --frame gives a file a frame";
	}
	if (animation && kind_of(input) == KIND_OBJ) {
		*option = "--animation";
		return "is read from a glTF or a COLLADA file: of an OBJ, export a file a frame and give them with --frame";
	}
	if (animation_frames && !animation) {
		*option = "--animation-frames";
		return "is for --animation's";
	}
	if (detail && !animation && !files) {
		*option = detail;
		return "is for a model animated by its points, --frame's or --animation's";
	}
	if (still && (animation || files)) {
		*option = still;
		return "is for a still model: a frame's light, or its levels, would be another's";
	}
	return NULL;
}

// What the model costs (#1050): its memory, and with --view each frame's drawing.
static void
cost_make(Model *m, const int32_t *points, const int32_t *normals, const int32_t *polygon_normals)
{
	MeshCost *cost = &m->cost;
	cost->points = m->level_count > 0 ? m->levels[0].points : m->point_count;
	cost->faces = finest_count(m);
	cost->frame_count = m->frame_count > 0 ? m->frame_count : 1;
	cost->viewed = m->views != NULL;
	cost->fixed = m->fixed != NULL;
	cost->lights = m->view.light_count;
	// The arrays are the C file's too, so the file for the disc is measured whether it is written or not
	char lamps_names[LAMP_GROUPS_MAX][sizeof("lamps_") + LAMP_GROUP_NAME];
	disc_arrays(m, lamps_names, points, normals, polygon_normals);
	cost->data_bytes = (long)disc_size() + (m->fixed ? m->fixed_count * MESH_FIXED_LIST_BYTES : 0);
	disc_drop();
	cost->vectors_bytes = m->frame_count > 0 ? (long)frame_vectors(m) * MESH_VECTOR_BYTES : 0;
	cost->vram_bytes = (long)characters_words(m) * MESH_CHAR_WORD + (long)m->gouraud_count * MESH_GOURAUD_BYTES;
	cost->cram_bytes = (long)m->palette_count * MESH_CHAR_WORD;
	cost->frames = (MeshCostFrame *)calloc((size_t)cost->frame_count, sizeof(MeshCostFrame));
	if (!cost->frames) {
		die_memory();
	}
	for (int f = 0; cost->viewed && f < cost->frame_count; f++) {
		int worked = m->frame_count > 0;
		mesh_cost_frame(cost, f, &m->views[f], m->fixed ? &m->views_fixed[f] : NULL, worked ? cost->points : 0,
			worked && m->frames.faces && cost->lights > 0 ? cost->faces : 0);
	}
	mesh_cost_worst(cost);
	if (cost->viewed) {
		cost->commands_bytes = (long)mesh_cost_way(cost, cost->worst_commands)->commands_most * MESH_COMMAND_BYTES;
	}
}

// ---------- The sheet of pictures (#1051) ----------

// The faces as they are read and decided (#1049), before they are paired, merged and shaded, each vertex by its place in the frames' v.
static void
faces_keep(Model *m)
{
	m->read = (Face *)malloc((size_t)m->face_count * sizeof(Face));
	if (!m->read) {
		die_memory();
	}
	memcpy(m->read, m->faces, (size_t)m->face_count * sizeof(Face));
	m->read_count = m->face_count;
	for (int f = 0; f < m->read_count; f++) {
		for (int k = 0; k < MESH_CORNERS; k++) {
			m->read[f].vertices[k] = m->points[m->read[f].corners[k]].v;
		}
	}
}

// A polygon's light, from its corners' places: AC over BD, as polygon_normals_fix16.
static uint16_t
face_lit(const Model *m, const double (*at)[3], uint16_t color)
{
	double n[3], length = 0.0;
	int32_t normal[3];
	for (int k = 0; k < 3; k++) {
		int i = (k + 1) % 3, j = (k + 2) % 3;
		n[k] = (at[2][i] - at[0][i]) * (at[3][j] - at[1][j]) - (at[2][j] - at[0][j]) * (at[3][i] - at[1][i]);
		length += n[k] * n[k];
	}
	length = sqrt(length);
	for (int k = 0; k < 3; k++) {
		normal[k] = length > 0.0 ? (int32_t)floor(n[k] / length * FIX16_ONE + 0.5) : 0;
	}
	return mesh_view_shade(&m->view, normal, color);
}

// The model as its file has it, in frame f.
static MeshSheetFace *
sheet_read(const Model *m, int f)
{
	MeshSheetFace *faces = (MeshSheetFace *)calloc((size_t)m->read_count, sizeof(MeshSheetFace));
	if (!faces) {
		die_memory();
	}
	const Vec3 *v = m->frame_count > 0 ? m->frame_v + (size_t)f * (size_t)m->v_count : m->v;
	for (int i = 0; i < m->read_count; i++) {
		const Face *face = &m->read[i];
		MeshSheetFace *to = &faces[i];
		const Material *material = face->material >= 0 ? &m->materials[face->material] : NULL;
		double at[MESH_CORNERS][3];
		to->count = face->count;
		for (int k = 0; k < MESH_CORNERS; k++) {
			const Vec3 *p = &v[face->vertices[k]];
			at[k][0] = p->x;
			at[k][1] = p->y;
			at[k][2] = p->z;
			mesh_view_project(&m->view, &m->views[f], at[k], to->corners[k]);
		}
		if (material && material->picture >= 0) {
			const Picture *picture = &m->pictures[material->picture];
			to->words = picture->words;
			to->w = picture->w;
			to->h = picture->h;
			to->lit = 1;
			for (int k = 0; k < MESH_CORNERS; k++) {
				const Vec2 *t = &m->vt[face->vts[k]];
				double light[3];
				for (int c = 0; c < 3; c++) {
					light[c] = light_channel(face->shade[k], c);
				}
				to->coords[k][0] = t->u * picture->w;
				to->coords[k][1] = (1.0 - t->v) * picture->h;
				to->colors[k] = color_word(light);
			}
		} else {
			for (int k = 0; k < MESH_CORNERS; k++) {
				to->colors[k] = face_lit(m, (const double (*)[3])at, (uint16_t)face->shade[k]);
			}
		}
	}
	return faces;
}

// Character i's dots as colours, 0 one that isn't drawn, through table t when it has one.
static uint16_t *
character_colors(const Model *m, int i, int t)
{
	const Character *c = &m->chars[i];
	const Picture *picture = &m->pictures[c->picture];
	uint16_t *words = (uint16_t *)malloc((size_t)c->w * (size_t)c->h * sizeof(uint16_t));
	if (!words) {
		die_memory();
	}
	for (int d = 0; d < c->w * c->h; d++) {
		if (c->colors == MESH_COLORS_RGB) {
			words[d] = picture->words[(size_t)(c->y + d / c->w) * (size_t)picture->w + (size_t)(c->x + d % c->w)];
		} else {
			const uint16_t *table = c->colors == MESH_COLORS_LOOKUP ? m->tables[t].words : m->palette;
			int none = c->dots[d] == 0 && (c->colors != MESH_COLORS_LOOKUP || c->transparent);
			words[d] = none ? 0 : table[c->dots[d]] | RGB1555_ALPHA;
		}
	}
	return words;
}

// The converted model in frame f, of points, a face as its command table has it: characters are every one's colours.
static MeshSheetFace *
sheet_converted(const Model *m, int f, const int32_t *points, uint16_t *const *characters)
{
	int count = finest_count(m);
	MeshSheetFace *faces = (MeshSheetFace *)calloc((size_t)count, sizeof(MeshSheetFace));
	if (!faces) {
		die_memory();
	}
	for (int i = 0; i < count; i++) {
		const Face *face = &m->faces[i];
		MeshSheetFace *to = &faces[i];
		double at[MESH_CORNERS][3];
		to->count = MESH_CORNERS;
		for (int k = 0; k < MESH_CORNERS; k++) {
			for (int c = 0; c < 3; c++) {
				at[k][c] = points[face->corners[k] * 3 + c] / FIX16_ONE;
			}
			mesh_view_project(&m->view, &m->views[f], at[k], to->corners[k]);
		}
		if (face->textured) {
			const Character *c = &m->chars[face->slot];
			// A lit table's or a group's (their words at every level lit, the picture's own).
			int table = c->colors == MESH_COLORS_LOOKUP
				? (face->colr * MESH_SRCA_UNIT / MESH_CHAR_WORD - m->char_words) / MESH_LOOKUP_COLORS : c->table;
			to->words = table == c->table ? characters[face->slot] : character_colors(m, face->slot, table);
			to->w = c->w;
			to->h = c->h;
			for (int k = 0; k < MESH_CORNERS; k++) {
				int right = (k == 1 || k == 2) != ((face->ctrl & MESH_CTRL_FLIP_H) != 0);
				int low = (k >= 2) != ((face->ctrl & MESH_CTRL_FLIP_V) != 0);
				to->coords[k][0] = right ? c->w : 0;
				to->coords[k][1] = low ? c->h : 0;
			}
		} else {
			to->colors[0] = face_lit(m, (const double (*)[3])at, face->colr);
		}
		if (face->gouraud >= 0) {
			to->gouraud = 1;
			memcpy(to->entries, m->gourauds[face->gouraud], sizeof(to->entries));
		}
	}
	return faces;
}

typedef struct {
	int depth, face;
} SheetSort;

// The far ones first, and of a sort list the last put in it (sdk/janus/libmic3d/sort.h).
static int
sheet_sort_compare(const void *a, const void *b)
{
	const SheetSort *left = (const SheetSort *)a, *right = (const SheetSort *)b;
	return left->depth != right->depth ? (left->depth < right->depth ? 1 : -1) : (left->face < right->face ? 1 : -1);
}

// The faces libmic3d draws, in its order (_face_backface_cull_test, _face_depth_calculate). Returns how many.
static int
sheet_order(const Model *m, const MeshSheetFace *faces, int *order)
{
	int count = finest_count(m), drawn = 0;
	double far = m->view.screen * (1 << far_level(m));
	SheetSort *sort = (SheetSort *)malloc((size_t)count * sizeof(SheetSort));
	if (!sort) {
		die_memory();
	}
	for (int f = 0; f < count; f++) {
		int c[MESH_CORNERS][2], list[MESH_CORNERS];
		for (int k = 0; k < MESH_CORNERS; k++) {
			c[k][0] = (int)floor(faces[f].corners[k][0]);
			c[k][1] = (int)floor(faces[f].corners[k][1]);
			list[k] = (int)(faces[f].corners[k][2] * (SHEET_SORT_LISTS - 1) / far);
		}
		if ((c[2][0] - c[0][0]) * (c[3][1] - c[1][1]) >= (c[2][1] - c[0][1]) * (c[3][0] - c[1][0])) {
			continue;
		}
		int least = list[0], most = list[0];
		for (int k = 1; k < MESH_CORNERS; k++) {
			least = list[k] < least ? list[k] : least;
			most = list[k] > most ? list[k] : most;
		}
		const char *type = mesh_sort_types[m->faces[f].sort];
		sort[drawn].depth = strcmp(type, "SORT_TYPE_MIN") == 0 ? least : strcmp(type, "SORT_TYPE_MAX") == 0 ? most
			: (list[0] + list[2]) / 2;
		sort[drawn++].face = f;
	}
	qsort(sort, (size_t)drawn, sizeof(SheetSort), sheet_sort_compare);
	for (int i = 0; i < drawn; i++) {
		order[i] = sort[i].face;
	}
	free(sort);
	return drawn;
}

// The frames shown: evenly from the first, and the one that takes the VDP1 longest among them. Returns how many.
static int
sheet_frames(const Model *m, int *frames)
{
	int count = m->cost.frame_count, rows = count < SHEET_ROWS ? count : SHEET_ROWS, near = 0;
	for (int i = 0; i < rows; i++) {
		frames[i] = i * count / rows;
		near = frames[i] <= m->cost.worst_vdp1 ? i : near;
	}
	frames[near] = m->cost.worst_vdp1;
	return rows;
}

// The model as its file has it, drawn libmic3d's usual way, and from its list: a column each, a row a frame.
static int
sheet_make(const Model *m, const char *path, const char *input, const int32_t *points)
{
	int frames[SHEET_ROWS];
	int rows = sheet_frames(m, frames), count = finest_count(m), columns = m->fixed ? 3 : 2;
	MeshSheetFace *read[SHEET_ROWS], *made[SHEET_ROWS];
	uint16_t **characters = (uint16_t **)calloc((size_t)m->char_count + 1, sizeof(uint16_t *));
	int32_t *own = (int32_t *)malloc((size_t)m->point_count * 3 * sizeof(int32_t));
	int *order = (int *)malloc((size_t)count * sizeof(int));
	if (!characters || !own || !order) {
		die_memory();
	}
	for (int i = 0; i < m->char_count; i++) {
		characters[i] = character_colors(m, i, m->chars[i].table);
	}
	double least[2] = { 1e9, 1e9 }, most[2] = { -1e9, -1e9 };
	for (int r = 0; r < rows; r++) {
		if (!points) {
			frame_points(m, frames[r], own);
		}
		read[r] = sheet_read(m, frames[r]);
		made[r] = sheet_converted(m, frames[r], points ? points : own, characters);
		for (int f = 0; f < m->read_count * MESH_CORNERS; f++) {
			for (int k = 0; k < 2; k++) {
				double at = read[r][f / MESH_CORNERS].corners[f % MESH_CORNERS][k];
				least[k] = at < least[k] ? at : least[k];
				most[k] = at > most[k] ? at : most[k];
			}
		}
	}
	int from[2], size[2];
	for (int k = 0; k < 2; k++) {
		double edge = k ? SHEET_MOST_Y : SHEET_MOST_X;
		int first = (int)floor(fmax(least[k], -edge)) - SHEET_ROOM;
		int last = (int)ceil(fmin(most[k], edge)) + SHEET_ROOM;
		from[k] = first;
		size[k] = last - first > SHEET_ROOM ? last - first : SHEET_ROOM;
	}
	MeshSheet sheet;
	mesh_sheet_new(&sheet, columns, rows, from[0], from[1], size[0], size[1]);
	for (int r = 0; r < rows; r++) {
		mesh_sheet_exact(&sheet, 0, r, read[r], m->read_count);
		int drawn = sheet_order(m, made[r], order);
		mesh_sheet_drawn(&sheet, 1, r, made[r], order, drawn);
		if (m->fixed) {
			const FixedList *fixed = &m->fixed[frames[r]];
			for (int i = 0; i < fixed->list.count; i++) {
				if (!m->faces[fixed->list.faces[i]].textured) {
					made[r][fixed->list.faces[i]].colors[0] = fixed->colors[i];
				}
			}
			mesh_sheet_drawn(&sheet, 2, r, made[r], fixed->list.faces, fixed->list.count);
		}
	}
	int failed = mesh_sheet_write(&sheet, path);
	if (!failed) {
		printf("satasset: %s: %s: the model as its file has it%s, drawn libmic3d's usual way%s, a row for each of its frames", input, path,
			m->decided ? " with its decisions" : "", m->fixed ? ", and from its list" : "");
		for (int r = 0; r < rows; r++) {
			printf(" %d", frames[r]);
			if (m->fixed) {
				printf(" (%ld dots of the list's not the usual way's)", mesh_sheet_apart(&sheet, r, 1, 2));
			}
		}
		printf("\n");
	}
	mesh_sheet_free(&sheet);
	for (int r = 0; r < rows; r++) {
		for (int f = 0; f < count; f++) {
			if (m->faces[f].textured && made[r][f].words != characters[m->faces[f].slot]) {
				free((void *)made[r][f].words);
			}
		}
		free(read[r]);
		free(made[r]);
	}
	for (int i = 0; i < m->char_count; i++) {
		free(characters[i]);
	}
	free(characters);
	free(own);
	free(order);
	return failed;
}

// The model as it is now, before its light is worked out, for what changes it or shows it.
static void
model_doc(const Model *m, MeshDoc *doc)
{
	int frames = m->frame_count > 0 ? m->frame_count : 1;
	mesh_doc_init(doc, frames, m->normals == 1);
	for (int i = 0; i < m->v_count; i++) {
		(void)mesh_doc_vertex_add(doc);
		for (int f = 0; f < frames; f++) {
			const Vec3 *v = f > 0 ? &m->frame_v[(size_t)f * (size_t)m->v_count + (size_t)i] : &m->v[i];
			double *to = mesh_doc_v(doc, i, f);
			to[0] = v->x;
			to[1] = v->y;
			to[2] = v->z;
		}
	}
	for (int i = 0; i < m->vn_count; i++) {
		(void)mesh_doc_normal_add(doc);
		for (int f = 0; f < frames; f++) {
			const Vec3 *n = f > 0 ? &m->frame_vn[(size_t)f * (size_t)m->vn_count + (size_t)i] : &m->vn[i];
			double *to = mesh_doc_vn(doc, i, f);
			to[0] = n->x;
			to[1] = n->y;
			to[2] = n->z;
		}
	}
	for (int i = 0; i < m->material_count; i++) {
		int added = mesh_doc_material_add(doc, m->materials[i].name, m->materials[i].rgb, m->materials[i].picture);
		if (m->materials[i].picture >= 0) {
			doc->materials[added].width = m->pictures[m->materials[i].picture].w;
			doc->materials[added].height = m->pictures[m->materials[i].picture].h;
		}
	}
	for (int f = 0; f < m->face_count; f++) {
		const Face *face = &m->faces[f];
		MeshDocFace *to = mesh_doc_face_add(doc);
		int textured = face->material >= 0 && m->materials[face->material].picture >= 0;
		to->count = face->count;
		to->material = face->material;
		to->source = face->source;
		to->origin = f;
		for (int k = 0; k < MESH_CORNERS; k++) {
			const Point *point = &m->points[face->corners[k]];
			to->corners[k] = point->v;
			to->normals[k] = point->vn;
			to->light[k] = face->shade[k];
			const Vec2 *t = textured && k < face->count ? &m->vt[face->vts[k]] : NULL;
			to->uv[k][0] = t ? t->u : 0.0;
			to->uv[k][1] = t ? t->v : 0.0;
		}
	}
}

// The decided model back into the reader's, before its light is worked out: the same faces in the same order, their points
// numbered again.
static int
model_decide(Model *m, const MeshDoc *doc, const char *path)
{
	int frames = doc->frames;
	if (doc->face_count == 0) {
		fprintf(stderr, "satasset: %s: its decisions leave no face\n", path);
		return 1;
	}
	for (int i = 0; i < doc->material_count; i++) {
		const MeshDocMaterial *from = &doc->materials[i];
		int added = i >= m->material_count;
		if (added) {
			grow((void **)&m->materials, &m->material_cap, m->material_count, sizeof(Material));
			m->materials[m->material_count++].name = copy_string(from->name);
		}
		// The word of a colour nobody changed is the reader's: an OBJ's material with no Kd has one of its own.
		if (added || memcmp(m->materials[i].rgb, from->rgb, sizeof(from->rgb)) != 0) {
			m->materials[i].color = color_word(from->rgb);
		}
		memcpy(m->materials[i].rgb, from->rgb, sizeof(from->rgb));
		m->materials[i].picture = from->picture;
	}
	// A point is a vertex with a normal, numbered as the faces come to it, as the OBJ's reader does. An animated model has a
	// vertex of its own for each, as frames_read leaves them: made below, once the points are known.
	free(m->v);
	free(m->v_joint);
	free(m->vn);
	free(m->first);
	free(m->points);
	free(m->faces);
	free(m->frame_v);
	free(m->frame_vn);
	m->frame_v = m->frame_vn = NULL;
	m->points = NULL;
	m->faces = NULL;
	m->point_count = m->point_cap = m->face_count = m->face_cap = 0;
	m->v = (Vec3 *)malloc(((size_t)doc->v_count + 1) * sizeof(Vec3));
	m->vn = (Vec3 *)malloc(((size_t)doc->vn_count + 1) * sizeof(Vec3));
	m->first = (int *)malloc(((size_t)doc->v_count + 1) * sizeof(int));
	if (!m->v || !m->vn || !m->first) {
		die_memory();
	}
	m->v_count = doc->v_count;
	m->vn_count = doc->vn_count;
	m->v_cap = m->first_cap = doc->v_count + 1;
	m->vn_cap = doc->vn_count + 1;
	for (int i = 0; i < doc->v_count; i++) {
		memcpy(&m->v[i], mesh_doc_v(doc, i, 0), sizeof(Vec3));
		m->first[i] = -1;
	}
	for (int i = 0; i < doc->vn_count; i++) {
		memcpy(&m->vn[i], mesh_doc_vn(doc, i, 0), sizeof(Vec3));
	}
	for (int f = 0; f < doc->face_count; f++) {
		const MeshDocFace *from = &doc->faces[f];
		grow((void **)&m->faces, &m->face_cap, m->face_count, sizeof(Face));
		Face *face = &m->faces[m->face_count++];
		memset(face, 0, sizeof(*face));
		face->count = from->count;
		face->material = from->material;
		face->source = from->source;
		face->gouraud = -1;
		face->fixed = from->fixed;
		face->limit = from->warp;
		int textured = from->material >= 0 && doc->materials[from->material].picture >= 0;
		for (int k = 0; k < MESH_CORNERS; k++) {
			int c = k < from->count ? k : from->count - 1;
			int p = point_of(m, from->corners[c], from->normals[c]);
			if (p >= MESH_POINTS_MAX) {
				fprintf(stderr, "satasset: %s: more points than polygon_t's 16-bit indices reach\n", path);
				return 1;
			}
			face->corners[k] = (uint16_t)p;
			face->shade[k] = from->light[c];
			face->vts[k] = -1;
			if (textured && k < from->count) {
				grow((void **)&m->vt, &m->vt_cap, m->vt_count, sizeof(Vec2));
				m->vt[m->vt_count].u = from->uv[k][0];
				m->vt[m->vt_count].v = from->uv[k][1];
				face->vts[k] = m->vt_count++;
			}
		}
		(void)face_fields(m, NULL, face);
	}
	if (m->frame_count == 0) {
		return 0;
	}
	size_t points = (size_t)m->point_count;
	m->frame_v = (Vec3 *)malloc((size_t)frames * points * sizeof(Vec3));
	m->frame_vn = doc->has_normals ? (Vec3 *)malloc((size_t)frames * points * sizeof(Vec3)) : NULL;
	m->doc_v = (int *)malloc(points * sizeof(int));
	free(m->v);
	free(m->v_joint);
	free(m->vn);
	m->v = (Vec3 *)malloc(points * sizeof(Vec3));
	m->vn = doc->has_normals ? (Vec3 *)malloc(points * sizeof(Vec3)) : NULL;
	if (!m->frame_v || !m->doc_v || !m->v || (doc->has_normals && (!m->frame_vn || !m->vn))) {
		die_memory();
	}
	for (size_t p = 0; p < points; p++) {
		Point *point = &m->points[p];
		for (int f = 0; f < frames; f++) {
			memcpy(&m->frame_v[(size_t)f * points + p], mesh_doc_v(doc, point->v, f), sizeof(Vec3));
			if (doc->has_normals) {
				memcpy(&m->frame_vn[(size_t)f * points + p], mesh_doc_vn(doc, point->vn, f), sizeof(Vec3));
			}
		}
		m->doc_v[p] = point->v;
		point->v = (int)p;
		point->vn = doc->has_normals ? (int)p : -1;
		point->next = -1;
	}
	memcpy(m->v, m->frame_v, points * sizeof(Vec3));
	if (doc->has_normals) {
		memcpy(m->vn, m->frame_vn, points * sizeof(Vec3));
	}
	m->v_cap = m->v_count = m->point_count;
	m->vn_cap = m->vn_count = doc->has_normals ? m->point_count : 0;
	return 0;
}

// Applies the decisions to the model, and says which of them the model no longer has a place for.
static int
decisions_take(Model *m, MeshDecisions *decisions, const char *path, const char *input, MeshDoc *doc)
{
	mesh_decisions_apply(decisions, doc);
	for (int i = 0; i < decisions->count; i++) {
		const MeshDecision *item = &decisions->items[i];
		if (!item->fits) {
			fprintf(stderr, "satasset: %s:%d: '%s' no longer fits the model, and isn't applied: %s\n", path, item->line, item->text,
				item->why);
		}
	}
	printf("satasset: %s: %d decisions, %d applied\n", path, decisions->count, decisions->count - decisions->unfit);
	return model_decide(m, doc, input);
}

// Memory of the size for a run's numbers, which are one at least.
static void *
run_new(size_t count, size_t size)
{
	void *p = calloc(count + 1, size);
	if (!p) {
		die_memory();
	}
	return p;
}

// The mesh into what a caller has of it: points a still model's, NULL for one animated by its points.
static void
run_fill(const Model *m, const int32_t *points, ModelRun *run)
{
	int animated = m->frame_count > 0;
	run->frames = animated ? m->frame_count : 1;
	run->point_count = m->point_count;
	size_t numbers = (size_t)run->frames * (size_t)m->point_count * 3;
	run->points = (int32_t *)run_new(numbers, sizeof(int32_t));
	for (size_t i = 0; i < numbers; i++) {
		run->points[i] = animated ? mesh_frames_unpack(&m->frames.scale, (int)(i % 3), m->frames.points[i]) : points[i];
	}
	run->vertices = (int *)run_new((size_t)m->point_count, sizeof(int));
	for (int i = 0; i < m->point_count; i++) {
		run->vertices[i] = m->doc_v ? m->doc_v[m->points[i].v] : m->points[i].v;
	}
	if (m->skin) {
		run->joints = (int *)run_new((size_t)m->point_count, sizeof(int));
		run->lost = (double *)run_new((size_t)m->point_count, sizeof(double));
		for (int i = 0; i < m->point_count; i++) {
			run->joints[i] = m->points[i].joint;
			run->lost[i] = m->points[i].lost;
		}
	}
	run->face_count = finest_count(m);
	run->faces = (ModelRunFace *)run_new((size_t)run->face_count, sizeof(ModelRunFace));
	run->parts = (int *)run_new((size_t)(m->ring_count > run->face_count ? m->ring_count : run->face_count), sizeof(int));
	for (int f = 0; f < run->face_count; f++) {
		const Face *face = &m->faces[f];
		ModelRunFace *to = &run->faces[f];
		memcpy(to->corners, face->corners, sizeof(to->corners));
		to->ctrl = face->ctrl;
		to->pmod = face->pmod;
		to->colr = face->colr;
		to->slot = face->textured ? face->slot : -1;
		to->sort = face->sort;
		to->gouraud = face->gouraud;
		to->count = face->count;
		to->material = face->material;
		to->problem = face->problem;
		to->why = face->why;
		to->first_part = run->part_count;
		// Without mesh_opt.c the faces are the model's own, one each.
		int ringed = m->ring && optimizes(m);
		int first = ringed ? face->part : f;
		int part = first;
		do {
			run->parts[run->part_count++] = part;
			part = ringed ? m->ring[part] : f;
		} while (part != first);
		to->part_count = run->part_count - to->first_part;
	}
	run->character_words = characters_words(m);
	run->lookup_words = m->table_count * MESH_LOOKUP_COLORS;
	run->characters = (uint16_t *)run_new((size_t)run->character_words, sizeof(uint16_t));
	run->textures = (ModelRunTexture *)run_new((size_t)m->char_count, sizeof(ModelRunTexture));
	run->texture_count = m->char_count;
	for (int i = 0; i < m->char_count; i++) {
		unsigned index, size;
		character_texture(m, i, &index, &size);
		run->textures[i].index = (uint16_t)index;
		run->textures[i].size = (uint16_t)size;
		for (int k = m->chars[i].offset; k < character_end(m, i); k++) {
			run->characters[k] = character_word(m, i, k);
		}
	}
	for (int k = 0; k < run->lookup_words; k++) {
		run->characters[m->char_words + k] = lookup_word(m, k);
	}
	run->palette_count = m->palette_count;
	run->palette = (uint16_t *)run_new(MESH_BANK_COLORS, sizeof(uint16_t));
	memcpy(run->palette, m->palette, sizeof(m->palette));
	run->gouraud_count = m->gouraud_count;
	run->gourauds = (uint16_t (*)[MESH_CORNERS])run_new((size_t)m->gouraud_count, sizeof(m->gourauds[0]));
	if (m->gouraud_count > 0) {
		memcpy(run->gourauds, m->gourauds, (size_t)m->gouraud_count * sizeof(m->gourauds[0]));
	}
	run->done = 1;
}

// The pictures, which the caller keeps.
static void
run_pictures(Model *m, ModelRun *run)
{
	run->picture_count = m->picture_count;
	run->pictures = (ModelRunPicture *)run_new((size_t)m->picture_count, sizeof(ModelRunPicture));
	for (int i = 0; i < m->picture_count; i++) {
		run->pictures[i].path = copy_string(m->pictures[i].path);
		run->pictures[i].w = m->pictures[i].w;
		run->pictures[i].h = m->pictures[i].h;
		run->pictures[i].rgba = m->pictures[i].rgba;
		m->pictures[i].rgba = NULL;
	}
}

void
model_run_free(ModelRun *run)
{
	mesh_doc_free(&run->read);
	mesh_doc_free(&run->decided);
	for (int i = 0; i < run->picture_count; i++) {
		free(run->pictures[i].path);
		free(run->pictures[i].rgba);
	}
	free(run->pictures);
	free(run->points);
	free(run->vertices);
	free(run->faces);
	free(run->parts);
	free(run->characters);
	free(run->textures);
	free(run->palette);
	free(run->gourauds);
	free(run->joints);
	free(run->lost);
	mesh_decisions_free(&run->decisions);
	memset(run, 0, sizeof(*run));
}

static int convert(int argc, char **argv, const ModelRunAsk *ask);

int
model_main(int argc, char **argv)
{
	return convert(argc, argv, NULL);
}

int
model_run(int argc, char **argv, const ModelRunAsk *ask)
{
	// xml.c's readers end the program at a broken file, and the conversion with no memory left: a caller that goes on gets the failure, and what the run had taken
	// of memory by then is lost.
	jmp_buf escape;
	volatile int code = 1;
	editor_escape = &escape;
	if (setjmp(escape) == 0) {
		code = convert(argc, argv, ask);
	}
	editor_escape = NULL;
	return code;
}

int
model_cost(int argc, char **argv, MeshCost *cost)
{
	memset(cost, 0, sizeof(*cost));
	const ModelRunAsk ask = { 0, NULL, NULL, cost, 0 };
	return model_run(argc, argv, &ask);
}

static int
convert(int argc, char **argv, const ModelRunAsk *ask)
{
	ModelRun *run = ask ? ask->run : NULL;
	if (run) {
		memset(run, 0, sizeof(*run));
	}
	const char *input = argv[2];
	const char *out_c = argv[3];
	const char *out_h = argv[4];
	const char *symbol = argv[5];
	if (symbol_refused(symbol)) {
		return 2;
	}
	const char *depfile = NULL;
	const char *lamps_path = NULL;
	double occlusion = 0.0;
	double light_tables = 0.0;
	const char *decisions_path = NULL;
	int no_decisions = 0;
	int sort = -1;
	int colors = -1;
	int optimize = -1;
	double warp = -1.0;
	int bake = 0;
	double bake_bend = -1.0;
	double bake_density = -1.0;
	int level_faces[MESH_LEVELS_MAX];
	int level_faces_count = 0;
	double level_error = -1.0;
	// Each of these takes three of argv, so argc entries hold every one.
	MaterialOptions sort_materials = { "--sort-material", NULL, 0 };
	MaterialOptions colors_materials = { "--colors-material", NULL, 0 };
	MaterialOptions optimize_materials = { "--optimize-material", NULL, 0 };
	sort_materials.items = (MaterialOption *)calloc((size_t)argc, sizeof(MaterialOption));
	colors_materials.items = (MaterialOption *)calloc((size_t)argc, sizeof(MaterialOption));
	optimize_materials.items = (MaterialOption *)calloc((size_t)argc, sizeof(MaterialOption));
	if (!sort_materials.items || !colors_materials.items || !optimize_materials.items) {
		die_memory();
	}
	static const char *const no_sort = "names a type that is not one of libmic3d's sort types";
	static const char *const no_colors = "names a colour mode that is not rgb, 16 or 256";
	static const char *const no_optimize = "names a level that is not none, pair or merge";
	// The input is the first frame.
	const char **frame_paths = (const char **)calloc((size_t)argc, sizeof(char *));
	if (!frame_paths) {
		die_memory();
	}
	int frame_files = 1;
	frame_paths[0] = input;
	const char *animation = NULL;
	int animation_frames = 0;
	int frame_bits = 0;
	int frame_normals = -1;
	const char *view_path = NULL;
	int fixed = 0;
	const char *costs_path = NULL;
	const char *sheet_path = NULL;
	MeshBudget budget = { 0, 0.0 };
	for (int i = 6; i < argc; i++) {
		// The option, for the message: i moves past its arguments.
		const char *option = argv[i];
		const char *why = NULL;
		if (strcmp(argv[i], "--depfile") == 0 && i + 1 < argc) {
			depfile = argv[++i];
		} else if (strcmp(argv[i], "--lamps") == 0 && i + 1 < argc) {
			why = lamps_path ? "is given once" : NULL;
			lamps_path = argv[++i];
		} else if (strcmp(argv[i], "--occlusion") == 0 && i + 1 < argc) {
			if (occlusion > 0.0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &occlusion) || !(occlusion > 0.0)) {
				why = "takes a distance, more than 0";
			}
		} else if (strcmp(argv[i], "--decisions") == 0 && i + 1 < argc) {
			why = decisions_path || no_decisions ? "is given once, or --no-decisions" : NULL;
			decisions_path = argv[++i];
		} else if (strcmp(argv[i], "--no-decisions") == 0) {
			why = decisions_path || no_decisions ? "is given once, or --decisions" : NULL;
			no_decisions = 1;
		} else if (strcmp(argv[i], "--light-tables") == 0 && i + 1 < argc) {
			if (light_tables > 0.0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &light_tables) || !(light_tables >= 1.0 && light_tables <= MESH_LIGHT_TABLES_MOST
				&& light_tables == floor(light_tables))) {
				why = "takes a count of tables, a whole number from 1";
			}
		} else if (strcmp(argv[i], "--sort") == 0 && i + 1 < argc) {
			if (sort >= 0) {
				why = "is given once";
			} else if ((sort = sort_type_of(argv[++i])) < 0) {
				why = no_sort;
			}
		} else if (strcmp(argv[i], "--colors") == 0 && i + 1 < argc) {
			if (colors >= 0) {
				why = "is given once";
			} else if ((colors = colors_of(argv[++i])) < 0) {
				why = no_colors;
			}
		} else if (strcmp(argv[i], "--optimize") == 0 && i + 1 < argc) {
			if (optimize >= 0) {
				why = "is given once";
			} else if ((optimize = optimize_of(argv[++i])) < 0) {
				why = no_optimize;
			}
		} else if (strcmp(argv[i], "--warp") == 0 && i + 1 < argc) {
			if (warp >= 0.0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &warp) || warp < 0.0) {
				why = "is a number of pixels, 0 or more";
			}
		} else if (strcmp(argv[i], "--bake") == 0) {
			why = bake ? "is given once" : NULL;
			bake = 1;
		} else if (strcmp(argv[i], "--bake-bend") == 0 && i + 1 < argc) {
			if (bake_bend >= 0.0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &bake_bend) || !(bake_bend >= 0.0 && bake_bend < 90.0)) {
				why = "is a number of degrees, 0 or more and less than 90";
			}
		} else if (strcmp(argv[i], "--bake-density") == 0 && i + 1 < argc) {
			if (bake_density >= 0.0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &bake_density) || !(bake_density > 0.0)) {
				why = "is a number of dots, more than 0";
			}
		} else if (strcmp(argv[i], "--level-faces") == 0 && i + 1 < argc) {
			why = level_faces_count > 0 ? "is given once" : option_counts(argv[++i], level_faces, &level_faces_count);
		} else if (strcmp(argv[i], "--level-error") == 0 && i + 1 < argc) {
			if (level_error >= 0.0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &level_error) || !(level_error > 0.0)) {
				why = "is a number of dots, more than 0";
			}
		} else if (strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
			frame_paths[frame_files++] = argv[++i];
		} else if (strcmp(argv[i], "--animation") == 0 && i + 1 < argc) {
			why = animation ? "is given once" : NULL;
			animation = argv[++i];
		} else if (strcmp(argv[i], "--animation-frames") == 0 && i + 1 < argc) {
			double count;
			if (animation_frames > 0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &count) || !(count >= 1.0 && count <= MESH_FRAMES_MAX) || floor(count) != count) {
				why = "is a number of frames, 1 to 65535";
			} else {
				animation_frames = (int)count;
			}
		} else if (strcmp(argv[i], "--frame-bits") == 0 && i + 1 < argc) {
			i++;
			if (frame_bits > 0) {
				why = "is given once";
			} else if (strcmp(argv[i], "8") != 0 && strcmp(argv[i], "16") != 0) {
				why = "is 8 or 16";
			}
			frame_bits = argv[i][0] == '8' ? 8 : 16;
		} else if (strcmp(argv[i], "--frame-normals") == 0 && i + 1 < argc) {
			if (frame_normals >= 0) {
				why = "is given once";
			} else if ((frame_normals = frame_normals_of(argv[++i])) < 0) {
				why = "is all, points, faces or none";
			}
		} else if (strcmp(argv[i], "--view") == 0 && i + 1 < argc) {
			why = view_path ? "is given once" : NULL;
			view_path = argv[++i];
		} else if (strcmp(argv[i], "--fixed") == 0) {
			why = fixed ? "is given once" : NULL;
			fixed = 1;
		} else if (strcmp(argv[i], "--costs") == 0 && i + 1 < argc) {
			why = costs_path ? "is given once" : NULL;
			costs_path = argv[++i];
		} else if (strcmp(argv[i], "--sheet") == 0 && i + 1 < argc) {
			why = sheet_path ? "is given once" : NULL;
			sheet_path = argv[++i];
		} else if (strcmp(argv[i], "--max-faces") == 0 && i + 1 < argc) {
			double count;
			if (budget.faces > 0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &count) || !(count >= 1.0 && count <= MESH_FRAMES_MAX) || floor(count) != count) {
				why = "is a number of faces, 1 to 65535";
			} else {
				budget.faces = (int)count;
			}
		} else if (strcmp(argv[i], "--max-ms") == 0 && i + 1 < argc) {
			if (budget.ms > 0.0) {
				why = "is given once";
			} else if (parse_number(argv[++i], &budget.ms) || !(budget.ms > 0.0)) {
				why = "is a number of milliseconds, more than 0";
			}
		} else if (strcmp(argv[i], optimize_materials.option) == 0 && i + 2 < argc) {
			why = option_material(&optimize_materials, argv[i + 1], optimize_of(argv[i + 2]), no_optimize);
			i += 2;
		} else if (strcmp(argv[i], sort_materials.option) == 0 && i + 2 < argc) {
			why = option_material(&sort_materials, argv[i + 1], sort_type_of(argv[i + 2]), no_sort);
			i += 2;
		} else if (strcmp(argv[i], colors_materials.option) == 0 && i + 2 < argc) {
			why = option_material(&colors_materials, argv[i + 1], colors_of(argv[i + 2]), no_colors);
			i += 2;
		} else if (strcmp(argv[i], "--depfile") == 0 || strcmp(argv[i], "--sort") == 0
			|| strcmp(argv[i], sort_materials.option) == 0 || strcmp(argv[i], "--colors") == 0
			|| strcmp(argv[i], colors_materials.option) == 0 || strcmp(argv[i], "--optimize") == 0
			|| strcmp(argv[i], optimize_materials.option) == 0 || strcmp(argv[i], "--warp") == 0
			|| strcmp(argv[i], "--bake-bend") == 0 || strcmp(argv[i], "--bake-density") == 0
			|| strcmp(argv[i], "--lamps") == 0 || strcmp(argv[i], "--occlusion") == 0 || strcmp(argv[i], "--light-tables") == 0 || strcmp(argv[i], "--level-faces") == 0
			|| strcmp(argv[i], "--level-error") == 0 || strcmp(argv[i], "--frame") == 0
			|| strcmp(argv[i], "--animation") == 0 || strcmp(argv[i], "--animation-frames") == 0
			|| strcmp(argv[i], "--frame-bits") == 0 || strcmp(argv[i], "--frame-normals") == 0
			|| strcmp(argv[i], "--decisions") == 0 || strcmp(argv[i], "--view") == 0
			|| strcmp(argv[i], "--costs") == 0 || strcmp(argv[i], "--sheet") == 0 || strcmp(argv[i], "--max-faces") == 0
			|| strcmp(argv[i], "--max-ms") == 0) {
			why = "lacks its arguments";
		} else {
			why = "is not an option of " MODEL_FORMAT;
		}
		if (!why && i + 1 >= argc && !bake && (bake_bend >= 0.0 || bake_density >= 0.0)) {
			option = bake_bend >= 0.0 ? "--bake-bend" : "--bake-density";
			why = "is for the characters --bake draws";
		}
		if (!why && i + 1 >= argc && occlusion > 0.0 && !lamps_path) {
			option = "--occlusion";
			why = "darkens the ambient of --lamps' list";
		}
		if (!why && i + 1 >= argc && level_error >= 0.0 && level_faces_count == 0) {
			option = "--level-error";
			why = "is for the levels --level-faces makes";
		}
		if (!why && i + 1 >= argc && fixed && (!view_path || level_faces_count > 0)) {
			option = "--fixed";
			why = !view_path ? "is for the side --view says" : "is of the whole model: its levels have faces of their own";
		}
		if (!why && i + 1 >= argc && budget.ms > 0.0 && !view_path) {
			option = "--max-ms";
			why = "is of the side --view says: what a frame takes depends on where it is seen from";
		}
		if (!why && i + 1 >= argc && sheet_path && !view_path) {
			option = "--sheet";
			why = "is of the side --view says";
		}
		if (!why && i + 1 >= argc) {
			why = frame_options_check(&option, input, frame_files > 1, animation, animation_frames > 0,
				frame_bits > 0 ? "--frame-bits" : frame_normals >= 0 ? "--frame-normals" : NULL,
				lamps_path ? "--lamps" : level_faces_count > 0 ? "--level-faces" : NULL);
		}
		if (why) {
			fprintf(stderr, "satasset: '%s' %s\n", option, why);
			fprintf(stderr, "usage: satasset %s <input.obj|input.gltf|input.glb|input.dae> <output.c> <output.h> <symbol> [--depfile <path>] [--sort <type>] [--sort-material <material> <type>]... [--colors <mode>] [--colors-material <material> <mode>]... [--optimize <level>] [--optimize-material <material> <level>]... [--warp <pixels>] [--bake] [--bake-bend <degrees>] [--bake-density <dots>] [--lamps <file>] [--occlusion <distance>] [--light-tables <count>] [--level-faces <count>[,<count>]...] [--level-error <dots>] [--frame <file>]... [--animation <name>] [--animation-frames <count>] [--frame-bits 8|16] [--frame-normals all|points|faces|none] [--view <file>] [--fixed] [--decisions <file> | --no-decisions] [--costs <file.json>] [--sheet <file.png>] [--max-faces <count>] [--max-ms <ms>]\n", MODEL_FORMAT);
			fprintf(stderr, "       <type>: SORT_TYPE_BFR, SORT_TYPE_MIN, SORT_TYPE_MAX or SORT_TYPE_CENTER\n");
			fprintf(stderr, "       <mode>: rgb, 16 or 256\n");
			fprintf(stderr, "       <level>: none, pair or merge\n");
			free(sort_materials.items);
			free(colors_materials.items);
			free(optimize_materials.items);
			free(frame_paths);
			return 2;
		}
	}

	char *upper = copy_string(symbol);
	for (char *p = upper; *p != '\0'; p++) {
		if (*p >= 'a' && *p <= 'z') {
			*p = (char)(*p - 'a' + 'A');
		}
	}

	Model m;
	memset(&m, 0, sizeof(m));
	m.normals = -1;
	m.sort = sort >= 0 ? sort : MESH_SORT_DEFAULT;
	m.sort_materials = sort_materials;
	m.colors = colors >= 0 ? colors : MESH_COLORS_RGB;
	m.colors_materials = colors_materials;
	m.optimize = optimize >= 0 ? optimize : MESH_OPT_MERGE;
	m.optimize_materials = optimize_materials;
	m.warp = warp >= 0.0 ? warp : MESH_OPT_WARP;
	m.bake = bake ? sin((bake_bend >= 0.0 ? bake_bend : MESH_OPT_BAKE_BEND) * MESH_RADIANS) : -1.0;
	m.bake_density = bake_density > 0.0 ? bake_density : 0.0;
	m.frame_bytes = frame_bits == 8 ? 1 : 2;
	m.frame_normals = frame_normals >= 0 ? frame_normals : MESH_FRAME_NORMALS_ALL;
	m.preview = ask && ask->preview;
	m.skin = ask && ask->skin;
	MeshDecisions decisions;
	memset(&decisions, 0, sizeof(decisions));
	char *beside = (char *)malloc(strlen(input) + sizeof(MESH_DECISIONS_EXTENSION));
	if (!beside) {
		die_memory();
	}
	sprintf(beside, "%s" MESH_DECISIONS_EXTENSION, input);
	int decisions_failed = 0;
	if (ask && ask->decisions) {
		decisions_failed = mesh_decisions_parse(decisions_path ? decisions_path : beside, ask->decisions, strlen(ask->decisions), &decisions);
	} else if (!no_decisions) {
		// The file beside the model is read when it is there; one that is asked for has to be.
		int came = mesh_decisions_read(decisions_path ? decisions_path : beside, &decisions);
		if (came < 0 && decisions_path) {
			fprintf(stderr, "satasset: %s: can't be opened\n", decisions_path);
		}
		decisions_failed = came > 0 || (came < 0 && decisions_path);
		if (came == 0) {
			add_dep(&m, decisions_path ? decisions_path : beside);
		}
	}
	m.decided = decisions.count > 0;
	GltfPose pose = { animation, 0, animation_frames, animation_frames == 0, 0.0 };
	int failed = decisions_failed || model_read(&m, input, animation ? &pose : NULL);
	int frames = animation ? pose.frames : frame_files;
	if (!failed && frames > MESH_FRAMES_MAX) {
		fprintf(stderr, "satasset: %s: %d frames, and libmic3d's mesh_frames_t holds %d\n", input, frames, MESH_FRAMES_MAX);
		failed = 1;
	}
	if (!failed && (animation || frame_files > 1)) {
		failed = frames_read(&m, frame_paths, frames, animation ? &pose : NULL);
	}
	if (!failed && run) {
		model_doc(&m, &run->read);
		run->read_done = 1;
	}
	if (!failed && (run || m.decided)) {
		MeshDoc doc;
		model_doc(&m, &doc);
		if (m.decided) {
			failed = decisions_take(&m, &decisions, decisions_path ? decisions_path : beside, input, &doc);
			m.warp = warp < 0.0 && decisions.warp >= 0.0 ? decisions.warp : m.warp;
		}
		if (run) {
			run->decided = doc;
			run->decided_done = 1;
		} else {
			mesh_doc_free(&doc);
		}
	}
	if (run) {
		run->decisions = decisions;
	} else {
		mesh_decisions_free(&decisions);
	}
	free(beside);
	if (!failed && run) {
		run->warp = m.warp;
		run_pictures(&m, run);
		m.ring_count = m.face_count;
		m.ring = (int *)run_new((size_t)m.face_count, sizeof(int));
	}
	Lamps lamps;
	memset(&lamps, 0, sizeof(lamps));
	if (!failed && lamps_path) {
		add_dep(&m, lamps_path);
		failed = lamps_read(lamps_path, &lamps);
		if (!failed && occlusion > 0.0) {
			lamps.occlude = occlusion;
			if (!(lamps.ambient[0] + lamps.ambient[1] + lamps.ambient[2] > 0.0)) {
				fprintf(stderr, "satasset: %s: --occlusion darkens the ambient, and the list gives none\n", lamps_path);
				failed = 1;
			}
		}
		if (!failed) {
			faces_lamps(&m, &lamps);
		}
		for (int g = 0; g < lamps.group_count; g++) {
			memcpy(m.groups[g].name, lamps.groups[g], sizeof(m.groups[g].name));
		}
		m.group_count = lamps.group_count;
	}
	if (!failed) {
		faces_light(&m);
		if (sheet_path) {
			faces_keep(&m);
		}
	}
	failed = failed || options_check(&m.sort_materials, input) || options_check(&m.colors_materials, input)
		|| options_check(&m.optimize_materials, input) || (optimizes(&m) && mesh_optimize(&m, input))
		|| levels_make(&m, input, level_faces, level_faces_count);
	if (!failed) {
		characters_colors(&m);
		faces_lit_tables(&m, input, (int)light_tables);
		failed = faces_shade(&m, input);
	}
	if (!failed) {
		failed = m.group_count > 0 && faces_groups(&m, &lamps, input);
	}
	lamps_free(&lamps);
	int32_t *points = NULL;
	int32_t *normals = NULL;
	int32_t *polygon_normals = NULL;
	int32_t bound[4] = { 0, 0, 0, 0 };
	if (!failed && m.frame_count > 0) {
		// (an animated model's points are numbered by its faces as they end, decided or not)
		if (!changes_asked(&m)) {
			points_renumber(&m);
		}
		failed = frames_pack(&m, frame_paths, frame_files);
		if (!failed) {
			frames_report(&m, input);
		}
	} else if (!failed) {
		points = (int32_t *)malloc((size_t)m.point_count * 3 * sizeof(int32_t));
		if (m.normals == 1) {
			normals = (int32_t *)malloc((size_t)m.point_count * 3 * sizeof(int32_t));
		}
		polygon_normals = (int32_t *)malloc((size_t)m.face_count * 3 * sizeof(int32_t));
		if (!points || (m.normals == 1 && !normals) || !polygon_normals) {
			die_memory();
		}
		failed = points_fix16(&m, input, points, normals);
	}
	if (!failed && m.frame_count == 0) {
		polygon_normals_fix16(&m, points, polygon_normals);
		bound_fix16(points, m.point_count, bound);
		for (int l = 0; l < m.level_count; l++) {
			bound_fix16(points, m.levels[l].points, m.levels[l].bound);
		}
		failed = levels_sizes(&m, input, level_error >= 0.0 ? level_error : MESH_LEVEL_ERROR);
	}
	if (!failed && view_path) {
		MeshView view;
		add_dep(&m, view_path);
		memcpy(m.view_bound, bound, sizeof(m.view_bound));
		failed = mesh_view_read(view_path, &view) || (fixed && fixed_make(&m, input, &view, view_path, points))
			|| views_make(&m, &view, view_path, points);
	}
	long vram = (long)characters_words(&m) * MESH_CHAR_WORD + (long)m.gouraud_count * MESH_GOURAUD_BYTES;
	if (!failed && vram > MESH_VDP1_VRAM_SIZE) {
		fprintf(stderr, "satasset: %s: the characters%s take %ld bytes, more than VDP1 VRAM's %d%s\n", input,
			m.gouraud_count > 0 ? " and Gouraud tables" : "", vram, MESH_VDP1_VRAM_SIZE,
			m.bake_count > 0 ? ": --bake-density gives the drawn ones fewer dots" : "");
		failed = 1;
	}
	if (!failed && run) {
		run_fill(&m, points, run);
	}
	if (!failed) {
		cost_make(&m, points, normals, polygon_normals);
	}
	// What only looks at the model writes no file, and no budget stops it.
	int looks = ask && (ask->preview || ask->cost);
	if (!failed && ask && ask->cost) {
		*ask->cost = m.cost;
		memset(&m.cost, 0, sizeof(m.cost));
	} else if (!failed && !looks) {
		mesh_cost_print(&m.cost, input);
		// The costs and the pictures first: they say what is over the budget
		failed = (costs_path && mesh_cost_write(&m.cost, costs_path, base_name(input)))
			|| (sheet_path && sheet_make(&m, sheet_path, input, points)) || mesh_cost_over(&m.cost, &budget, input);
	}
	if (!failed && !looks) {
		failed = (disc_asked ? write_disc(&m, out_c, out_h, base_name(input), symbol, upper, points, normals,
				polygon_normals, bound)
			: write_header(&m, out_h, base_name(input), symbol, upper)
			|| write_source(&m, out_c, base_name(input), base_name(out_h), symbol, upper, points, normals,
				polygon_normals, bound))
			|| (depfile && write_depfile(&m, depfile, out_c));
	}
	free(points);
	free(normals);
	free(polygon_normals);
	free(upper);
	free(sort_materials.items);
	free(colors_materials.items);
	free(optimize_materials.items);
	free(frame_paths);
	model_free(&m);
	return failed ? 1 : 0;
}
