#include "workspace_fixtures.hpp"
#include <cymcp/core.hpp>
#ifdef _WIN32
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <array>
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT value) { if (FAILED(value)) throw std::runtime_error("Cannot generate native image fixture"); }
}
void write_workspace_fixtures(const std::filesystem::path& directory) {
    check(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); struct Apartment { ~Apartment() { CoUninitialize(); } } apartment;
    std::filesystem::create_directories(directory);
    ComPtr<IWICImagingFactory> factory; check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
    ComPtr<IWICStream> stream; check(factory->CreateStream(&stream)); check(stream->InitializeFromFilename((directory / "checker.png").c_str(), GENERIC_WRITE));
    ComPtr<IWICBitmapEncoder> encoder; check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)); check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame; ComPtr<IPropertyBag2> properties; check(encoder->CreateNewFrame(&frame, &properties)); check(frame->Initialize(properties.Get())); check(frame->SetSize(2, 2));
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA; check(frame->SetPixelFormat(&format));
    std::array<BYTE, 16> pixels{40,180,240,255, 210,80,35,255, 210,80,35,255, 40,180,240,255};
    check(frame->WritePixels(2, 8, pixels.size(), pixels.data())); check(frame->Commit()); check(encoder->Commit());
}
#else
#include "Raster.h"
#include <fstream>
void write_workspace_fixtures(const std::filesystem::path& directory) {
    std::filesystem::create_directories(directory);
    const unsigned char pixels[]{240,180,40,255, 35,80,210,255, 35,80,210,255, 240,180,40,255};
    const auto png = raster::png(pixels, 2, 2);
    std::ofstream out(directory / "checker.png", std::ios::binary);
    out.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
    if (!out) throw std::runtime_error("Cannot generate native image fixture");
}
#endif
