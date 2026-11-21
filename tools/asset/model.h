/**
 *    Name:         model.h
 *    Description:  satasset's mesh format (#85): a Wavefront OBJ model into libmic3d's mesh (model.c).
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MODEL_H
#define SATASSET_MODEL_H

// The format's name on satasset's command line.
#define MODEL_FORMAT "mesh"

// satasset's main hands a mesh conversion over whole, with its own arguments: a model is not a picture,
// so none of the picture formats' steps (stb_image, the RGB1555 pixels) apply. Returns the exit code.
int model_main(int argc, char **argv);

#endif
