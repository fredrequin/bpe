/*
Bit plane encoder
Please note:
(1)   Before you download and use the program, you must read and agree the license agreement carefully.
(2)   We supply the source code and program WITHOUT ANY WARRANTIES. The users will be responsible
        for any loses or damages caused by the use of the source code and the program.

Author:
Hongqiang Wang
Department of Electrical Engineering
University of Nebraska-Lincoln
Email: hqwang@bigred.unl.edu, hqwang@eecomm.unl.edu

Your comment and suggestions are welcome. Please report bugs to me via email and I would greatly appreciate it.
Nov. 3, 2006
*/
#include <math.h>
#include <stdlib.h>
#include "global.h"
#include "substream.h"
#include "vectors.h"

extern void HeaderOutput(StructCodingPara *PtrCoding);

int64_t DeConvTwosComp(uint64_t complement, int leftmost)
{
/*   To determine the integer value of a 2's complement code
Case #1            If the leftmost bit is 0:
      1.            Write down the integer value of the pure binary code
Case #2            If the leftmost bit is 1:
      1.            Complement the bits.
     2.            Add 1.
     3.            Determine the integer value of the pure binary code from step 2.
     4.            Negate
     E.g.            32-bit 2's complement code 1111 1111 1111 1111 1111 1111 1111 1011
      1.            0000 0000 0000 0000 0000 0000 0000 0100            Complement the bits.
      2.            0000 0000 0000 0000 0000 0000 0000 0101     Add 1.
        3.            5                      Determine the integer value of the pure binary code from step 2.
      4.            -5                                                                     Negate*/

    if ((leftmost >= INT64_WIDTH) || (leftmost == 0)) ErrorMsg(BPE_DATA_ERROR);

    if (complement & ((uint64_t)1 << (leftmost - 1)))
    {
        int64_t Original = -(int64_t)(((~complement) & (((uint64_t)1 << leftmost) - 1)) + 1);
        return Original;
    }
    else
    {
        return (int64_t)complement;
    }
}

uint64_t ConvTwosComp(int64_t Original, int leftmost)
{
/*      To determine the 2's complement code for a number.
      Case #1            If the number is >= 0:
         1.            Write down the number's pure binary code
      Case #2            If the number is < 0:
          1.            Write down the pure binary code for the integer without its sign
          2.            Complement the bits
         3.            Add 1

      E.g.            32-bit 2's complement of -5
         1.            0000 0000 0000 0000 0000 0000 0000 0101  32-bit pure binary of 5
         2.            1111 1111 1111 1111 1111 1111 1111 1010      complement
         3.            1111 1111 1111 1111 1111 1111 1111 1011  add 1*/

    if (leftmost == 1) return (uint64_t)0;

    if ((leftmost >= INT64_WIDTH) || (leftmost == 0)) ErrorMsg(BPE_DATA_ERROR);

    if (Original >= 0)
    {
        return (uint64_t)Original;
    }
    else
    {
        uint64_t complement = ~((uint64_t)(-Original));
        complement &= (((uint64_t)1 << leftmost) - 1);
        complement ++;
        return complement;
    }
}



