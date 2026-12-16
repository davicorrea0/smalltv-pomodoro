//
// GIF Animator
// written by Larry Bank
// bitbank@pobox.com
// Arduino port started 7/5/2020
// Original GIF code written 20+ years ago :)
// The goal of this code is to decode images up to 480x320
// using no more than 22K of RAM (if sent directly to an LCD display)
//
// Copyright 2020 BitBank Software, Inc. All Rights Reserved.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//    http://www.apache.org/licenses/LICENSE-2.0
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// Modified 2026 in AnimatedGIF-LowMem (https://github.com/davicorrea0/AnimatedGIF-LowMem):
//   - Input validation, safe allocation arithmetic, checked getComment()
//   - Compile-time Turbo-disable stubs, transient work RAII, and idempotent close()
//   - Supports both gif.inl (library) and gif_inl.h (sketch src/ vendoring)
//===========================================================================
#include "AnimatedGIF.h"

// Here is all of the actual code...
#if defined(__has_include) && !__has_include("gif.inl") && __has_include("gif_inl.h")
#include "gif_inl.h"
#else
#include "gif.inl"
#endif

//
// Memory initialization
//
int AnimatedGIF::open(uint8_t *pData, int iDataSize, GIF_DRAW_CALLBACK *pfnDraw)
{
    return GIF_openRAM(&_gif, pData, iDataSize, pfnDraw);
} /* open() */

#ifdef ARDUINO
int AnimatedGIF::openFLASH(uint8_t *pData, int iDataSize, GIF_DRAW_CALLBACK *pfnDraw)
{
    return GIFOpenMem(&_gif, pData, iDataSize, readFLASH, pfnDraw);
} /* openFLASH() */
#endif
void AnimatedGIF::mergeTransparent(uint8_t *pSrc, uint8_t *pDst, uint8_t ucTrans, int iLen) 
{
   GIF_mergeTransparent(pSrc, pDst, ucTrans, iLen);
} /* mergeTransparent() */

void AnimatedGIF::cookPixels(uint8_t *pSrc, uint8_t *pDst, int iTrans, int iLen, uint32_t *pPalette, uint16_t *pRGB565)
{
   GIF_cookPixels(pSrc, pDst, iTrans, iLen, pPalette, pRGB565);
} /* cookPixels() */
//
// Returns the first comment block found (if any)
//
int AnimatedGIF::getComment(char *pDest)
{
    return GIFGetCommentImpl(&_gif, pDest);
} /* getComment() */

