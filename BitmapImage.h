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
    RECT Place(const RECT& client) const;
    void Draw(HDC dc, const RECT& target) const;

private:
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;
};