void DCEncoder(StructCodingPara *PtrCoding,
                     BitPlaneBits *BlockInfo,
                     int StartIndex,
                     int gaggles,
                     int Max_k,
                     int ID_Length)
{
   int i = 0;
   int k = 0;
   int min_k = 0;

   int min_bits   = 65536;
   int total_bits = 0;

   /* --- Begin bug fix (Kiely) --- */
   uint8_t uncoded_flag = ~0;   // this is the flag indicating that uncoded option used

   // determine code choice min_k to use, either via brute-force optimum calculation, or heuristic approach
   if(PtrCoding->PtrHeader->Header.Part3.OptDCSelect == TRUE) {  // brute-force optimum code selection
      min_k = uncoded_flag;   // uncoded option used, unless we find a better option below

      for ( k = 0; k <= Max_k; k ++)
      {
         if (StartIndex==0)
            total_bits = PtrCoding->N;   // cost of uncoded first sample
         else
            total_bits = 0;

         for (i = max(StartIndex,1); i < StartIndex + gaggles; i ++)
            total_bits += ((BlockInfo[i].MappedDC >> k ) + 1) + k;  // coded sample cost

         if((total_bits < min_bits) && (total_bits < PtrCoding->N * gaggles)) {
            min_bits = total_bits;
            min_k = k;
         }
      }
   } else {  // heuristic code option selection
      int delta = 0;
      int J = gaggles;
        int offset = 0;

      if (StartIndex==0)
        {
          J = gaggles-1;
            offset = 1;
        }

        // nkeffix : As specified in 122x0b1c3 section4.3.2.11
        //           in eq.20 in 4.3.2.11 Delta sum for the first gaggle should not include the first uncoded value
      for (i = StartIndex + offset; i < StartIndex + gaggles; i ++) // First Gaggle contains 15 Samples Check ME
         delta += BlockInfo[i].MappedDC;

      if (64*delta >= 23*J*(1<<(PtrCoding->N)))
          min_k = uncoded_flag;   // indicate that uncoded option is to be used
      else if (207 * J > 128 * delta)
         min_k = 0;
      else if ((long)(J * (1<<(PtrCoding->N + 5))) <= (long)(128 * delta + 49 * J))
         min_k = PtrCoding->N - 2;
      else {
         min_k = 0;
         while ((long)(J * (1 << (min_k + 7))) <= (long)(128 * delta + 49 * J))
            min_k++;
         min_k--;
      }
   }

   // Indicate the selected coding option
   BitsOutput(PtrCoding, min_k, ID_Length);

   // Now output coded (or uncoded) values
   for (i = StartIndex; i < StartIndex + gaggles; i ++){
       if ((min_k == uncoded_flag) || (i==0))
         BitsOutput(PtrCoding, BlockInfo[i].MappedDC, PtrCoding->N);  // uncoded
      else
         BitsOutput(PtrCoding, 1, ((BlockInfo[i].MappedDC) >> min_k)+1);    // coded (first part)
   }
   // if we have coded samples, then we also have to send the second part
   if (min_k != uncoded_flag)
      for (i = max(StartIndex,1); i < StartIndex + gaggles; i ++)
         BitsOutput(PtrCoding, BlockInfo[i].MappedDC, min_k);
   /* --- End bug fix (Kiely) --- */
}



void DCEntropyEncoder(StructCodingPara* PtrCoding,
                 BitPlaneBits *BlockInfo)
{
   int Max_k = 0;
   int ID_Length = 0;
   int GaggleStartIndex = 0;
   int gaggles = 0;

   if (PtrCoding->N  == 2) {
      Max_k = 0;
      ID_Length = 1;
   } else if (PtrCoding->N <=4) {
      Max_k = 2;
      ID_Length = 2;
   } else if (PtrCoding->N <=8) {
      Max_k = 6;
      ID_Length = 3;
   } else if (PtrCoding->N <=10) {
      Max_k = 8;
      ID_Length = 4;
   }


   /* --- Begin bug fix (Kiely) --- */
   while (GaggleStartIndex < PtrCoding->PtrHeader->Header.Part3.S_20Bits)
   {
      gaggles = min(GAGGLE_SIZE, PtrCoding->PtrHeader->Header.Part3.S_20Bits - GaggleStartIndex);
      DCEncoder(PtrCoding, BlockInfo, GaggleStartIndex, gaggles, Max_k, ID_Length);
      GaggleStartIndex += gaggles;
   }
   /* --- End bug fix (Kiely) --- */


   if(PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits < PtrCoding->QuantizationFactorQ)
   {
      int i;
      int k;

      /* --- Begin bug fix (Kiely) --- */
      int numaddbitplanes;

      // calculate number of additional bit planes to include in DC coefficient coding (section 4.3.3 of the recommendation)
      if (PtrCoding->PtrHeader->Header.Part4.DWTType == INTEGER_WAVELET)
          numaddbitplanes = PtrCoding->QuantizationFactorQ -
             max( PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits, PtrCoding->PtrHeader->Header.Part4.CustomWtLL3_2bits );
      else
          numaddbitplanes = PtrCoding->QuantizationFactorQ - PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits;

      // loop on each bit plane in order of decreasing significance
      for (i = 0; i < numaddbitplanes; i ++)
         for (k = 0; k < PtrCoding->PtrHeader->Header.Part3.S_20Bits; k++)
            BitsOutput(PtrCoding, BlockInfo[k].DCRemainder >>(PtrCoding->QuantizationFactorQ - i - 1), 1);
      /* --- End bug fix (Kiely) --- */
   }
   return;
}


