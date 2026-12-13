#include "BitmapImage.h"

#include <commdlg.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <exception>
#include <string>
#include <utility>

namespace {
constexpr wchar_t WindowClass[] = L"BitmapWindow";
constexpr wchar_t WindowTitle[] = L"Просмотр BMP";
constexpr wchar_t ImagePrompt[] = L"Выберите файл BMP через меню «Файл» или Ctrl+O.";
constexpr COLORREF Background = RGB(42, 56, 70);
constexpr WORD OpenCommand = 100;

struct WindowState {
    BitmapImage image;
    double centerX = 0.5;
    double centerY = 0.5;
    bool dragging = false;
    POINT dragOffset{};
    std::array<COLORREF, 16> customColors{};

    RECT FigureAt(HWND window) const {
        RECT area{};
        GetClientRect(window, &area);
        return image.Place(area, centerX, centerY);
    }
};

POINT MousePosition(LPARAM parameter) {
    return {GET_X_LPARAM(parameter), GET_Y_LPARAM(parameter)};
}

void OpenBitmap(HWND window, WindowState& state) {
    std::array<wchar_t, 32768> path{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFilter = L"Изображения BMP (*.bmp)\0*.bmp\0Все файлы (*.*)\0*.*\0";
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrTitle = L"Открыть изображение";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) {
        if (CommDlgExtendedError()) {
            MessageBoxW(window, L"Не удалось открыть диалог выбора файла.", WindowTitle, MB_OK | MB_ICONERROR);
        }
        return;
    }

    try {
        BitmapImage selected;
        const auto result = selected.Load(window, path.data(), Background);
        if (result == BitmapImage::LoadResult::Ready) {
            state.image = std::move(selected);
            state.centerX = 0.5;
            state.centerY = 0.5;
            std::wstring title = WindowTitle;
            title += L" — ";
            title += path.data() + dialog.nFileOffset;
            SetWindowTextW(window, title.c_str());
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        if (result == BitmapImage::LoadResult::NoFigure) {
            MessageBoxW(window, L"После удаления фона в файле не осталось фигуры.",
                WindowTitle, MB_OK | MB_ICONERROR);
            return;
        }
    } catch (const std::exception&) {
        MessageBoxW(window, L"Недостаточно памяти для обработки изображения.", WindowTitle, MB_OK | MB_ICONERROR);
        return;
    }
    MessageBoxW(window, L"Файл BMP не удалось прочитать.", WindowTitle, MB_OK | MB_ICONERROR);
}

void Paint(HWND window, const WindowState& state) {
    PAINTSTRUCT paint{};
    const HDC dc = BeginPaint(window, &paint);
    RECT client{};
    GetClientRect(window, &client);
    const HBRUSH background = CreateSolidBrush(Background);
    FillRect(dc, &paint.rcPaint, background);
    DeleteObject(background);
    if (!state.image.Empty()) {
        state.image.Draw(dc, state.image.Place(client, state.centerX, state.centerY));
    } else {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(228, 233, 239));
        SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        DrawTextW(dc, ImagePrompt, -1, &client, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    EndPaint(window, &paint);
}

void StartDragging(HWND window, WindowState& state, POINT point) {
    const auto figure = state.FigureAt(window);
    if (!state.image.HitTest(figure, point)) {
        return;
    }
    state.dragOffset = {point.x - (figure.left + figure.right) / 2,
        point.y - (figure.top + figure.bottom) / 2};
    SetCapture(window);
    state.dragging = GetCapture() == window;
}

void MoveFigure(HWND window, WindowState& state, POINT point) {
    if (!state.dragging) {
        return;
    }
    RECT client{};
    GetClientRect(window, &client);
    if (client.right > 0 && client.bottom > 0) {
        state.centerX = std::clamp(static_cast<double>(point.x - state.dragOffset.x) / client.right, 0.0, 1.0);
        state.centerY = std::clamp(static_cast<double>(point.y - state.dragOffset.y) / client.bottom, 0.0, 1.0);
        InvalidateRect(window, nullptr, FALSE);
    }
}

void ChooseFill(HWND window, WindowState& state, POINT point) {
    if (!state.image.HitTest(state.FigureAt(window), point)) {
        return;
    }
    CHOOSECOLORW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.rgbResult = state.image.FillColor();
    dialog.lpCustColors = state.customColors.data();
    dialog.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&dialog)) {
        state.image.SetFillColor(dialog.rgbResult);
        InvalidateRect(window, nullptr, FALSE);
    }
}

LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* state = reinterpret_cast<WindowState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!state) {
        return DefWindowProcW(window, message, wParam, lParam);
    }
    switch (message) {
    case WM_COMMAND:
        if (LOWORD(wParam) == OpenCommand) {
            OpenBitmap(window, *state);
            return 0;
        }
        break;
    case WM_SIZE:
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        Paint(window, *state);
        return 0;
    case WM_LBUTTONDOWN:
        StartDragging(window, *state, MousePosition(lParam));
        return 0;
    case WM_MOUSEMOVE:
        MoveFigure(window, *state, MousePosition(lParam));
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == window) {
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        state->dragging = false;
        return 0;
    case WM_RBUTTONUP:
        ChooseFill(window, *state, MousePosition(lParam));
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = WindowClass;
    if (!RegisterClassExW(&windowClass)) {
        return 1;
    }

    const HMENU menu = CreateMenu();
    const HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, OpenCommand, L"&Открыть…\tCtrl+O");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&Файл");
    WindowState state;
    const HWND window = CreateWindowExW(0, WindowClass, WindowTitle, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 920, 680, nullptr, menu, instance, &state);
    if (!window) {
        DestroyMenu(menu);
        return 1;
    }

    ACCEL openShortcut{FVIRTKEY | FCONTROL, 'O', OpenCommand};
    const HACCEL accelerators = CreateAcceleratorTableW(&openShortcut, 1);
    ShowWindow(window, show);
    MSG message{};
    BOOL received;
    while ((received = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        if (!accelerators || !TranslateAcceleratorW(window, accelerators, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (accelerators) {
        DestroyAcceleratorTable(accelerators);
    }
    return received == -1 ? 1 : static_cast<int>(message.wParam);
}
