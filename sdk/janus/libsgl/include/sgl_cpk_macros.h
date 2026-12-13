/**
 *    Name:         sgl_cpk_macros.h
 *    Description:  The macros of sgl_cpk.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sgl_cpk.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SGL_CPK_MACROS_H_
#define _JANUS_SGL_SGL_CPK_MACROS_H_

/** The buffer address field of a CPK parameter structure. */
#define CPK_PARA_BUF_ADDR(p) ((p)->buf_addr)

/** The buffer size field of a CPK parameter structure. */
#define CPK_PARA_BUF_SIZE(p) ((p)->buf_size)

/** The PCM data address field of a CPK parameter structure. */
#define CPK_PARA_PCM_ADDR(p) ((p)->pcm_addr)

/** The PCM data size field of a CPK parameter structure. */
#define CPK_PARA_PCM_SIZE(p) ((p)->pcm_size)

/** The work area address field of a CPK parameter structure. */
#define CPK_PARA_WORK_ADDR(p) ((p)->work_addr)

/** The work area size field of a CPK parameter structure. */
#define CPK_PARA_WORK_SIZE(p) ((p)->work_size)

#endif /* _JANUS_SGL_SGL_CPK_MACROS_H_ */