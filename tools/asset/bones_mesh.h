/**
 *    Name:         bones_mesh.h
 *    Description:  satasset's bones format (#1173): a glTF with a skin into the mesh of mic3d/bones.h (bones_mesh.c).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_BONES_MESH_H
#define SATASSET_BONES_MESH_H

// The format's name on satasset's command line.
#define BONES_FORMAT "bones"

// satasset's main hands the conversion over whole, with its own arguments, as a model's (model.h). Returns the exit code.
int bones_main(int argc, char **argv);

#endif
