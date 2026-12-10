#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "PortraitCover.h"

#include <algorithm>
#include <string>

namespace portrait_cover {
namespace {

constexpr wchar_t kWindowClass[] = L"retroFITS.PortraitCover";
constexpr wchar_t kTitle[] = L"Generating assets\u2026";
HWND cover = nullptr;
HWND owner = nullptr;
ATOM windowClass = 0;
Progress painted;
ULONGLONG started = 0;
ULONGLONG paintedSeconds = 0;

std::wstring Clock(ULONGLONG seconds) {
    const auto minutes = seconds / 60;
    const auto remainder = seconds % 60;
    return std::to_wstring(minutes) + (remainder < 10 ? L":0" : L":") + std::to_wstring(remainder);
}

void Paint(HWND window) {
    PAINTSTRUCT paint{};
    const auto dc = BeginPaint(window, &paint);
    RECT bounds{};
    GetClientRect(window, &bounds);
    FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    const auto oldFont = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    const int center = bounds.bottom / 2;
    const auto text = [&](const wchar_t* value, int y) {
        RECT row{bounds.left, y - 12, bounds.right, y + 12};
        DrawTextW(dc, value, -1, &row, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    text(kTitle, center - 46);
    auto count = std::to_wstring(painted.finished - painted.failed) + L" of " +
                 std::to_wstring(painted.total) + L" portraits generated";
    if (painted.failed) count += L"  \u00b7  " + std::to_wstring(painted.failed) + L" failed";
    text(count.c_str(), center - 22);

    const auto width = std::min(bounds.right * 3 / 4, 420L);
    const auto left = (bounds.right - width) / 2;
    RECT bar{left, center, left + width, center + 8};
    SetDCBrushColor(dc, RGB(51, 51, 51));
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    FillRect(dc, &bar, brush);
    bar.right = left + static_cast<LONG>(width * (static_cast<double>(painted.finished) / static_cast<double>(painted.total)));
    SetDCBrushColor(dc, RGB(0, 191, 255));
    FillRect(dc, &bar, brush);

    auto time = L"Elapsed " + Clock(paintedSeconds) + L"  \u00b7  ETA ";
    if (painted.finished == painted.total) {
        time += L"0:00";
    } else if (painted.finished) {
        const auto remaining = (GetTickCount64() - started) * (painted.total - painted.finished) /
                               painted.finished;
        time += Clock(std::max<ULONGLONG>(1, (remaining + 999) / 1000));
    } else {
        time += L"Estimating\u2026";
    }
    text(time.c_str(), center + 30);
    SelectObject(dc, oldFont);
    EndPaint(window, &paint);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT:
        Paint(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATEANDEAT;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

}

bool Update(Progress progress) {
    const auto game = GetForegroundWindow();
    DWORD process = 0;
    RECT client{};
    POINT origin{};
    GetWindowThreadProcessId(game, &process);
    if (process != GetCurrentProcessId() || GetWindow(game, GW_OWNER) || IsIconic(game) ||
        !GetClientRect(game, &client) || !ClientToScreen(game, &origin) ||
        client.right <= 0 || client.bottom <= 0 || !progress.total) {
        if (cover) ShowWindow(cover, SW_HIDE);
        return false;
    }
    if (cover && (owner != game || !IsWindow(cover))) Close();
    if (!started) started = GetTickCount64();
    const auto seconds = (GetTickCount64() - started) / 1000;
    const bool changed = painted.total != progress.total || painted.finished != progress.finished ||
                         painted.failed != progress.failed || paintedSeconds != seconds;
    painted = progress;
    paintedSeconds = seconds;
    if (!cover) {
        const auto module = GetModuleHandleW(nullptr);
        if (!windowClass) {
            WNDCLASSW klass{};
            klass.hInstance = module;
            klass.lpfnWndProc = WindowProc;
            klass.lpszClassName = kWindowClass;
            windowClass = RegisterClassW(&klass);
            if (!windowClass) return false;
        }
        cover = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kWindowClass, kTitle, WS_POPUP,
                                origin.x, origin.y, client.right, client.bottom, game, nullptr, module, nullptr);
        if (!cover) return false;
        owner = game;
    }
    RECT bounds{};
    GetWindowRect(cover, &bounds);
    if (!IsWindowVisible(cover) || bounds.left != origin.x || bounds.top != origin.y ||
        bounds.right - bounds.left != client.right || bounds.bottom - bounds.top != client.bottom) {
        if (!SetWindowPos(cover, HWND_TOP, origin.x, origin.y, client.right, client.bottom,
                          SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW)) return false;
        RedrawWindow(cover, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    } else if (changed) {
        InvalidateRect(cover, nullptr, FALSE);
    }
    return true;
}

void Close() {
    if (cover) DestroyWindow(cover);
    cover = nullptr;
    owner = nullptr;
    started = 0;
}

}
