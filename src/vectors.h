/*
 * vectors.h - Test vectors for HDL verification (encoder side).
 *
 * Enabled with the command line option -v <directory> (the directory must
 * exist). Without this option every vec_xxx() function returns immediately.
 *
 * One text file per observation point:
 *   - one hexadecimal value per line, with a fixed number of digits
 *     ((width + 3) / 4), two's complement on 'width' bits for signed values;
 *   - lines starting with '#' are comments:
 *       . 2 header lines: description, then width and number representation;
 *       . "# segment <n>" before the values of each segment;
 *       . in dwt_ac.hex (and dwt_ac_float.hex), "# segment <n> block <m>
 *         (image block <k>)" before the 63 values of each block;
 *     numbering starts at 0, <m> is the block index inside the segment and
 *     <k> the block index inside the image (raster order of the 8x8 blocks);
 *   - the last line of each file is VEC_END_MARK.
 *
 * Any value that does not fit in the declared width aborts the program: the
 * widths below are a specification of the hardware buses, not a hint.
 */
#ifndef VECTORS_H
#define VECTORS_H

#include <stdint.h>

#define VEC_END_MARK "# END"

/* Bus widths (bits) */
#define VEC_W_COEF        24   /* DWT coefficients, signed (measured: 21 bits are   */
                               /* enough for 16-bit pixels, see the patch notes)    */
#define VEC_W_SEG_S       21   /* number of blocks in the segment, 1..2^20          */
#define VEC_W_BITDEPTH_DC  6   /* BitDepthDC, 1..32 (true value, not mod 32)        */
#define VEC_W_BITDEPTH_AC  5   /* BitDepthAC and BitDepthAC_Block, 0..31            */
#define VEC_W_FLOAT       32   /* IEEE 754 single precision, raw bit pattern        */

/* Observation points; the order must match the desc[] table of vectors.c */
typedef enum
{
   VEC_DWT_DC,          /* per block: DC coefficient, after the subband weights        */
   VEC_DWT_AC,          /* per block: 63 AC coefficients, coding order                 */
   VEC_SEG_S,           /* per segment: number of blocks S (true value, not mod 2^20)  */
   VEC_SEG_BITDEPTH_DC, /* per segment: BitDepthDC (CCSDS 122.0-B-2, eq. 12)           */
   VEC_SEG_BITDEPTH_AC, /* per segment: BitDepthAC (eq. 13)                            */
   VEC_BLK_BITDEPTH_AC, /* per block: BitDepthAC_Block (eq. 14)                        */
   VEC_DWT_DC_FLOAT,    /* float DWT only: DC before rounding, IEEE 754 single         */
   VEC_DWT_AC_FLOAT,    /* float DWT only: 63 AC before rounding, coding order         */
   VEC_COUNT
} VecId;

/* Creates the files in 'dir' and writes their header; returns 0 on success.
   float_dwt != 0 also creates the VEC_DWT_*_FLOAT files. */
int  vec_open(const char *dir, int float_dwt);

/* 1 between vec_open() and vec_close(), 0 otherwise */
int  vec_enabled(void);

/* Writes "# segment <n>" in every file (except the float ones); call it once at
   the start of each segment, before any value of that segment. */
void vec_segment_begin(void);

/* Writes "# segment <n> block <m> (image block <k>)" in file 'id';
   m is the index of the block inside the current segment. */
void vec_block_begin(VecId id, uint32_t m);

/* Writes one integer value; aborts if it does not fit in the width of 'id' */
void vec_put(VecId id, int64_t value);

/* Writes one float as its IEEE 754 single precision bit pattern */
void vec_put_float(VecId id, float value);

/* Writes a comment line "# <text>", text formatted like printf() */
void vec_comment(VecId id, const char *fmt, ...);

/* Writes VEC_END_MARK in every file and closes them */
void vec_close(void);

#endif
