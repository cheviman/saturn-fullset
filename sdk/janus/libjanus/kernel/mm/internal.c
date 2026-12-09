/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <sys/cdefs.h>

#include <mm/tlsf.h>
#include <mm/mm_stats.h>

#include <scu/map.h>

#include <internal.h>

#include <crash/crash-internal.h>

#define TLSF_HANDLE_PRIVATE       (0)
#define TLSF_HANDLE_USER          (1)
#define TLSF_HANDLE_COUNT         (2)

#define TLSF_POOL_PRIVATE_START ((uint32_t)&_private_pool[0])
#define TLSF_POOL_PRIVATE_SIZE  (0xA000)

/* Past the program, and past the symbol table its binary may carry after it (#25): __crash_symbols_size_get is 0
 * with none */
#define TLSF_POOL_USER_START    ((uint32_t)&__end + __crash_symbols_size_get())
#define TLSF_POOL_USER_END      (HWRAM(HWRAM_SIZE))

static uint8_t _private_pool[TLSF_POOL_PRIVATE_SIZE];

/* The user pool's end, for __mm_stats_walk: the end of high work RAM unless __mm_init_heap_end said another (#269) */
static uint32_t _user_pool_end = TLSF_POOL_USER_END;

static tlsf_t _tlsf_handles[TLSF_HANDLE_COUNT];

static mm_stats_walker_t _current_stats_walker;
static mm_stats_walk_entry_t _current_entry;

static void _stats_walker(tlsf_t tlsf, mm_stats_walker_t walker, void *work);

static void _default_stats_walker(const mm_stats_walk_entry_t *walk_entry);

static void _tlsf_walker(void *ptr, size_t size, int used, void *user);

#if defined(MALLOC_IMPL_TLSF)
/* The user pool from start to end, or none (#410). start is the program's end plus its symbols' size, and a program
 * and its symbols that pass end (satsym embed refuses them, but a size can come from elsewhere) once made the pool's
 * size wrap to almost 4 GB. tlsf_pool_create writes its control block at start whatever the size, so it isn't called
 * when the pool can't hold that block, a pool's overhead and the smallest block: every allocation from the user pool
 * returns NULL then. Compared by subtraction, so that a start that wrapped past 4 GB can't pass for one inside. */
static tlsf_t
_user_pool_create(uint32_t program_end, uint32_t symbols_size, uint32_t end)
{
    if ((program_end >= end) || (symbols_size >= (end - program_end))) {
        return NULL;
    }

    const uint32_t start = program_end + symbols_size;

    if ((end - start) < (tlsf_size() + tlsf_pool_overhead() + tlsf_block_size_min())) {
        return NULL;
    }

    return tlsf_pool_create((void *)start, end - start);
}
#endif /* MALLOC_IMPL_TLSF */

void
__mm_init(void)
{
    master_state()->tlsf_handles = &_tlsf_handles[0];

    master_state()->tlsf_handles[TLSF_HANDLE_PRIVATE] =
      tlsf_pool_create((void *)TLSF_POOL_PRIVATE_START, TLSF_POOL_PRIVATE_SIZE);

#if defined(MALLOC_IMPL_TLSF)
    master_state()->tlsf_handles[TLSF_HANDLE_USER] =
      _user_pool_create((uint32_t)&__end, __crash_symbols_size_get(), TLSF_POOL_USER_END);
#else
    master_state()->tlsf_handles[TLSF_HANDLE_USER] = NULL;
#endif /* MALLOC_IMPL_TLSF */
}

/* __mm_init with the user pool ending at end, not at the end of high work RAM: for a start whose description keeps the
 * memory above for itself (sys_start.heap_end, sys/init.h, #583; libsgl's, #269: SGL's system area, where its
 * master stack is). __mm_init's lines again rather
 * than one function under both: every way of sharing them changed __mm_init's code, so every Janus program's
 * (#269's A.BIN control). The heap's start goes through an empty asm as a plain number: __end is declared a
 * pointer (internal.h), so GCC took the pool for an object of 4 bytes and warned that TLSF's control block
 * overflowed it once this was inlined into libsgl's start (#269). */