void DCGaggleDecoding(StructCodingPara *PtrCoding,
                     BitPlaneBits *BlockInfo,
                     int StartIndex,
                     int gaggles,
                     int Max_k,
                     short ID_Length)
{
   int i;
   int counter = 0;
   uint8_t min_k;
   uint32_t TempWord =0;
   BOOL uncoded = FALSE;

   // makes the least ID_Length bits to ones.
   BitsRead(PtrCoding, &TempWord, ID_Length);
   min_k = (uint8_t) TempWord;

   if( (ID_Length == 1 && min_k == 1) || (ID_Length == 2 && min_k == 3) ||
      (ID_Length == 3 && min_k == 7) || (ID_Length == 4 && min_k == 15))
       uncoded = TRUE;

   /* --- Begin bug fix (Kiely) --- */
   for (i = StartIndex; i < StartIndex + gaggles; i ++)
   {
       if ((uncoded == TRUE)||(i==0)){  // if first value in segment, then it's an uncoded reference
         BitsRead(PtrCoding, &TempWord, PtrCoding->N);
         BlockInfo[i].MappedDC = TempWord;
      } else {
          // read first part of coded sample
         counter = 0;
         // rice decoding
         BitsRead(PtrCoding, &TempWord, 1);
         while ((TempWord == 0)&&(PtrCoding->RateReached != TRUE)){
             counter++;
            BitsRead(PtrCoding, &TempWord, 1);
         }
         if (PtrCoding->RateReached == TRUE)
            break;
         BlockInfo[i].MappedDC = counter;
         BlockInfo[i].MappedDC <<= min_k;
      }
   }
   // If we have coded samples, and we haven't reached the limit, then decode each second part
   if ((uncoded == FALSE) && (PtrCoding->RateReached != TRUE)){
      for( i = max(StartIndex,1); i < StartIndex + gaggles; i++){
         BitsRead(PtrCoding, &TempWord, min_k);
         BlockInfo[i].MappedDC += TempWord;
         if (PtrCoding->RateReached == TRUE)
            break;
      }
   }
   /* --- End bug fix (Kiely) --- */

   return;
}



short DCEntropyDecoder(StructCodingPara *PtrCoding,
                  BitPlaneBits *BlockInfo)
{
   int Max_k = 0;
   int gaggles = 15;
   int GaggleStartIndex = 0;
   uint8_t ID_Length = 0;

   if ( PtrCoding->N == 2) {
      Max_k = 0;
      ID_Length = 1;
   } else if ( PtrCoding->N <=4) {
      Max_k = 2;
      ID_Length = 2;
   } else if ( PtrCoding->N <=8) {
      Max_k = 6;
      ID_Length = 3;
   } else if ( PtrCoding->N <=10) {
      Max_k = 8;
      ID_Length = 4;
   } else
      ErrorMsg(BPE_DATA_ERROR);


   /* --- Begin bug fix (Kiely) --- */
   while( GaggleStartIndex < PtrCoding->PtrHeader->Header.Part3.S_20Bits ){
      gaggles = min(GAGGLE_SIZE, PtrCoding->PtrHeader->Header.Part3.S_20Bits - GaggleStartIndex);
      DCGaggleDecoding(PtrCoding, BlockInfo, GaggleStartIndex, gaggles, Max_k, ID_Length);
      GaggleStartIndex += gaggles;
   }
   /* --- End bug fix (Kiely) --- */

   return BPE_OK;
}


