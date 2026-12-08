/*
 * substream.c - Segment made of sub-streams, as in the hardware encoder
 * (see substream.h).
 *
 * Data:
 *   - one sub-stream = a bit string (packed, MSB first) with its source
 *     (prologue or engine), bit plane, stage and first gaggle;
 *   - the sub-streams of each source are kept in the order they are written
 *     (one queue per source: the output FIFO of the hardware coder);
 *   - the merge commands: the source of each sub-stream, in the order of the
 *     segment. The encoder codes the stages in the order of the segment
 *     (stage s of every gaggle, then stage s+1), so a command is added when
 *     a sub-stream is opened; sub_segment_end() reads the queues with these
 *     commands, as the merge does.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "global.h"
#include "substream.h"
#include "vectors.h"

typedef struct
{
   uint8_t  *data;          /* bits, MSB first                                */
   uint32_t  nbits;
   uint32_t  cap;           /* bytes allocated                                */
   int       src;           /* SUB_SRC_PROLOGUE or 1 + engine                 */
   int       plane;         /* bit plane (bit plane sub-streams)              */
   int       stage;         /* 0 .. 4                                         */
   int       gaggle;        /* first gaggle written in the sub-stream         */
   int       gaggle_last;   /* last gaggle written in the sub-stream          */
} SubStream;

/* configuration */
static int        cfg_engines     = SUB_ENGINES_DEFAULT;
static int        cfg_interleaved = 0;

/* segment */
static int        capture   = 0;    /* 1 between sub_segment_begin() and the replay */
static SubStream *cur       = NULL; /* sub-stream receiving the bits                */
static SubStream  prologue;
static uint32_t   hdr_bits  = 0;    /* prologue: end of the header                  */
static uint32_t   dc_bits   = 0;    /* prologue: end of the coded DCs               */
static int        gaggles   = 0;    /* gaggles of the segment                       */
static int        per_eng   = 1;    /* contiguous: gaggles per engine               */

static SubStream **subs     = NULL; /* bit plane sub-streams, in command order      */
static int         nsubs    = 0;
static int         capsubs  = 0;
static SubStream  *open_sub[SUB_ENGINES_MAX];   /* open sub-stream of each engine   */


void sub_config(int engines, int interleaved)
{
   if (engines < 1 || engines > SUB_ENGINES_MAX)
      ErrorMsg(BPE_INVALID_CODING_PARAMETERS);
   cfg_engines     = engines;
   cfg_interleaved = interleaved ? 1 : 0;
}

int sub_engines(void)
{
   return cfg_engines;
}

static void sub_free(SubStream *s)
{
   free(s->data);
   s->data  = NULL;
   s->nbits = 0;
   s->cap   = 0;
}

static void sub_put_bit(SubStream *s, int b)
{
   if ((s->nbits >> 3) >= s->cap)
   {
      uint32_t old = s->cap;

      s->cap  = old ? 2 * old : 64;
      s->data = (uint8_t *)realloc(s->data, s->cap);
      if (s->data == NULL)
         ErrorMsg(BPE_MEM_ERROR);
      memset(s->data + old, 0, s->cap - old);   /* the bits are ORed in */
   }
   if (b)
      s->data[s->nbits >> 3] |= (uint8_t)(0x80 >> (s->nbits & 7));
   s->nbits++;
}

static int sub_get_bit(const SubStream *s, uint32_t i)
{
   return (s->data[i >> 3] >> (7 - (i & 7))) & 1;
}


void sub_segment_begin(StructCodingPara *Ptr)
{
   int e;

   gaggles = (int)((Ptr->PtrHeader->Header.Part3.S_20Bits + GAGGLE_SIZE - 1) / GAGGLE_SIZE);
   per_eng = (gaggles + cfg_engines - 1) / cfg_engines;
   sub_free(&prologue);
   prologue.src = SUB_SRC_PROLOGUE;
   hdr_bits = 0;
   dc_bits  = 0;
   for (e = 0; e < SUB_ENGINES_MAX; e++)
      open_sub[e] = NULL;
   nsubs   = 0;
   cur     = &prologue;
   capture = 1;
}

void sub_header_end(StructCodingPara *Ptr)
{
   uint32_t limit = Ptr->PtrHeader->Header.Part2.SegByteLimit_27Bits;

   if (!capture)
      return;
   hdr_bits = prologue.nbits;
   /* as BitsOutput(): the segment is full when the limit is reached */
   if (limit != 0 && hdr_bits >= limit * 8)
      ErrorMsg(BPE_RATE_ERROR);
}

