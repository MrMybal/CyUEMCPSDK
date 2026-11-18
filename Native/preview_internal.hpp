#pragma once
#include "preview.hpp"
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
namespace cyue {
using Microsoft::WRL::ComPtr;
inline void checked(HRESULT result, const char* code) { if (FAILED(result)) throw cymcp::Error(code, code); }
struct PreviewDevice {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> target, staging;
    int width = 0, height = 0;
    explicit PreviewDevice();
    void resize(int w, int h);
    std::shared_ptr<PreviewPixels> pixels(uint64_t revision);
};
class MeshPreview {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    MeshPreview(PreviewDevice&, const PreviewSource&, const std::atomic_bool&);
    ~MeshPreview();
    uint64_t triangles() const;
    std::shared_ptr<PreviewPixels> render(const PreviewCamera&, uint64_t);
};
} // namespace cyue