void DPCM_DCMapper(BitPlaneBits *BlockInfo,
               int size,
               short N)
{
   int i;
   long * diff_DC = NULL;
   long theta = 0;
   long X_Min = 0;
   uint32_t Bits1 = 0;
   uint32_t X_Max;
   uint32_t Max_Mapped = 0;
   X_Min = - (1<<(N-1));
   X_Max = ((1<<(N-1)) - 1);

   diff_DC = (long *)calloc(size,sizeof(long));
   BlockInfo[0].MappedDC = BlockInfo[0].ShiftedDC; // the reference DC

   for (i = 0; i < (N - 1); i++)
      Bits1 = (Bits1<<1)+1;

   if((BlockInfo[0].ShiftedDC & (1 << (N -1))) > 0) // minus 0
      /* Bug, I believe */
      // BlockInfo[0].ShiftedDC = -(short)(((~(BlockInfo[0].ShiftedDC - 1)) & Bits1));
      BlockInfo[0].ShiftedDC = -(short)( ((BlockInfo[0].ShiftedDC^Bits1) & Bits1) + 1 );
   else
      BlockInfo[0].ShiftedDC = BlockInfo[0].ShiftedDC;  // positive.

   diff_DC[0] = BlockInfo[0].ShiftedDC;

   for (i = 1; i < size; i++)
   {
      if((BlockInfo[i].ShiftedDC & (1 << (N -1))) > 0) // minus 0
         /*  Bug  */
         // BlockInfo[i].ShiftedDC = -(short)((~(BlockInfo[i].ShiftedDC - 1)) & Bits1);
         BlockInfo[i].ShiftedDC = -(short)( ((BlockInfo[i].ShiftedDC^Bits1) & Bits1) + 1 );
      else
         BlockInfo[i].ShiftedDC = BlockInfo[i].ShiftedDC;  // positive.
      diff_DC[i] = BlockInfo[i].ShiftedDC - BlockInfo[i - 1].ShiftedDC ;  //DCtwos[i] - DCtwos[i - 1];
   }

   for (i = 1; i < size; i++)
   {
      theta = min(BlockInfo[i - 1].ShiftedDC - X_Min, X_Max - BlockInfo[i - 1].ShiftedDC);
      if (diff_DC[i] >= 0 && diff_DC[i] <= theta)
         BlockInfo[i].MappedDC = 2 * diff_DC[i];
      else if(diff_DC[i] <0 && diff_DC[i] >= -theta)
         BlockInfo[i].MappedDC = - 2 * diff_DC[i] - 1;
      else
         BlockInfo[i].MappedDC = theta + labs(diff_DC[i]);

      if(BlockInfo[i].MappedDC > Max_Mapped)
         Max_Mapped = BlockInfo[i].MappedDC;
   }
   free(diff_DC);
   return;
}

/*
 * Coding order of the 63 AC coefficients of a block, used for the test vectors
 * (CCSDS 122.0-B-2, 4.1 and table 4-1; it is also the order of stage 4):
 *
 *   p0 p1 p2                     parents     (level 3: HL3, LH3, HH3)
 *   C0[4] C1[4] C2[4]            children    (level 2: HL2, LH2, HH2)
 *   H00[4] .. H03[4]             grandchildren of family 0 (HL1)
 *   H10[4] .. H13[4]             grandchildren of family 1 (LH1)
 *   H20[4] .. H23[4]             grandchildren of family 2 (HH1)
 *
 * Each group of 4 is a 2x2 square read row by row. The table gives the
 * (row, column) position of each coefficient in the 8x8 regrouped block built
 * by CoeffRegroup(), whose layout is:
 *
 *        col 0   1   2   3   4   5   6   7
 *   row 0    DC  p0  C0  C0  H00 H00 H01 H01
 *       1    p1  p2  C0  C0  H00 H00 H01 H01
 *       2    C1  C1  C2  C2  H02 H02 H03 H03
 *       3    C1  C1  C2  C2  H02 H02 H03 H03
 *       4    H10 H10 H11 H11 H20 H20 H21 H21
 *       5    H10 H10 H11 H11 H20 H20 H21 H21
 *       6    H12 H12 H13 H13 H22 H22 H23 H23
 *       7    H12 H12 H13 H13 H22 H22 H23 H23
 *
 * Not static: also used by FloatVectors() in waveletbpe.c.
 */
const uint8_t ac_order[63][2] =
{
   /* parents p0 (HL3), p1 (LH3), p2 (HH3) */
   {0,1},
   {1,0},
   {1,1},
   /* children C0 (HL2), C1 (LH2), C2 (HH2) */
   {0,2}, {0,3},
   {1,2}, {1,3},

   {2,0}, {2,1},
   {3,0}, {3,1},

   {2,2}, {2,3},
   {3,2}, {3,3},
   /* grandchildren H00 H01 H02 H03 (HL1) */
   {0,4}, {0,5},
   {1,4}, {1,5},

   {0,6}, {0,7},
   {1,6}, {1,7},

   {2,4}, {2,5},
   {3,4}, {3,5},

   {2,6}, {2,7},
   {3,6}, {3,7},
   /* grandchildren H10 H11 H12 H13 (LH1) */
   {4,0}, {4,1},
   {5,0}, {5,1},

   {4,2}, {4,3},
   {5,2}, {5,3},

   {6,0}, {6,1},
   {7,0}, {7,1},

   {6,2}, {6,3},
   {7,2}, {7,3},
   /* grandchildren H20 H21 H22 H23 (HH1) */
   {4,4}, {4,5},
   {5,4}, {5,5},

   {4,6}, {4,7},
   {5,6}, {5,7},
   
   {6,4}, {6,5},
   {7,4}, {7,5},

   {6,6}, {6,7},
   {7,6}, {7,7}
};