//
// Allocate a block of memory to hold the entire canvas (as 8-bpp)
//
int AnimatedGIF::allocFrameBuf(GIF_ALLOC_CALLBACK *pfnAlloc)
{
    if (_gif.iCanvasWidth > 0 && _gif.iCanvasHeight > 0 && _gif.pFrameBuffer == NULL)
    {
        // Overflow-safe canvas size calculation: width * (height + 3)
        uint32_t w = (uint32_t)_gif.iCanvasWidth;
        uint32_t h = (uint32_t)_gif.iCanvasHeight + 3U;
        if (w > (uint32_t)INT32_MAX / h)
            return GIF_INVALID_PARAMETER;
        uint32_t iCanvasSize = w * h;
        if (pfnAlloc == nullptr) {
            _gif.pFrameBuffer = (unsigned char *)malloc(iCanvasSize);
        } else {
            _gif.pFrameBuffer = (unsigned char *)(*pfnAlloc)(iCanvasSize);
        }
        if (_gif.pFrameBuffer == NULL)
            return GIF_ERROR_MEMORY;
        return GIF_SUCCESS;
    }
    return GIF_INVALID_PARAMETER;
} /* allocFrameBuf() */
//
// Allocate a block of memory to hold the Turbo Buffer entire canvas (as 8-bpp)
// as well as 32k needed for faster decoding
//
int AnimatedGIF::allocTurboBuf(GIF_ALLOC_CALLBACK *pfnAlloc)
{
#if GIF_DISABLE_TURBO
    (void)pfnAlloc;
    _gif.iError = GIF_UNSUPPORTED_FEATURE;
    return GIF_UNSUPPORTED_FEATURE;
#else
    if (_gif.iCanvasWidth > 0 && _gif.iCanvasHeight > 0 && _gif.pTurboBuffer == NULL)
    {
        uint32_t w = (uint32_t)_gif.iCanvasWidth;
        uint32_t h = (uint32_t)_gif.iCanvasHeight;
        if (w > ((uint32_t)INT32_MAX - (uint32_t)TURBO_BUFFER_SIZE) / h)
            return GIF_INVALID_PARAMETER;
        uint32_t iTurboSize = (uint32_t)TURBO_BUFFER_SIZE + (w * h);
        if (pfnAlloc == nullptr) {
            _gif.pTurboBuffer = (unsigned char *)malloc(iTurboSize);
        } else {
            _gif.pTurboBuffer = (unsigned char *)(*pfnAlloc)(iTurboSize);
        }
        if (_gif.pTurboBuffer == NULL)
            return GIF_ERROR_MEMORY;
        return GIF_SUCCESS;
    }
    return GIF_INVALID_PARAMETER;
#endif
} /* allocTurboBuf() */
//
// Set the frame buffer pointer
//
void AnimatedGIF::setFrameBuf(void *pFrameBuf)
{
    _gif.pFrameBuffer = (uint8_t*)pFrameBuf;
}
//
// Set the Turbo buffer pointer
//
void AnimatedGIF::setTurboBuf(void *pBuf)
{
#if GIF_DISABLE_TURBO
    (void)pBuf;
    _gif.iError = GIF_UNSUPPORTED_FEATURE;
#else
    _gif.pTurboBuffer = (uint8_t *)pBuf;
#endif
} /* setTurboBuf() */
//
// Set the DRAW callback behavior to RAW (default)
// or COOKED (requires allocating a frame buffer)
//
int AnimatedGIF::setDrawType(int iType)
{
    if (iType != GIF_DRAW_RAW && iType != GIF_DRAW_COOKED)
        return GIF_INVALID_PARAMETER; // invalid drawing mode
    _gif.ucDrawType = (uint8_t)iType;
    return GIF_SUCCESS;
} /* setDrawType() */
//
// Release the memory used by the Turbo buffer
//
int AnimatedGIF::freeTurboBuf(GIF_FREE_CALLBACK *pfnFree)
{
#if GIF_DISABLE_TURBO
    (void)pfnFree;
    return GIF_UNSUPPORTED_FEATURE;
#else
    if (_gif.pTurboBuffer)
    {
        (*pfnFree)(_gif.pTurboBuffer);
        _gif.pTurboBuffer = NULL;
        return GIF_SUCCESS;
    }
    return GIF_INVALID_PARAMETER;
#endif
} /* freeTurboBuf() */
//
// Release the memory used by the frame buffer
//
int AnimatedGIF::freeFrameBuf(GIF_FREE_CALLBACK *pfnFree)
{
    if (_gif.pFrameBuffer)
    {
        (*pfnFree)(_gif.pFrameBuffer);
        _gif.pFrameBuffer = NULL;
        return GIF_SUCCESS;
    }
    return GIF_INVALID_PARAMETER;
} /* freeFrameBuf() */
int AnimatedGIF::getInfo(GIFINFO *pInfo)
{
   return GIF_getInfo(&_gif, pInfo);
} /* getInfo() */
#ifdef __LINUX__
int AnimatedGIF::open(const char *szFilename, GIF_DRAW_CALLBACK *pfnDraw)
{
    return GIF_openFile(&_gif, szFilename, pfnDraw);
} /* open() */
#endif // __LINUX__
//
// File (SD/MMC) based initialization
//
int AnimatedGIF::open(const char *szFilename, GIF_OPEN_CALLBACK *pfnOpen, GIF_CLOSE_CALLBACK *pfnClose, GIF_READ_CALLBACK *pfnRead, GIF_SEEK_CALLBACK *pfnSeek, GIF_DRAW_CALLBACK *pfnDraw)
{
    _gif.iError = GIF_SUCCESS;
    _gif.pfnRead = pfnRead;
    _gif.pfnSeek = pfnSeek;
    _gif.pfnDraw = pfnDraw;
    _gif.pfnOpen = pfnOpen;
    _gif.pfnClose = NULL;
    _gif.GIFFile.fHandle = (*pfnOpen)(szFilename, &_gif.GIFFile.iSize);
    if (_gif.GIFFile.fHandle == NULL) {
       _gif.iError = GIF_FILE_NOT_OPEN;
       return 0;
    }
    _gif.pfnClose = pfnClose;
    return GIFInit(&_gif);

} /* open() */

void AnimatedGIF::close()
{
    GIF_close(&_gif);
} /* close() */

void AnimatedGIF::reset()
{
    GIF_reset(&_gif);
} /* reset() */

void AnimatedGIF::begin(unsigned char ucPaletteType)
{
    GIFWorkEnd(&_gif);
    GIF_begin(&_gif, ucPaletteType);
} /* begin() */
//
// Play a single frame
// returns:
// 1 = good result and more frames exist
// 0 = no more frames exist, a frame may or may not have been played: use getLastError() and look for GIF_SUCCESS to know if a frame was played
// -1 = error
int AnimatedGIF::playFrame(bool bSync, int *delayMilliseconds, void *pUser)
{
    int rc;
#if !defined(__MACH__) && !defined(__LINUX__)
    long lTime = millis();
#endif

    rc = GIF_playFrame(&_gif, delayMilliseconds, pUser);
#if !defined(__MACH__) && !defined(__LINUX__)
    if (bSync && rc >= 0) {
        lTime = millis() - lTime;
        if (lTime < _gif.iFrameDelay)
            delay(_gif.iFrameDelay - lTime);
    }
#else
    (void)bSync;
#endif
    return rc;
} /* playFrame() */

#if GIF_ENABLE_COOPERATIVE
int AnimatedGIF::beginFrame(void *pUser)
{
    return GIF_beginFrame(&_gif, pUser);
} /* beginFrame() */

int AnimatedGIF::decodeStep(uint32_t u32BudgetUs, int *delayMilliseconds)
{
    return GIF_decodeStep(&_gif, u32BudgetUs, delayMilliseconds);
} /* decodeStep() */

int AnimatedGIF::decodeLines(int iMaxLines, int *delayMilliseconds)
{
    return GIF_decodeLines(&_gif, iMaxLines, delayMilliseconds);
} /* decodeLines() */

bool AnimatedGIF::frameComplete() const
{
    return GIF_frameComplete(&_gif) != 0;
} /* frameComplete() */
#endif // GIF_ENABLE_COOPERATIVE

