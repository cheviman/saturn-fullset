/**
 *    Name:         lamps.h
 *    Description:  A model's light from a list of lamps, with the shadows of its own faces (#957): satasset mesh --lamps
 *                  (lamps.c says the file's format and the arithmetic)
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: groups, #1010)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_LAMPS_H
#define SATASSET_LAMPS_H

// The most groups of a list, and a name's most characters and its end: it is part of a C name.
#define LAMP_GROUPS_MAX 16
#define LAMP_GROUP_NAME 25
// In place of a group: none of them, or a lamp that is in none.
#define LAMP_NO_GROUP -1

typedef struct {
	double at[3];
	double color[3];
	double reach;
	int group;
} Lamp;

typedef struct {
	double ambient[3];
	Lamp *items;
	int count;
	char groups[LAMP_GROUPS_MAX][LAMP_GROUP_NAME];
	int group_count;
} Lamps;

// A triangle that casts a shadow, and the face of the model it is of.
typedef struct {
	double corners[3][3];
	int face;
} LampWall;

// Reads the list. 0, or 1 with the reason and its line on stderr; lamps_free after either.
int lamps_read(const char *path, Lamps *lamps);
void lamps_free(Lamps *lamps);

// The light on a corner of a face: at, the corner; centre, the face's; normal, one long, where it looks. Each channel of
// out is from 0, none, to 1, the material's colour as it is. The lamps
// of the group without are left out.
void lamps_light(const Lamps *lamps, const LampWall *walls, int wall_count, int face, const double *at,
	const double *centre, const double *normal, int without, double *out);

#endif
