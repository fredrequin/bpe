/*
 * vectors.c - Test vectors for HDL verification (encoder side).
 *
 * The encoder calls these functions at the points where a hardware block would
 * produce an output (end of the DWT, end of the bit depth computation, ...).
 * Each observation point is written to its own text file so that a Verilog or
 * VHDL testbench can read them independently, at its own pace.
 *
 * File format (see also vectors.h):
 *   # <description>                         \
 *   # width <n> bits, <signedness>          / header, 2 lines
 *   # segment 0                             <- segment separator
 *   # segment 0 block 0 (image block 0)     <- block separator (dwt_ac only)
 *   000680                                  <- one value per line, fixed width
 *   ...
 *   # END                                   <- end mark, last line
 *
 * Usage: vec_open() once before encoding, then vec_segment_begin() at the start
 * of each segment, vec_put()/vec_put_float() for every value, and vec_close()
 * at the end. Every function returns immediately when the vectors are not
 * enabled, so the calls can stay in the encoder at no cost.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include "vectors.h"

/* Static description of one observation point */
typedef struct
{
   const char *file;        /* file name, created in the vector directory     */
   uint8_t     width;       /* bus width in bits (number of significant bits) */
   uint8_t     is_signed;   /* 1: two's complement, 0: unsigned                */
   const char *desc;        /* text written on the first line of the file     */
} VecDesc;

/* One entry per VecId, in the same order as the enum of vectors.h */
static const VecDesc desc[VEC_COUNT] =
{
   { "dwt_dc.hex",          VEC_W_COEF,        1, "DWT DC coefficient, one per block, blocks in coding order" },
   { "dwt_ac.hex",          VEC_W_COEF,        1, "DWT AC coefficients, 63 per block in coding order: "
                                                  "p0 p1 p2, C0[4] C1[4] C2[4], H00[4]..H03[4] H10[4]..H13[4] H20[4]..H23[4]" },
   { "seg_s.hex",           VEC_W_SEG_S,       0, "number of blocks S, one per segment" },
   { "seg_bitdepth_dc.hex", VEC_W_BITDEPTH_DC, 0, "BitDepthDC, one per segment" },
   { "seg_bitdepth_ac.hex", VEC_W_BITDEPTH_AC, 0, "BitDepthAC, one per segment" },
   { "blk_bitdepth_ac.hex", VEC_W_BITDEPTH_AC, 0, "BitDepthAC_Block, one per block" },
   { "dwt_dc_float.hex",    VEC_W_FLOAT,       0, "float DWT: DC coefficient before rounding, one per block, "
                                                  "IEEE 754 single precision bit pattern" },
   { "dwt_ac_float.hex",    VEC_W_FLOAT,       0, "float DWT: AC coefficients before rounding, 63 per block in "
                                                  "coding order (same as dwt_ac.hex), IEEE 754 single precision bit pattern" },
   { "sub_prologue.hex",    VEC_W_SUB,         0, "prologue sub-stream (header, coded DCs, coded BitDepthAC_Block), "
                                                  "64-bit words MSB first, one sub-stream per segment" },
   { "merge_cmd.hex",       VEC_W_MERGE_CMD,   0, "merge commands: source of each sub-stream in the order of the segment "
                                                  "(0: prologue, 1+e: bit plane engine e), 1F: end of the segment" },
   { "sub_eng0.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 0, 64-bit words MSB first" },
   { "sub_eng1.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 1, 64-bit words MSB first" },
   { "sub_eng2.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 2, 64-bit words MSB first" },
   { "sub_eng3.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 3, 64-bit words MSB first" },
   { "sub_eng4.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 4, 64-bit words MSB first" },
   { "sub_eng5.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 5, 64-bit words MSB first" },
   { "sub_eng6.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 6, 64-bit words MSB first" },
   { "sub_eng7.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 7, 64-bit words MSB first" },
   { "sub_eng8.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 8, 64-bit words MSB first" },
   { "sub_eng9.hex",        VEC_W_SUB,         0, "bit plane sub-streams of engine 9, 64-bit words MSB first" },
   { "sub_eng10.hex",       VEC_W_SUB,         0, "bit plane sub-streams of engine 10, 64-bit words MSB first" },
   { "sub_eng11.hex",       VEC_W_SUB,         0, "bit plane sub-streams of engine 11, 64-bit words MSB first" },
   { "sub_eng12.hex",       VEC_W_SUB,         0, "bit plane sub-streams of engine 12, 64-bit words MSB first" },
   { "sub_eng13.hex",       VEC_W_SUB,         0, "bit plane sub-streams of engine 13, 64-bit words MSB first" },
   { "sub_eng14.hex",       VEC_W_SUB,         0, "bit plane sub-streams of engine 14, 64-bit words MSB first" },
   { "sub_eng15.hex",       VEC_W_SUB,         0, "bit plane sub-streams of engine 15, 64-bit words MSB first" },
};

/* Run-time state */
static FILE    *fp[VEC_COUNT];   /* open files; NULL when the file is not used     */
static int      active = 0;      /* 1 between vec_open() and vec_close()           */
static int32_t  segment = -1;    /* current segment number, 0 for the first one     */
static uint32_t first_block = 0; /* image index of the first block of the segment   */
static uint32_t seg_blocks = 0;  /* number of blocks written in previous segments   */

/* The two float files only exist for the float DWT */
static int is_float_file(int id)
{
   return id == VEC_DWT_DC_FLOAT || id == VEC_DWT_AC_FLOAT;
}

