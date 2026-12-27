/**
 *    Name:         reload.h
 *    Description:  janus reload (#28): a running program's assets, converted and sent again as their files change.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_RELOAD_H
#define JANUS_RELOAD_H

int cmd_reload(const char *root, int argc, char **argv);
int cmd_log(const char *root, int argc, char **argv);

#endif
