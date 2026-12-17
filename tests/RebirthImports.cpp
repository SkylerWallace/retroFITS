#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_3.h>
#include <dwmapi.h>
#include <mmsystem.h>
#include <dsound.h>
#include <Xinput.h>
extern "C" {
#include <hidsdi.h>
}
#include <wrl/client.h>
#include <cassert>
#include <cstdio>
#include <string>

using Microsoft::WRL::ComPtr;

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    const auto module = GetModuleHandleW(argv[1]);
    assert(module && GetProcAddress(module, "D3DDisassemble") &&
           GetProcAddress(module, "D3DPERF_BeginEvent") && GetProcAddress(module, "D3D11CreateDevice"));

    // Exercise the same static imports as Rebirth. Use software rendering so
    // the test needs neither a window nor a particular graphics card.
    D3DPERF_BeginEvent(0, L"retroFITS test");
    D3DPERF_EndEvent();
    wchar_t system[MAX_PATH]{};
    assert(GetSystemDirectoryW(system, MAX_PATH));
    assert(GetModuleHandleW((std::wstring(system) + L"\\d3d9.dll").c_str()));

    ComPtr<IDXGIFactory> factory;
    ComPtr<IDXGIFactory1> factory1;
    ComPtr<IDXGIFactory2> factory2;
    assert(SUCCEEDED(CreateDXGIFactory(IID_PPV_ARGS(&factory))));
    assert(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory1))));
    assert(SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory2))));
    BOOL composition{};
    assert(SUCCEEDED(DwmIsCompositionEnabled(&composition)));

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL level{};
    assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                     D3D11_SDK_VERSION, &device, &level, &context)));
    assert(device && context && device->GetFeatureLevel() == level);
    ComPtr<ID3D11Device> second;
    assert(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, nullptr, nullptr, &second, nullptr, nullptr)));
    assert(second);

    constexpr char shader[] = "float4 main() : SV_Target { return 1; }";
    ComPtr<ID3DBlob> bytes, text;
    assert(SUCCEEDED(D3DCompile(shader, sizeof(shader) - 1, nullptr, nullptr, nullptr,
                                "main", "ps_4_0", 0, 0, &bytes, nullptr)));
    assert(SUCCEEDED(D3DDisassemble(bytes->GetBufferPointer(), bytes->GetBufferSize(), 0, nullptr, &text)));
    assert(text && text->GetBufferSize());

    TIMECAPS caps{};
    assert(timeGetDevCaps(&caps, sizeof(caps)) == TIMERR_NOERROR);
    assert(timeBeginPeriod(caps.wPeriodMin) == TIMERR_NOERROR);
    timeGetTime();
    assert(timeEndPeriod(caps.wPeriodMin) == TIMERR_NOERROR);

    GUID hid{};
    HidD_GetHidGuid(&hid);
    assert(hid.Data1 == 0x4d1e55b2);
    // Invalid indices and null outputs exercise the ordinal imports without
    // activating controllers, speakers, or microphones.
    XINPUT_STATE state{};
    XINPUT_VIBRATION vibration{};
    assert(XInputGetState(XUSER_MAX_COUNT, &state) != ERROR_SUCCESS);
    assert(XInputSetState(XUSER_MAX_COUNT, &vibration) != ERROR_SUCCESS);
    assert(FAILED(DirectSoundCreate8(nullptr, nullptr, nullptr)));
    assert(FAILED(DirectSoundCaptureCreate8(nullptr, nullptr, nullptr)));
    assert(FAILED(DirectSoundCaptureEnumerateW(nullptr, nullptr)));
    assert(GetModuleHandleW((std::wstring(system) + L"\\" + argv[1]).c_str()));
    std::wprintf(L"%ls passed\n", argv[1]);
}
