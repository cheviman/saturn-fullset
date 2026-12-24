/**
 *    Name:         vq.c
 *    Description:  satvideo's codebook training (#50): see vq.h.
 *    Version:      0.2.0
 *    Created:      22-12-2026
 *    Modified:     24-12-2026 (0.2.0: each vector's nearest centroid looked for on every thread, #987); 22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Splitting the worst cluster along its widest component, then Lloyd's iterations (the LBG design: Linde, Buzo and
 *    Gray, "An algorithm for vector quantizer design", 1980). Integers only.
 */

#include <stdlib.h>
#include <string.h>

#include "jobs.h"
#include "vq.h"

// The vectors a thread takes at once.
#define PART_VECTORS	256

uint32_t
vq_distance(const int16_t *a, const int16_t *b, const uint8_t *weights, unsigned dim, uint32_t limit)
{
	uint32_t sum = 0;

	// Three components at a time, a pixel's, and the limit is checked between pixels.
	for (unsigned i = 0; i < dim; i += 3) {
		const int d0 = a[i] - b[i];
		const int d1 = a[i + 1] - b[i + 1];
		const int d2 = a[i + 2] - b[i + 2];

		sum += (uint32_t)(weights[0] * d0 * d0 + weights[1] * d1 * d1 + weights[2] * d2 * d2);
		if (sum >= limit) {
			return sum;
		}
	}
	return sum;
}

unsigned
vq_nearest(const int16_t *vector, const int16_t *centroids, unsigned count, const uint8_t *weights, unsigned dim,
	uint32_t *distance)
{
	uint32_t best = UINT32_MAX;
	unsigned at = 0;

	for (unsigned i = 0; i < count; i++) {
		const uint32_t d = vq_distance(vector, centroids + (size_t)i * dim, weights, dim, best);

		if (d < best) {
			best = d;
			at = i;
		}
	}
	*distance = best;
	return at;
}

// Every vector's nearest centroid, in owner[], and its distance, in distance[].
typedef struct {
	const int16_t *vectors, *centroids;
	unsigned count, dim;		// of centroids, and of their components
	const uint8_t *weights;
	uint16_t *owner;
	uint32_t *distance;
} Owners;

static void
owners_part(void *work, unsigned long first, unsigned long end)
{
	const Owners * const w = work;

	for (unsigned long i = first; i < end; i++) {
		w->owner[i] = (uint16_t)vq_nearest(w->vectors + (size_t)i * w->dim, w->centroids, w->count, w->weights, w->dim,
			&w->distance[i]);
	}
}

typedef struct {
	unsigned long first, count;	// its vectors in order[]
	uint64_t distortion;		// from its centroid
} Cluster;

// The centroid of a run of order[], rounded to the nearest, and its distortion.
static void
cluster_measure(const int16_t *vectors, const uint32_t *order, unsigned dim, const uint8_t *weights, Cluster *cluster,
	int16_t *centroid)
{
	int64_t sum[VQ_DIM_MAX] = { 0 };

	for (unsigned long i = 0; i < cluster->count; i++) {
		const int16_t * const v = vectors + (size_t)order[cluster->first + i] * dim;

		for (unsigned c = 0; c < dim; c++) {
			sum[c] += v[c];
		}
	}
	for (unsigned c = 0; c < dim; c++) {
		const int64_t n = (int64_t)cluster->count;

		centroid[c] = (int16_t)((sum[c] >= 0) ? (sum[c] + n / 2) / n : -((-sum[c] + n / 2) / n));
	}
	cluster->distortion = 0;
	for (unsigned long i = 0; i < cluster->count; i++) {
		cluster->distortion += vq_distance(vectors + (size_t)order[cluster->first + i] * dim, centroid, weights, dim,
			UINT32_MAX);
	}
}

// Splits a cluster in two by the component whose weighted spread is largest, at its mean. The vectors below it stay
// first. Returns how many, 0 or all when it can't be split.
static unsigned long
cluster_split(const int16_t *vectors, uint32_t *order, unsigned dim, const uint8_t *weights, const Cluster *cluster,
	const int16_t *centroid)
{
	uint64_t spread[VQ_DIM_MAX] = { 0 };
	unsigned widest = 0;

	for (unsigned long i = 0; i < cluster->count; i++) {
		const int16_t * const v = vectors + (size_t)order[cluster->first + i] * dim;

		for (unsigned c = 0; c < dim; c++) {
			const int d = v[c] - centroid[c];

			spread[c] += (uint64_t)(weights[c % 3] * d * d);
		}
	}
	for (unsigned c = 1; c < dim; c++) {
		if (spread[c] > spread[widest]) {
			widest = c;
		}
	}

	unsigned long low = 0;

	for (unsigned long i = 0; i < cluster->count; i++) {
		const uint32_t n = order[cluster->first + i];

		if (vectors[(size_t)n * dim + widest] <= centroid[widest]) {
			order[cluster->first + i] = order[cluster->first + low];
			order[cluster->first + low] = n;
			low++;
		}
	}
	return low;
}

