/**
 *    Name:         vq.h
 *    Description:  satvideo's codebook training (#50): vectors into up to 256 centroids, in integers only, so that the
 *                  same vectors give the same centroids on every platform.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATVIDEO_VQ_H
#define SATVIDEO_VQ_H

#include <stdint.h>

// The most components a vector has: a 4x4 block of three.
#define VQ_DIM_MAX	48
// The most centroids: a codebook's or a palette's entries.
#define VQ_ENTRIES_MAX	256

// The squared distance between two vectors, each component's weighted, given up once it passes limit.
uint32_t vq_distance(const int16_t *a, const int16_t *b, const uint8_t *weights, unsigned dim, uint32_t limit);

// The nearest of count centroids to a vector; *distance gets its distance.
unsigned vq_nearest(const int16_t *vector, const int16_t *centroids, unsigned count, const uint8_t *weights,
	unsigned dim, uint32_t *distance);

// Trains up to entries centroids on count vectors of dim components each: the cluster with the largest distortion is
// split until there are enough (or none has any), then iterations of Lloyd's. Returns the centroids, 0 when out of
// memory or count is 0.
unsigned vq_train(const int16_t *vectors, unsigned long count, unsigned dim, const uint8_t *weights,
	unsigned entries, unsigned iterations, int16_t *centroids);

// Moves *used centroids already there toward count new vectors, with iterations of Lloyd's; an entry no vector takes,
// and one past *used up to entries, takes the vector coded worst. *used grows by the ones added.
void vq_refine(const int16_t *vectors, unsigned long count, unsigned dim, const uint8_t *weights, unsigned entries,
	unsigned iterations, int16_t *centroids, unsigned *used);

#endif
