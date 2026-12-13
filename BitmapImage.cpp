#include "BitmapImage.h"

#include <algorithm>
#include <memory>
#include <type_traits>
#include <unordered_map>
#include <utility>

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

constexpr std::uint32_t ColorMask = 0x00ffffff;

std::uint32_t DibColor(COLORREF color) {
    return (static_cast<std::uint32_t>(GetRValue(color)) << 16)
        | (static_cast<std::uint32_t>(GetGValue(color)) << 8)
        | GetBValue(color);
}

template <typename Visit>
void ForEachEdgePixel(std::size_t width, std::size_t height, Visit visit) {
    for (std::size_t x = 0; x < width; ++x) {
        visit(x);
        if (height > 1) {
            visit((height - 1) * width + x);
        }
    }
    for (std::size_t y = 1; y + 1 < height; ++y) {
        visit(y * width);
        if (width > 1) {
            visit(y * width + width - 1);
        }
    }
}

std::vector<std::uint8_t> Exterior(const std::vector<std::uint32_t>& image,
    std::size_t width, std::size_t height) {
    std::unordered_map<std::uint32_t, std::size_t> counts;
    std::uint32_t background = 0;
    std::size_t highestCount = 0;
    ForEachEdgePixel(width, height, [&](std::size_t index) {
        const auto color = image[index] & ColorMask;
        const auto count = ++counts[color];
        if (count > highestCount) {
            background = color;
            highestCount = count;
        }
    });

    std::vector<std::uint8_t> outside(image.size());
    std::vector<std::size_t> pending;
    auto visit = [&](std::size_t index) {
        if (!outside[index] && (image[index] & ColorMask) == background) {
            outside[index] = 1;
            pending.push_back(index);
        }
    };
    ForEachEdgePixel(width, height, visit);
    for (std::size_t head = 0; head < pending.size(); ++head) {
        const auto index = pending[head];
        const auto x = index % width;
        if (x != 0) visit(index - 1);
        if (x + 1 < width) visit(index + 1);
        if (index >= width) visit(index - width);
        if (index + width < image.size()) visit(index + width);
    }
    return outside;
}

RECT FigureBounds(const std::vector<std::uint8_t>& outside, int width, int height) {
    RECT bounds{width, height, 0, 0};
    for (int y = 0; y < height; ++y) {
        const auto row = static_cast<std::size_t>(y) * width;
        for (int x = 0; x < width; ++x) {
            if (!outside[row + x]) {
                bounds.left = std::min(bounds.left, static_cast<LONG>(x));
                bounds.top = std::min(bounds.top, static_cast<LONG>(y));
                bounds.right = std::max(bounds.right, static_cast<LONG>(x + 1));
                bounds.bottom = std::max(bounds.bottom, static_cast<LONG>(y + 1));
            }
        }
    }
    return bounds;
}
}

BitmapImage::LoadResult BitmapImage::Load(HWND window, const wchar_t* path, COLORREF canvasColor) {
    using BitmapHandle = std::unique_ptr<std::remove_pointer_t<HBITMAP>, DeleteBitmap>;
    const BitmapHandle bitmap(static_cast<HBITMAP>(
        LoadImageW(nullptr, path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION)));
    BITMAP description{};
    if (!bitmap || !GetObjectW(bitmap.get(), sizeof(description), &description)) {
        return LoadResult::InvalidFile;
    }

    const int bitmapWidth = description.bmWidth;
    const int bitmapHeight = description.bmHeight;
    if (bitmapWidth <= 0 || bitmapHeight <= 0) {
        return LoadResult::InvalidFile;
    }
    const auto columns = static_cast<std::size_t>(bitmapWidth);
    const auto rows = static_cast<std::size_t>(bitmapHeight);
    if (columns > pixels.max_size() / rows) {
        return LoadResult::InvalidFile;
    }
    std::vector<std::uint32_t> decoded(columns * rows);
    BITMAPINFO info = BitmapInfo(bitmapWidth, bitmapHeight);
    const HDC dc = GetDC(window);
    if (!dc) {
        return LoadResult::InvalidFile;
    }
    const int read = GetDIBits(dc, bitmap.get(), 0, bitmapHeight, decoded.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(window, dc);
    if (read != bitmapHeight) {
        return LoadResult::InvalidFile;
    }

    const auto outside = Exterior(decoded, columns, rows);
    const RECT bounds = FigureBounds(outside, bitmapWidth, bitmapHeight);
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom) {
        return LoadResult::NoFigure;
    }

    const auto canvas = DibColor(canvasColor);
    const int figureWidth = bounds.right - bounds.left;
    const int figureHeight = bounds.bottom - bounds.top;
    std::vector<std::uint32_t> figure;
    figure.reserve(static_cast<std::size_t>(figureWidth) * figureHeight);
    for (LONG y = bounds.top; y < bounds.bottom; ++y) {
        const auto row = static_cast<std::size_t>(y) * columns;
        for (LONG x = bounds.left; x < bounds.right; ++x) {
            const auto index = row + x;
            figure.push_back(outside[index] ? canvas : decoded[index] & ColorMask);
        }
    }
    width = figureWidth;
    height = figureHeight;
    pixels = std::move(figure);
    return LoadResult::Ready;
}

RECT BitmapImage::Place(const RECT& client) const {
    if (Empty() || client.right <= 0 || client.bottom <= 0) {
        return {};
    }
    const double scale = std::min({1.0, 0.90 * client.right / width, 0.90 * client.bottom / height});
    const int drawnWidth = std::max(1, static_cast<int>(width * scale));
    const int drawnHeight = std::max(1, static_cast<int>(height * scale));
    const int left = (client.right - drawnWidth) / 2;
    const int top = (client.bottom - drawnHeight) / 2;
    return {left, top, left + drawnWidth, top + drawnHeight};
}

void BitmapImage::Draw(HDC dc, const RECT& target) const {
    const BITMAPINFO info = BitmapInfo(width, height);
    StretchDIBits(dc, target.left, target.top, target.right - target.left, target.bottom - target.top,
        0, 0, width, height, pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
}
