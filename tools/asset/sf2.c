/**
 *    Name:         sf2.c
 *    Description:  A SoundFont 2 file read, and the zones a note plays found in it (#107), for satasset's song
 *                  format (song.c).
 *    Version:      0.2.0
 *    Created:      25-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written from the SoundFont 2.01 specification; no other reader's code was read.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "sf2.h"

// The RIFF sfbk header: "RIFF", the size, "sfbk" (the SoundFont 2.01 specification, section 3.1).
#define RIFF_HEADER_SIZE 12
// A RIFF chunk: 4 bytes of id and 4 of little-endian size (the SoundFont 2.01 specification, section 3.1).
#define CHUNK_HEADER_SIZE 8
// The pdta chunks' record sizes in bytes (the SoundFont 2.01 specification, sections 4.1 to 4.9).
#define PHDR_RECORD_SIZE 38
#define PBAG_RECORD_SIZE 4
#define PMOD_RECORD_SIZE 10
#define PGEN_RECORD_SIZE 4
#define INST_RECORD_SIZE 22
#define IBAG_RECORD_SIZE 4
#define IMOD_RECORD_SIZE 10
#define IGEN_RECORD_SIZE 4
#define SHDR_RECORD_SIZE 46
// The generators the song format reads (the SoundFont 2.01 specification, section 8.1.2).
#define SF2_GEN_INSTRUMENT 41
#define SF2_GEN_KEY_RANGE 43
#define SF2_GEN_VEL_RANGE 44
#define SF2_GEN_KEYNUM 46
#define SF2_GEN_VELOCITY 47
#define SF2_GEN_INITIAL_ATTENUATION 48
#define SF2_GEN_COARSE_TUNE 51
#define SF2_GEN_FINE_TUNE 52
#define SF2_GEN_SAMPLE_ID 53
#define SF2_GEN_SAMPLE_MODES 54
#define SF2_GEN_SCALE_TUNING 56
#define SF2_GEN_OVERRIDING_ROOT_KEY 58
#define SF2_GEN_ATTACK_VOL_ENV 34
#define SF2_GEN_DECAY_VOL_ENV 36
#define SF2_GEN_SUSTAIN_VOL_ENV 37
#define SF2_GEN_RELEASE_VOL_ENV 38
// A time generator's default: -12000 timecents, 2^(-12000/1200) s, 1 ms (section 8.1.3).
#define SF2_TIMECENTS_DEFAULT (-12000)
// The generators the song format does not carry, so a zone's ignored bit is set when one is present.
static const int sf2_ignored_gens[] = {
	5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 35,
	39, 40, 42, 49, 55, 57, 59, 60
};

// A little-endian 16-bit number from the file's bytes (the SoundFont 2.01 specification, section 3.1).
static uint16_t
le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

// A little-endian 32-bit number from the file's bytes (the SoundFont 2.01 specification, section 3.1).
static uint32_t
le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// A chunk's id as a 4-character string, for an error message.
static void
chunk_id_str(const uint8_t *p, char *out)
{
	out[0] = (char)p[0];
	out[1] = (char)p[1];
	out[2] = (char)p[2];
	out[3] = (char)p[3];
	out[4] = '\0';
}

// A chunk's data and size, refusing when it runs past the parent's end (the SoundFont 2.01 specification, section 3.1).
static int
chunk_data(const uint8_t *start, const uint8_t *end, const char *path, const uint8_t **data, uint32_t *size)
{
	if (end - start < CHUNK_HEADER_SIZE) {
		fprintf(stderr, "satasset: %s: chunk runs past the file\n", path);
		return 1;
	}
	uint32_t sz = le32(start + 4);
	if ((size_t)(sz + CHUNK_HEADER_SIZE) > (size_t)(end - start)) {
		char id[5];
		chunk_id_str(start, id);
		fprintf(stderr, "satasset: %s: chunk %s runs past the file\n", path, id);
		return 1;
	}
	*data = start + CHUNK_HEADER_SIZE;
	*size = sz;
	return 0;
}

// The pdta chunks as read, for sf2_zones.
static int
read_pdta(const uint8_t *data, uint32_t size, const char *path, Sf2 *sf2)
{
	const uint8_t *phdr = NULL, *pbag = NULL, *pgen = NULL, *inst = NULL, *ibag = NULL, *igen = NULL, *shdr = NULL;
	uint32_t phdr_size = 0, pbag_size = 0, pgen_size = 0, inst_size = 0, ibag_size = 0, igen_size = 0, shdr_size = 0;
	uint32_t pos = 0;
	while (pos < size) {
		if (size - pos < CHUNK_HEADER_SIZE) {
			fprintf(stderr, "satasset: %s: pdta chunk runs past the file\n", path);
			return 1;
		}
		const uint8_t *chunk = data + pos;
		uint32_t sz = le32(chunk + 4);
		if (sz + CHUNK_HEADER_SIZE > size - pos) {
			char id[5];
			chunk_id_str(chunk, id);
			fprintf(stderr, "satasset: %s: chunk %s runs past the file\n", path, id);
			return 1;
		}
		if (memcmp(chunk, "phdr", 4) == 0) {
			phdr = chunk + CHUNK_HEADER_SIZE;
			phdr_size = sz;
		} else if (memcmp(chunk, "pbag", 4) == 0) {
			pbag = chunk + CHUNK_HEADER_SIZE;
			pbag_size = sz;
		} else if (memcmp(chunk, "pgen", 4) == 0) {
			pgen = chunk + CHUNK_HEADER_SIZE;
			pgen_size = sz;
		} else if (memcmp(chunk, "inst", 4) == 0) {
			inst = chunk + CHUNK_HEADER_SIZE;
			inst_size = sz;
		} else if (memcmp(chunk, "ibag", 4) == 0) {
			ibag = chunk + CHUNK_HEADER_SIZE;
			ibag_size = sz;
		} else if (memcmp(chunk, "igen", 4) == 0) {
			igen = chunk + CHUNK_HEADER_SIZE;
			igen_size = sz;
		} else if (memcmp(chunk, "shdr", 4) == 0) {
			shdr = chunk + CHUNK_HEADER_SIZE;
			shdr_size = sz;
		}
		pos += CHUNK_HEADER_SIZE + sz + (sz & 1);
	}
	if (!phdr || !pbag || !pgen || !inst || !ibag || !igen || !shdr) {
		fprintf(stderr, "satasset: %s: pdta: missing\n", path);
		return 1;
	}
	if (phdr_size % PHDR_RECORD_SIZE || pbag_size % PBAG_RECORD_SIZE || pgen_size % PGEN_RECORD_SIZE ||
	    inst_size % INST_RECORD_SIZE || ibag_size % IBAG_RECORD_SIZE || igen_size % IGEN_RECORD_SIZE ||
	    shdr_size % SHDR_RECORD_SIZE) {
		fprintf(stderr, "satasset: %s: pdta: N bytes is not a whole number of M-byte records\n", path);
		return 1;
	}
	if (!phdr_size || !pbag_size || !pgen_size || !inst_size || !ibag_size || !igen_size || !shdr_size) {
		fprintf(stderr, "satasset: %s: pdta: N bytes is not a whole number of M-byte records\n", path);
		return 1;
	}
	sf2->phdr = phdr;
	sf2->pbag = pbag;
	sf2->pgen = pgen;
	sf2->inst = inst;
	sf2->ibag = ibag;
	sf2->igen = igen;
	sf2->preset_count = phdr_size / PHDR_RECORD_SIZE - 1;
	sf2->instrument_count = inst_size / INST_RECORD_SIZE - 1;
	sf2->pbag_count = pbag_size / PBAG_RECORD_SIZE;
	sf2->pgen_count = pgen_size / PGEN_RECORD_SIZE;
	sf2->ibag_count = ibag_size / IBAG_RECORD_SIZE;
	sf2->igen_count = igen_size / IGEN_RECORD_SIZE;
	sf2->sample_count = shdr_size / SHDR_RECORD_SIZE - 1;
	sf2->samples = calloc(sf2->sample_count ? sf2->sample_count : 1, sizeof(Sf2Sample));
	if (!sf2->samples) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	for (uint32_t i = 0; i < sf2->sample_count; i++) {
		const uint8_t *r = shdr + i * SHDR_RECORD_SIZE;
		Sf2Sample *s = &sf2->samples[i];
		memcpy(s->name, r, 20);
		s->name[20] = '\0';
		s->start = le32(r + 20);
		s->end = le32(r + 24);
		s->loop_start = le32(r + 28);
		s->loop_end = le32(r + 32);
		s->rate = le32(r + 36);
		s->original_pitch = r[40];
		s->correction = (int8_t)r[41];
		s->link = le16(r + 42);
		s->type = le16(r + 44);
	}
	// Validate the bag and generator indices (the SoundFont 2.01 specification, sections 4.2 to 4.8).
	uint32_t prev_bag = 0;
	for (uint32_t i = 0; i <= sf2->preset_count; i++) {
		uint32_t bag = le16(phdr + i * PHDR_RECORD_SIZE + 24);
		if (bag < prev_bag || bag >= sf2->pbag_count) {
			fprintf(stderr, "satasset: %s: preset bag index out of range\n", path);
			return 1;
		}
		prev_bag = bag;
	}
	prev_bag = 0;
	for (uint32_t i = 0; i <= sf2->instrument_count; i++) {
		uint32_t bag = le16(inst + i * INST_RECORD_SIZE + 20);
		if (bag < prev_bag || bag >= sf2->ibag_count) {
			fprintf(stderr, "satasset: %s: instrument bag index out of range\n", path);
			return 1;
		}
		prev_bag = bag;
	}
	uint32_t prev_gen = 0;
	for (uint32_t i = 0; i < sf2->pbag_count; i++) {
		uint32_t gen = le16(pbag + i * PBAG_RECORD_SIZE);
		if (gen < prev_gen || gen >= sf2->pgen_count) {
			fprintf(stderr, "satasset: %s: preset generator index out of range\n", path);
			return 1;
		}
		if (i > 0 && gen - prev_gen > SF2_ZONE_GENS_MAX) {
			fprintf(stderr, "satasset: %s: a preset zone of %u generators; a zone sets each at most once (%d)\n", path,
				(unsigned)(gen - prev_gen), SF2_ZONE_GENS_MAX);
			return 1;
		}
		prev_gen = gen;
	}
	prev_gen = 0;
	for (uint32_t i = 0; i < sf2->ibag_count; i++) {
		uint32_t gen = le16(ibag + i * IBAG_RECORD_SIZE);
		if (gen < prev_gen || gen >= sf2->igen_count) {
			fprintf(stderr, "satasset: %s: instrument generator index out of range\n", path);
			return 1;
		}
		if (i > 0 && gen - prev_gen > SF2_ZONE_GENS_MAX) {
			fprintf(stderr, "satasset: %s: an instrument zone of %u generators; a zone sets each at most once (%d)\n",
				path, (unsigned)(gen - prev_gen), SF2_ZONE_GENS_MAX);
			return 1;
		}
		prev_gen = gen;
	}
	// Validate the instrument and sample indices (the SoundFont 2.01 specification, sections 4.7 and 4.8).
	for (uint32_t i = 0; i < sf2->pgen_count; i++) {
		uint32_t oper = le16(pgen + i * PGEN_RECORD_SIZE);
		if (oper == SF2_GEN_INSTRUMENT) {
			int32_t amount = (int16_t)le16(pgen + i * PGEN_RECORD_SIZE + 2);
			if (amount < 0 || (uint32_t)amount >= sf2->instrument_count) {
				fprintf(stderr, "satasset: %s: instrument index out of range\n", path);
				return 1;
			}
		}
	}
	for (uint32_t i = 0; i < sf2->igen_count; i++) {
		uint32_t oper = le16(igen + i * IGEN_RECORD_SIZE);
		if (oper == SF2_GEN_SAMPLE_ID) {
			uint32_t amount = le16(igen + i * IGEN_RECORD_SIZE + 2);
			if (amount >= sf2->sample_count) {
				fprintf(stderr, "satasset: %s: sample index out of range\n", path);
				return 1;
			}
		}
	}
	// Validate the sample points (the SoundFont 2.01 specification, section 4.9).
	for (uint32_t i = 0; i < sf2->sample_count; i++) {
		if (sf2->samples[i].start > sf2->samples[i].end || sf2->samples[i].end > sf2->points) {
			fprintf(stderr, "satasset: %s: sample %s: points %u..%u past smpl's %u\n", path, sf2->samples[i].name,
			        sf2->samples[i].start, sf2->samples[i].end, sf2->points);
			return 1;
		}
	}
	return 0;
}

int
sf2_read(const char *path, const uint8_t *buf, size_t size, Sf2 *sf2)
{
	memset(sf2, 0, sizeof(*sf2));
	if (size < RIFF_HEADER_SIZE || memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "sfbk", 4) != 0) {
		fprintf(stderr, "satasset: %s: not a SoundFont (no RIFF sfbk header)\n", path);
		return 1;
	}
	const uint8_t *start = buf + RIFF_HEADER_SIZE;
	const uint8_t *end = buf + size;
	while (start < end) {
		const uint8_t *data;
		uint32_t sz;
		if (chunk_data(start, end, path, &data, &sz)) {
			return 1;
		}
		if (memcmp(start, "LIST", 4) == 0) {
			if (sz < 4) {
				fprintf(stderr, "satasset: %s: chunk LIST runs past the file\n", path);
				return 1;
			}
			const uint8_t *list_start = data + 4;
			if (memcmp(data, "sdta", 4) == 0) {
				const uint8_t *smpl = NULL;
				uint32_t smpl_size = 0;
				uint32_t pos = 0;
				while (pos < sz - 4) {
					if (sz - 4 - pos < CHUNK_HEADER_SIZE) {
						fprintf(stderr, "satasset: %s: sdta chunk runs past the file\n", path);
						return 1;
					}
					const uint8_t *chunk = list_start + pos;
					uint32_t csz = le32(chunk + 4);
					if (csz + CHUNK_HEADER_SIZE > sz - 4 - pos) {
						char id[5];
						chunk_id_str(chunk, id);
						fprintf(stderr, "satasset: %s: chunk %s runs past the file\n", path, id);
						return 1;
					}
					if (memcmp(chunk, "smpl", 4) == 0) {
						smpl = chunk + CHUNK_HEADER_SIZE;
						smpl_size = csz;
					}
					pos += CHUNK_HEADER_SIZE + csz + (csz & 1);
				}
				if (!smpl) {
					fprintf(stderr, "satasset: %s: no smpl chunk\n", path);
					return 1;
				}
				sf2->points = smpl_size / 2;
				sf2->points_owned = malloc(sf2->points ? sf2->points * sizeof(int16_t) : 1);
				if (!sf2->points_owned) {
					fprintf(stderr, "satasset: out of memory\n");
					return 1;
				}
				for (uint32_t i = 0; i < sf2->points; i++) {
					sf2->points_owned[i] = (int16_t)le16(smpl + i * 2);
				}
				sf2->data = sf2->points_owned;
			} else if (memcmp(data, "pdta", 4) == 0) {
				if (read_pdta(list_start, sz - 4, path, sf2)) {
					return 1;
				}
			}
		}
		start += CHUNK_HEADER_SIZE + sz + (sz & 1);
	}
	return 0;
}

// The zone's generators, as the SoundFont 2.01 specification has them (section 8.1.2), at most SF2_ZONE_GENS_MAX:
// sf2_read refuses a file with a zone of more, and the copy stops there all the same, so a file can't write past the
// callers' arrays.
static void
zone_gens(const uint8_t *bag, const uint8_t *gen, uint32_t bag_count, uint32_t bag_ndx, uint32_t gen_count,
          uint16_t *opers, int32_t *amounts, uint32_t *count)
{
	*count = 0;
	if (bag_ndx >= bag_count) {
		return;
	}
	uint32_t start = le16(bag + bag_ndx * 4);
	uint32_t stop = bag_ndx + 1 < bag_count ? le16(bag + (bag_ndx + 1) * 4) : gen_count;
	for (uint32_t i = start; i < stop && i < gen_count && *count < SF2_ZONE_GENS_MAX; i++) {
		uint32_t oper = le16(gen + i * 4);
		int32_t amount;
		if (oper == SF2_GEN_KEY_RANGE || oper == SF2_GEN_VEL_RANGE) {
			amount = (int32_t)(le16(gen + i * 4 + 2) & 0xFF) | ((int32_t)(le16(gen + i * 4 + 2) >> 8) << 8);
		} else if (oper == SF2_GEN_INSTRUMENT || oper == SF2_GEN_SAMPLE_ID) {
			amount = (int32_t)le16(gen + i * 4 + 2);
		} else {
			amount = (int32_t)(int16_t)le16(gen + i * 4 + 2);
		}
		opers[*count] = (uint16_t)oper;
		amounts[*count] = amount;
		(*count)++;
	}
}

// The zone's key and velocity ranges, inclusive (the SoundFont 2.01 specification, section 8.1.2): its own keyRange
// and velRange over the ones the caller gives (the global zone's, or 0 to 127).
static void
zone_ranges(const uint16_t *opers, const int32_t *amounts, uint32_t count, int *key_lo, int *key_hi, int *vel_lo,
            int *vel_hi)
{
	for (uint32_t i = 0; i < count; i++) {
		if (opers[i] == SF2_GEN_KEY_RANGE) {
			*key_lo = (int)(amounts[i] & 0xFF);
			*key_hi = (int)(amounts[i] >> 8);
		} else if (opers[i] == SF2_GEN_VEL_RANGE) {
			*vel_lo = (int)(amounts[i] & 0xFF);
			*vel_hi = (int)(amounts[i] >> 8);
		}
	}
}

int
sf2_zones(const Sf2 *sf2, int bank, int program, int key, int velocity, Sf2Zone *zones, int max)
{
	uint32_t preset_ndx = sf2->preset_count;
	for (uint32_t i = 0; i < sf2->preset_count; i++) {
		if (le16(sf2->phdr + i * PHDR_RECORD_SIZE + 20) == (uint16_t)program &&
		    le16(sf2->phdr + i * PHDR_RECORD_SIZE + 22) == (uint16_t)bank) {
			preset_ndx = i;
			break;
		}
	}
	if (preset_ndx >= sf2->preset_count) {
		return -1;
	}
	uint32_t pbag_start = le16(sf2->phdr + preset_ndx * PHDR_RECORD_SIZE + 24);
	// The next record's bag index closes this preset's: the terminal EOP record's after the last one.
	uint32_t pbag_stop = le16(sf2->phdr + (preset_ndx + 1) * PHDR_RECORD_SIZE + 24);
	// The preset's global zone: the first zone without an instrument generator (the SoundFont 2.01 specification,
	// section 8.1.2).
	uint16_t p_global_opers[SF2_ZONE_GENS_MAX];
	int32_t p_global_amounts[SF2_ZONE_GENS_MAX];
	uint32_t p_global_count = 0;
	// Only the first zone can be the global one.
	if (pbag_start < pbag_stop) {
		const uint32_t i = pbag_start;
		uint16_t opers[SF2_ZONE_GENS_MAX];
		int32_t amounts[SF2_ZONE_GENS_MAX];
		uint32_t count = 0;
		zone_gens(sf2->pbag, sf2->pgen, sf2->pbag_count, i, sf2->pgen_count, opers, amounts, &count);
		int has_instr = 0;
		for (uint32_t j = 0; j < count; j++) {
			if (opers[j] == SF2_GEN_INSTRUMENT) {
				has_instr = 1;
				break;
			}
		}
		if (!has_instr) {
			memcpy(p_global_opers, opers, count * sizeof(uint16_t));
			memcpy(p_global_amounts, amounts, count * sizeof(int32_t));
			p_global_count = count;
		}
	}
	int p_key_lo = 0, p_key_hi = 127, p_vel_lo = 0, p_vel_hi = 127;
	zone_ranges(p_global_opers, p_global_amounts, p_global_count, &p_key_lo, &p_key_hi, &p_vel_lo, &p_vel_hi);
	int count = 0;
	for (uint32_t i = pbag_start; i < pbag_stop; i++) {
		uint16_t opers[SF2_ZONE_GENS_MAX];
		int32_t amounts[SF2_ZONE_GENS_MAX];
		uint32_t count_g = 0;
		zone_gens(sf2->pbag, sf2->pgen, sf2->pbag_count, i, sf2->pgen_count, opers, amounts, &count_g);
		int has_instr = 0;
		int instr = -1;
		for (uint32_t j = 0; j < count_g; j++) {
			if (opers[j] == SF2_GEN_INSTRUMENT) {
				has_instr = 1;
				instr = (int)amounts[j];
				break;
			}
		}
		if (!has_instr) {
			continue;
		}
		int key_lo = p_key_lo, key_hi = p_key_hi, vel_lo = p_vel_lo, vel_hi = p_vel_hi;
		zone_ranges(opers, amounts, count_g, &key_lo, &key_hi, &vel_lo, &vel_hi);
		if (key < key_lo || key > key_hi || velocity < vel_lo || velocity > vel_hi) {
			continue;
		}
		uint32_t ibag_start = le16(sf2->inst + instr * INST_RECORD_SIZE + 20);
		// The next record's bag index closes this instrument's: the terminal EOI record's after the last one.
		uint32_t ibag_stop = le16(sf2->inst + (instr + 1) * INST_RECORD_SIZE + 20);
		// The instrument's global zone (the SoundFont 2.01 specification, section 8.1.2).
		uint16_t i_global_opers[SF2_ZONE_GENS_MAX];
		int32_t i_global_amounts[SF2_ZONE_GENS_MAX];
		uint32_t i_global_count = 0;
		if (ibag_start < ibag_stop) {
			const uint32_t j = ibag_start;
			uint16_t opers2[SF2_ZONE_GENS_MAX];
			int32_t amounts2[SF2_ZONE_GENS_MAX];
			uint32_t count2 = 0;
			zone_gens(sf2->ibag, sf2->igen, sf2->ibag_count, j, sf2->igen_count, opers2, amounts2, &count2);
			int has_sample = 0;
			for (uint32_t k = 0; k < count2; k++) {
				if (opers2[k] == SF2_GEN_SAMPLE_ID) {
					has_sample = 1;
					break;
				}
			}
			if (!has_sample) {
				memcpy(i_global_opers, opers2, count2 * sizeof(uint16_t));
				memcpy(i_global_amounts, amounts2, count2 * sizeof(int32_t));
				i_global_count = count2;
			}
		}
		int i_key_lo = 0, i_key_hi = 127, i_vel_lo = 0, i_vel_hi = 127;
		zone_ranges(i_global_opers, i_global_amounts, i_global_count, &i_key_lo, &i_key_hi, &i_vel_lo, &i_vel_hi);
		for (uint32_t j = ibag_start; j < ibag_stop; j++) {
			uint16_t opers2[SF2_ZONE_GENS_MAX];
			int32_t amounts2[SF2_ZONE_GENS_MAX];
			uint32_t count2 = 0;
			zone_gens(sf2->ibag, sf2->igen, sf2->ibag_count, j, sf2->igen_count, opers2, amounts2, &count2);
			int has_sample = 0;
			int sample = -1;
			for (uint32_t k = 0; k < count2; k++) {
				if (opers2[k] == SF2_GEN_SAMPLE_ID) {
					has_sample = 1;
					sample = (int)amounts2[k];
					break;
				}
			}
			if (!has_sample) {
				continue;
			}
			int key_lo2 = i_key_lo, key_hi2 = i_key_hi, vel_lo2 = i_vel_lo, vel_hi2 = i_vel_hi;
			zone_ranges(opers2, amounts2, count2, &key_lo2, &key_hi2, &vel_lo2, &vel_hi2);
			if (key < key_lo2 || key > key_hi2 || velocity < vel_lo2 || velocity > vel_hi2) {
				continue;
			}
			Sf2Zone zone;
			memset(&zone, 0, sizeof(zone));
			zone.sample = (uint32_t)sample;
			const Sf2Sample *s = &sf2->samples[sample];
			int g0 = 0, g1 = 0, g2 = 0, g3 = 0, g4 = 0, g12 = 0, g45 = 0, g50 = 0, g17 = 0, g46 = -1, g47 = -1, g48 = 0,
			    g51 = 0, g52 = 0, g54 = 0, g56 = 100, g58 = -1;
			// The volume envelope (#202): attackVolEnv, decayVolEnv and releaseVolEnv in timecents, -12000 (1 ms) by
			// default, and sustainVolEnv in centibels, 0 by default (section 8.1.3).
			int g34 = SF2_TIMECENTS_DEFAULT, g36 = SF2_TIMECENTS_DEFAULT, g37 = 0, g38 = SF2_TIMECENTS_DEFAULT;
			for (uint32_t k = 0; k < i_global_count; k++) {
				switch (i_global_opers[k]) {
				case 0: g0 = (int)i_global_amounts[k]; break;
				case 1: g1 = (int)i_global_amounts[k]; break;
				case 2: g2 = (int)i_global_amounts[k]; break;
				case 3: g3 = (int)i_global_amounts[k]; break;
				case 4: g4 = (int)i_global_amounts[k]; break;
				case 12: g12 = (int)i_global_amounts[k]; break;
				case 17: g17 = (int)i_global_amounts[k]; break;
				case SF2_GEN_ATTACK_VOL_ENV: g34 = (int)i_global_amounts[k]; break;
				case SF2_GEN_DECAY_VOL_ENV: g36 = (int)i_global_amounts[k]; break;
				case SF2_GEN_SUSTAIN_VOL_ENV: g37 = (int)i_global_amounts[k]; break;
				case SF2_GEN_RELEASE_VOL_ENV: g38 = (int)i_global_amounts[k]; break;
				case 45: g45 = (int)i_global_amounts[k]; break;
				case 46: g46 = (int)i_global_amounts[k]; break;
				case 47: g47 = (int)i_global_amounts[k]; break;
				case 48: g48 = (int)i_global_amounts[k]; break;
				case 50: g50 = (int)i_global_amounts[k]; break;
				case 51: g51 = (int)i_global_amounts[k]; break;
				case 52: g52 = (int)i_global_amounts[k]; break;
				case 54: g54 = (int)i_global_amounts[k]; break;
				case 56: g56 = (int)i_global_amounts[k]; break;
				case 58: g58 = (int)i_global_amounts[k]; break;
				}
			}
			for (uint32_t k = 0; k < count2; k++) {
				switch (opers2[k]) {
				case 0: g0 = (int)amounts2[k]; break;
				case 1: g1 = (int)amounts2[k]; break;
				case 2: g2 = (int)amounts2[k]; break;
				case 3: g3 = (int)amounts2[k]; break;
				case 4: g4 = (int)amounts2[k]; break;
				case 12: g12 = (int)amounts2[k]; break;
				case 17: g17 = (int)amounts2[k]; break;
				case SF2_GEN_ATTACK_VOL_ENV: g34 = (int)amounts2[k]; break;
				case SF2_GEN_DECAY_VOL_ENV: g36 = (int)amounts2[k]; break;
				case SF2_GEN_SUSTAIN_VOL_ENV: g37 = (int)amounts2[k]; break;
				case SF2_GEN_RELEASE_VOL_ENV: g38 = (int)amounts2[k]; break;
				case 45: g45 = (int)amounts2[k]; break;
				case 46: g46 = (int)amounts2[k]; break;
				case 47: g47 = (int)amounts2[k]; break;
				case 48: g48 = (int)amounts2[k]; break;
				case 50: g50 = (int)amounts2[k]; break;
				case 51: g51 = (int)amounts2[k]; break;
				case 52: g52 = (int)amounts2[k]; break;
				case 54: g54 = (int)amounts2[k]; break;
				case 56: g56 = (int)amounts2[k]; break;
				case 58: g58 = (int)amounts2[k]; break;
				}
			}
			int p_g17 = 0, p_g48 = 0, p_g51 = 0, p_g52 = 0, p_g56 = 0;
			int p_g34 = 0, p_g36 = 0, p_g37 = 0, p_g38 = 0;
			for (uint32_t k = 0; k < p_global_count; k++) {
				switch (p_global_opers[k]) {
				case 17: p_g17 = (int)p_global_amounts[k]; break;
				case SF2_GEN_ATTACK_VOL_ENV: p_g34 = (int)p_global_amounts[k]; break;
				case SF2_GEN_DECAY_VOL_ENV: p_g36 = (int)p_global_amounts[k]; break;
				case SF2_GEN_SUSTAIN_VOL_ENV: p_g37 = (int)p_global_amounts[k]; break;
				case SF2_GEN_RELEASE_VOL_ENV: p_g38 = (int)p_global_amounts[k]; break;
				case 48: p_g48 = (int)p_global_amounts[k]; break;
				case 51: p_g51 = (int)p_global_amounts[k]; break;
				case 52: p_g52 = (int)p_global_amounts[k]; break;
				case 56: p_g56 = (int)p_global_amounts[k]; break;
				}
			}
			for (uint32_t k = 0; k < count_g; k++) {
				switch (opers[k]) {
				case 17: p_g17 = (int)amounts[k]; break;
				case SF2_GEN_ATTACK_VOL_ENV: p_g34 = (int)amounts[k]; break;
				case SF2_GEN_DECAY_VOL_ENV: p_g36 = (int)amounts[k]; break;
				case SF2_GEN_SUSTAIN_VOL_ENV: p_g37 = (int)amounts[k]; break;
				case SF2_GEN_RELEASE_VOL_ENV: p_g38 = (int)amounts[k]; break;
				case 48: p_g48 = (int)amounts[k]; break;
				case 51: p_g51 = (int)amounts[k]; break;
				case 52: p_g52 = (int)amounts[k]; break;
				case 56: p_g56 = (int)amounts[k]; break;
				}
			}
			g17 += p_g17;
			g48 += p_g48;
			g51 += p_g51;
			g52 += p_g52;
			g56 += p_g56;
			// A preset zone's envelope generators are added to the instrument's (section 9.4).
			g34 += p_g34;
			g36 += p_g36;
			g37 += p_g37;
			g38 += p_g38;
			zone.start = s->start + (uint32_t)g0 + 32768u * (uint32_t)g4;
			zone.end = s->end + (uint32_t)g1 + 32768u * (uint32_t)g12;
			zone.loop_start = s->loop_start + (uint32_t)g2 + 32768u * (uint32_t)g45;
			zone.loop_end = s->loop_end + (uint32_t)g3 + 32768u * (uint32_t)g50;
			zone.sample_modes = g54 & 3;
			if (zone.sample_modes == 2) {
				zone.sample_modes = 0;
			}
			zone.root_key = (g58 >= 0 && g58 <= 127) ? g58 : ((s->original_pitch <= 127)
			                                                     ? (int)s->original_pitch
			                                                     : 60);
			zone.key = (g46 >= 0 && g46 <= 127) ? g46 : key;
			zone.velocity = (g47 >= 0 && g47 <= 127) ? g47 : velocity;
			zone.tune = g51 * 100 + g52 + s->correction;
			zone.scale_tuning = g56;
			zone.attenuation = (g48 < 0) ? 0 : ((g48 > 1440) ? 1440 : g48);
			zone.pan = (g17 < -500) ? -500 : ((g17 > 500) ? 500 : g17);
			zone.rate = s->rate;
			zone.attack_tc = g34;
			zone.decay_tc = g36;
			zone.sustain_cb = g37;
			zone.release_tc = g38;
			zone.ignored = 0;
			for (uint32_t k = 0; k < i_global_count; k++) {
				if (i_global_opers[k] < SF2_GEN_COUNT) {
					int ign = 0;
					for (uint32_t m = 0; m < sizeof(sf2_ignored_gens) / sizeof(sf2_ignored_gens[0]); m++) {
						if (sf2_ignored_gens[m] == (int)i_global_opers[k]) {
							ign = 1;
							break;
						}
					}
					if (ign) {
						zone.ignored |= (uint64_t)1 << i_global_opers[k];
					}
				}
			}
			for (uint32_t k = 0; k < count2; k++) {
				if (opers2[k] < SF2_GEN_COUNT) {
					int ign = 0;
					for (uint32_t m = 0; m < sizeof(sf2_ignored_gens) / sizeof(sf2_ignored_gens[0]); m++) {
						if (sf2_ignored_gens[m] == (int)opers2[k]) {
							ign = 1;
							break;
						}
					}
					if (ign) {
						zone.ignored |= (uint64_t)1 << opers2[k];
					}
				}
			}
			for (uint32_t k = 0; k < p_global_count; k++) {
				if (p_global_opers[k] < SF2_GEN_COUNT) {
					int ign = 0;
					for (uint32_t m = 0; m < sizeof(sf2_ignored_gens) / sizeof(sf2_ignored_gens[0]); m++) {
						if (sf2_ignored_gens[m] == (int)p_global_opers[k]) {
							ign = 1;
							break;
						}
					}
					if (ign) {
						zone.ignored |= (uint64_t)1 << p_global_opers[k];
					}
				}
			}
			for (uint32_t k = 0; k < count_g; k++) {
				if (opers[k] < SF2_GEN_COUNT) {
					int ign = 0;
					for (uint32_t m = 0; m < sizeof(sf2_ignored_gens) / sizeof(sf2_ignored_gens[0]); m++) {
						if (sf2_ignored_gens[m] == (int)opers[k]) {
							ign = 1;
							break;
						}
					}
					if (ign) {
						zone.ignored |= (uint64_t)1 << opers[k];
					}
				}
			}
			if (count < max) {
				zones[count] = zone;
			}
			count++;
		}
	}
	return count;
}

void
sf2_free(Sf2 *sf2)
{
	free(sf2->samples);
	free(sf2->points_owned);
	memset(sf2, 0, sizeof(*sf2));
}
