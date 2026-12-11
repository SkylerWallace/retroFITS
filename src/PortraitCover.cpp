#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "PortraitCover.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <utility>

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
ULONGLONG focusLeftAt = 0;
HANDLE spinnerTimer = nullptr;
std::mutex paintMutex;

std::wstring Clock(ULONGLONG seconds) {
    const auto minutes = seconds / 60;
    const auto remainder = seconds % 60;
    return std::to_wstring(minutes) + (remainder < 10 ? L":0" : L":") + std::to_wstring(remainder);
}

void PaintLoadingCircle(HDC dc, const RECT& bounds) {
    const int x = bounds.right / 2;
    const int y = bounds.bottom / 2 - 82;
    constexpr int radius = 13;
    constexpr double fullTurn = 6.283185307179586;
    const RECT area{x - radius - 3, y - radius - 3, x + radius + 4, y + radius + 4};
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    const auto brush = SelectObject(dc, GetStockObject(DC_BRUSH));
    const auto pen = SelectObject(dc, GetStockObject(NULL_PEN));
    const auto angle = (GetTickCount64() % 1200) * fullTurn / 1200.0;
    for (int i = 0; i < 10; ++i) {
        const auto theta = angle - i * fullTurn / 18.0;
        const int dotX = x + static_cast<int>(std::lround(radius * std::cos(theta)));
        const int dotY = y + static_cast<int>(std::lround(radius * std::sin(theta)));
        SetDCBrushColor(dc, RGB(0, 191 - i * 15, 255 - i * 20));
        Ellipse(dc, dotX - 2, dotY - 2, dotX + 3, dotY + 3);
    }
    SelectObject(dc, pen);
    SelectObject(dc, brush);
}

void CALLBACK AnimateLoadingCircle(void* parameter, BOOLEAN) {
    const auto window = static_cast<HWND>(parameter);
    // HighResShot can block the game's message pump. Draw only the spinner on
    // the cover window while the rest of the screen holds the last count.
    std::unique_lock lock(paintMutex, std::try_to_lock);
    RECT bounds{};
    if (!lock || !IsWindowVisible(window) || !GetClientRect(window, &bounds)) return;
    if (const auto dc = GetDC(window)) {
        PaintLoadingCircle(dc, bounds);
        ReleaseDC(window, dc);
    }
}

void DestroyCoverWindow() {
    if (const auto timer = std::exchange(spinnerTimer, nullptr)) {
        DeleteTimerQueueTimer(nullptr, timer, INVALID_HANDLE_VALUE);
    }
    if (cover && IsWindow(cover)) DestroyWindow(cover);
    cover = nullptr;
    owner = nullptr;
}

void Paint(HWND window) {
    std::lock_guard lock(paintMutex);
    PAINTSTRUCT paint{};
    const auto dc = BeginPaint(window, &paint);
    RECT bounds{};
    GetClientRect(window, &bounds);
    FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    PaintLoadingCircle(dc, bounds);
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
    if (painted.total) {
        bar.right = left + static_cast<LONG>(width * (static_cast<double>(painted.finished) / painted.total));
        SetDCBrushColor(dc, RGB(0, 191, 255));
        FillRect(dc, &bar, brush);
    }

    auto time = L"Elapsed " + Clock(paintedSeconds) + L"  \u00b7  ETA ";
    if (painted.finished == painted.total) {
        time += L"0:00";
    } else if (painted.finished) {
        const auto remaining = (GetTickCount64() - started) * (painted.total - painted.finished) / painted.finished;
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

bool Update(Progress progress, bool capturing) {
    const auto foreground = GetForegroundWindow();
    const auto now = GetTickCount64();
    DWORD process = 0;
    GetWindowThreadProcessId(foreground, &process);
    if (!owner || !IsWindow(owner) || !IsWindow(cover)) {
        DestroyCoverWindow();
        if (process != GetCurrentProcessId() || GetWindow(foreground, GW_OWNER)) return false;
    }
    const auto game = owner ? owner : foreground;
    if (process == GetCurrentProcessId()) focusLeftAt = 0;
    else if (!focusLeftAt) focusLeftAt = now;
    // Keep the cover anchored to Rebirth through brief focus changes during a capture.
    if (IsIconic(game) || !progress.total || (focusLeftAt && now - focusLeftAt >= 750)) {
        if (cover) ShowWindow(cover, SW_HIDE);
        return false;
    }
    RECT client{};
    POINT origin{};
    const bool positioned = GetClientRect(game, &client) && ClientToScreen(game, &origin) &&
                            client.right > 0 && client.bottom > 0;
    const bool visible = cover && IsWindowVisible(cover);
    if (!positioned && !visible) return false;

    if (!started) started = now;
    const auto seconds = (now - started) / 1000;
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
        cover = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kWindowClass, kTitle, WS_POPUP,
                                origin.x, origin.y, client.right, client.bottom, game, nullptr, module, nullptr);
        if (!cover) return false;
        owner = game;
        CreateTimerQueueTimer(&spinnerTimer, nullptr, AnimateLoadingCircle, cover, 33, 33, WT_EXECUTEDEFAULT);
    }

    RECT bounds{};
    GetWindowRect(cover, &bounds);
    const bool move = positioned && (!visible || (!capturing &&
        (bounds.left != origin.x || bounds.top != origin.y ||
         bounds.right - bounds.left != client.right || bounds.bottom - bounds.top != client.bottom)));
    constexpr UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    if (move) {
        if (!SetWindowPos(cover, HWND_TOPMOST, origin.x, origin.y, client.right, client.bottom,
                          flags | SWP_SHOWWINDOW)) return false;
    } else {
        SetWindowPos(cover, HWND_TOPMOST, 0, 0, 0, 0, flags | SWP_NOMOVE | SWP_NOSIZE);
    }
    if (move || changed) RedrawWindow(cover, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    return true;
}

void Close() {
    DestroyCoverWindow();
    started = 0;
    focusLeftAt = 0;
}

}
