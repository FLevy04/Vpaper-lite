#include "image.h"

#include <wincodec.h>

namespace vl {

bool LoadPng(const std::wstring& path, Image& out, std::wstring* error) {
    out = Image();
    auto fail = [&](const wchar_t* msg) -> bool {
        if (error) *error = msg;
        return false;
    };

    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
        return fail(L"PNG file not found.");

    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IWICImagingFactory, (void**)&factory);
    if (FAILED(hr)) return fail(L"WIC imaging factory unavailable.");

    IWICBitmapDecoder* decoder = nullptr;
    hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                            WICDecodeMetadataCacheOnLoad, &decoder);
    if (FAILED(hr)) {
        factory->Release();
        return fail(L"Could not decode PNG.");
    }

    IWICBitmapFrameDecode* frame = nullptr;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr)) {
        decoder->Release();
        factory->Release();
        return fail(L"PNG has no frame.");
    }

    IWICFormatConverter* conv = nullptr;
    hr = factory->CreateFormatConverter(&conv);
    if (SUCCEEDED(hr)) {
        hr = conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                              nullptr, 0.0, WICBitmapPaletteTypeMedianCut);
    }
    if (FAILED(hr)) {
        if (conv) conv->Release();
        frame->Release();
        decoder->Release();
        factory->Release();
        return fail(L"Unsupported PNG pixel format.");
    }

    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    if (w == 0 || h == 0 || w > 8192 || h > 8192) {
        conv->Release();
        frame->Release();
        decoder->Release();
        factory->Release();
        return fail(L"Invalid PNG dimensions.");
    }

    out.w = (int)w;
    out.h = (int)h;
    out.px.resize((size_t)w * h);
    const UINT stride = w * 4;
    hr = conv->CopyPixels(nullptr, stride, stride * h, (BYTE*)out.px.data());
    if (FAILED(hr)) {
        out = Image();
        conv->Release();
        frame->Release();
        decoder->Release();
        factory->Release();
        return fail(L"Could not read PNG pixels.");
    }

    // WIC's 32bppBGRA data is B,G,R,A in memory. On little-endian CPUs that
    // already maps to the uint32 convention used everywhere in this app:
    // bits 16-23 = R, bits 8-15 = G, bits 0-7 = B, bits 24-31 = A.

    conv->Release();
    frame->Release();
    decoder->Release();
    factory->Release();
    return true;
}

} // namespace vl
