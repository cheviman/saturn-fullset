/**
 *    Name:         release.h
 *    Description:  janus release (#440): a project's release disc, built, checked against the Saturn's requirements and
 *                  run to its check, then written with its SAROO folder.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_RELEASE_H
#define JANUS_RELEASE_H

/* janus.c's: a project's check, and the one .cue in its disc_dir_rel (NULL with the reason said). */
int cmd_check(const char *root, int argc, char **argv);
char *find_disc(const char *project, const char *disc_dir_rel, const char *build_hint);

int cmd_release(const char *root, int argc, char **argv);

#endif