/*
 * Writes the test vectors of the current segment. Called by DCEncoding() once
 * BitDepthDC, BitDepthAC and the BitDepthAC_Block of every block are known,
 * i.e. just before the segment header is written.
 *
 * Per segment : S, BitDepthDC, BitDepthAC.
 * Per block   : DC, 63 AC (coding order, see ac_order), BitDepthAC_Block.
 *
 * The header fields are coded modulo 2^20 (S) and modulo 32 (BitDepthDC): the
 * vectors give the true values, i.e. what the hardware computes before the
 * truncation to the header field width.
 */
static void SegmentVectors(StructCodingPara *PtrCoding, BitPlaneBits *BlockInfo)
{
   uint32_t S           = PtrCoding->PtrHeader->Header.Part3.S_20Bits;
   uint32_t bitdepth_dc = PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits;
   uint32_t i, k;

   if (S == 0)
      S = 1u << 20;              /* field value 0 means 2^20 blocks */
   if (bitdepth_dc == 0)
      bitdepth_dc = 32;          /* field value 0 means 32 bits     */

   vec_segment_begin();          /* "# segment <n>" in every file */
   vec_put(VEC_SEG_S, S);
   vec_put(VEC_SEG_BITDEPTH_DC, bitdepth_dc);
   vec_put(VEC_SEG_BITDEPTH_AC, PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits);

   for (i = 0; i < S; i++)
   {
      long **blk = BlockInfo[i].PtrBlockAddress;   /* 8 rows of the 8x8 regrouped block */

      vec_put(VEC_DWT_DC, blk[0][0]);
      vec_block_begin(VEC_DWT_AC, i);              /* "# segment <n> block <i> ..." */
      for (k = 0; k < 63; k++)
         vec_put(VEC_DWT_AC, blk[ac_order[k][0]][ac_order[k][1]]);
      vec_put(VEC_BLK_BITDEPTH_AC, BlockInfo[i].BitMaxAC);
   }
}

void DCEncoding(StructCodingPara *PtrCoding,
             long **BlockString,
             BitPlaneBits *BlockInfo)

