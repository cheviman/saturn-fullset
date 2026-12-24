/**
 *    Name:         sha256.h
 *    Description:  SHA-256 (FIPS 180-4) of a file, which the updater checks a package and each of its files by (#43).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_SHA256_H
#define JANUS_SHA256_H

/* 64 hexadecimal digits and the 0. */
#define SHA256_TEXT_SIZE 65

/* The file's SHA-256 in lower case and its size in bytes. 0, or -1 when it can't be read. */
int sha256_file(const char *path, char text[SHA256_TEXT_SIZE], unsigned long long *size);

#endif
