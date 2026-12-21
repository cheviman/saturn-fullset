/*
 * expand_block_v2.c - LZSA2 block decompressor implementation
 *
 * Copyright (C) 2019 Emmanuel Marty
 *
 * This software is provided 'as-is', without any express or implied
 * warranty.  In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 */

/*
 * Uses the libdivsufsort library Copyright (c) 2003-2008 Yuta Mori
 *
 * Inspired by LZ4 by Yann Collet. https://github.com/lz4/lz4
 * With help, ideas, optimizations and speed measurements by spke <zxintrospec@gmail.com>
 * With ideas from Lizard by Przemyslaw Skibinski and Yann Collet. https://github.com/inikep/lizard
 * Also with ideas from smallz4 by Stephan Brumme. https://create.stephan-brumme.com/smallz4/
 *
 */

#include <stdlib.h>
#include <string.h>
#include "format.h"
#include "expand_block_v2.h"
#include "../match_copy.h"

/* ALTERED for Janus (#942): the literals from which a call to memcpy() pays for itself */
#define LITERALS_MEMCPY_MIN 16

#ifdef _MSC_VER
#define FORCE_INLINE __forceinline
#else /* _MSC_VER */
#define FORCE_INLINE __attribute__((always_inline))
#endif /* _MSC_VER */

static inline FORCE_INLINE unsigned int lzsa_get_nibble_v2(const unsigned char **ppInBlock, const unsigned char *pInBlockEnd, int *nCurNibbles, unsigned char *nibbles, unsigned int *nValue) {
   if ((*nCurNibbles ^= 1) != 0) {
      const unsigned char *pInBlock = *ppInBlock;
      if (pInBlock < pInBlockEnd) {
         (*nibbles) = *pInBlock++;
         *ppInBlock = pInBlock;
         (*nValue) = ((unsigned int)((*nibbles) & 0xf0)) >> 4;
         return 0;
      }
      else {
         return -1;
      }
   }

   (*nValue) = (unsigned int)((*nibbles) & 0x0f);
   return 0;
}

static inline FORCE_INLINE int lzsa_build_len_v2(const unsigned char **ppInBlock, const unsigned char *pInBlockEnd, int *nCurNibbles, unsigned char *nibbles, unsigned int *nLength) {
   unsigned int nValue;

   if (!lzsa_get_nibble_v2(ppInBlock, pInBlockEnd, nCurNibbles, nibbles, &nValue)) {
      (*nLength) += nValue;

      if (nValue == 15) {
         const unsigned char *pInBlock = *ppInBlock;

         if (pInBlock < pInBlockEnd) {
            (*nLength) += ((unsigned int)*pInBlock++);

            if ((*nLength) == 257) {
               if ((pInBlock + 1) < pInBlockEnd) {
                  (*nLength) = ((unsigned int)*pInBlock++);
                  (*nLength) |= (((unsigned int)*pInBlock++) << 8);
               }
               else {
                  return -1;
               }
            }
            else if ((*nLength) == 256) {
               (*nLength) = 0;
            }
         }
         else {
            return -1;
         }

         *ppInBlock = pInBlock;
      }

      return 0;
   }
   else {
      return -1;
   }
}

/*
 * ALTERED for Janus (Sebastian Toyos, 01-12-2026, #394), as the zlib licence above asks to mark: the block decoder
 * is lzsa_decompressor_expand_block_v2's body, as it was, in a function that also takes a service and a step. Before
 * each token, once the output is step bytes or more past where the service was last called, it is called again, so
 * a program can keep a sound that plays from the disc going while a block is unpacked (fs_load()). With no service
 * the check is compiled out.
 *
 * ALTERED again (Sebastian Toyos, 21-12-2026, #942): the copies. The reference copies 4 literals, 10 bytes of a short
 * match and 16 at a time of a long one with memcpy() while the output's end is 20 bytes away or more. A CPU with
 * unaligned access does that in a load and a store; on the SH-2 each is a call, and half of the decoder's time was in
 * memcpy(). Here a match is copied by match_copy.h, by longwords where its offset lets it, and nothing is written past
 * the bytes a token gives. The bounds, the errors and the output are the reference's (sdk/tests/unpack).
 */
