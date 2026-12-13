#include "BitmapImage.h"

#include <algorithm>
#include <memory>

namespace {
BITMAPINFO BitmapInfo(int width, int height) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    return info;
}

struct DeleteBitmap {
    void operator()(HBITMAP bitmap) const { DeleteObject(bitmap); }
};
}

bool BitmapImage::Load(HWND window, const wchar_t* path) {
    using BitmapHandle = std::unique_ptr<std::remove_pointer_t<HBITMAP>, DeleteBitmap>;
    const BitmapHandle bitmap(static_cast<HBITMAP>(
        LoadImageW(nullptr, path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION)));
    BITMAP description{};
    if (!bitmap || !GetObjectW(bitmap.get(), sizeof(description), &description)) {
        return false;
    }

    const int bitmapWidth = description.bmWidth;
    const int bitmapHeight = description.bmHeight;
    if (bitmapWidth <= 0 || bitmapHeight <= 0) {
        return false;
    }
    const auto columns = static_cast<std::size_t>(bitmapWidth);
    const auto rows = static_cast<std::size_t>(bitmapHeight);
    if (columns > pixels.max_size() / rows) {
        return false;
    }
    std::vector<std::uint32_t> decoded(columns * rows);
    BITMAPINFO info = BitmapInfo(bitmapWidth, bitmapHeight);
    const HDC dc = GetDC(window);
    if (!dc) {
        return false;
    }
    const int read = GetDIBits(dc, bitmap.get(), 0, bitmapHeight, decoded.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(window, dc);
    if (read != bitmapHeight) {
        return false;
    }

    width = bitmapWidth;
    height = bitmapHeight;
    pixels = std::move(decoded);
    return true;
}

RECT BitmapImage::Place(const RECT& client) const {
    if (Empty() || client.right <= 0 || client.bottom <= 0) {
        return {};
    }
    const double scale = (std::min)({1.0, 0.90 * client.right / width, 0.90 * client.bottom / height});
    const int drawnWidth = (std::max)(1, static_cast<int>(width * scale));
    const int drawnHeight = (std::max)(1, static_cast<int>(height * scale));
    const int left = (client.right - drawnWidth) / 2;
    const int top = (client.bottom - drawnHeight) / 2;
    return {left, top, left + drawnWidth, top + drawnHeight};
}

void BitmapImage::Draw(HDC dc, const RECT& target) const {
    const BITMAPINFO info = BitmapInfo(width, height);
    StretchDIBits(dc, target.left, target.top, target.right - target.left, target.bottom - target.top,
        0, 0, width, height, pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
}
