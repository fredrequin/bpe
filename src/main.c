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
March 9, 2008
*/

#include <string.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "getopt.h"
#include "global.h"
#include "vectors.h"
#include "substream.h"

//#define DEMO

extern void EncoderEngine(StructCodingPara * PtrCoding);
extern void DecoderEngine(StructCodingPara * PtrCoding);
extern void HeaderInilization(StructCodingPara *Ptr);
void DebugInfo(char *m);

#define VERSION "Last modified on December 03, 2021\n"
#define DEBUG
#ifndef DEBUG
#define DEBUG
#endif

void Usage()
{
   fprintf(stderr, "/******************   Bit Plane Encoder Using Wavelet Transform    ************/\n");
   fprintf(stderr, VERSION);
   fprintf(stderr, "bpe [-e]/[-d] [Input_file_name] [-o Output_file_name] [-r BitsPerPixel]\n");
   fprintf(stderr, "\nParameters: \n");
   fprintf(stderr, "[-e]: encoding filename.\n");
   fprintf(stderr, "[-d]: decoding filename.\n");
   fprintf(stderr, "[-o]: provide ouput file name.\n");
   fprintf(stderr, "[-r]: bits per pixel for encoding. (by default it is 0 and encoded to the last bitplane\n");
   fprintf(stderr, "[-w]: the number of pixels of each row.\n");
   fprintf(stderr, "[-h]: the number of pixels of each column.\n");
   fprintf(stderr, "[-b]: the number of bits of each pixel. By default it is 8.\n");
   fprintf(stderr, "[-f]: byte order of a pixel, if it consists of more than one bytes.\n      0 means litttle endian, 1 means big endian. Default value is 0.\n");
   fprintf(stderr, "[-t]: wavelet transform. 1 is integer 9-7 DWT and 0 is floating 9-7 DWT. By default it is integer DWT\n");
   fprintf(stderr, "[-s]: the number of blocks in each segment. By default it is 256.\n");
   fprintf(stderr, "[-l]: Set OptDCSelect. By default it is 1 (enabled).\n");
   fprintf(stderr, "[-k]: Set OptACSelect. By default it is 1 (enabled).\n");
   fprintf(stderr, "[-m]: Set DCStop. By default it is 0 (disabled).\n");
   fprintf(stderr, "[-n]: Set Stage Stop (0-3). By default is 3 (all).\n");
   fprintf(stderr, "[-p]: Set Biplane Stop. By default is 0 (all).\n");
   fprintf(stderr, "[-v]: directory where test vectors are written (encoder only).\n");
   fprintf(stderr, "[-j]: bit plane engines of the hardware encoder: number (1-16, default 4), then 'i' for\n"
                   "      interleaved gaggles (default: contiguous), e.g. -j 4 or -j 4i. Sets the sub-streams\n"
                   "      of the segment and their test vectors, never the coded stream.\n");
 //fprintf(stderr, "[-a]: Set alternative Stage Stop mode. By default is 0 (standard).\n");
   fprintf(stderr, "\n");
   fprintf(stderr, "eg 1: bpe -e sensin.img -o codes -r 1.0 -w 256 -h 256 -s 256  \n");
   fprintf(stderr, "eg 2: bpe -d codes -o ss.img \n");
   fprintf(stderr, "\n");
   fprintf(stderr, "*************   Author: Hongqiang Wang                 **************\n");
   fprintf(stderr, "*************   Department of Electrical Engineering   **************\n");
   fprintf(stderr, "*************   University of Nebraska - Lincoln       **************\n");
   fprintf(stderr, "*************   March 9, 2008                          **************\n");
   fprintf(stderr, "/********************************************************************\n");
   return;
}


BOOL ParameterValidCheck(StructCodingPara *PtrCoding)
{

      if((PtrCoding->PtrHeader->Header.Part2.SegByteLimit_27Bits != 0) &&( PtrCoding->BitsPerPixel <= 0 ))
         return FALSE;

    if (PtrCoding->ImageWidth < IMAGE_WIDTH_MIN) return FALSE;
    if (PtrCoding->ImageWidth > IMAGE_WIDTH_MAX) return FALSE;

    if (PtrCoding->ImageRows < IMAGE_ROWS_MIN) return FALSE;

    if (PtrCoding->PtrHeader->Header.Part3.S_20Bits < SEGMENT_S_MIN) return FALSE;
    if (PtrCoding->PtrHeader->Header.Part3.S_20Bits > SEGMENT_S_MAX) return FALSE;

    if (PtrCoding->BitsPerPixel == UINT16_MAX) return FALSE;

    return TRUE;
}

/************************************************/
#ifndef DEBUG
#define DEBUG
#endif

