<!--
	Name:         polygon.md
	Description:  The behavior of SGL and SBL functions, module polygon (#22)
	Version:      0.4.2
	Created:      28-11-2026
	Modified:     29-12-2026
	Author:       Sebastian Toyos
-->
# 3D: polygons, perspective, lights, Gouraud

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## Models with several faces (#271)

What the polygon functions draw for a model, measured as "The list of a frame" in sprite.md says (commit 4eac812 (build/emu-msvc of 30-11-2026)): cubes of six faces, three quads in a row and single quads, drawn with each function (115 scenarios in [`records/list_models.txt`](records/list_models.txt), and the ones among sprites in [`records/list_depth.txt`](records/list_depth.txt)).

- **Faces.** Each face that is drawn is one command, with its own ATTR (the same index in both tables). The faces are sorted by their own depth, like the other commands, and equal keys keep the order of the table: three quads at one z come out as 1, 2, 3.
- **Corners.** Corner A to D of the command are the points the face's Vertices name, in that order (an index repeated gives its point twice), unless the corner it starts at moves ("The corner a command starts at" in sprite.md). The order of the vertices doesn't decide whether the face is drawn.
- **Single_Plane looks at the face's normal.** Without a turn, a Single_Plane face is drawn when its normal's z is negative and isn't with 0 or a positive z, in any order of the vertices; Dual_Plane is drawn in all three. The normal is the one given, not one worked out from the points (36 quads, each with its corners).
- **The ATTR's flag (#386).** Single_Plane is 0 and Dual_Plane 1 (interface.json), and only bit 0 of the flag counts: with it at 1 the face is drawn from both sides, at 0 from the front only, and bits 1 to 7 changed nothing. A face that isn't drawn because of its side still makes the call return 1. (1024 faces with every flag value from 00 to FF, each with the normal toward the eye and away from it, with slPutPolygon and with slDispPolygon(..., 1).)
- **Which side is the front (#386).** With slPutPolygon a face is seen from the front, and drawn when its flag is Single_Plane, when its normal turned by the matrix, times the point its Vertices[0] names after the matrix, is below 0. Both are taken as in "The projection" below: the turned normal's component k is the normal's three components times column k of the matrix, the products added and then divided by 65536 and rounded down; the point is the one the projection starts from, with its z at least a quarter of the near plane ("The least z of a point", below). The product is the three products of the components added, exact. With slDispPolygon, which has no perspective, the face is seen from the front when the turned normal's z is below 0. (600 random Single_Plane faces with each function, turned about up to three axes and moved across, at z 150 to 400, among them faces seen nearly edge-on: the rule gives every face drawn or not. 600 more with slPutPolygon and the vertices in another order of the same points, (1, 2, 3, 0), (2, 3, 0, 1) and (3, 0, 1, 2): the rule with Vertices[0] gives all 600, and with the model's point 0 it misses 29, with another corner 12 to 24, with the four corners' products added 18, and with the turned normal's z alone 39.) //? A product of exactly 0 didn't come up: whether it is the front isn't known.
- **The projection (#386).** A point after the matrix is kept in 16.16 fixed point: its component k is the point's three components times column k of the matrix, the products added (64 bits) with the translation times 65536, and then divided by 65536 and rounded down. A corner of the command is then X times f and Y times f, each divided by 2 to the 32 and rounded down, where f is the screen distance with its fraction cleared, times 65536, divided by Z and rounded down, with Z never less than a quarter of the near plane ("The least z of a point", below). The distance is the one slPerspective sets and leaves in MsScreenDist (a program that writes MsScreenDist doesn't change the projection: system.md). After slInitSystem the distance is 160.0, and after slPerspective(DEGtoANG(60.0)) it is 01150000 (277.0) where MsScreenDist holds 011535DB. (735 random quads, turned or not, whose points and translations have fractions, from z 100 to 2000, with the distance at 160.0 and after slPerspective(DEGtoANG(60.0)): the rule gives every corner of every one; the points rounded to whole units after the matrix miss 709 of them, the distance with its fraction 5, and X times the distance divided by Z without f 5.) #386's cases weren't kept: [`records/list_projection.txt`](records/list_projection.txt) is the record now (#543): 1024 quads with fractions in their points and translations, each its own model under a matrix put with slLoadMatrix, a quarter of them unturned, 384 at 160.0 and 640 after slPerspective(DEGtoANG(60.0)), 256 of these measured after the rule was read and chosen where the distance with its fraction gives another corner. The rule gives the 15 words of every command, with the corner it starts at as "The corner a command starts at" in sprite.md says, and the 8 quads with no command are the ones whose key is below that distance's near plane (MsScreenDist shifted right by 1, 138.6). The distance with its fraction misses 447 of the 1024 (192 of the 384 chosen at random at 60 degrees; 160.0 has no fraction), X times the distance divided by Z without f 30, and the points rounded to whole units after the matrix 679. The same calls in the reverse order gave the same commands.
- **The depth of the key.** SORT_MIN takes the least z of the face's corners, SORT_MAX the greatest, and SORT_CEN the mean of its four vertices, the sum divided by 4, rounded down (a repeated vertex counts twice); the key is its integer part, except where UseNearClip decides whether the face is drawn, which takes it with its fraction ("Near and far are the key's", below). The z are after the matrix, each at least a quarter of the near plane ("The least z of a point", below), and the key has no near plane taken away. It doesn't depend on which corner has which z. //? Whether the order of the faces looks at the key's fraction isn't measured: the depths with a fraction measured for it are rounded down.
- **Near and far are the key's (#386, #543).** A face is drawn or not by its key alone, whatever its corners, with SORT_MIN, SORT_MAX or SORT_CEN. Without UseNearClip it is the key's integer part that counts: the face is drawn when it is at least the near plane's integer part (80 after slInitSystem, "The z that returns 0" in sprite.md) and, after slWindow, at most the near plane plus the window's fifth argument. With UseNearClip it is the key with its fraction, in 16.16 (SORT_CEN's sum divided by 4 and rounded down there): the face is drawn when it is above the near plane's integer part halved (40 after slInitSystem; every level in slNearClipFlag below) and, after slWindow, at most the near plane plus the fifth argument; and a face with UseNearClip whose four corners are all outside the window isn't drawn (slNearClipFlag below). So with a fifth argument of 100, SORT_CEN's 180.75 is drawn without UseNearClip and not with it, 181 in neither and 180.0 in both; with UseNearClip a key of 40.00002 is drawn and one of 40.0 isn't. A face drawn with corners on both sides of either plane keeps its corners where the projection puts them, none moved to the plane (a point nearer than a quarter of it is taken there: "The least z of a point", below), and the corner it starts at follows "The corner a command starts at" in sprite.md. (A quad of 40 units with each of its corners at 60 or 100, 20 or 100 and 35 or 100 about the near plane 80, in the 16 ways, and at 150 or 250 about the far limit 180 (slWindow's fifth argument 100), with each sort and with UseNearClip or not: 576 faces. With SORT_CEN and the near corners at 20, one corner near gives the key 80, drawn, and two give 60, not drawn; with UseNearClip three near give 40, not drawn, and two give 60, drawn.) The record is [`records/list_near_far.txt`](records/list_near_far.txt) (#543): the 16 ways of such a quad with its corners at 60 or 100, 20 or 100, 35 or 100 and 79 or 80 about the near plane 80, and at 150 or 250 and 180 or 181 about the far limit 180, with each sort and with UseNearClip or not (576 faces); then 252 measured after them, with the four z in 16.16 from 1 unit below 40, 80 and 180 to 1 unit above, through 1/65536 on each side. The rule gives all 828; the integer part with UseNearClip too misses 44, the fraction without it too 29, and the nearest corner in place of the key 239. The same calls in the reverse order gave the same faces.
- **The least z of a point (#1056).** A point whose z after the matrix is less than a quarter of the near plane is projected as if its z were that quarter, its X and Y as they are; so is a point behind the viewer, with a negative z. The quarter is MsScreenDist, with its fraction, shifted right by the level (slZdspLevel) and then by 2, in 16.16: after slInitSystem it is 20.0, and slZdspLevel(1) to (7) give 20.0, 10.0, 5.0, 2.5, 1.25, 0.625 and 0.3125. After slPerspective(DEGtoANG(60.0)) they are 0022A6BB, 0011535D, 0008A9AE, 000454D7, 00022A6B, 00011535 and 00008A9A. It is the same for slPutPolygon, slPutPolygonS and slPutPolygonX, and with UseNearClip. The key and the side test take the same z: SORT_CEN's mean counts that quarter for the point, so with three corners at 100 and the near plane at 80 a face is drawn wherever the fourth is, behind the viewer included, and with three at 99.75 it isn't drawn unless the fourth is at 20.75 or more; and a Single_Plane face whose Vertices[0] is that point takes its side as if the point were at the quarter. The corners past 512 dots are then brought closer, as "Points very far out" says. Measured: native emulator, chevoz a9ed3799, Sega's SGL: [`records/list_least_z.txt`](records/list_least_z.txt), quads with one point at the z tried and the other three at 400, SORT_MAX, at the seven levels and with both distances, in steps down to 1/65536. The rule gives all 22080 corners read, those of the same programs with the levels in reverse order and with slPutPolygonS and slPutPolygonX included. At 160.0, of 3008 corners a half in place of the quarter misses 2560, an eighth 1120 and the quarter plus 1/65536 1153; after slPerspective(DEGtoANG(60.0)) the quarter of the distance with its fraction cleared misses 1135 of 3072. The key and the side: [`records/list_near_key.txt`](records/list_near_key.txt), levels 1 to 3 and both distances: the rule gives every reading, 90432, and the point's own z misses 6544 of the 81920 faces with SORT_CEN, 135 of the 320 places in the list and 2720 of the 8192 Single_Plane faces. The 626 lines of [`records/near_clip.txt`](records/near_clip.txt), a quad turned about X, agree: its own z misses 15 and the quarter none. //? Not measured: the console.
- **SORT_BFR** gives a face the key of the last face drawn before it in the same model, so it goes right after it when nothing else has that key. A face that isn't drawn (its normal) doesn't count, and the next SORT_BFR takes the one before. With no face drawn before it in its model, a SORT_BFR face isn't drawn. Nothing carries over from another model or from the sprites (6 scenarios of models among 15 sprites).
- **slPutPolygonS and slPutPolygonX** gave slPutPolygon's commands word by word for the 10 models of cubes and quads. **slDispPolygon** draws without perspective, and its second argument chooses the attributes: 0 uses the first ATTR for every face, and 1, 2, 3, 5 and 6 each face's own. The faces still sort by depth. //? Other values of the second argument aren't measured, nor what its bits are.
- **What they return.** The functions that return a value return 1 for a model with every face turned away, off the screen or too near, and 0 only for the limits in sprite.md. A cube at z 30, 10 or -300 had no command. The cubes moved off the screen, up to 1000 units across at z 300, still had their commands.
- **Points very far out (#386, #1056).** slPutPolygon, slPutPolygonS and slPutPolygonX, with UseGouraud too, bring each point more than 512 dots from the center, across or down, closer to it, by itself: the other points don't count. slNearClipFlag(0) turns this off, and slNearClipFlag(1) on again; it starts on. With x and y the projected point's whole dots from the center, both from -512 to 512, nothing changes. If not:
  1. P is the point with x and y divided by 2 to the s, rounded down. s is made in four parts, each the least that will do on top of the ones before it: x at 512 or less, then y at 512 or less, then x at -512 or more (this part is even), then y at -512 or more.
  2. The corner starts at 2P if both its coordinates are from -512 to 512, and at P if not. P/2, P/4 and P/8, each rounded down, are then added to it in that order, each one only if both coordinates of the sum stay from -512 to 512.

  So a far corner ends near the edge of the 512 dots, not on it, and its direction from the center changes a little. (600, -20) gives (487, -17), (1000, -20) gives (500, -10), and (-600, -20) gives (-432, -16): the even part is only x's below -512. slDispPolygon brings nothing closer: its corners are the points. Measured: native emulator, chevoz cad81ca2, Sega's SGL: [`records/list_corners_far.txt`](records/list_corners_far.txt): 4400 points, the 1000 at z 300 with fractions measured after the rule was read, no miss (of those 1000: the third part not kept even misses 133, looking at x alone in step 2 460, y below -512 before x 42), and 1000 points of slDispPolygon, each at its own place. The corner such a command starts at follows the polygons' rule (sprite.md, "The corner a command starts at"), on the corners where SGL brought them (#513). The other two functions, and points farther out: [`records/list_far_calls.txt`](records/list_far_calls.txt) (#1056, chevoz a9ed3799), 1000 points at z 300, 955 of them past 512 dots, and 1000 at z 160 out to 32000 dots across and down, each drawn with slPutPolygon, slPutPolygonS, slPutPolygonX and slPutPolygonX with UseGouraud, before any slNearClipFlag, after slNearClipFlag(0) and after slNearClipFlag(1). The rule gives every corner of the four before any call and after 1, and the point itself every one after 0. If the point itself were drawn, 955 and 1000 of them would miss; with the third part not kept even 110 and 89, and looking at x alone in step 2, 465 and 458. //? Not measured: the console.

- **Options in a model (#386).** A cube of six Dual_Plane faces, drawn with slPutPolygon at z 300 turned three ways, each face with its own texno (0 to 3), color mode (CL16Bnk, CL16Look, CL256Bnk and CL32KRGB in turn), color and gstb (E000 plus the face). With UseTexture, CMDCTRL is the ATTR's dir as it is (0002 with sprNoflip, a distorted sprite), CMDSRCA and CMDSIZE are the texture table entry's CGadr and HVsize, and CMDPMOD, CMDCOLR and CMDGRDA are the ATTR's atrb, color and gstb as they are. With UseGouraud and CL_Gouraud in atrb, CMDCTRL is 0004 (from sprPolygon), CMDPMOD atrb with its Gouraud bit, CMDCOLR the color and CMDGRDA the gstb; CMDSRCA and CMDSIZE aren't written (they keep what the entry held, "The tables" in sprite.md). Both together give the textured command with atrb's Gouraud bit. With UseNearClip alone the words are those without it, CMDGRDA the gstb too. The corners are the projection's in all of them (72 commands). UseLight and UseDepth are in slLight and slSetDepthLimit below.

//? Not measured: lit or UseDepth faces in a model with several faces, either of them with a texture or Gouraud, and the console.

## `slDispPolygon`

`bool slDispPolygon(PDATA *, uint16_t)`

Draws the polygon model without perspective: with a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200) and a second argument of 0, the polygon command (table 3) has corners (-10, -15), (30, -15), (30, 25), (-10, 25), the model's points moved by x 10 and y 5 with z left out (slPutPolygon's projection of the same quad is 32 dots wide, this one 40), and it returned 1.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slDispPolygon(&poly, 0)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF6, CMDYA FFF1, CMDXB 001E, CMDYB FFF1, CMDXC 001E, CMDYC 0019, CMDXD FFF6, CMDYD 0019, CMDGRDA 0000
- returned (ret1): 00000001

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slDispPolygon(&poly, 0)`: printed ret1=00000001
- `slDispPolygon(&poly, 0)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x1)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x2)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x4)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x8)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x10)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x20)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x40)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x80)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x100)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x200)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x400)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x800)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x1000)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x2000)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x4000)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x8000)`: printed ret1=00000001

Argument 2, bit by bit against 0 (the register bits that change): none; no register bit changes for bits 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: textured or shaded polygons, and second arguments other than 0, 1, 2, 3, 5 and 6 ("Models with several faces", at the head of this file, has what these do: #271, and which side of a face it draws: #386).

## `slGouraudTblCopy`

`void slGouraudTblCopy(void)`

Copies the program's Gouraud table (`slInitGouraud`) to VDP1 VRAM, at the table number given to slInitGouraud times 8. Without the call nothing reaches VDP1 VRAM. It copies from the first entry up to the last one the drawing gave colors to, 8 bytes each: one polygon with gstb E000 wrote 8 bytes and left the next 16 as they were, two with E000 and E001 wrote 16, and two with E000 and E002 wrote 24, E001's entry with what the program's table had there. With no polygon with UseGouraud it copies nothing.

Before slInitGouraud its destination and its source aren't set. In the round-1 case, below, it wrote over VDP1's first command table.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: the 24 bytes at 0x25C70000 (E000 x 8) were filled with 5A5A before each case and read after slGouraudTblCopy, called right after each slSynch ([`records/gouraud.txt`](records/gouraud.txt), the "shot" lines). The same drawing with no copy left all of them at 5A5A.

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slGouraudTblCopy()`.
- VDP1 command table 0: CMDCTRL 1009 to 2000, CMDLINK 0004 to 0200, CMDPMOD 0000 to 0600, CMDCOLR 0000 to 2000