/*
 * Creates the vector files in 'dir' (which must already exist) and writes their
 * header. Returns 0 on success, 1 if a file cannot be created; in that case the
 * files already opened are closed and the vectors stay disabled.
 */
int vec_open(const char *dir, int float_dwt, int engines)
{
   char path[1024];
   int  id;

   memset(fp, 0, sizeof(fp));
   for (id = 0; id < VEC_COUNT; id++)
   {
      if (!float_dwt && is_float_file(id))
         continue;                              /* integer DWT: no float files */
      if (id >= VEC_SUB_ENG0 && id - VEC_SUB_ENG0 >= engines)
         continue;                              /* engines not used */

      snprintf(path, sizeof(path), "%s/%s", dir, desc[id].file);
      if ((fp[id] = fopen(path, "w")) == NULL)
      {
         fprintf(stderr, "vectors: cannot create %s\n", path);
         while (--id >= 0)                      /* undo what has been opened */
            if (fp[id] != NULL)
               fclose(fp[id]);
         return 1;
      }

      /* 2-line header: description, then width and number representation */
      fprintf(fp[id], "# %s\n# width %u bits, %s\n", desc[id].desc, desc[id].width,
              is_float_file(id) ? "IEEE 754 single precision"
              : desc[id].is_signed ? "signed (two's complement)" : "unsigned");
   }

   active      = 1;
   segment     = -1;                            /* incremented by vec_segment_begin() */
   first_block = 0;
   seg_blocks  = 0;
   return 0;
}

int vec_enabled(void)
{
   return active;
}

/*
 * Starts a new segment: writes "# segment <n>" in every file. The float files
 * are skipped because they are written before the segments are known (by the
 * DWT, see FloatVectors() in waveletbpe.c), which writes its own separators.
 */
void vec_segment_begin(void)
{
   int id;

   if (!active)
      return;
   segment++;
   first_block = seg_blocks;                    /* image index of block 0 of this segment */
   for (id = 0; id < VEC_COUNT; id++)
      if (fp[id] != NULL && !is_float_file(id))
         fprintf(fp[id], "# segment %d\n", segment);
}

/*
 * Writes the separator of block 'm' (index inside the current segment) in file
 * 'id'. The image index of the block is first_block + m. dwt_ac.hex is written
 * for every block, so it is also used to count the blocks of the segment.
 */
void vec_block_begin(VecId id, uint32_t m)
{
   if (!active)
      return;
   fprintf(fp[id], "# segment %d block %u (image block %u)\n", segment, m, first_block + m);
   if (id == VEC_DWT_AC)
      seg_blocks = first_block + m + 1;         /* blocks written so far, all segments */
}

/*
 * Writes one integer value. The value must fit in the declared width: a value
 * out of range means that the bus width of vectors.h is too small for this
 * data, which is a design error, so the program stops (abort() so that a
 * debugger stops on the faulty call). The value is written with (width+3)/4
 * hexadecimal digits; negative values are written in two's complement on
 * 'width' bits, e.g. -1 on 24 bits gives FFFFFF.
 */
void vec_put(VecId id, int64_t value)
{
   const uint8_t  w    = desc[id].width;
   const int64_t  lo   = desc[id].is_signed ? -((int64_t)1 << (w - 1)) : 0;
   const int64_t  hi   = desc[id].is_signed ?  ((int64_t)1 << (w - 1)) - 1 : ((int64_t)1 << w) - 1;
   const uint64_t mask = ((uint64_t)1 << w) - 1;

   if (!active || fp[id] == NULL)
      return;
   if (value < lo || value > hi)
   {
      fprintf(stderr, "vectors: %s: value %lld does not fit in %u %s bits\n", desc[id].file,
              (long long)value, w, desc[id].is_signed ? "signed" : "unsigned");
      abort();
   }
   fprintf(fp[id], "%0*llX\n", (w + 3) / 4, (unsigned long long)((uint64_t)value & mask));
}

/* Writes one 64-bit word (16 hexadecimal digits): files of width 64 only */
void vec_put_u64(VecId id, uint64_t value)
{
   if (!active || fp[id] == NULL)
      return;
   if (desc[id].width != 64)
   {
      fprintf(stderr, "vectors: %s: not a 64-bit file\n", desc[id].file);
      abort();
   }
   fprintf(fp[id], "%016llX\n", (unsigned long long)value);
}

/*
 * Writes one float as its raw IEEE 754 single precision bit pattern (8 hex
 * digits). memcpy() copies the bits without any conversion; it is the portable
 * way to do it (a pointer cast would break the strict aliasing rules).
 * In SystemVerilog, $bitstoshortreal() gives back the value.
 */
void vec_put_float(VecId id, float value)
{
   uint32_t bits;

   if (!active || fp[id] == NULL)
      return;
   memcpy(&bits, &value, sizeof(bits));
   fprintf(fp[id], "%08lX\n", (unsigned long)bits);
}

/* Writes a comment line "# <text>", text formatted like printf() */
void vec_comment(VecId id, const char *fmt, ...)
{
   va_list ap;

   if (!active || fp[id] == NULL)
      return;
   fputs("# ", fp[id]);
   va_start(ap, fmt);
   vfprintf(fp[id], fmt, ap);
   va_end(ap);
   fputc('\n', fp[id]);
}

/* Writes the end mark in every file and closes them; the vectors are disabled */
void vec_close(void)
{
   int id;

   if (!active)
      return;
   for (id = 0; id < VEC_COUNT; id++)
   {
      if (fp[id] == NULL)
         continue;
      fprintf(fp[id], VEC_END_MARK "\n");
      fclose(fp[id]);
      fp[id] = NULL;
   }
   active = 0;
}