void sub_dc_end(void)
{
   if (!capture)
      return;
   dc_bits = prologue.nbits;
}

/* engine of a gaggle */
static int sub_engine_of(int gaggle)
{
   return cfg_interleaved ? gaggle % cfg_engines : gaggle / per_eng;
}

void sub_select(StructCodingPara *Ptr, int stage, uint32_t block)
{
   int        gaggle = (int)(block / GAGGLE_SIZE);
   int        e      = sub_engine_of(gaggle);
   SubStream *s      = open_sub[e];

   if (!capture)
      return;
   /* new sub-stream: new bit plane or stage, or new gaggle (interleaved) */
   if (s == NULL || s->plane != Ptr->BitPlane || s->stage != stage ||
       (cfg_interleaved && s->gaggle != gaggle))
   {
      s = (SubStream *)calloc(1, sizeof(SubStream));
      if (s == NULL)
         ErrorMsg(BPE_MEM_ERROR);
      s->src    = 1 + e;
      s->plane  = Ptr->BitPlane;
      s->stage  = stage;
      s->gaggle = gaggle;
      if (nsubs == capsubs)
      {
         capsubs = capsubs ? 2 * capsubs : 256;
         subs = (SubStream **)realloc(subs, capsubs * sizeof(SubStream *));
         if (subs == NULL)
            ErrorMsg(BPE_MEM_ERROR);
      }
      subs[nsubs++] = s;
      open_sub[e]   = s;
   }
   s->gaggle_last = gaggle;
   cur = s;
}

/* As BitsOutput(): 'length' bits, the bits above bit 31 are zeros */
int sub_capture(uint32_t bit, int length)
{
   int i;

   if (!capture)
      return 0;
   for (i = length - 1; i >= 0; i--)
      sub_put_bit(cur, (i < 32) ? (int)((bit >> i) & 1) : 0);
   return 1;
}

/* Replays bits [from, to) of a sub-stream through BitsOutput(), 32 bits at a time */
static void sub_replay(StructCodingPara *Ptr, const SubStream *s, uint32_t from, uint32_t to)
{
   while (from < to)
   {
      int      n = (to - from > 32) ? 32 : (int)(to - from);
      uint32_t v = 0;
      int      i;

      for (i = 0; i < n; i++)
         v = (v << 1) | (uint32_t)sub_get_bit(s, from + i);
      BitsOutput(Ptr, v, n);
      from += n;
   }
}

/* Test vectors: one sub-stream as 64-bit words (MSB first, zeros after the last bit) */
static void sub_vectors(VecId id, const SubStream *s)
{
   uint32_t w, i;

   for (w = 0; w < (s->nbits + 63) / 64; w++)
   {
      uint64_t word = 0;
      for (i = 0; i < 64; i++)
      {
         uint32_t k = w * 64 + i;
         word = (word << 1) | (uint64_t)((k < s->nbits) ? sub_get_bit(s, k) : 0);
      }
      vec_put_u64(id, word);
   }
}

void sub_segment_end(StructCodingPara *Ptr)
{
   int k;

   if (!capture)
      return;
   capture = 0;

   if (vec_enabled())
   {
      vec_comment(VEC_SUB_PROLOGUE, "sub-stream prologue nbits %u (header %u, DC %u, AC depths %u)",
                  prologue.nbits, hdr_bits, dc_bits - hdr_bits, prologue.nbits - dc_bits);
      sub_vectors(VEC_SUB_PROLOGUE, &prologue);
      vec_put(VEC_MERGE_CMD, SUB_SRC_PROLOGUE);
      for (k = 0; k < nsubs; k++)
      {
         const SubStream *s  = subs[k];
         VecId            id = (VecId)(VEC_SUB_ENG0 + s->src - 1);

         vec_comment(id, "sub-stream plane %d stage %d gaggles %d..%d nbits %u",
                     s->plane, s->stage, s->gaggle, s->gaggle_last, s->nbits);
         sub_vectors(id, s);
         vec_put(VEC_MERGE_CMD, s->src);
      }
      vec_put(VEC_MERGE_CMD, SUB_CMD_END);
   }

   /* merge: prologue, then the bit plane sub-streams in command order */
   sub_replay(Ptr, &prologue, 0, prologue.nbits);
   for (k = 0; k < nsubs; k++)
   {
      sub_replay(Ptr, subs[k], 0, subs[k]->nbits);
      sub_free(subs[k]);
      free(subs[k]);
   }
   nsubs = 0;
   sub_free(&prologue);
   cur = NULL;
}