//? Not measured: whether the copy is over when the call returns, called from V-blank (as SaturnRingLib does), and called twice for one frame.

## `slInitGouraud`

`void slInitGouraud(GOURAUDTBL (*), uint32_t, uint32_t, uint8_t *)`

Starts the Gouraud shading slPutPolygonX works out from its light. `table` is the program's table, one entry of 4 colors for each shaded polygon; the third argument is the Gouraud table number (a VDP1 address divided by 8, as in CMDGRDA) of the table's first entry; and the fourth is a work buffer of one byte for each vertex of a model. It also goes back to the starting color table, whose entry i is i in red, green and blue, with bit 15 at 0 (0000, 0421, 0842, ... 7FFF): the one slSetGouraudColor(C_RGB(31, 31, 31)) gives.

**How a polygon gets its colors.** When a model is drawn with slPutPolygonX, each of its polygons with UseGouraud in its ATTR gets its 4 colors in the entry (gstb - the third argument) of the program's table. The order is that of its vertices:

- The light, slPutPolygonX's second argument, is turned into the model's axes: component k is row k of the matrix it is drawn with times the light, with its 3 products added and then divided by 65536 and rounded down.
- d is the turned light times the vertex's normal, with its 3 products added and then divided by 65536 and rounded down. The index is (10000H - d) / 1000H, rounded down, and kept from 0 to 31. So a normal along the light gives 0 and one against it gives 31.
//? A face's light rounds another way (slLight, "Where the rule rounds"): whether a vertex's does where the products have a fraction isn't measured.
- The color is the one at that index of the current color table (slSetGouraudTbl, slSetGouraudColor).

