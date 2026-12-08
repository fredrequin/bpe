/*
 * substream.h - Segment made of sub-streams, as in the hardware encoder.
 *
 * The hardware encoder does not write the bits of a segment in one stream:
 *   - the prologue coder writes the header, the coded DCs (with their
 *     additional bit planes) and the coded BitDepthAC_Block: sub-stream
 *     "prologue" (source 0);
 *   - E bit plane engines code the bit planes in parallel. The gaggles of
 *     the segment are shared between the engines, contiguous (engine e codes
 *     gaggles e*G' .. e*G'+G'-1, with G' = ceil(G / E), G = number of
 *     gaggles) or interleaved (engine e codes gaggles e, e+E, e+2E, ...).
 *     For each bit plane and each stage (0 .. 4), each engine writes the
 *     bits of its blocks in a sub-stream (source 1 + e): one sub-stream per
 *     (bit plane, stage) with contiguous gaggles, one per (bit plane, stage,
 *     gaggle) with interleaved gaggles. A stage that is not coded (stage 0
 *     above q, StageStop, BitPlaneStop) gives no sub-stream; a coded stage
 *     gives one, even empty, for every engine that has blocks;
 *   - the merge (seg_merge) reads the sub-streams in the order of the
 *     segment (merge commands: prologue, then for each bit plane and each
 *     stage, the engines in gaggle order) and only then applies the segment
 *     rules: cut at SegByteLimit, code word alignment, fill.
 *
 * The encoder does the same: between sub_segment_begin() and
 * sub_segment_end(), BitsOutput() only appends the bits to the current
 * sub-stream (sub_capture()), the encoder selects the sub-stream with
 * sub_select() where an engine would start a stage, and sub_segment_end()
 * replays the sub-streams through BitsOutput() in the merge order: the byte
 * limit, the alignment and the fill of SegmentBufferFlushEncoder() then
 * apply to the whole segment, as in the merge. The coded stream is the same
 * as without sub-streams (bit for bit); the encoder just does not stop when
 * the byte limit is reached, the merge cuts the segment.
 *
 * With the test vectors (option -v), sub_segment_end() also writes the
 * sub-streams and the merge commands (see vectors.h).
 */
#ifndef SUBSTREAM_H
#define SUBSTREAM_H

#include <stdint.h>
#include "global.h"

#define SUB_ENGINES_MAX     16    /* bit plane engines                          */
#define SUB_ENGINES_DEFAULT  4
#define SUB_SRC_PROLOGUE     0    /* merge command: source of the prologue       */
#define SUB_CMD_END       0x1F    /* merge command: end of the segment           */

/* Number of bit plane engines (1 .. SUB_ENGINES_MAX) and gaggle sharing
   (0: contiguous, 1: interleaved); call it before encoding (option -j). */
void sub_config(int engines, int interleaved);
int  sub_engines(void);

/* Start of a segment: the bits go to the prologue sub-stream. */
void sub_segment_begin(StructCodingPara *Ptr);

/* End of the header (in the prologue sub-stream). Stops the encoder with
   BPE_RATE_ERROR if the header alone reaches the byte limit, as before. */
void sub_header_end(StructCodingPara *Ptr);

/* End of the coded DCs (in the prologue sub-stream), for the vectors only. */
void sub_dc_end(void);

/* Bit plane sub-stream of the engine of block 'block' (index in the
   segment), for stage 'stage' (0 .. 4) of the bit plane Ptr->BitPlane. */
void sub_select(StructCodingPara *Ptr, int stage, uint32_t block);

/* Called by BitsOutput(): appends the bits to the current sub-stream and
   returns 1 inside a segment, returns 0 otherwise (the bits are written). */
int  sub_capture(uint32_t bit, int length);

/* End of the segment: replays the sub-streams through BitsOutput() in the
   merge order (and writes the vectors). */
void sub_segment_end(StructCodingPara *Ptr);

#endif