{
   uint16_t BitDepthDC = 0;
   uint16_t BitDepthAC = 0;
   uint16_t QuantizationFactorQ_prime;
   int i, j;

   int32_t ACBitMaxOneBlock = 1;
   int32_t Max_DC = 0;
   int32_t MaxACSegment = 0;
   uint32_t BlockIndex;

   int32_t DC_Min = 0x10000;
   int32_t DC_Max = -0x10000;

   uint32_t Temp_BitMaxDC = 0;

   for(BlockIndex = PtrCoding->BlockCounter;
      BlockIndex < PtrCoding->BlockCounter + PtrCoding->PtrHeader->Header.Part3.S_20Bits;
      BlockIndex++)
   {
      uint32_t IndexStart = BlockIndex - PtrCoding->BlockCounter;

      BlockInfo[IndexStart].PtrBlockAddress = (BlockString + BlockIndex * BLOCK_SIZE) ;

      *BlockInfo[IndexStart].PtrBlockAddress = *(BlockString + BlockIndex * BLOCK_SIZE);

      /******         Begin the DC coding processing, Coding stage 0      *****/

      // Begin to see if the DC value is bigger than the previous one.
      // determine BitDepthAC and Bit2sDC;

      if ((AMPLITUDE(BlockInfo[IndexStart].PtrBlockAddress[0][0])) > AMPLITUDE(Max_DC) )
         Max_DC = BlockInfo[IndexStart].PtrBlockAddress[0][0];

      if ((uint32_t)(AMPLITUDE(BlockInfo[IndexStart].PtrBlockAddress[0][0])) > Temp_BitMaxDC )
         Temp_BitMaxDC =AMPLITUDE(BlockInfo[IndexStart].PtrBlockAddress[0][0]);

      if (BlockInfo[IndexStart].PtrBlockAddress[0][0] > DC_Max)
         DC_Max = BlockInfo[IndexStart].PtrBlockAddress[0][0];

      if (BlockInfo[IndexStart].PtrBlockAddress[0][0] < DC_Min)
         DC_Min = BlockInfo[IndexStart].PtrBlockAddress[0][0];

      BlockInfo[IndexStart].BitMaxAC = 0;
      ACBitMaxOneBlock = 0;
      // search for the max bit length of AC of each block
      for (i = 0; i < BLOCK_SIZE; i ++)
         for (j = 0; j < BLOCK_SIZE; j++)
         {
            uint32_t AbsAC = 0;
            if ((i == 0) && (j == 0)) continue;

            AbsAC = AMPLITUDE(BlockInfo[IndexStart].PtrBlockAddress[i][j]);
            if((int32_t) AbsAC > ACBitMaxOneBlock)
               ACBitMaxOneBlock = AbsAC;
            if((int32_t)AbsAC > MaxACSegment)
               MaxACSegment = AbsAC;
         }
      BlockInfo[IndexStart].BitMaxAC = 0;
      while (ACBitMaxOneBlock > 0)
      {
         ACBitMaxOneBlock >>= 1;
         BlockInfo[IndexStart].BitMaxAC ++;
      }
   }

   PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits = 0;
   PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits = 0;

   while (MaxACSegment > 0) {
      MaxACSegment >>= 1;
      PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits ++;
   }

   //Max_DC can be minus

   if (DC_Min >= 0)
      Max_DC = DC_Max;
   else if( DC_Max <= 0)
      Max_DC = DC_Min;
   else if(DC_Max >= AMPLITUDE(DC_Min))
      Max_DC = DC_Max;
   else
      Max_DC = DC_Min;

   if(Max_DC >= 0)
   {
      while (Max_DC > 0)
      {
         Max_DC >>= 1;
         PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits ++;
      }
   }
   else
   {
      uint32_t temp = -Max_DC;
      while (temp > 0)
      {
         temp >>= 1;
         PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits ++;
      }
      if( (1 << (PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits -1)) == -Max_DC)
         PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits --;
   }

   PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits++; // include the sign bit.

   // consider one bit to indicate negative or positive.
   // because BitDepthAC and BitDepthDC will be transmitted to the decoder, the decoder can get
   // exactly the same ns, which can be used for the shifting operation of DC values.
   BitDepthDC = PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits;
   BitDepthAC = PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits;

   /* Test vectors (option -v): the bit depths of the segment are now known */
   if (vec_enabled())
      SegmentVectors(PtrCoding, BlockInfo);

   HeaderOutput(PtrCoding);
   sub_header_end(PtrCoding);   /* BPE_RATE_ERROR if the header reaches the byte limit */

   if (PtrCoding->SegmentFull == TRUE)
      ErrorMsg(BPE_RATE_ERROR);

   if (BitDepthDC <= 3)
      QuantizationFactorQ_prime = 0;
   else if (((BitDepthDC - (1 + (BitDepthAC >> 1))) <= 1)&&(BitDepthDC > 3))
      QuantizationFactorQ_prime = BitDepthDC - 3;
   else if (((BitDepthDC - (1 + (BitDepthAC >> 1))) > 10)&&(BitDepthDC > 3))
      QuantizationFactorQ_prime = BitDepthDC - 10;
   else
      QuantizationFactorQ_prime = 1 + (BitDepthAC>>1);

   if(PtrCoding->PtrHeader->Header.Part4.DWTType == INTEGER_WAVELET)
      // have to consider the scaling factor
      PtrCoding->QuantizationFactorQ = max(QuantizationFactorQ_prime,
          PtrCoding->PtrHeader->Header.Part4.CustomWtLL3_2bits);
   else
      PtrCoding->QuantizationFactorQ = (uint8_t) QuantizationFactorQ_prime;

   /////////////////////////  Shift the DC component //////////////////////

   for (i = 0; i < PtrCoding->PtrHeader->Header.Part3.S_20Bits; i++) // shift the DC component to the right
   {
      uint32_t NewNum = ConvTwosComp(BlockInfo[i].PtrBlockAddress[0][0], BitDepthDC);
      BlockInfo[i].ShiftedDC = (NewNum >> PtrCoding->QuantizationFactorQ);
      BlockInfo[i].DCRemainder = (uint16_t)(NewNum & ((1 << PtrCoding->QuantizationFactorQ) - 1));
   }

   PtrCoding->N = max(PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits
      - PtrCoding->QuantizationFactorQ, 1);

   // the maximum value of the N is 10.

   if (PtrCoding->N == 1)
   {
      for(i = 0; i < PtrCoding->PtrHeader->Header.Part3.S_20Bits; i++) // shift the DC component to the right
         BitsOutput(PtrCoding,BlockInfo[i].ShiftedDC, 1);
      return;
   }
   // 2.2 Sample-spit entropy for bit shifted DC's
   DPCM_DCMapper(BlockInfo, PtrCoding->PtrHeader->Header.Part3.S_20Bits, PtrCoding->N);
      //PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits - PtrCoding->N);
   DCEntropyEncoder(PtrCoding, BlockInfo);

   //ADDITIONAL BIT PLANES OF DC COEFFICIENTS
   //The coding of quantized DC coefficients described
   //in Section 4.3.1 effectively encodes the first
   //BitDepthDC-q bits of each DC coefficient.
   //When q >BitDepthAC, the next q-BitDepthAC bits
   //of each DC coefficient appear in the coded bitstream.
   //The appropriate bits of each DC coefficient are concatenated,
   //for each bit plane. That is, we have the (q-1)th most-significant
   //bit of each DC coefficient, followed by the (q-2)th most-significant bit,
   //and so on, until the BitDepthACth bit of each DC coefficient
   //(Recall that bits are indexed so that the least significant bit is
   //referred to as the 0th most significant bit.)

}