The command's CMDPMOD, CMDCOLR and CMDGRDA are the ATTR's. The program's table only reaches VDP1 VRAM with slGouraudTblCopy. A polygon without UseGouraud leaves its entry as it was. With two polygons with the same gstb, the entry had the second one's colors.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: a quad with CL_Gouraud and UseGouraud and gstb E000, drawn in every frame with slPutPolygonX. The index: 240 cases with random normals and lights (each component from -1.0 to 1.0) and turns about up to three axes, and 30 of them scaled too, with a table whose entry i is 8000H + i; the rule gives the 960 words, and it doesn't without the turn or with the index one higher. The color table is read through normals that give each index in order. Both are in [`records/gouraud.txt`](records/gouraud.txt), and so are lights of 2.0, 0.5 and 0 and the two-polygon cases. slInitGouraud after slSetGouraudTbl gave the starting colors again. A light at (0, 0, 0) gives 16 everywhere. slInitGouraud alone changes no VDP2 register.

//? Not measured: what the second argument (the largest number of polygons) limits: with 1, two polygons still got their entries and both were copied. Also: a gstb below the third argument, more than one face per model, a textured polygon, and what the work buffer holds.

## `slLight`

`void slLight(FIXED *)`

With UseLight in the quad's sort byte, the light's direction sets the polygon's color: without any slLight call the quad's CMDCOLR is BDFF (801F without UseLight); slLight((0, 0, 1)) left BDFF (the same as without the call), slLight((0, 0, -1)) gave 800F, and slLight((0.7071, 0, 0.7071)) gave AD7F. The quad's normal is (0, 0, -1).

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

