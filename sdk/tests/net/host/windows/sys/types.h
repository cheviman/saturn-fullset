/**
 *    Name:         types.h
 *    Description:  Windows's <sys/types.h> with POSIX's ssize_t (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

typedef intptr_t ssize_t;
#define SSIZE_MAX INTPTR_MAX
