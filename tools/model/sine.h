/**
 *    Name:         sine.h
 *    Description:  gamemath's table of the sine for view.cpp: sine.c.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The entry's sine in fix16, 1024 of them a turn.
int32_t satmodel_sine(unsigned entry);

#ifdef __cplusplus
}
#endif
