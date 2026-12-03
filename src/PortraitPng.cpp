#include "PortraitPng.h"
#include <Windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <stdexcept>
#include <cwctype>

namespace portrait_png {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

fs::path Resolve(const fs::path& root, const fs::path& relative) {
    if (relative.empty() || relative.is_absolute() || relative.has_root_path())
        throw std::invalid_argument("Expected relative PNG path");
    for (const auto& part : relative) {
        if (part == L".." || part.native().find(L':') != std::wstring::npos)
            throw std::invalid_argument("Invalid PNG path component");
    }
    auto ext = relative.extension().wstring();
    for (auto& c : ext) c = static_cast<wchar_t>(std::towlower(c));
    if (ext != L".png") throw std::invalid_argument("Expected PNG extension");
    auto base = fs::canonical(root);
    auto path = fs::canonical(base / relative);
    auto a = base.begin(), b = path.begin();
    for (; a != base.end(); ++a, ++b) {
        if (b == path.end() || *a != *b) throw std::invalid_argument("PNG outside portrait root");
    }
    if (!fs::is_regular_file(path)) throw std::invalid_argument("Expected regular PNG file");
    return path;
}

Image Decode(const fs::path& png) {
    constexpr std::uintmax_t maxFile = 32 * 1024 * 1024;
    constexpr UINT maxDimension = 4096;
    if (!fs::is_regular_file(png) || fs::file_size(png) > maxFile)
        throw std::invalid_argument("PNG file unavailable or too large");
    struct Apartment {
        HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
    } apartment;
    auto check = [](HRESULT hr) { if (FAILED(hr)) throw std::runtime_error("WIC PNG decode failed"); };
    if (apartment.status != RPC_E_CHANGED_MODE) check(apartment.status);
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
    ComPtr<IWICBitmapDecoder> decoder;
    check(factory->CreateDecoderFromFilename(png.c_str(), nullptr, GENERIC_READ,
                                             WICDecodeMetadataCacheOnDemand, &decoder));
    GUID format{};
    check(decoder->GetContainerFormat(&format));
    if (format != GUID_ContainerFormatPng) throw std::invalid_argument("Not a PNG image");
    UINT frames = 0;
    check(decoder->GetFrameCount(&frames));
    if (frames != 1) throw std::invalid_argument("Expected a single PNG frame");
    ComPtr<IWICBitmapFrameDecode> frame;
    check(decoder->GetFrame(0, &frame));
    UINT w = 0, h = 0;
    check(frame->GetSize(&w, &h));
    if (!w || !h || w > maxDimension || h > maxDimension)
        throw std::invalid_argument("PNG dimensions outside limits");
    ComPtr<IWICFormatConverter> converter;
    check(factory->CreateFormatConverter(&converter));
    check(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
        WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    Image image{w, h, std::vector<std::uint8_t>(static_cast<std::size_t>(w) * h * 4)};
    check(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(image.rgba.size()), image.rgba.data()));
    return image;
}
}