**The rule (#386).** A face with UseLight and no texture (with one, see below) gets in CMDCOLR its ATTR's color with each of its three 5-bit channels c made c + i - 16, kept from 0 to 31, and bit 15 at 1, whatever the color's is, in every color mode. i comes from the face's normal turned by the matrix as the front test turns it ("Which side is the front", at the head of this file: component k is the normal times column k of the matrix, the 3 products added, divided by 65536 and rounded down), negated for a face seen from the back (drawn because it is Dual_Plane): d is that times the light slLight keeps, the light negated ("What slLight keeps", below), the 3 products added, divided by 65536 and rounded down, and i = (10000H + d) / 1000H rounded down and kept from 0 to 31. So a normal against the light, seen from the front, adds 15, and one along it takes 16 away. Where the products have no fraction this is the rule #386 wrote, (10000H - d) / 1000H with d the light turned into the model's axes times the normal; where they have one, d is the other side of a fraction from it (#546, below). The three directions above are this rule's. (300 quads with CL32KRGB and random colors, normals, turns about up to three axes and lights, one light for each frame of 20, all with Dual_Plane, 153 seen from the front and 147 from the back: the rule gives every CMDCOLR. Each product rounded on its own gives the same index in all 300, so that rounding isn't told apart.) Bit 15 and the color modes (#508's verdict, round 11, native at 165f7f9b): 960 quads in two runs with other random colors, normals, turns and lights, a quarter in each of CL16Bnk, CL16Look, CL256Bnk and CL32KRGB, half of them with bit 15 at 0 in the color, 474 seen from the front and 486 from the back: the rule gives all 960 CMDCOLR, and with bit 15 as the color has it 480 miss. The three cubes' lit faces of `sdk/tests/sgl_cubes`, linked with SGL, have bit 15 at 1 in all 18.

**A lit face with a texture (#934).** With UseLight and UseTexture both, CMDCOLR is the ATTR's color as it is, with no light in it, in the four color modes measured. In CL16Look and CL32KRGB, whose dots come out as RGB, the light goes in as Gouraud shading with one of the 32 greys slInitSystem leaves at 0x25C7FF00 (`system.md`, "Beyond the tables"): CMDGRDA is FFE0H + i, with the same i as above, and CMDPMOD atrb with its Gouraud bit set, whether atrb had it or not. i goes in CMDGRDA also when the face has UseGouraud (instead of the gstb) or UseDepth (instead of the depth's level). With CL16Bnk and CL256Bnk, whose pixels are palette codes, the light does nothing: the words are those the face has without UseLight, the gstb or the depth's level in CMDGRDA. So SaturnRingLib's flat shaded teapot, 512 textured faces in CL32KRGB, is lit by its greys.

**The other mixes (#934).** A face without a texture that is lit has the lit color, and the depth's level or its gstb in CMDGRDA, as each option gives alone: UseLight and UseDepth together give both. UseDepth wins over UseGouraud in CMDGRDA. UseGouraud alone doesn't set the Gouraud bit in CMDPMOD: that is atrb's. UseDepth sets it.

Measured (#934): native emulator, chevoz cad81ca2, Sega's SGL: two runs of 576 quads each, every mix of UseTexture, UseLight, UseDepth and UseGouraud, the color modes and atrb's Gouraud bit at random, with random colors, normals, turns and lights; the 288 textured and lit ones are in [`records/lit_texture.txt`](records/lit_texture.txt); the other 864, which the rules above and "The other mixes" give, are in no record. The rule gives every CMDPMOD, CMDCOLR and CMDGRDA of the 1152; it was written from the first run, before the second was made. Broken copies miss, of the 288 textured and lit: no grey at all 139, the grey in every color mode 149, the Gouraud bit left as atrb has it 25, the depth's level winning over the grey 74, the light in CMDCOLR 282.

//? Not measured: CL64Bnk and CL128Bnk in a lit face with a texture.

**Where the rule rounds (#546).** Measured on the native emulator: 960 quads under matrices loaded with slLoadMatrix, turned about three axes and moved (the record [records/list_light_turned.txt](records/list_light_turned.txt)), one slLight each frame of 20, in two sets: 480 chosen before the rule was read where #386's text, with each division rounded down or toward zero, gives different indexes, and 480 chosen after it, where the rule and #386's text differ (random lights) and where the rule and (FFFFH - d) / 1000H for a front face, d from the light as given, differ (lights along an axis). The rule gives every CMDCOLR of the 960, and of list_light_start.txt's 783, and of #508's 960; broken copies miss: #386's text 197 (none of the 783), the turned normal times the light as given with #386's two formulas 69, the normal negated before it is turned for a face seen from the back 67. The frames in reverse order gave every command the same.

**What slLight keeps (#546).** slLight keeps the light it is given negated, the three components exactly: no length is set and the matrix current at the call doesn't change it. (slLight with 14 vectors, (0, 0, 10000H), (0, 0, 10001H), (0, 0, FFFFH), (0, 0, FFFEH), (0, 0, 20000H), (0, 0, 8000H), (0, 0, -10000H), the two other axes, (B505H, 0, B505H), (12345H, -23456H, 34567H), (0, 0, 7FFFFFFFH), (0, 0, 1) and (3000H, 4000H, 0), and with (0, 0, 10000H) under the matrix turned 90 degrees about y and about x, 30 about y, moved and scaled by 2: the three words where SGL's work area holds the light, found by what changes between two calls, held each vector negated, 7FFFFFFFH as 80000001H.) So slLight((0, 0, 10001H)) and (0, 0, FFFFH) light the faces as the rule says for those lights; the differences #546 first saw from (0, 0, 10000H) are the rule's rounding, not a change to the vector.

**The light before any slLight (#546).** slInitSystem leaves the light (0, 0, 1.0), 10000H in z exactly: UseLight faces drawn with no slLight call follow the rule above with that light, and their commands are the same as after slLight((0, 0, 1.0)).

Measured (#546): native emulator, 783 faces, each its own model of a quad 40 units across at z 200 with color 4210H (CL32KRGB) and UseLight, drawn with the unit matrix and no slLight in the program: normals along each axis from 1.0 to 16384.0 of both signs, 180 random, 468 along z facing the eye where a light's z from FFB0H to 10060H flips the index, and 45 along z seen from the back. Recorded in [records/list_light_start.txt](records/list_light_start.txt). The rule with (0, 0, 10000H) gives every CMDCOLR, in this order and with the frames reversed, and it is the only light with x and y from -1 to 1 and z within 256 of 10000H (in 16.16) that does; broken copies miss: (0, 0, FFFFH) 15 faces, (0, 0, 10001H) 3, (1/65536, 0, 1.0) 23, the sides swapped 723. The same program with slLight((0, 0, 10000H)) before the faces gave every command the same, and so did slLight((0, 0, 10001H)); slLight((0, 0, FFFFH)) changed 18 and (0, 0, FFFEH) 29. The control, the faces off, drew none of them.

//? Not measured: what the faces get from a light set under a matrix other than the unit one (what slLight keeps is the same, "What slLight keeps"). A light set once before every frame is measured (list_light_start.txt), and one set every frame (list_light_turned.txt).
//? The case changed nothing the dump sees and printed no value: the calls `slLight(dir)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slNearClipFlag`

`void slNearClipFlag(uint32_t)`

1, which is also how SGL starts, brings a polygon's corners more than 512 dots from the center closer to it, by the rule of "Points very far out" at the head of this file. 0 leaves them where the projection puts them. UseNearClip, in the polygon's ATTR, doesn't change that. With the flag at 0 it leaves out the faces with a corner very far out (the last point below), and it decides from how near a polygon is drawn:

- Without UseNearClip a polygon is drawn when its depth is at least the near plane: at 80 but not at 79 after slInitSystem or slZdspLevel(1), at 40 but not at 35 with level 2, and at 20 but not at 15 with level 3 (the last two in steps of 5).
- With UseNearClip it starts closer. After slInitSystem it is drawn at 41 but not at 40, both flat and turned 45 degrees about X. In steps of 5, level 1 gives 45 but not 40, level 2 gives 25 but not 20, and level 3 also gives 25 but not 20.
- **The rule at every level (#545).** With N the near plane, MsScreenDist shifted right by the level (slZdspLevel), and K the face's key ("The depth of the key", at the head of this file): without UseNearClip the face is drawn when K's integer part is at least N's integer part; with UseNearClip when K, with its fraction, is above N's integer part halved, and not when its four corners, where the command gets them, are all outside the window ("Inside and outside" in sprite.md: x from -160 to 159 and y from -112 to 111 about the center of slInitSystem's window). The four corners count even when the window is inside the quad: a square from -113 to 112 dots at z 200 isn't drawn with UseNearClip and is without it. So after slPerspective(DEGtoANG(60.0)) (MsScreenDist 011535DB), level 3's N is 34.65: without UseNearClip a flat quad is drawn from 34.0, with it above 17.0. The near plane 80's 41 and 40 are this rule's; at z 20, level 2's quad isn't above 20, and level 3's, which is above 10, has its four corners outside (the quad at x 5 and y 3; at z 25 it has one inside).
- Measured (#545): flat quads at every level from 1 to 7, with MsScreenDist 00A00000 and 011535DB, each distance and level in a program of its own: z from 0.25 to 64 in quarters with each option, then UseNearClip in 1/64 steps about each threshold, with the quad 2 units and 1/4 unit across (the 2-unit quad has all four corners outside below z 1.44 with 00A00000, which hid the threshold at levels 6 and 7); and 23 shapes at z 200, inside the window or with their four corners outside, with each option ([`records/list_near_levels.txt`](records/list_near_levels.txt), 8338 faces). The rule gives every command; the near plane with its fraction in place of its integer part misses 161 with UseNearClip and 14 without, the key's integer part with UseNearClip 556, and leaving the four corners out 238. The same programs with the calls in reverse order drew the same commands. It also gives the 176 lines of [`records/near_clip.txt`](records/near_clip.txt) with angle 0 in its "start" and "level n" parts (without the four corners, 2 miss). Where both options draw the quad, it has the same corners, whether the flag is 0, 1 or not set yet. The flag makes no difference for a 40 unit quad that is in front of the plane.
- For a quad 120 units wide and 240 high, turned so that one edge passes the near plane, the corners more than 512 dots from the center differ with the flag. With 0, and z at 60, the two nearest corners are (-440, -586) and (520, -586). With 1 or no call they are (-358, -477) and (422, -477). The rule of "Points very far out", taken from flat quads, gives the corners with 1 or no call from those with 0 in all 100 cases, 76 of them with a corner moved. With a smaller angle only one corner moves, (520, -510) to (487, -479). Both flags give the same corners once the quad is far enough away. UseNearClip made no difference in any of these 75 cases.
- **With 0, UseNearClip and a corner very far out (#1056).** After slNearClipFlag(0) a face with UseNearClip isn't drawn when one of its corners is out of -1024 to 1023, across or down (dots from the center): with the corner at 1023 to the right or down it is drawn and at 1024 it isn't, and to the left or up it is drawn at -1024 and not at -1025, diagonals included. Without UseNearClip, or with the flag at 1, which brings the corner closer, it is drawn out to the last corner tried, 8100. Measured: native emulator, chevoz a9ed3799, Sega's SGL: [`records/list_near_out.txt`](records/list_near_out.txt), a quad at z 160 with three corners inside the window and one far out in eight directions, dot by dot about the limit, with both options and both flags. //? Not measured: two or more corners out, another window or resolution than slInitSystem's, and the console.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: a quad drawn with slPutPolygon in every frame, and VDP1's table 3 read after 3 of them, in 288 cases with the small quad (3 flag states, both options, 4 angles and 12 distances), 188 for the levels and the first distance drawn, and 150 for the large quad (3 flag states, both options, 5 angles and 5 distances): [`records/near_clip.txt`](records/near_clip.txt). Every flag state was set once, in the order no call, 0, 1.

With corners on both sides of the near plane, the face is drawn or not by its key alone, against the near plane, or above 40 with UseNearClip ("Near and far are the key's", at the head of this file, #386).

//? Not measured: from how near slPutPolygonX and textured polygons are drawn, the four corners outside another window than slInitSystem's, and on the console.
An earlier frame changes what is drawn nearer than the near plane, and what decides it is the program's time, not its calls: measured on the console (#818; [`records/near_state_console.txt`](records/near_state_console.txt), five discs; the native's faces in [`records/list_near_state.txt`](records/list_near_state.txt)). After a frame at level 1 with No_Option faces nearer than the near plane and a frame with 8 UseNearClip faces nearer than UseNearClip's limit, a later level 3 draws some of its faces nearer than the near plane, at the projection of the same quad at z MsScreenDist >> 3: of a frame of 256 faces whose rule gives 177 commands (79 faces nearer than the near plane), the console drew 243 to 252. Whether it comes depends on what the program does between frames: with no pause after each frame both level-3 frames drew more, every time, even in a run with no near frames before it once a run had them (discs A and B); with a pause, only the first frame after the near frames, and with a pause of 7 ms only in the first of three such runs (discs C and D) where one of 50 ms brought it in all three (disc E). The program's first two level-3 frames, after slInitSystem and 8 frames with nothing drawn, drew 0 and 96 commands on three discs, with no near frames before them. The same calls giving different frames, no rule of the calls gives SGL's result here: ours draws by the rule ("Near and far are the key's", at the head of this file), and libsgl keeps no exception for it, since no list of SGL's results exists for a program to rely on. The native draws other counts: its master spends 5.6 ms on 256 slPutPolygon calls where the console spends 10.4 to 11.2 (#847).

## `slPerspective`

`void slPerspective(ANGLE)`

Sets the perspective's angle of view: after slPerspective(60 degrees), a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200) projected to corners (-14, -21), (41, -21), (41, 34), (-14, 34) where without the call it gave (-8, -12), (23, -12), (23, 19), (-8, 19).

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slPerspective(DEGtoANG(60.0))`.
- VDP1 command table 3: CMDXA FFF8 to FFF2, CMDYA FFF4 to FFEB, CMDXB 0017 to 0029, CMDYB FFF4 to FFEB, CMDXC 0017 to 0029, CMDYC 0013 to 0022, CMDXD FFF8 to FFF2, CMDYD 0013 to 0022

**The rule (#386).** slPerspective(a) sets MsScreenDist (system.md) to W times 2 to the 32, divided by |T| and rounded down, or 7FFFFFFFH when that is larger or T is 0. W is half the screen width in dots (160 with TV_320x224 and TV_320x240, 352 with TV_704x480), and T, in 16.16, is the tangent SGL's slTan gives for the angle 4j with j = (a + 4) / 8, rounded down: the half angle, in steps of 8. For j up to 2048 (a up to 3FFBH, 90 degrees) T is the true tangent of pi j / 8192 times 65536, rounded down; above it no rule was found, so T is given for each j from 2049 to 8192 in [`records/slPerspective.txt`](records/slPerspective.txt), with the SHA-256 of the 65535 distances. So 60 degrees gives 011535DB and 90 degrees 00A00000, the value slInitSystem leaves. The projection takes this distance with its fraction cleared ("The projection", at the head of this file). (MsScreenDist read right after slPerspective(a) for every a from 0001H to FFFFH with TV_320x224, and every 512th a with TV_704x480 and TV_320x240; the rule and the record give all 65793 readings.)

//? Not measured: why slTan's values above j = 2048 are what they are; what the projection does with 7FFFFFFFH (after slPerspective(0) the next slSynch didn't return, once, not followed up).

## `slPutPolygon`

`bool slPutPolygon(PDATA *)`

Draws the polygon model for this frame: with a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), the frame's VDP1 list held, after SGL's clipping and local-coordinate commands (tables 0 to 2), a polygon command (table 3: CMDCTRL 0004, CMDPMOD 0028, CMDCOLR 801F) with corners (-8, -12), (23, -12), (23, 19), (-8, 19) from the local origin, and it returned 1. The quad shows on screen as a 32 by 32 dot red square.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygon(&poly)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000
- returned (ret1): 00000001

//? Not measured: textured, Gouraud and lit polygons. #271 measured the sort, the models with several faces ("Models with several faces", at the head of this file) and what makes it return 0 ("The limits" in sprite.md).

## `slPutPolygonS`

`bool slPutPolygonS(PDATA *)`

With a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), the frame's VDP1 list held the same polygon command as slPutPolygon's (table 3, same corners and color), and it returned 1.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygonS(&poly)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000
- returned (ret1): 00000001

//? Not measured: in what slPutPolygonS differs from slPutPolygon: with this quad, and with the models of several faces of #271 ("Models with several faces", at the head of this file), they gave the same commands; and so they did with points very far out, with slNearClipFlag's two values, and with points nearer than a quarter of the near plane (#1056).

## `slPutPolygonX`

`void slPutPolygonX(XPDATA *, FIXED *)`

With a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), one normal per vertex pointing at the viewer and a light vector (0, 0, 1), the frame's VDP1 list held the same polygon command as slPutPolygon's (table 3, color 801F, the same corners).

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygonX(&polyx, light)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000

//? With the models of several faces of #271 ("Models with several faces", at the head of this file) it gave slPutPolygon's commands. Not measured: the polygon was flat and unlit in its attributes, so the light and the vertex normals changed nothing seen here; a Gouraud or lit polygon is the case still to measure.

## `slSetAmbient`

`void slSetAmbient(uint16_t)`

On the lit quad (UseLight, the default light), slSetAmbient(7C1F) changed nothing: CMDCOLR stayed BDFF.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: the ambient color with a light that does not face the polygon, where it would show.
//? The case changed nothing the dump sees and printed no value: the calls `slSetAmbient(0x1234)`; `slSetAmbient(0x5678)`; `slSetAmbient(0x9ABC)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetDepthLimit`

`void slSetDepthLimit(uint32_t, uint16_t, uint16_t)`

With UseDepth in the quad's sort byte the polygon is drawn in Gouraud mode: CMDPMOD 002C and CMDGRDA 0006 where the plain quad has 0028 and 0000. slSetDepthLimit(0, 4, 5) changed CMDGRDA from 0006 to 001F.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

**The rule (#386).** slSetDepthLimit(near, depth, step) sets the level a UseDepth face gets in CMDGRDA: its key minus near, shifted right by depth - step, and kept from 0 to 2 to the step, minus 1. The level is added to the table number slSetDepthTbl's second argument gives (0 without it: 8000H gave 8006 above), and isn't kept to the table's count: see slSetDepthTbl (#544). near is in whole units, not 16.16: with 100 a face at z 134 got 1 and one at 118 got 0, and 640000H gave 0 everywhere. Before any call the levels are those of slSetDepthLimit(0, 10, 5), z / 32 up to 31, and the 0006 above is the quad at z 200. With depth below step it isn't that rule: see below (#626). (A flat quad with UseDepth and CL32KRGB at 127 depths from 86 to 5132, after each of 14 calls: (0, 10, 5), (0, 12, 5), (0, 11, 4), (0, 13, 8), (0, 16, 8), (0, 9, 3), (100, 10, 5), (640000H, 10, 5), and (0, 4, 5), (0, 5, 5), (0, 1, 5), (0, 1, 8), (0, 2, 8) and (0, 4, 10) with depth below step; the rule gives every CMDGRDA of the 8 calls with depth of step or more, the other 6 gave the top level at every depth, and CMDPMOD is 002C in all.)

**Depth below step (#626).** With k the key's whole part less near: from k = 2^depth - 1 up the level is the top one, 2^step - 1 (with step 12 and 20 only the word's low 12 bits were read, all ones); at k = 0 and below it is 0; and in between, k from 1 to 2^depth - 2, the program stops: slPutPolygon returns 1 and the slSynch after it never returns. Nothing in between gave a level. So with depth 1 every key has a level, and with (0, 8, 12) and (1, 8, 20), which stopped a program whose quads started at z 86, the first z was one of those in between. There is no level to give there: SGL hangs. With depth equal to step the rule above holds: k itself, kept to the top.

Measured (#626): native emulator, chevoz cad81ca2, Sega's SGL: [`records/depth_near.txt`](records/depth_near.txt), one quad a frame with z going down one by one, and programs with one z each. The edge is where this says in the 10 settings with depth of 2 or more and below step: 15 gives the top and 14 stops with (0, 4, 5) and (0, 4, 10), 3 and 2 with (0, 2, 8), 95 and 94 with (80, 4, 5), also with 0.5 more in z and with slZdspLevel(1), 83 and 82 with (80, 2, 8), 87 and 86 with (80, 3, 5) and (80, 3, 4), 207 and 206 with (80, 7, 8), 255 and 254 with (0, 8, 12), 256 and 255 with (1, 8, 20); (80, 1, 5) has its top at 81 and 0 at 80, with no stop. Alone in a program, keys 81, 83, 87, 91 and 93 stop with (80, 4, 5), 81 with (80, 2, 8) and 200 with (80, 8, 12), and 80 gives 0 with the three. A shift to the left by step - depth, k << 1 for (0, 4, 5), would give 30 at 15, where the level is 31. The controls: (80, 10, 5) gives 0 from 84 down, and (80, 5, 5) 4, 3, 2, 1 and 0 from 84 to 80.

//? Not measured: whether the level takes the face's key or another z (the quads were flat, so their corners and key agree). slSetDepthLimit(0, 0, 5) didn't return; why isn't known. (2, 3, 10) stopped a run that didn't tell at which z; its depth is below step too. Nothing on the console.
//? The case changed nothing the dump sees and printed no value: the calls `slSetDepthLimit(toFIXED(1.0), 0x0001, 0x0001)`; `slSetDepthLimit(toFIXED(10.0), 0xFFFF, 0x0002)`; `slSetDepthLimit(toFIXED(100.0), 0x00FF, 0x00FF)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetDepthTbl`

`void slSetDepthTbl(uint16_t *, uint16_t, uint16_t)`

**The rule (#544).** slSetDepthTbl(table, number, count) writes, before it returns, count entries of 8 bytes into VDP1 VRAM from number * 8 on: entry i is four words, each table[i] as it is (bit 15 isn't set). Nothing else changes from 64 bytes before the first entry to 128 after the last. The table is copied by the call: changed after it, VRAM kept the old words through the next slSynch. count isn't kept to 32: 33 and 64 wrote 33 and 64 entries. A UseDepth face's CMDGRDA is number plus its level from slSetDepthLimit, and the level isn't kept to count: with number A003 and count 5, a face at level 31 got A022. Its CMDPMOD is 00EC with SGL's ATTRIBUTE macro (CL32KRGB and sprPolygon), the plain face's 00E8 with Gouraud on.

Measured (#544): native emulator, slSetDepthLimit(80, 10, 5) once, then 18 cases, each in its own frames: the VRAM about number * 8 filled with A55A, the call, the words read right after it and after the frame's slSynch, and six UseDepth faces at levels 0, 1, 5, count - 1, count and 31. The cases: numbers 8000, E000 (32), E020 (16), E040 (8); 9000 with counts 1, 2, 3, 7, 8, 9, 16, 31, 33 and 64; 6000, 8001 and C000 (32), A003 (5); tables of grey ramps, colours with bit 15 at 0, random words and FFFF followed by 1, 2, 3. Recorded in [records/list_depth_tbl.txt](records/list_depth_tbl.txt). The rule gives every word and every CMDGRDA, in this order and in reverse order; broken copies miss: bit 15 set 9 of 18 cases, one word an entry or two colours an entry 18, count kept to 32 2; the level kept to count - 1, 27 of 108 faces. The control, the calls off, printed none of these lines.

Earlier measurements, before the rule:

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slSetDepthTbl(depth_tbl, 0xe000, 32)`; `slSetDepthTbl(depth_tbl, 0xe020, 16)`; `slSetDepthTbl(depth_tbl, 0xe040, 8)`.
- VDP1 VRAM beyond the command tables: 224 bytes differ, from 0x25c70000

On the UseDepth quad, slSetDepthTbl(a table of 32 colors from 8000 to FFFF, 0x8000, 32) changed CMDGRDA from 0006 to 8006 and 252 bytes of VDP1 VRAM from 0x25C40002 on.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

Their byte counts are against a dump without the call, whose VRAM there wasn't recorded, so they aren't checked word by word.

//? Not measured: count 0; a number whose entries run past the end of VDP1 VRAM; the console.

## `slSetFlatColor`

`void slSetFlatColor(uint16_t)`

On the lit quad (UseLight, the default light), slSetFlatColor(7C1F) changed CMDCOLR from BDFF to BC1F; on the unlit quad (round 1) it changed nothing.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: other colors; what the color is combined with.
//? The case changed nothing the dump sees and printed no value: the calls `slSetFlatColor(0x1234)`; `slSetFlatColor(0x5678)`; `slSetFlatColor(0x9ABC)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetGouraudColor`

`void slSetGouraudColor(uint16_t)`

Makes a color table of 32 entries for slPutPolygonX's Gouraud shading (`slInitGouraud`), from one color. Each of entry i's three channels is i + c - 31, where c is that channel of the color, and 0 when that is below 0. Bit 15 is 0, whatever the argument's is. So entry 31 is the color and each entry before it is one step darker in every channel.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: all 32 entries for C_RGB(31, 31, 31), (10, 20, 5), (0, 0, 0), (1, 2, 3) and (16, 8, 24), and for 7FFF and 0421 ([`records/gouraud.txt`](records/gouraud.txt)). The rule gives the 256 words, the starting table's included, and it doesn't with c x i / 31 instead.

//? Not measured: on the console.

## `slSetGouraudTbl`

`void slSetGouraudTbl(uint16_t *)`

Makes the 32 colors at the address the color table of slPutPolygonX's Gouraud shading (`slInitGouraud`). Entry 0 is for a normal along the light and entry 31 for one against it. The colors go to the program's table as they are, bit 15 included. It replaces the table of slSetGouraudColor, and that one replaces it, whichever is called last.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: with a table whose entry i is 8000H + i the four vertices' words were 8000, 8000, 8001 and 8003, and with one whose entry i is 8000H + 400H (31 - i), they were FC00, FC00, F800 and F000. After slSetGouraudColor(C_RGB(31, 0, 0)) they were 0000, 0000, 0001 and 0003, and after the first table again, its values ([`records/gouraud.txt`](records/gouraud.txt) has the 960 words of the index's rule, all with the first table).

//? Not measured: whether SGL reads the table in the call or keeps its address and reads it when it draws (the tables here were static and were never changed).

## `slWindow`

`bool slWindow(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t)`

Sets the 3D window: after slWindow(5, 5, 155, 105, 80, 55, 50), the last of three calls, the frame's VDP1 user clipping command (table 1) spans (5, 5) to (155, 105), the local coordinates command (table 2) is (55, 50), and the red quad at z 200 was not drawn (table 3 is END): the fifth argument, 80, is a depth limit the quad is beyond.

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slWindow(0, 0, 160, 112, 80, 56, 100)`; `slWindow(10, 10, 150, 100, 80, 55, 200)`; `slWindow(5, 5, 155, 105, 80, 55, 50)`.
- VDP1 command table 1: CMDXA 0000 to 0005, CMDYA 0000 to 0005, CMDXC 013F to 009B, CMDYC 00DF to 0069
- VDP1 command table 2: CMDXA 00A0 to 0037, CMDYA 0070 to 0032
- VDP1 command table 3: CMDCTRL 0004 to 8000 (END here now)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(1, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(-1, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(2, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(100, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(-100, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(255, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0x7FFF, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 1, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, -1, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 2, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 100, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, -100, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 255, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0x7FFF, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 0, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 1, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, -1, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 2, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 100, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, -100, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 255, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 0x7FFF, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 0, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 1, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, -1, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 2, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 100, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, -100, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 255, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 0x7FFF, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 0, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 1, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, -1, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 2, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 100, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, -100, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 255, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 0x7FFF, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 0, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 1, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, -1, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 2, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 100, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, -100, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 255, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 0x7FFF, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 0)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 1)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, -1)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 2)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, -100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 255)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 0x7FFF)`: printed ret1=00000001

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: that the quad's absence is the depth limit (a window with a limit past 200 is the case that shows it); what the earlier calls left; the first call's (0, 0, 160, 112, 80, 56, 100) user clipping.

## `slZdspLevel`

`void slZdspLevel(uint16_t)`

Moves the nearest depth that is drawn: the plain quad at z 15 is not drawn without the call (table 3 END) and is drawn after slZdspLevel(7) (table 3 a polygon command); at z 200, slZdspLevel(1) and slZdspLevel(7) changed nothing.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

**Levels (#386).** The near plane is MsScreenDist shifted right by the level, 80.0 before any call (level 1): "The z that returns 0, and the near plane" in sprite.md. Only 1 to 7 are taken: slZdspLevel(0), and every value above 7 measured (8 to 17, 20, 24, 31, 32, 33, 63, 64, 255, 256, 7FFFH, 8000H and FFFFH), changed nothing, and the level set before stayed. (The near plane read through slSetSprite's return, halving over the FIXED values, after slZdspLevel(3) and then each value: 1 to 7 gave 00500000 to 00014000, each half the one before, and the rest 00140000, level 3's.)

What a level does to the polygons' near plane, at every level, is in slNearClipFlag above (#545), and the least z it takes a polygon's point at in "The least z of a point", at the head of this file (#1056).
//? The case changed nothing the dump sees and printed no value: the calls `slZdspLevel(1)`; `slZdspLevel(0x8000)`; `slZdspLevel(0xFFFF)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.
