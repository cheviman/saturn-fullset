/* Each CPU's thread-local block (#48), INCLUDEd inside the output section that holds .bss, after its input
 * sections, by janus.x and by a program's own linker script (#188), which INCLUDEs janus-tls.x before that
 * section: ___tls_size is janus-tls.x's. In .bss, so the blocks take no room in the program and stay below
 * ___bss_end, where .uncached starts and, after it, the heap. __sys_init (the master's) and cpu_dual.c (the
 * slave's) fill each one from the template with picolibc's _init_tls, so what crt0's clear leaves there
 * doesn't matter. */
. = ALIGN (16);
___master_tls = .;
. = . + ___tls_size;
. = ALIGN (16);
___slave_tls = .;
. = . + ___tls_size;