unsigned
vq_train(const int16_t *vectors, unsigned long count, unsigned dim, const uint8_t *weights, unsigned entries,
	unsigned iterations, int16_t *centroids)
{
	if (count == 0 || entries == 0 || entries > VQ_ENTRIES_MAX || dim > VQ_DIM_MAX) {
		return 0;
	}

	uint32_t *order = malloc(count * sizeof(*order));
	uint16_t *owner = malloc(count * sizeof(*owner));
	uint16_t *now = malloc(count * sizeof(*now));
	uint32_t *distance = malloc(count * sizeof(*distance));
	Cluster clusters[VQ_ENTRIES_MAX];
	unsigned used = 1;

	if (!order || !owner || !now || !distance) {
		free(order);
		free(owner);
		free(now);
		free(distance);
		return 0;
	}
	for (unsigned long i = 0; i < count; i++) {
		order[i] = (uint32_t)i;
	}
	clusters[0].first = 0;
	clusters[0].count = count;
	cluster_measure(vectors, order, dim, weights, &clusters[0], centroids);

	while (used < entries) {
		unsigned worst = 0;

		for (unsigned i = 1; i < used; i++) {
			if (clusters[i].distortion > clusters[worst].distortion) {
				worst = i;
			}
		}
		if (clusters[worst].distortion == 0) {
			break;
		}

		const unsigned long low = cluster_split(vectors, order, dim, weights, &clusters[worst],
			centroids + (size_t)worst * dim);

		if (low == 0 || low == clusters[worst].count) {
			clusters[worst].distortion = 0;
			continue;
		}
		clusters[used].first = clusters[worst].first + low;
		clusters[used].count = clusters[worst].count - low;
		clusters[worst].count = low;
		cluster_measure(vectors, order, dim, weights, &clusters[worst], centroids + (size_t)worst * dim);
		cluster_measure(vectors, order, dim, weights, &clusters[used], centroids + (size_t)used * dim);
		used++;
	}

	for (unsigned pass = 0; pass < iterations; pass++) {
		int64_t *sum = calloc((size_t)used * dim, sizeof(*sum));
		unsigned long members[VQ_ENTRIES_MAX] = { 0 };
		unsigned long moved = 0;

		if (!sum) {
			break;
		}

		Owners owners = { vectors, centroids, used, dim, weights, now, distance };

		jobs_run(count, PART_VECTORS, owners_part, &owners);
		for (unsigned long i = 0; i < count; i++) {
			const int16_t * const v = vectors + (size_t)i * dim;
			const unsigned n = now[i];

			moved += (pass == 0 || owner[i] != n);
			owner[i] = (uint16_t)n;
			members[n]++;
			for (unsigned c = 0; c < dim; c++) {
				sum[(size_t)n * dim + c] += v[c];
			}
		}
		for (unsigned n = 0; n < used; n++) {
			// A centroid no vector chose stays where it is.
			if (members[n] == 0) {
				continue;
			}
			for (unsigned c = 0; c < dim; c++) {
				const int64_t s = sum[(size_t)n * dim + c];
				const int64_t m = (int64_t)members[n];

				centroids[(size_t)n * dim + c] = (int16_t)((s >= 0) ? (s + m / 2) / m : -((-s + m / 2) / m));
			}
		}
		free(sum);
		if (moved == 0) {
			break;
		}
	}

	free(order);
	free(owner);
	free(now);
	free(distance);
	return used;
}

void
vq_refine(const int16_t *vectors, unsigned long count, unsigned dim, const uint8_t *weights, unsigned entries,
	unsigned iterations, int16_t *centroids, unsigned *used)
{
	unsigned n = *used;
	uint16_t *owner = malloc((count + 1) * sizeof(*owner));
	uint32_t *distance = malloc((count + 1) * sizeof(*distance));
	int64_t *sum = malloc((size_t)VQ_ENTRIES_MAX * dim * sizeof(*sum));

	if (!owner || !distance || !sum) {
		free(owner);
		free(distance);
		free(sum);
		return;
	}
	for (unsigned pass = 0; pass < iterations; pass++) {
		unsigned long members[VQ_ENTRIES_MAX] = { 0 };

		Owners owners = { vectors, centroids, n, dim, weights, owner, distance };

		jobs_run(count, PART_VECTORS, owners_part, &owners);
		for (unsigned long i = 0; i < count; i++) {
			members[owner[i]]++;
		}
		// An entry nothing uses, or one still free, goes to the vector coded worst.
		for (unsigned e = 0; e < entries; e++) {
			if (e < n && members[e] != 0) {
				continue;
			}

			unsigned long worst = 0;

			for (unsigned long i = 1; i < count; i++) {
				if (distance[i] > distance[worst]) {
					worst = i;
				}
			}
			if (count == 0 || distance[worst] == 0) {
				break;
			}
			if (e >= n) {
				n = e + 1;
			}
			memcpy(centroids + (size_t)e * dim, vectors + (size_t)worst * dim, dim * sizeof(*centroids));
			members[owner[worst]]--;
			owner[worst] = (uint16_t)e;
			members[e] = 1;
			distance[worst] = 0;
		}
		memset(sum, 0, (size_t)VQ_ENTRIES_MAX * dim * sizeof(*sum));
		for (unsigned long i = 0; i < count; i++) {
			for (unsigned c = 0; c < dim; c++) {
				sum[(size_t)owner[i] * dim + c] += vectors[(size_t)i * dim + c];
			}
		}
		for (unsigned e = 0; e < n; e++) {
			if (members[e] == 0) {
				continue;
			}
			for (unsigned c = 0; c < dim; c++) {
				const int64_t s = sum[(size_t)e * dim + c];
				const int64_t m = (int64_t)members[e];

				centroids[(size_t)e * dim + c] = (int16_t)((s >= 0) ? (s + m / 2) / m : -((-s + m / 2) / m));
			}
		}
	}
	*used = n;
	free(owner);
	free(distance);
	free(sum);
}
