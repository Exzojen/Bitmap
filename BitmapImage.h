#pragma once

#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <vector>

class BitmapImage {
public:
    enum class LoadResult { Ready, InvalidFile, NoFigure };

    LoadResult Load(HWND window, const wchar_t* path, COLORREF canvasColor);
    bool Empty() const { return pixels.empty(); }
    RECT Place(const RECT& client, double centerX, double centerY) const;
    void Draw(HDC dc, const RECT& target) const;
    bool HitTest(const RECT& target, POINT point) const;
    COLORREF FillColor() const { return fillColor; }
    void SetFillColor(COLORREF color);

private:
    enum class PixelRole : std::uint8_t { Exterior, Detail, Fill };
    int width = 0;
    int height = 0;
    COLORREF fillColor = 0;
    std::vector<std::uint32_t> pixels;
    std::vector<PixelRole> roles;
};
