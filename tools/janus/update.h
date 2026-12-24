/**
 *    Name:         update.h
 *    Description:  The versions of Janus installed side by side in one folder, which one is current, and the updater
 *                  that adds one (#43). How they lie in the folder is in update.c.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_UPDATE_H
#define JANUS_UPDATE_H

#include <stddef.h>

/* A release's version, x.y.z and nothing else. */
typedef struct {
	int part[3];
} release_version;

int version_parse(const char *text, release_version *v);	/* 0, or -1 when text is no version */
int version_compare(const release_version *a, const release_version *b);

/* The version of the Janus installed at <root>: its MANIFEST.json's, or this program's own when it has none (an
   install made from the repository). malloc'd. */
char *installed_version(const char *root);
/* The folder of the installed <version> beside <root>'s, or NULL. */
char *find_installed(const char *root, const char *version);

/* One release's part of a CHANGELOG.md: the text after its "## x.y.z" heading, up to the next. */
typedef void (*changelog_cb)(const char *heading, size_t heading_size, const char *body, size_t body_size, void *user);
/* Calls cb for each release after <from> up to <to>, as the file has them, the newest first. How many. */
int changelog_between(const char *text, const char *from, const char *to, changelog_cb cb, void *user);

/* The commands. root: this janus's install. Their result is janus's: 0, 1 it failed, 2 a wrong command line. */
int cmd_update(const char *root, int argc, char **argv);
int cmd_rollback(const char *root, int argc, char **argv);
int cmd_use(const char *root, int argc, char **argv);
int cmd_versions(const char *root, int argc, char **argv);

#endif
