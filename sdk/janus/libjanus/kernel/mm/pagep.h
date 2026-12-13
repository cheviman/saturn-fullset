#ifndef _JANUS_KERNEL_MM_PAGEP_H_
#define _JANUS_KERNEL_MM_PAGEP_H_

/// @file
/// @brief Page pool allocator: fixed-size page pools backed by a memb pool, with alloc and free.

#include <stdint.h>

#include <sys/cdefs.h>

#include <mm/memb.h>

/// @brief A page pool backed by a fixed-size memory pool.
typedef struct pagep {
    /// @brief The underlying memory pool that provides pages.
    memb_t memb;
} pagep_t;

/// @brief A contiguous block of pages allocated from a page pool.
typedef struct pages {
    /// @brief Pointer to the start of the allocated pages.
    void *base;
    /// @brief Number of pages allocated; 0 on failure.
    uint32_t count;
} pages_t;

static_assert(sizeof(pages_t) == 8);

__BEGIN_DECLS

/// @brief Allocates a page pool's memory from the heap, aligned to the page size.
/// @param pagep Pool to initialise.
/// @param page_count Number of pages, must be greater than 0.
/// @param page_size Page size in bytes, must be a power of two.
/// @par Example
/// @code{.c}
/// pagep_t pool;
/// pagep_pool_hwram_alloc(&pool, 4, 256);
/// @endcode
void pagep_pool_hwram_alloc(pagep_t *pagep, uint32_t page_count, size_t page_size);
/// @brief Frees the HW RAM backing a page pool.
/// @param pagep Pool to free.
/// @par Example
/// @code{.c}
/// pagep_t pool;
/// pagep_pool_hwram_alloc(&pool, 4, 256);
/// pagep_pool_hwram_free(&pool);
/// @endcode
void pagep_pool_hwram_free(pagep_t *pagep);

/// @brief Initialises a page pool over a caller-supplied base address.
/// @param pagep Pool to initialise.
/// @param base Base address, must be aligned to page_size.
/// @param page_count Number of pages, must be greater than 0.
/// @param page_size Page size in bytes, must be a power of two.
/// @par Example
/// @code{.c}
/// pagep_t pool;
/// uint8_t buf[1024];
/// pagep_pool_init(&pool, buf, 4, 256);
/// @endcode
void pagep_pool_init(pagep_t *pagep, void *base, uint32_t page_count, size_t page_size);

/// @brief Returns the number of pages needed to hold byte_size bytes.
/// @param pagep Pool whose page size is used for the calculation.
/// @param byte_size Number of bytes to accommodate.
/// @return Page count rounded up to the next whole page.
/// @par Example
/// @code{.c}
/// pagep_t pool;
/// pagep_pool_hwram_alloc(&pool, 4, 256);
/// size_t n = pagep_page_count(&pool, 600);
/// @endcode
size_t pagep_page_count(const pagep_t *pagep, size_t byte_size);
/// @brief Allocates a contiguous block of pages to hold byte_size bytes.
/// @param pagep Pool to allocate from.
/// @param byte_size Number of bytes needed.
/// @return Allocated pages, with count 0 on failure.
/// @par Example
/// @code{.c}
/// pagep_t pool;
/// pagep_pool_hwram_alloc(&pool, 4, 256);
/// pages_t p = pagep_byte_alloc(&pool, 600);
/// @endcode
pages_t pagep_byte_alloc(pagep_t *pagep, size_t byte_size);
/// @brief Allocates a contiguous block of page_count pages.
/// @param pagep Pool to allocate from.
/// @param page_count Number of pages to allocate.
/// @return Allocated pages, with count 0 on failure.
/// @par Example
/// @code{.c}
/// pagep_t pool;
/// pagep_pool_hwram_alloc(&pool, 4, 256);
/// pages_t p = pagep_page_alloc(&pool, 2);
/// @endcode
pages_t pagep_page_alloc(pagep_t *pagep, uint32_t page_count);

/// @brief Frees a previously allocated block of pages.
/// @param pagep Pool the pages were allocated from.
/// @param pages Block of pages to free.
/// @par Example
/// @code{.c}
/// pagep_t pool;
/// pagep_pool_hwram_alloc(&pool, 4, 256);
/// pages_t p = pagep_page_alloc(&pool, 2);
/// pagep_free(&pool, &p);
/// @endcode
void pagep_free(pagep_t *pagep, pages_t *pages);

__END_DECLS

#endif /* !_JANUS_KERNEL_MM_PAGEP_H_ */
