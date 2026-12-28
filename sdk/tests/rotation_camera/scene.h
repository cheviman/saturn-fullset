// The #1108 disc's scene, read by main.c and by camera.py. World y is up; a map's dot (u, v) is at the world point
// x = origin_x + u / dots, z = origin_z + v / dots (the floor's v the other way, to prove flip_z).

// Screen dots and lines, the focal distance (90 degrees at 320 dots) and the view's centre.
#define SCREEN_W 320
#define SCREEN_H 224
#define FOCAL 160
#define CENTRE_X 160
#define CENTRE_Y 112

// Map dots a world unit.
#define DOTS 16
// The floor: 6 x 6 pages of 32 x 32 tiles of 16 x 16 dots, 3072 x 3072, planes of 2 x 2 pages; 4 x 4 pages of 2 x 1
// planes in the wide disc.
#define FLOOR_PAGES 6
#define FLOOR_PLANE_PAGES 4
#define WIDE_PAGES 4
#define WIDE_PLANE_PAGES 2
#define FLOOR_Y 0
#define FLOOR_ORIGIN_X -96
#define FLOOR_ORIGIN_Z -96
#define FLOOR_FLIP_Z 1
// The ceiling: 4 x 4 pages, 2048 x 2048, planes of 2 x 2 (2 x 1 in the wide disc).
#define CEILING_PAGES 4
#define CEILING_PLANE_PAGES 4
#define CEILING_Y 24
#define CEILING_ORIGIN_X -64
#define CEILING_ORIGIN_Z -64
#define CEILING_FLIP_Z 0

// A map's colour squares are SQUARE_TILES x SQUARE_TILES tiles; square (i, j) has colour 1 + (3 i + 5 j) mod 7.
#define SQUARE_TILES 4
#define COLOURS 7

// Colours in 5 bits, red green blue, floor 1 to 7, ceiling 1 to 7, the walls and the counter's squares.
#define FLOOR_COLOURS { {31,0,0}, {0,31,0}, {0,0,31}, {31,31,0}, {31,0,31}, {0,31,31}, {31,31,31} }
#define CEILING_COLOURS { {16,0,0}, {0,16,0}, {0,0,16}, {16,16,0}, {16,0,16}, {0,16,16}, {16,16,16} }
#define WALL_COLOURS { {24,12,0}, {12,24,0}, {0,12,24}, {24,0,12} }

// The walls: from (x0, z0) to (x1, z1), from y0 up to y1.
#define WALL_COUNT 4
#define WALLS { {-16,-24, -8,-24, 0, 8}, {8,-24, 8,-16, 0, 12}, {-24,8, -24,16, 16, 24}, {16,16, 8,24, 0, 24} }

// The pose counter: COUNTER_BITS squares of COUNTER_DOTS dots, bit 0 at the left, from dot (COUNTER_X, COUNTER_Y).
#define COUNTER_BITS 5
#define COUNTER_DOTS 6
#define COUNTER_STEP 8
#define COUNTER_X 8
#define COUNTER_Y 8