static inline FORCE_INLINE int lzsa_expand_block_v2_service(const unsigned char *pInBlock, const int nBlockSize, unsigned char *pOutData, const int nOutDataOffset, const int nBlockMaxSize, void (*pService)(void), const unsigned int nServiceStep) {
   const unsigned char *pInBlockEnd = pInBlock + nBlockSize;
   unsigned char *pCurOutData = pOutData + nOutDataOffset;
   const unsigned char *pOutDataEnd = pCurOutData + nBlockMaxSize;
   const unsigned char *pServiceAt = pCurOutData + nServiceStep;
   int nCurNibbles = 0;
   unsigned char nibbles = 0;
   int nMatchOffset = 0;

   while (pInBlock < pInBlockEnd) {
      if (pService != NULL && pCurOutData >= pServiceAt) {
         pService();
         pServiceAt = pCurOutData + nServiceStep;
      }

      const unsigned char token = *pInBlock++;
      unsigned int nLiterals = (unsigned int)((token & 0x18) >> 3);

      if (nLiterals != 0) {
         if (nLiterals == LITERALS_RUN_LEN_V2) {
            if (lzsa_build_len_v2(&pInBlock, pInBlockEnd, &nCurNibbles, &nibbles, &nLiterals))
               return -1;
         }

         if ((pInBlock + nLiterals) <= pInBlockEnd &&
            (pCurOutData + nLiterals) <= pOutDataEnd) {
            if (nLiterals >= LITERALS_MEMCPY_MIN) {
               memcpy(pCurOutData, pInBlock, nLiterals);
               pInBlock += nLiterals;
               pCurOutData += nLiterals;
            }
            else if (nLiterals != 0) { /* a run's length can be 0 */
               pCurOutData = match_bytes_copy(pCurOutData, pInBlock, nLiterals);
               pInBlock += nLiterals;
            }
         }
         else {
            return -1;
         }
      }

      if (pInBlock < pInBlockEnd) { /* The last token in the block does not include match information */
         const unsigned char nOffsetMode = token & 0xc0;
         unsigned int nValue;

         switch (nOffsetMode) {
         case 0x00:
            /* 5 bit offset */
            if (lzsa_get_nibble_v2(&pInBlock, pInBlockEnd, &nCurNibbles, &nibbles, &nValue))
               return -1;
            nMatchOffset = nValue << 1;
            nMatchOffset |= ((token & 0x20) >> 5);
            nMatchOffset ^= 0x1e;
            nMatchOffset++;
            break;

         case 0x40:
            /* 9 bit offset */
            nMatchOffset = (unsigned int)(*pInBlock++);
            nMatchOffset |= (((unsigned int)(token & 0x20)) << 3);
            nMatchOffset ^= 0x0ff;
            nMatchOffset++;
            break;

         case 0x80:
            /* 13 bit offset */
            if (lzsa_get_nibble_v2(&pInBlock, pInBlockEnd, &nCurNibbles, &nibbles, &nValue))
               return -1;
            nMatchOffset = (unsigned int)(*pInBlock++);
            nMatchOffset |= (nValue << 9);
            nMatchOffset |= (((unsigned int)(token & 0x20)) << 3);
            nMatchOffset ^= 0x1eff;
            nMatchOffset += (512 + 1);
            break;

         default:
            /* Check if this is a 16 bit offset or a rep-match */
            if ((token & 0x20) == 0) {
               /* 16 bit offset */
               nMatchOffset = (((unsigned int)(*pInBlock++)) << 8);
               if (pInBlock >= pInBlockEnd) return -1;
               nMatchOffset |= (unsigned int)(*pInBlock++);
               nMatchOffset ^= 0xffff;
               nMatchOffset++;
            }
            break;
         }

         const unsigned char *pSrc = pCurOutData - nMatchOffset;
         if (pSrc >= pOutData) {
            unsigned int nMatchLen = (unsigned int)(token & 0x07) + MIN_MATCH_SIZE_V2;
            if (nMatchLen == (MATCH_RUN_LEN_V2 + MIN_MATCH_SIZE_V2)) {
               if (lzsa_build_len_v2(&pInBlock, pInBlockEnd, &nCurNibbles, &nibbles, &nMatchLen))
                  return -1;
               if (nMatchLen == 0)
                  break;
            }

            /* pSrc is pCurOutData or before it, so this is the source's bound too */
            if ((pCurOutData + nMatchLen) <= pOutDataEnd) {
               if (nMatchLen >= MATCH_LONG_MIN)
                  pCurOutData = match_long_copy(pCurOutData, (uint32_t)nMatchOffset, nMatchLen);
               else
                  pCurOutData = match_bytes_copy(pCurOutData, pSrc, nMatchLen);
            }
            else {
               return -1;
            }
         }
         else {
            return -1;
         }
      }
   }

   return (int)(pCurOutData - (pOutData + nOutDataOffset));
}

/**
 * Decompress one LZSA2 data block
 *
 * @param pInBlock pointer to compressed data
 * @param nBlockSize size of compressed data, in bytes
 * @param pOutData pointer to output decompression buffer (previously decompressed bytes + room for decompressing this block)
 * @param nOutDataOffset starting index of where to store decompressed bytes in output buffer (and size of previously decompressed bytes)
 * @param nBlockMaxSize total size of output decompression buffer, in bytes
 *
 * @return size of decompressed data in bytes, or -1 for error
 */
int lzsa_decompressor_expand_block_v2(const unsigned char *pInBlock, const int nBlockSize, unsigned char *pOutData, const int nOutDataOffset, const int nBlockMaxSize) {
   return lzsa_expand_block_v2_service(pInBlock, nBlockSize, pOutData, nOutDataOffset, nBlockMaxSize, NULL, 0);
}

int lzsa_decompressor_expand_block_v2_service(const unsigned char *pInBlock, const int nBlockSize, unsigned char *pOutData, const int nOutDataOffset, const int nBlockMaxSize, void (*pService)(void), const unsigned int nServiceStep) {
   return lzsa_expand_block_v2_service(pInBlock, nBlockSize, pOutData, nOutDataOffset, nBlockMaxSize, pService, nServiceStep);
}
