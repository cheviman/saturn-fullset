/**
 *    Name:         dae.h
 *    Description:  satasset's COLLADA reader (#1047): a .dae's scene into what gltf.h gives of a glTF's (dae.c).
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     29-12-2026 (0.2.0: skins and animations, #1088)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_DAE_H
#define SATASSET_DAE_H

#include "gltf.h"

// Reads path's scene into out, which gltf_free gives back, also after a failure. Returns 0, or 1 after a message on
// stderr that names the file, the line and the element it can't take ("satasset: <path>: line <n>: <element>: ...").
// pose is the moment of one of its animations the scene is read at, as gltf_read's; NULL reads it as it stands.
int dae_read(const char *path, GltfPose *pose, Gltf *out);

// Whether a file is COLLADA's, by its name's end, ".dae" in any case.
int dae_named(const char *path);

// gltf_read, or dae_read when the name says so.
int scene_file_read(const char *path, GltfPose *pose, Gltf *out);

#endif
