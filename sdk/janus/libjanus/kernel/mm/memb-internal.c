#include <gamemath/defs.h>

#include "memb-internal.h"

int
__memb_memb_request_init(memb_t *memb, void *pool,
    const memb_request_t *request)
{
    assert(memb != NULL);
    assert(pool != NULL);

    assert(request->block_count != 0);
    assert(request->block_size != 0);

    const size_t ref_size = sizeof(memb_ref_t) * request->block_count;
    memb_ref_t * const refs = request->malloc_func(ref_size);
    assert(refs != NULL);

    memb->type = MEMB_TYPE_SET;
    memb->size = request->block_size;
    memb->count = request->block_count;
    memb->refs = refs;
    memb->pool = pool;
    /* memb_memb_free frees a set's refs with it (#121): libyaul left it unset, so freeing a pool
     * set over the caller's memory called whatever the field held */
    memb->free = request->free_func;

    memb_init(memb);

    return 0;
}

int
__memb_memb_request_alloc(memb_t *memb, const memb_request_t *request)
{
    assert(memb != NULL);

    assert(request->block_count != 0);
    assert(request->block_size != 0);

    const uint32_t align = max(request->align, 4UL);

    const size_t ref_size = sizeof(memb_ref_t) * request->block_count;
    const size_t pool_size = request->block_size * request->block_count;

    /* Allocate all memory needed in a single request */
    void * const area = request->memalign_func(align, ref_size + pool_size);
    assert(area != NULL);

    const uintptr_t area_ptr = (uintptr_t)area;

    memb->type = MEMB_TYPE_DYNAMIC;
    memb->size = request->block_size;
    memb->count = request->block_count;
    memb->refs = (void *)(area_ptr + pool_size);
    /* Have the pool be at the top of the allocation request for alignment */
    memb->pool = (void *)area_ptr;

    memb->free = request->free_func;

    memb_init(memb);

    return 0;
}
