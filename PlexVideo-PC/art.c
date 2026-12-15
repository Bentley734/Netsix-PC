/* Plex Video • poster thumbnails from Plexify PC. SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <windows.h>
#include <wincodec.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "net.h"
#include <stdio.h>

enum { MAX_BYTES = 8 * 1024 * 1024, MAX_PIXELS = 16 * 1024 * 1024 };

/* Decode from memory on the requesting worker. Limit both transfer size and
 * decoded dimensions before asking WIC for pixels. */
static int decode_cover(uint8_t *bytes, size_t size, uint8_t *out) {
    const CLSID *codec;
    if (size >= 3 && !memcmp(bytes, "\xff\xd8\xff", 3)) codec = &CLSID_WICJpegDecoder;
    else if (size >= 8 && !memcmp(bytes, "\x89PNG\r\n\x1a\n", 8)) codec = &CLSID_WICPngDecoder;
    else return -1;

    HRESULT co = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(co) && co != RPC_E_CHANGED_MODE) return -1;
    IWICImagingFactory *factory = NULL;
    IWICStream *stream = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICBitmapClipper *crop = NULL;
    IWICBitmapScaler *scale = NULL;
    IWICBitmapSource *bgra = NULL;
    UINT width, height;
    int result = -1;
#define TRY(call) do { if (FAILED(call)) goto done; } while (0)
    TRY(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                         &IID_IWICImagingFactory, (void **)&factory));
    TRY(IWICImagingFactory_CreateStream(factory, &stream));
    TRY(IWICStream_InitializeFromMemory(stream, bytes, (DWORD)size));
    TRY(CoCreateInstance(codec, NULL, CLSCTX_INPROC_SERVER, &IID_IWICBitmapDecoder, (void **)&decoder));
    TRY(IWICBitmapDecoder_Initialize(decoder, (IStream *)stream, WICDecodeMetadataCacheOnDemand));
    TRY(IWICBitmapDecoder_GetFrame(decoder, 0, &frame));
    TRY(IWICBitmapFrameDecode_GetSize(frame, &width, &height));
    if (!width || !height || width > 8192 || height > 8192 || width * height > MAX_PIXELS) goto done;

    UINT edge = min(width, height);
    WICRect rect = {(width - edge) / 2, (height - edge) / 2, edge, edge};
    TRY(IWICImagingFactory_CreateBitmapClipper(factory, &crop));
    TRY(IWICBitmapClipper_Initialize(crop, (IWICBitmapSource *)frame, &rect));
    TRY(IWICImagingFactory_CreateBitmapScaler(factory, &scale));
    TRY(IWICBitmapScaler_Initialize(scale, (IWICBitmapSource *)crop, COVER, COVER,
        edge < COVER ? WICBitmapInterpolationModeCubic : WICBitmapInterpolationModeFant));
    TRY(WICConvertBitmapSource(&GUID_WICPixelFormat32bppBGRA, (IWICBitmapSource *)scale, &bgra));
    TRY(IWICBitmapSource_CopyPixels(bgra, NULL, COVER * 4, COVER_BYTES, out));
    result = 0;
#undef TRY
done:
    if (bgra) IWICBitmapSource_Release(bgra);
    if (scale) IWICBitmapScaler_Release(scale);
    if (crop) IWICBitmapClipper_Release(crop);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (stream) IWICStream_Release(stream);
    if (factory) IWICImagingFactory_Release(factory);
    if (SUCCEEDED(co)) CoUninitialize();
    return result;
}

int load_cover(const struct pv_config *config, const char *path, uint8_t *out) {
    if (strncmp(path, "/library/metadata/",18) || strstr(path,"..")) return -1;
    char url[768];
    int n=snprintf(url,sizeof url,"%s%s",config->base,path);
    if (n<0 || n>=(int)sizeof url) return -1;
    uint8_t *bytes=NULL;
    size_t size=0;
    int result=-1;
    if (!net_get(url,config->headers,&bytes,&size,MAX_BYTES,NULL) && bytes && size<=MAX_BYTES)
        result=decode_cover(bytes,size,out);
    free(bytes);
    return result;
}
