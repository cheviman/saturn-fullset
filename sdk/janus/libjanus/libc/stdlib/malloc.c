#include <sys/cdefs.h>

#if defined(MALLOC_IMPL_TLSF)
#include <mm/tlsf.h>
#endif /* MALLOC_IMPL_TLSF */

#include <internal.h>

/* __used, here and on the rest of the family (free, realloc, memalign, calloc, posix_memalign) and on
 * kernel/mm/internal.c's __user_* (#48): GCC takes malloc and the others for builtins, and the symbol table
 * of an LTO object doesn't list its calls to builtins. A program's call to malloc then shows up only in
 * LTO's output, which brings this file in after LTO has dropped what nothing listed, __user_malloc among
 * it ("undefined reference to `___user_malloc'", liblayer2d's draw_list.c). abort.c says the same of abort.
 * libyaul's -ffreestanding turned the builtins off. */
void * __weak __used
malloc(size_t n)
{
    extern void *__user_malloc(size_t n);

    return __user_malloc(n);
}