void DPCM_DCDeMapper(BitPlaneBits *BlockInfo,
                int size,
                short N)
{
   int i;
   long theta = 0;
   uint32_t X_Max = (1 << (N-1)) - 1;
   long X_Min = - (1<< (N-1));

   long * diff_DC;

   uint32_t Bits1 = 0;

   diff_DC = (long *)calloc(size,sizeof(long));

   BlockInfo[0].ShiftedDC = BlockInfo[0].MappedDC;
   diff_DC[0] = BlockInfo[0].ShiftedDC;

   for (i = 0; i < (N - 1); i ++)
      Bits1 = (Bits1<<1)+1;

   if((BlockInfo[0].ShiftedDC & (1 << (N -1))) > 0) // minus 0
      /* Bug, I believe */
      // BlockInfo[0].ShiftedDC = -(short)(((~(BlockInfo[0].ShiftedDC - 1)) & Bits1));
      BlockInfo[0].ShiftedDC = -(short)( ((BlockInfo[0].ShiftedDC^Bits1) & Bits1) + 1 );
   else
      BlockInfo[0].ShiftedDC = BlockInfo[0].ShiftedDC;  // positive.

   for (i = 1; i < size; i++)
   {
      theta = min(BlockInfo[i-1].ShiftedDC - X_Min, X_Max - BlockInfo[i-1].ShiftedDC);

      /* --- Begin bug fix (Kiely) --- */
      if (BlockInfo[i].MappedDC > 2*theta)
      {
         if ((long int)BlockInfo[i - 1].ShiftedDC < 0)
            diff_DC[i] = BlockInfo[i].MappedDC - theta;
         else
            diff_DC[i] = theta - BlockInfo[i].MappedDC;
      }
      else
      {
         if (BlockInfo[i].MappedDC & 1) /* odd value */
            diff_DC[i] = -(long)(BlockInfo[i].MappedDC + 1) / 2 ;
         else /* even value */
            diff_DC[i] = BlockInfo[i].MappedDC / 2;
      }
      BlockInfo[i].ShiftedDC = diff_DC[i] + BlockInfo[i - 1].ShiftedDC;
      /* --- End bug fix (Kiely) --- */

   }
   free(diff_DC);
   return;
}


