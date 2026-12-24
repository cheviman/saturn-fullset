/**
 *    Name:         project.h
 *    Description:  Which version of Janus a project is built with, and its move to another (#43): janus pin and janus
 *                  migrate, and the pinned version's janus run in this one's place.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_PROJECT_H
#define JANUS_PROJECT_H

#include <stddef.h>

/* A .in file of the template with its @JANUS_...@ replaced (janus.c). 0, or -1 with the reason said. */
int render_in_file(const unsigned char *src, size_t len, const char *project, const char *title, const char *root,
	const char *file_label, unsigned char **out, size_t *out_size);

/* When the project's janus-version.txt names another version than this janus's, runs that one's janus with the same
   command line: 1, and *rc is its result (or the failure's, with the reason said). 0 when this janus is the one. */
int run_pinned(const char *root, const char *project, int argc, char **argv, int *rc);

int cmd_pin(const char *root, int argc, char **argv);
int cmd_migrate(const char *root, int argc, char **argv);

#endif
