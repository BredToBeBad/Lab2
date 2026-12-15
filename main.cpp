#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <cmath>
#include <utility>
#include <exception>
#include "image_logic.h"

// Laboratory 2, variant 13. Muzychenko Vladimir, NMT-343901.
constexpr UINT ID_OPEN = 1001, ID_RESET = 1002, ID_EXIT = 1003;
Image img;
int offsetX = 0, offsetY = 0;
bool dragging = false;
POINT dragStart{};
int startX = 0, startY = 0;

// WinAPI loads standard BMP formats; GetDIBits converts them to 32-bit RGB.
bool loadBmp(HWND hwnd, const wchar_t* path) {
    HBITMAP bmp = static_cast<HBITMAP>(LoadImageW(nullptr, path, IMAGE_BITMAP,
        0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION));
    if (!bmp) return false;
    BITMAP bm{};
    if (!GetObjectW(bmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0 ||
        1LL * bm.bmWidth * bm.bmHeight > 16000000) {
        DeleteObject(bmp);
        return false;
    }
    Image next;
    next.w = bm.bmWidth;
    next.h = bm.bmHeight;
    try { next.pixels.resize(static_cast<size_t>(next.w) * next.h); }
    catch (...) { DeleteObject(bmp); return false; }
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = next.w;
    bi.bmiHeader.biHeight = -next.h; // top-down coordinates
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(hwnd);
    int rows = dc ? GetDIBits(dc, bmp, 0, next.h, next.pixels.data(), &bi, DIB_RGB_COLORS) : 0;
    if (dc) ReleaseDC(hwnd, dc);
    DeleteObject(bmp);
    if (rows != next.h) return false;
    for (auto& p : next.pixels) p &= 0x00FFFFFF;
    try { next.analyze(); }
    catch (...) { return false; }
    img = std::move(next);
    offsetX = offsetY = 0;
    InvalidateRect(hwnd, nullptr, FALSE);
    return true;
}

void openBmp(HWND hwnd) {
    wchar_t path[4096]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"BMP files (*.bmp)\0*.bmp\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(path) / sizeof(wchar_t));
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn) && !loadBmp(hwnd, path))
        MessageBoxW(hwnd, L"Не удалось открыть BMP-файл.", L"Ошибка", MB_OK | MB_ICONERROR);
}

// Variant 13: right edge, vertically centered. Scale down for small windows.
RECT imageRect(HWND hwnd) {
    RECT client{}; GetClientRect(hwnd, &client);
    int cw = client.right, ch = client.bottom;
    if (img.w == 0 || cw <= 0 || ch <= 0) return RECT{};
    const int margin = 16;
    int aw = std::max(1, cw - 2 * margin), ah = std::max(1, ch - 2 * margin);
    double scale = std::min({1.0, double(aw) / img.w, double(ah) / img.h});
    int w = std::max(1, int(img.w * scale)), h = std::max(1, int(img.h * scale));
    int x = std::clamp(cw - margin - w + offsetX, 0, std::max(0, cw - w));
    int y = std::clamp((ch - h) / 2 + offsetY, 0, std::max(0, ch - h));
    return RECT{x, y, x + w, y + h};
}

bool hitFigure(HWND hwnd, int x, int y) {
    RECT r = imageRect(hwnd);
    POINT p{x, y};
    if (!PtInRect(&r, p)) return false;
    int sx = int(1LL * (x - r.left) * img.w / (r.right - r.left));
    int sy = int(1LL * (y - r.top) * img.h / (r.bottom - r.top));
    return !img.outside[sy * img.w + sx];
}

void paint(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    RECT client{}; GetClientRect(hwnd, &client);
    FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    if (!img.pixels.empty()) {
        RECT r = imageRect(hwnd);
        if (r.right > r.left && r.bottom > r.top) {
            // Manual pixel composition: the outside mask is replaced with white.
            // StretchDIBits only displays/scales the already processed bitmap.
            try {
                auto output = img.compose(0xFFFFFF);
                BITMAPINFO bi{};
                bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bi.bmiHeader.biWidth = img.w;
                bi.bmiHeader.biHeight = -img.h;
                bi.bmiHeader.biPlanes = 1;
                bi.bmiHeader.biBitCount = 32;
                bi.bmiHeader.biCompression = BI_RGB;
                SetStretchBltMode(dc, COLORONCOLOR);
                StretchDIBits(dc, r.left, r.top, r.right - r.left, r.bottom - r.top,
                    0, 0, img.w, img.h, output.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
            } catch (...) {
                const wchar_t msg[] = L"Недостаточно памяти для отображения.";
                TextOutW(dc, 16, 16, msg, lstrlenW(msg));
            }
        }
    } else {
        const wchar_t msg[] = L"Файл → Открыть BMP... (или Ctrl+O)";
        SetBkMode(dc, TRANSPARENT);
        TextOutW(dc, 16, 16, msg, lstrlenW(msg));
    }
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HMENU menu = CreateMenu(), file = CreatePopupMenu();
        AppendMenuW(file, MF_STRING, ID_OPEN, L"Открыть BMP...\tCtrl+O");
        AppendMenuW(file, MF_STRING, ID_RESET, L"Вернуть исходный вид");
        AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(file, MF_STRING, ID_EXIT, L"Выход");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"Файл");
        SetMenu(hwnd, menu);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_OPEN: openBmp(hwnd); break;
        case ID_RESET: offsetX = offsetY = 0; img.recolor = -1; InvalidateRect(hwnd, nullptr, FALSE); break;
        case ID_EXIT: DestroyWindow(hwnd); break;
        }
        return 0;
    case WM_SIZE: InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_PAINT: paint(hwnd); return 0;
    case WM_LBUTTONDOWN:
        if (hitFigure(hwnd, GET_X_LPARAM(lp), GET_Y_LPARAM(lp))) {
            // Normalize offset to the actual position before dragging.
            RECT r = imageRect(hwnd), c{}; GetClientRect(hwnd, &c);
            startX = r.left - (c.right - 16 - (r.right-r.left));
            startY = r.top - (c.bottom - (r.bottom-r.top))/2;
            dragStart = POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            dragging = true; SetCapture(hwnd);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (dragging) {
            offsetX = startX + GET_X_LPARAM(lp) - dragStart.x;
            offsetY = startY + GET_Y_LPARAM(lp) - dragStart.y;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (dragging) { dragging = false; ReleaseCapture(); }
        return 0;
    case WM_CAPTURECHANGED: dragging = false; return 0;
    case WM_RBUTTONUP:
        if (hitFigure(hwnd, GET_X_LPARAM(lp), GET_Y_LPARAM(lp))) {
            img.recolor = (img.recolor + 1) % 5;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    const wchar_t cls[] = L"Lab2Window";
    WNDCLASSW wc{};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = cls;
    if (!RegisterClassW(&wc)) return 1;
    HWND hwnd = CreateWindowExW(0, cls, L"Лабораторная работа № 2 — вариант 13",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 850, 560,
        nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd, show); UpdateWindow(hwnd);
    // No image properties or file path are hardcoded: use File -> Open BMP.
    ACCEL shortcut{FVIRTKEY | FCONTROL, 'O', ID_OPEN};
    HACCEL accel = CreateAcceleratorTableW(&shortcut, 1);
    MSG msg{};
    BOOL status;
    while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        if (!accel || !TranslateAcceleratorW(hwnd, accel, &msg)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
    }
    if (accel) DestroyAcceleratorTable(accel);
    return status == -1 ? 1 : static_cast<int>(msg.wParam);
}
