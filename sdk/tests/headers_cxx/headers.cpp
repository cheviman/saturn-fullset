/**
 *    Name:         headers.cpp
 *    Description:  Janus's headers as a C++ program includes them (#1065). Compiling is the check: a header that takes a
 *                  fix16_t, a class in C++, for a number stops the build, and the C programs don't see it.
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     27-12-2026 (0.1.1: codec/qoa_pool.h and the pool its macro defines, #1096)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <gamemath.h>

#include <codec/qoa_pool.h>

CODEC_QOA_POOL_DEFINE(_effects, 1024, 2, 8, CPU_JOB_SLAVE);

int32_t
effects_init(void)
{
	return codec_qoa_pool_init(&_effects);
}
