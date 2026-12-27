/**
 *    Name:         dae.h
 *    Description:  satasset's COLLADA reader (#1047): a .dae's scene into what gltf.h gives of a glTF's (dae.c).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_DAE_H
#define SATASSET_DAE_H

#include "gltf.h"

// Reads path's scene into out, which gltf_free gives back, also after a failure. Returns 0, or 1 after a message on
// stderr that names the file, the line and the element it can't take ("satasset: <path>: line <n>: <element>: ...").
int dae_read(const char *path, Gltf *out);

#endif
