/**
 *    Name:         assert.h
 *    Description:  Stands in for the C library's assert.h in cdfs_test. Janus's CD file system headers
 *                  check their structures' Saturn sizes with static_assert, and on the PC those sizes
 *                  differ: sector_buffer_t is a union of uint32_t, uint16_t and uint8_t arrays, and
 *                  cdfs_filelist_entry_t's alignment and size depend on the host's pointer width. The
 *                  test reaches every field by name, never by its offset, so the size checks are left
 *                  out. A failed assert goes to cdfs_test_assert_failed, so the test can expect one
 *                  (#187).
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CDFS_TEST_ASSERT_H
#define CDFS_TEST_ASSERT_H

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

// cdfs_test.c: jumps back to a case that expects the assert, or prints it and aborts.
void cdfs_test_assert_failed(const char *file, int line, const char *expression);

#define assert(e)	((e) ? (void)0 : cdfs_test_assert_failed(__FILE__, __LINE__, #e))

// A declaration, so the ';' after each static_assert(...) at file scope still closes one.
#define static_assert(...)	extern int cdfs_test_static_assert_skipped

#endif
