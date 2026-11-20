/**
 *    Name:         queue.h
 *    Description:  Janus's own sys/queue.h for smpc_test, on every host: MSVC has none and glibc's and
 *                  macOS's differ from Janus's, whose TAILQ the peripheral list is. Janus's libc folder
 *                  can't go on the include path (its stdlib.h and string.h would replace the host's).
 *    Version:      0.1.0
 *    Created:      20-11-2026
 *    Modified:     20-11-2026
 *    Author:       Sebastian Toyos
 */

#include "../../../../janus/libjanus/libc/libc/sys/queue.h"