short DCDeCoding(StructCodingPara *PtrCoding,  StructFreBlockString *StrBlocks,  BitPlaneBits *BlockInfo)
{
   int i, k;
   short BitDepthDC;
   short BitDepthAC;
   uint16_t QuantizationFactorQ_prime;

   BitDepthDC = PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits;
   BitDepthAC = PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits;

   for (i = 0; i < PtrCoding->PtrHeader->Header.Part3.S_20Bits; i++)
   {
      BlockInfo[i].PtrBlockAddress = (StrBlocks->FreqBlkString  + i * BLOCK_SIZE) ;
      *BlockInfo[i].PtrBlockAddress = *(StrBlocks->FreqBlkString  + i * BLOCK_SIZE);
      BlockInfo[i].PtrBlockAddressFloating= (StrBlocks->FloatingFreqBlk  + i * BLOCK_SIZE) ;
      *BlockInfo[i].PtrBlockAddressFloating = *(StrBlocks->FloatingFreqBlk  + i * BLOCK_SIZE);
      // clear DecodingDCRemainder (perhaps this has been done elsewhere, I'm not sure)
      BlockInfo[i].DecodingDCRemainder = 0;   // Kiely
   }

   if (BitDepthDC <= 3)
      QuantizationFactorQ_prime = 0;
   else if (((BitDepthDC - (1 + (BitDepthAC >> 1))) <= 1)&&(BitDepthDC > 3))
      QuantizationFactorQ_prime = BitDepthDC - 3;
   else if (((BitDepthDC - (1 + (BitDepthAC >> 1))) > 10)&&(BitDepthDC > 3))
      QuantizationFactorQ_prime = BitDepthDC - 10;
   else
      QuantizationFactorQ_prime = (1 + (BitDepthAC>>1));

   if(PtrCoding->PtrHeader->Header.Part4.DWTType == INTEGER_WAVELET)
      // have to consider the scaling factor
      PtrCoding->QuantizationFactorQ = max(QuantizationFactorQ_prime,
          PtrCoding->PtrHeader->Header.Part4.CustomWtLL3_2bits);
   else
      PtrCoding->QuantizationFactorQ = (uint8_t) QuantizationFactorQ_prime;
   // 2.2 Sample-spit entropy for bit shifted DC's
   PtrCoding->N = max(PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits    - PtrCoding->QuantizationFactorQ, 1);

   if (PtrCoding->N == 1)
      for (i = 0; i < PtrCoding->PtrHeader->Header.Part3.S_20Bits; i ++) // shift the DC component to the right
         BitsRead(PtrCoding, (uint32_t *)&BlockInfo[i].ShiftedDC, 1);
   else
   {
      short r = DCEntropyDecoder(PtrCoding, BlockInfo);
      if (r != BPE_OK) return r;

      DPCM_DCDeMapper(BlockInfo, PtrCoding->PtrHeader->Header.Part3.S_20Bits, PtrCoding->N);
   }

   /* --- Begin bug fix (Kiely) --- */
   // Need to decode second state (section 4.3.3) DC bits here, if any
   //  (they form the beginning of DecodingDCRemainder)
   if(PtrCoding->QuantizationFactorQ > PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits)
   {
      int numaddbitplanes;
      uint32_t TempWord;

      // calculate number of additional bit planes to include in DC coefficient coding (section 4.3.3 of the recommendation)
      if (PtrCoding->PtrHeader->Header.Part4.DWTType == INTEGER_WAVELET)
          numaddbitplanes = PtrCoding->QuantizationFactorQ -
             max( PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits, PtrCoding->PtrHeader->Header.Part4.CustomWtLL3_2bits );
      else
          numaddbitplanes = PtrCoding->QuantizationFactorQ - PtrCoding->PtrHeader->Header.Part1.BitDepthAC_5Bits;

      for (i = 0; i < numaddbitplanes; i++)
         for (k = 0; k < PtrCoding->PtrHeader->Header.Part3.S_20Bits; k++)
         {
            BitsRead(PtrCoding, &TempWord, 1);
            BlockInfo[k].DecodingDCRemainder += TempWord << (PtrCoding->QuantizationFactorQ - i - 1) ;
         }
   }
   /* --- End bug fix (Kiely) --- */

   PtrCoding->N = PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits - PtrCoding->QuantizationFactorQ;

   for (i = 0; i < PtrCoding->PtrHeader->Header.Part3.S_20Bits; i++)
   {
      // shift the DC component to the right
      BlockInfo[i].ShiftedDC = (int32_t)((uint32_t)BlockInfo[i].ShiftedDC << PtrCoding->QuantizationFactorQ);
      *(*BlockInfo[i].PtrBlockAddress) = DeConvTwosComp((uint64_t)((int64_t)BlockInfo[i].ShiftedDC), PtrCoding->PtrHeader->Header.Part1.BitDepthDC_5Bits);
   }

   return BPE_OK;
}
