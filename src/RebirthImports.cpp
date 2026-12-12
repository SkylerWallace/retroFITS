#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _DWMAPI_
#define _WINMM_
#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <d3d11on12.h>
#include <d3dcompiler.h>
#include <dxgi1_3.h>
#include <dwmapi.h>
#include <mmsystem.h>
#include <dsound.h>
#include <Xinput.h>
extern "C" {
#include <hidsdi.h>
}
#include <cstring>

namespace {

constexpr wchar_t Compiler[] = L"\\D3DCompiler_43.dll";
constexpr wchar_t D3D9[] = L"\\d3d9.dll";
constexpr wchar_t D3D11[] = L"\\d3d11.dll";
constexpr wchar_t Dxgi[] = L"\\dxgi.dll";
constexpr wchar_t Dwm[] = L"\\dwmapi.dll";
constexpr wchar_t Sound[] = L"\\dsound.dll";
constexpr wchar_t Gamepad[] = L"\\xinput1_3.dll";
constexpr wchar_t Timer[] = L"\\winmm.dll";
constexpr wchar_t Hid[] = L"\\hid.dll";

// Resolve on first use, outside retroFITS startup. An absolute path is essential
// because the game has already loaded our own DLL under the same base name.
template<size_t N>
HMODULE LoadSystemLibrary(const wchar_t (&suffix)[N]) {
    wchar_t path[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(path, MAX_PATH);
    if (!length || length > MAX_PATH - N) return nullptr;
    std::memcpy(path + length, suffix, sizeof(suffix));
    return LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

template<auto& Suffix>
HMODULE SystemModule() {
    static const auto module = LoadSystemLibrary(Suffix);
    return module;
}

template<typename Function>
Function Resolve(HMODULE module, const char* name) {
    return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
}

} // namespace

// Each wrapper uses the SDK declaration for both sides of the call.
#define SYSTEM_FUNCTION(library, name) \
    static const auto fn = Resolve<decltype(&name)>(SystemModule<library>(), #name)

// Rebirth 1.004 and 1.005 import these Direct3D functions by name.
HRESULT WINAPI D3DDisassemble(LPCVOID data, SIZE_T size, UINT flags, LPCSTR comments,
                              ID3DBlob** output) {
    SYSTEM_FUNCTION(Compiler, D3DDisassemble);
    if (fn) return fn(data, size, flags, comments, output);
    if (output) *output = nullptr;
    return E_FAIL;
}

int WINAPI D3DPERF_BeginEvent(D3DCOLOR color, LPCWSTR name) {
    SYSTEM_FUNCTION(D3D9, D3DPERF_BeginEvent);
    return fn ? fn(color, name) : -1;
}

int WINAPI D3DPERF_EndEvent() {
    SYSTEM_FUNCTION(D3D9, D3DPERF_EndEvent);
    return fn ? fn() : -1;
}

HRESULT WINAPI D3D11CreateDevice(
    IDXGIAdapter* adapter, D3D_DRIVER_TYPE driver, HMODULE software, UINT flags,
    const D3D_FEATURE_LEVEL* levels, UINT count, UINT sdk, ID3D11Device** device,
    D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context) {
    SYSTEM_FUNCTION(D3D11, D3D11CreateDevice);
    if (fn) return fn(adapter, driver, software, flags, levels, count, sdk, device, level, context);
    if (device) *device = nullptr;
    if (context) *context = nullptr;
    return E_FAIL;
}

// The game's Streamline interposer can also request the swap-chain variant.
HRESULT WINAPI D3D11CreateDeviceAndSwapChain(
    IDXGIAdapter* adapter, D3D_DRIVER_TYPE driver, HMODULE software, UINT flags,
    const D3D_FEATURE_LEVEL* levels, UINT count, UINT sdk, const DXGI_SWAP_CHAIN_DESC* desc,
    IDXGISwapChain** swapChain, ID3D11Device** device, D3D_FEATURE_LEVEL* level,
    ID3D11DeviceContext** context) {
    SYSTEM_FUNCTION(D3D11, D3D11CreateDeviceAndSwapChain);
    if (fn) return fn(adapter, driver, software, flags, levels, count, sdk, desc,
                      swapChain, device, level, context);
    if (swapChain) *swapChain = nullptr;
    if (device) *device = nullptr;
    if (context) *context = nullptr;
    return E_FAIL;
}

// Media Foundation can use D3D11 on the game's D3D12 device.
HRESULT WINAPI D3D11On12CreateDevice(
    IUnknown* base, UINT flags, const D3D_FEATURE_LEVEL* levels, UINT count,
    IUnknown* const* queues, UINT queueCount, UINT nodeMask, ID3D11Device** device,
    ID3D11DeviceContext** context, D3D_FEATURE_LEVEL* level) {
    SYSTEM_FUNCTION(D3D11, D3D11On12CreateDevice);
    if (fn) return fn(base, flags, levels, count, queues, queueCount, nodeMask, device, context, level);
    if (device) *device = nullptr;
    if (context) *context = nullptr;
    return E_FAIL;
}

HRESULT WINAPI CreateDXGIFactory(REFIID iid, void** factory) {
    SYSTEM_FUNCTION(Dxgi, CreateDXGIFactory);
    return fn ? fn(iid, factory) : E_FAIL;
}

HRESULT WINAPI CreateDXGIFactory1(REFIID iid, void** factory) {
    SYSTEM_FUNCTION(Dxgi, CreateDXGIFactory1);
    return fn ? fn(iid, factory) : E_FAIL;
}

HRESULT WINAPI CreateDXGIFactory2(UINT flags, REFIID iid, void** factory) {
    SYSTEM_FUNCTION(Dxgi, CreateDXGIFactory2);
    return fn ? fn(flags, iid, factory) : E_FAIL;
}

HRESULT WINAPI DXGIGetDebugInterface1(UINT flags, REFIID iid, void** debug) {
    SYSTEM_FUNCTION(Dxgi, DXGIGetDebugInterface1);
    return fn ? fn(flags, iid, debug) : E_NOINTERFACE;
}

HRESULT WINAPI DwmFlush() {
    SYSTEM_FUNCTION(Dwm, DwmFlush);
    return fn ? fn() : E_FAIL;
}

HRESULT WINAPI DwmGetCompositionTimingInfo(HWND window, DWM_TIMING_INFO* info) {
    SYSTEM_FUNCTION(Dwm, DwmGetCompositionTimingInfo);
    return fn ? fn(window, info) : E_FAIL;
}

HRESULT WINAPI DwmIsCompositionEnabled(BOOL* enabled) {
    SYSTEM_FUNCTION(Dwm, DwmIsCompositionEnabled);
    return fn ? fn(enabled) : E_FAIL;
}

HRESULT WINAPI DwmSetWindowAttribute(HWND window, DWORD attribute, LPCVOID data, DWORD size) {
    SYSTEM_FUNCTION(Dwm, DwmSetWindowAttribute);
    return fn ? fn(window, attribute, data, size) : E_FAIL;
}

HRESULT WINAPI DwmEnableBlurBehindWindow(HWND window, const DWM_BLURBEHIND* blur) {
    SYSTEM_FUNCTION(Dwm, DwmEnableBlurBehindWindow);
    return fn ? fn(window, blur) : E_FAIL;
}

HRESULT WINAPI DwmGetColorizationColor(DWORD* color, BOOL* opaque) {
    SYSTEM_FUNCTION(Dwm, DwmGetColorizationColor);
    return fn ? fn(color, opaque) : E_FAIL;
}

// Ordinal 100 is also XInputGetStateEx. Use this DLL's actual filename to
// distinguish the two even after the system copy of XInput has loaded.
extern "C" FARPROC ResolveDwmOrdinal(WORD ordinal) {
    static const bool isGamepad = [] {
        HMODULE self{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&ResolveDwmOrdinal), &self)) return false;
        wchar_t path[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(self, path, MAX_PATH);
        constexpr size_t suffixLength = ARRAYSIZE(Gamepad) - 1;
        return length >= suffixLength && length < MAX_PATH &&
               lstrcmpiW(path + length - suffixLength, Gamepad) == 0;
    }();
    const auto module = isGamepad && ordinal == 100 ? SystemModule<Gamepad>() : SystemModule<Dwm>();
    return module ? GetProcAddress(module, MAKEINTRESOURCEA(ordinal)) : nullptr;
}

// Rebirth calls XInput and DirectSound by ordinal (see RebirthImports.def).
DWORD WINAPI XInputGetState(DWORD index, XINPUT_STATE* state) WIN_NOEXCEPT {
    SYSTEM_FUNCTION(Gamepad, XInputGetState);
    return fn ? fn(index, state) : ERROR_DEVICE_NOT_CONNECTED;
}

DWORD WINAPI XInputSetState(DWORD index, XINPUT_VIBRATION* vibration) WIN_NOEXCEPT {
    SYSTEM_FUNCTION(Gamepad, XInputSetState);
    return fn ? fn(index, vibration) : ERROR_DEVICE_NOT_CONNECTED;
}

HRESULT WINAPI DirectSoundCreate8(LPCGUID id, LPDIRECTSOUND8* sound, LPUNKNOWN outer) {
    SYSTEM_FUNCTION(Sound, DirectSoundCreate8);
    return fn ? fn(id, sound, outer) : DSERR_NODRIVER;
}

HRESULT WINAPI DirectSoundCaptureCreate8(LPCGUID id, LPDIRECTSOUNDCAPTURE8* sound, LPUNKNOWN outer) {
    SYSTEM_FUNCTION(Sound, DirectSoundCaptureCreate8);
    return fn ? fn(id, sound, outer) : DSERR_NODRIVER;
}

HRESULT WINAPI DirectSoundCaptureEnumerateW(LPDSENUMCALLBACKW callback, LPVOID user) {
    SYSTEM_FUNCTION(Sound, DirectSoundCaptureEnumerateW);
    return fn ? fn(callback, user) : DSERR_NODRIVER;
}

MMRESULT WINAPI timeBeginPeriod(UINT period) {
    SYSTEM_FUNCTION(Timer, timeBeginPeriod);
    return fn ? fn(period) : TIMERR_NOCANDO;
}

MMRESULT WINAPI timeEndPeriod(UINT period) {
    SYSTEM_FUNCTION(Timer, timeEndPeriod);
    return fn ? fn(period) : TIMERR_NOCANDO;
}

MMRESULT WINAPI timeGetDevCaps(LPTIMECAPS caps, UINT size) {
    SYSTEM_FUNCTION(Timer, timeGetDevCaps);
    return fn ? fn(caps, size) : TIMERR_NOCANDO;
}

DWORD WINAPI timeGetTime() {
    SYSTEM_FUNCTION(Timer, timeGetTime);
    return fn ? fn() : GetTickCount();
}

void WINAPI HidD_GetHidGuid(LPGUID guid) {
    SYSTEM_FUNCTION(Hid, HidD_GetHidGuid);
    if (fn) fn(guid);
}

BOOLEAN WINAPI HidD_GetAttributes(HANDLE device, PHIDD_ATTRIBUTES attributes) {
    SYSTEM_FUNCTION(Hid, HidD_GetAttributes);
    return fn && fn(device, attributes);
}

BOOLEAN WINAPI HidD_GetPreparsedData(HANDLE device, PHIDP_PREPARSED_DATA* data) {
    SYSTEM_FUNCTION(Hid, HidD_GetPreparsedData);
    return fn && fn(device, data);
}

BOOLEAN WINAPI HidD_FreePreparsedData(PHIDP_PREPARSED_DATA data) {
    SYSTEM_FUNCTION(Hid, HidD_FreePreparsedData);
    return fn && fn(data);
}

#define HID_BUFFER_FUNCTION(name) \
    BOOLEAN WINAPI name(HANDLE device, PVOID buffer, ULONG length) { \
        SYSTEM_FUNCTION(Hid, name); \
        return fn && fn(device, buffer, length); \
    }
HID_BUFFER_FUNCTION(HidD_GetFeature)
HID_BUFFER_FUNCTION(HidD_SetFeature)
HID_BUFFER_FUNCTION(HidD_GetManufacturerString)
HID_BUFFER_FUNCTION(HidD_GetProductString)
HID_BUFFER_FUNCTION(HidD_GetSerialNumberString)
#undef HID_BUFFER_FUNCTION

NTSTATUS WINAPI HidP_GetCaps(PHIDP_PREPARSED_DATA data, PHIDP_CAPS caps) {
    SYSTEM_FUNCTION(Hid, HidP_GetCaps);
    return fn ? fn(data, caps) : HIDP_STATUS_INTERNAL_ERROR;
}

NTSTATUS WINAPI HidP_GetValueCaps(HIDP_REPORT_TYPE type, PHIDP_VALUE_CAPS caps,
                                 PUSHORT count, PHIDP_PREPARSED_DATA data) {
    SYSTEM_FUNCTION(Hid, HidP_GetValueCaps);
    return fn ? fn(type, caps, count, data) : HIDP_STATUS_INTERNAL_ERROR;
}

NTSTATUS WINAPI HidP_GetUsageValueArray(HIDP_REPORT_TYPE type, USAGE page, USHORT link, USAGE usage,
    PCHAR value, USHORT length, PHIDP_PREPARSED_DATA data, PCHAR report, ULONG size) {
    SYSTEM_FUNCTION(Hid, HidP_GetUsageValueArray);
    return fn ? fn(type, page, link, usage, value, length, data, report, size) : HIDP_STATUS_INTERNAL_ERROR;
}
#undef SYSTEM_FUNCTION
