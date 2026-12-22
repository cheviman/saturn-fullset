/**
 *    Name:         queue.h
 *    Description:  The two macros of FreeBSD's sys/queue.h that Janus's smpc/peripheral.h declares its types with, for
 *                  a build of a game's logic on Windows (#27), whose compilers have no sys/queue.h
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef HOST_SYS_QUEUE_H
#define HOST_SYS_QUEUE_H

#define TAILQ_HEAD(name, type)			\
struct name {					\
	struct type *tqh_first;			\
	struct type **tqh_last;			\
}

#define TAILQ_ENTRY(type)			\
struct {					\
	struct type *tqe_next;			\
	struct type **tqe_prev;			\
}

#endif /* !HOST_SYS_QUEUE_H */