void
__mm_init_heap_end(void *end __unused)
{
    master_state()->tlsf_handles = &_tlsf_handles[0];

    master_state()->tlsf_handles[TLSF_HANDLE_PRIVATE] =
      tlsf_pool_create((void *)TLSF_POOL_PRIVATE_START, TLSF_POOL_PRIVATE_SIZE);

#if defined(MALLOC_IMPL_TLSF)
    uint32_t program_end = (uint32_t)&__end;

    __asm__ ("" : "+r" (program_end));

    _user_pool_end = (uint32_t)end;

    master_state()->tlsf_handles[TLSF_HANDLE_USER] =
      _user_pool_create(program_end, __crash_symbols_size_get(), _user_pool_end);
#else
    master_state()->tlsf_handles[TLSF_HANDLE_USER] = NULL;
#endif /* MALLOC_IMPL_TLSF */
}

void *
__malloc(size_t n)
{
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_PRIVATE];

    return tlsf_malloc(handle, n);
}

void *
__realloc(void *old, size_t new_len)
{
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_PRIVATE];

    return tlsf_realloc(handle, old, new_len);
}

void *
__memalign(size_t align, size_t n)
{
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_PRIVATE];

    return tlsf_memalign(handle, align, n);
}

void
__free(void *addr)
{
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_PRIVATE];

    tlsf_free(handle, addr);
}

void * __used /* malloc.c says why */
__user_malloc(size_t n __unused) /* Keep as __unused */
{
#if defined(MALLOC_IMPL_TLSF)
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_USER];

    if (handle == NULL) {
        return NULL; /* No user pool (#410, _user_pool_create) */
    }

    return tlsf_malloc(handle, n);
#endif /* MALLOC_IMPL_TLSF */
}

void * __used
__user_realloc(void *old __unused, size_t new_len __unused) /* Keep as __unused */
{
#if defined(MALLOC_IMPL_TLSF)
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_USER];

    if (handle == NULL) {
        return NULL;
    }

    return tlsf_realloc(handle, old, new_len);
#endif /* MALLOC_IMPL_TLSF */
}

void * __used
__user_memalign(size_t align __unused, size_t n __unused) /* Keep as __unused */
{
#if defined(MALLOC_IMPL_TLSF)
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_USER];

    if (handle == NULL) {
        return NULL;
    }

    return tlsf_memalign(handle, align, n);
#endif /* MALLOC_IMPL_TLSF */
}

void __used
__user_free(void *addr __unused) /* Keep as __unused */
{
#if defined(MALLOC_IMPL_TLSF)
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_USER];

    if (handle == NULL) {
        return; /* Nothing was allocated from it: free(NULL) */
    }

    tlsf_free(handle, addr);
#else
    assert(false && "Missing implementation. Override malloc symbol");
#endif /* MALLOC_IMPL_TLSF */
}

void
__mm_stats_walk(mm_stats_walker_t walker __unused, void *work __unused) /* Keep as __unused */
{
#if defined(MALLOC_IMPL_TLSF)
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_USER];

    if (handle == NULL) {
        return; /* No user pool: nothing to walk (#410) */
    }

    _current_entry.pool_type = MM_STATS_TYPE_USER;
    _current_entry.pool_address = TLSF_POOL_USER_START;
    _current_entry.pool_size = _user_pool_end - TLSF_POOL_USER_START;

    _stats_walker(handle, walker, work);
#endif /* MALLOC_IMPL_TLSF */
}

void
__mm_stats_private_walk(mm_stats_walker_t walker, void *work)
{
    tlsf_t const handle = master_state()->tlsf_handles[TLSF_HANDLE_PRIVATE];

    _current_entry.pool_type = MM_STATS_TYPE_JANUS;
    _current_entry.pool_address = TLSF_POOL_PRIVATE_START;
    _current_entry.pool_size = TLSF_POOL_PRIVATE_SIZE;

    _stats_walker(handle, walker, work);
}

static void
_stats_walker(tlsf_t tlsf, mm_stats_walker_t walker, void *work)
{
    tlsf_pool_t const pool = tlsf_pool_get(tlsf);

    _current_stats_walker = (walker != NULL) ? walker : _default_stats_walker;

    _current_entry.work = work;

    tlsf_pool_walk(pool, _tlsf_walker, NULL);
}

static void
_default_stats_walker(const mm_stats_walk_entry_t *walk_entry __unused)
{
}

static void
_tlsf_walker(void *ptr, size_t size, int used, void *user __unused)
{
    _current_entry.address = (uintptr_t)ptr;
    _current_entry.size = size;
    _current_entry.used = (bool)used;

    _current_stats_walker(&_current_entry);
}