int main(int argc, char **argv)
{
    clock_t tStart = clock();
    extern char *optarg;
    char i = 0;
    long TotalPixels = 0;
    char StringBuffer[MAX_FILE_NAME_SIZE]  = {""};
    char VectorDir[MAX_FILE_NAME_SIZE] = {""};

    StructCodingPara *PtrCoding = NULL;

    BOOL BoolEnCoder = FALSE;
    BOOL BoolDeCoder = FALSE ;

    time_t  t0, t1; /* time_t  defined in <time.h> and <sys/types.h> as long */
    clock_t c0, c1; /* clock_t defined in <time.h> and <sys/types.h> as int */

    // F_CodingInfo = NULL;
    PtrCoding = (StructCodingPara *) calloc(sizeof(StructCodingPara), 1);
    HeaderInilization(PtrCoding);


    //*********************************************************

    StringBuffer[MAX_FILE_NAME_SIZE-1] = '\0';
    while ((i = getopt(argc, argv, "e:d:o:r:h:w:b:f:t:s:g:l:k:m:n:p:a:v:j:")) != EOF)
    {
        switch (i)
        {
            case 'e':
            {
                BoolEnCoder = TRUE; // encoder.
                strncpy(PtrCoding->InputFile, optarg, MAX_FILE_NAME_SIZE);
                PtrCoding->InputFile[MAX_FILE_NAME_SIZE-1] = '\0';
                break;
            }
            case 'd':
            {
                BoolDeCoder = TRUE; // decoder
                strncpy(PtrCoding->InputFile, optarg, MAX_FILE_NAME_SIZE);
                PtrCoding->InputFile[MAX_FILE_NAME_SIZE-1] = '\0';
                break;
            }
            case 'v':   // test vectors directory (encoder)
            {
                strncpy(VectorDir, optarg, MAX_FILE_NAME_SIZE);
                VectorDir[MAX_FILE_NAME_SIZE-1] = '\0';
                break;
            }
            case 'j':   // bit plane engines (sub-streams of the hardware encoder)
            {
                char *end;
                long  n = strtol(optarg, &end, 10);

                if (n < 1 || n > SUB_ENGINES_MAX || (*end != '\0' && strcmp(end, "i") != 0))
                {
                    Usage();
                    ErrorMsg(BPE_INVALID_CODING_PARAMETERS);
                }
                sub_config((int)n, *end == 'i');
                break;
            }
            case 'o':
            {
                strncpy(PtrCoding->CodingOutputFile, optarg, MAX_FILE_NAME_SIZE);
                PtrCoding->CodingOutputFile[MAX_FILE_NAME_SIZE-1] = '\0';
                break;
            }
            case 'r':   // coding BitsPerPixel, bits per pixels
            {
                double tmp;
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                tmp = atof(StringBuffer) * 64.0;
                if ((tmp < 0.0) || (tmp > 1024.0))
                {
                    // Outside allowed range
                    PtrCoding->BitsPerPixel = (uint16_t)UINT16_MAX;
                }
                else
                {
                    // Range OK [0..16]
                    PtrCoding->BitsPerPixel = (uint16_t)tmp;
                }
                break;
            }
            case 'h':  // row size
            {
                int32_t tmp;
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                tmp = atoi(StringBuffer);
                if (tmp < 0) tmp = 0;
                PtrCoding->ImageRows = tmp;
                break;
            }
            case 'w':   // col size
            {
                int32_t tmp;
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                tmp = atoi(StringBuffer);
                if (tmp < 0) tmp = 0;
                PtrCoding->ImageWidth = tmp;
                break;
            }
            case 'f': // flip order. 0: little endian (LSB first)
            {
                // usually for intel processor, it is 0, the default value.
                //, 1: big endian
                // If it is 1, byte order will be changed later.
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PixelByteOrder = (atoi(StringBuffer) > 0) ? 1 : 0;
                break;
            }
            case 'b': // bit per pixel
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part4.PixelBitDepth_4Bits = atoi(StringBuffer) % 16;
                break;
            }
            case 't':  // type of wavelet transform
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part4.DWTType = (atoi(StringBuffer) > 0) ? INTEGER_WAVELET : FLOAT_WAVELET;
                break;
            }
            case 'g':  // signed pixels or not
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part4.SignedPixels = (atoi(StringBuffer) > 0) ? TRUE : FALSE;
                break;
            }
            case 's':
            {
                int32_t tmp;
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                tmp = atoi(StringBuffer);
                if (tmp < 0) tmp = 0;
                PtrCoding->PtrHeader->Header.Part3.S_20Bits = tmp;
                break;
            }
            // nkeffix : add support for OptDCSelect, OptACSelect, DCStop, StageStop and BitplaneStop
            //           according to 122x0b1c3 in sections 4.2.3 and 4.2.4
            case 'l':   // OptDCSelect
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part3.OptDCSelect = (atoi(StringBuffer) > 0) ? TRUE : FALSE;
                break;
            }
            case 'k':   // Set OptACSelect
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part3.OptACSelect = (atoi(StringBuffer) > 0) ? TRUE : FALSE;
                break;
            }
            case 'm':   // Set DC Stop
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part2.DCstop = (atoi(StringBuffer) > 0) ? TRUE : FALSE;
                break;
            }
            case 'n':   // Set Stage Stop
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part2.StageStop_2Bits = atoi(StringBuffer) & 0x3;
                break;
            }
            case 'p':   // Set Bitplane Stop
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->PtrHeader->Header.Part2.BitPlaneStop_5Bits = atoi(StringBuffer) & 0x1F;
                break;
            }
            case 'a':   // Set alternative Stage Stop mode
            {
                strncpy(StringBuffer, optarg, MAX_FILE_NAME_SIZE-1);
                PtrCoding->altStageStop = atoi(StringBuffer);
                break;
            }
            default:
            {
                Usage();
                ErrorMsg(BPE_INVALID_CODING_PARAMETERS);
            }
        }
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////// Validate coding parameters //////////////////////////////////////////////////////////////
    
    if (
        (BoolEnCoder && BoolDeCoder) ||
        ((!BoolEnCoder) && (!BoolDeCoder)) ||
        (strcmp(PtrCoding->CodingOutputFile, "") == 0) ||   // strcmp returns 0 if both strings are identical.
        (strcmp(PtrCoding->InputFile, "") == 0)
       )
    {
        Usage();
        ErrorMsg(BPE_INVALID_CODING_PARAMETERS);
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

    if (BoolEnCoder)
    {
        // Check validility of the input parameters.
        if (ParameterValidCheck(PtrCoding) == FALSE) ErrorMsg(BPE_INVALID_CODING_PARAMETERS);
    
        // nkeffix : set SegByteLimit_27Bits to maxmimum value if BitsPerPixel is not set.
        if ((PtrCoding->BitsPerPixel != 0) && PtrCoding->PtrHeader->Header.Part2.SegByteLimit_27Bits == 0)
        {
            PtrCoding->PtrHeader->Header.Part2.SegByteLimit_27Bits = PtrCoding->PtrHeader->Header.Part3.S_20Bits * PtrCoding->BitsPerPixel / 8;
        }
        else
        {
            PtrCoding->PtrHeader->Header.Part2.SegByteLimit_27Bits = BYTE_SEGMENT_MAX;
        }
    
        // DebugInfo( "\tBegin to encode...\n");
    
        // record the encoding time.
        t0 = time(NULL);
        c0 = clock();
        /* Test vectors (option -v): the float files are only created for the float DWT */
        if (VectorDir[0] != '\0' &&
            vec_open(VectorDir, PtrCoding->PtrHeader->Header.Part4.DWTType == FLOAT_WAVELET, sub_engines()) != 0)
            ErrorMsg(BPE_FILE_ERROR);
        EncoderEngine(PtrCoding);
        vec_close();
        c1 = clock();
        t1 = time(NULL);
    
        // DebugInfo( "\tEncoding Success!\n");
        // fprintf (stderr, "\telapsed CPU time:        %f\n", (float) (c1 - c0)/CLOCKS_PER_SEC);
    
        TotalPixels = PtrCoding->ImageRows *  PtrCoding->ImageWidth;
        // fprintf(F_CodingInfo, "Success! %f ", (float) PtrCoding->Bits->TotalBitCounter/ TotalPixels);
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

    if (BoolDeCoder)
    {
        short TotalBitsPerpixel = 0;
    
        if (PtrCoding->BitsPerPixel == UINT16_MAX) ErrorMsg(BPE_INVALID_CODING_PARAMETERS);
    
        // DebugInfo( "\tBegin to decode...\n");
        // record the decoding time.
        t0 = time(NULL);
        c0 = clock();
        DecoderEngine(PtrCoding);
        c1 = clock();
        t1 = time(NULL);
    
        // DebugInfo( "\tDecoding Success!\n");
        // fprintf (stderr, "\telapsed CPU time:        %f\n", (float) (c1 - c0)/CLOCKS_PER_SEC);
    
        TotalBitsPerpixel = PtrCoding->PtrHeader->Header.Part4.PixelBitDepth_4Bits;
        if (TotalBitsPerpixel == 0) TotalBitsPerpixel = 16;
    
        TotalPixels = PtrCoding->ImageRows *  PtrCoding->ImageWidth;
        /*
        fprintf(F_CodingInfo, "%s %f  %d  %d  %d", "Success!", (float) PtrCoding->Bits->TotalBitCounter/ TotalPixels,
            PtrCoding->ImageRows, PtrCoding->ImageWidth, TotalBitsPerpixel);
        */
    }
    printf("Time taken: %.2fs\n", (double)(clock() - tStart) / CLOCKS_PER_SEC);
    free(PtrCoding);

    return 0;
}
