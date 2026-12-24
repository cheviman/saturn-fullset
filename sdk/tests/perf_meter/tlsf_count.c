/**
 *    Name:         tlsf_count.c
 *    Description:  Janus's tlsf.c with each pool's walks counted (#605), for walks.c. The file defines every symbol of
 *                  libjanus's tlsf.o, so ld takes this one and not the library's; the allocator's code is the same.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <mm/tlsf.h>

#include "tlsf_count.h"

// tlsf.h names Janus's allocator __janus_ by macros: its walk takes another name here, and the counted one below that.
#undef tlsf_pool_walk
#define tlsf_pool_walk	_pool_walk_real
static void _pool_walk_real(tlsf_pool_t pool, tlsf_walker_t walker, void *user);
#include "../../janus/libjanus/kernel/mm/tlsf.c"
#undef tlsf_pool_walk
#define tlsf_pool_walk	__janus_tlsf_pool_walk

typedef struct walk {
	tlsf_walker_t walker;
	void *user;
	tlsf_count_t *count;
} walk_t;

tlsf_count_t tlsf_counts[TLSF_COUNT_POOLS];

static void
_count_walker(void *ptr, size_t size, int used, void *user)
{
	walk_t * const walk = user;

	walk->count->blocks++;
	walk->walker(ptr, size, used, walk->user);
}

void
tlsf_pool_walk(tlsf_pool_t pool, tlsf_walker_t walker, void *user)
{
	for (uint32_t i = 0; i < TLSF_COUNT_POOLS; i++) {
		tlsf_count_t * const count = &tlsf_counts[i];

		if ((count->pool == NULL) || (count->pool == pool)) {
			walk_t walk = { .walker = walker, .user = user, .count = count };

			count->pool = pool;
			count->walks++;
			_pool_walk_real(pool, _count_walker, &walk);
			return;
		}
	}
}
