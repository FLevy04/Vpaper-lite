#pragma once
#include "common.h"

namespace vl {

struct Image {
    int w = 0;
    int h = 0;
    std::vector<uint32_t> px; // RGBA, top-down

    bool Valid() const { return w > 0 && h > 0 && px.size() == (size_t)w * (size_t)h; }
};

// Decodes a PNG through Windows Imaging Component; no third-party image code.
bool LoadPng(const std::wstring& path, Image& out, std::wstring* error);

} // namespace vl
