#include "preview_internal.hpp"
#include <assimp/Importer.hpp>
#include <assimp/IOStream.hpp>
#include <assimp/IOSystem.hpp>
#include <assimp/ProgressHandler.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <algorithm>
#include <array>
#include <cmath>
namespace cyue {
namespace {
using namespace DirectX;
constexpr size_t max_triangles = 1000000, max_vertices = 2000000;
struct MemoryStream : Assimp::IOStream {
    const std::vector<unsigned char>& bytes; size_t position = 0;
    explicit MemoryStream(const std::vector<unsigned char>& b) : bytes(b) {}
    size_t Read(void* output, size_t size, size_t count) override { if (!size) return 0; auto n = std::min(count, (bytes.size() - position) / size); std::memcpy(output, bytes.data() + position, n * size); position += n * size; return n; }
    size_t Write(const void*, size_t, size_t) override { return 0; }
    aiReturn Seek(size_t offset, aiOrigin origin) override {
        size_t value = offset;
        if (origin == aiOrigin_END) { if (offset > bytes.size()) return aiReturn_FAILURE; value = bytes.size() - offset; }
        else if (origin == aiOrigin_CUR) { if (offset > bytes.size() - position) return aiReturn_FAILURE; value += position; }
        if (value > bytes.size()) return aiReturn_FAILURE; position = value; return aiReturn_SUCCESS;
    }
    size_t Tell() const override { return position; }
    size_t FileSize() const override { return bytes.size(); }
    void Flush() override {}
};
struct MemoryFiles : Assimp::IOSystem {
    const std::vector<unsigned char>& bytes; std::string name;
    MemoryFiles(const std::vector<unsigned char>& b, std::string n) : bytes(b), name(std::move(n)) {}
    bool Exists(const char* path) const override { auto p = std::string(path); while (p.rfind("./", 0) == 0) p.erase(0, 2); return p == name; }
    char getOsSeparator() const override { return '/'; }
    Assimp::IOStream* Open(const char* path, const char* mode) override { return Exists(path) && mode && mode[0] == 'r' ? new MemoryStream(bytes) : nullptr; }
    void Close(Assimp::IOStream* stream) override { delete stream; }
};
struct Progress : Assimp::ProgressHandler {
    const std::atomic_bool& stop;
    explicit Progress(const std::atomic_bool& s) : stop(s) {}
    bool Update(float) override { return !stop; }
};
uint32_t word(const unsigned char* data) { uint32_t value; std::memcpy(&value, data, 4); return value; }
void validate_glb(const std::vector<unsigned char>& bytes) {
    if (bytes.size() < 20 || word(bytes.data()) != 0x46546c67 || word(bytes.data() + 4) != 2 || word(bytes.data() + 8) != bytes.size()) throw cymcp::Error("InvalidModel", "InvalidModel");
    const auto length = word(bytes.data() + 12);
    if (length > bytes.size() - 20 || word(bytes.data() + 16) != 0x4e4f534a) throw cymcp::Error("InvalidModel", "InvalidModel");
    const auto document = cymcp::parse_json(std::string(reinterpret_cast<const char*>(bytes.data() + 20), length), 32 * 1024 * 1024);
    for (const char* group : {"buffers", "images"}) if (document.contains(group)) for (const auto& entry : document.at(group)) {
        const auto uri = entry.value("uri", std::string());
        if (!uri.empty() && uri.rfind("data:", 0) != 0) throw cymcp::Error("ExternalModelResourceBlocked", "ExternalModelResourceBlocked");
    }
}
ComPtr<ID3D11ShaderResourceView> texture(PreviewDevice& gpu, const aiTexture* source) {
    if (!source) return {};
    std::vector<unsigned char> rgba; UINT w = source->mWidth, h = source->mHeight;
    if (!h) {
        if (w > 32 * 1024 * 1024) throw cymcp::Error("PreviewTooLarge", "PreviewTooLarge");
        ComPtr<IWICImagingFactory> factory; checked(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)), "ModelTextureUnavailable");
        ComPtr<IWICStream> stream; checked(factory->CreateStream(&stream), "ModelTextureUnavailable");
        checked(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(source->pcData), w), "ModelTextureUnavailable");
        ComPtr<IWICBitmapDecoder> decoder; checked(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder), "ModelTextureUnavailable");
        ComPtr<IWICBitmapFrameDecode> image; checked(decoder->GetFrame(0, &image), "ModelTextureUnavailable"); checked(image->GetSize(&w, &h), "ModelTextureUnavailable");
        if (!w || !h || uint64_t(w) * h > 20000000) throw cymcp::Error("PreviewTooLarge", "PreviewTooLarge");
        const auto scale = std::min(1., 2048. / std::max(w, h)); w = std::max(1u, UINT(w * scale)); h = std::max(1u, UINT(h * scale));
        ComPtr<IWICBitmapScaler> scaler; checked(factory->CreateBitmapScaler(&scaler), "ModelTextureUnavailable"); checked(scaler->Initialize(image.Get(), w, h, WICBitmapInterpolationModeFant), "ModelTextureUnavailable");
        ComPtr<IWICFormatConverter> converter; checked(factory->CreateFormatConverter(&converter), "ModelTextureUnavailable"); checked(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom), "ModelTextureUnavailable");
        rgba.resize(size_t(w) * h * 4); checked(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(rgba.size()), rgba.data()), "ModelTextureUnavailable");
    } else {
        if (!w || uint64_t(w) * h > 20000000) throw cymcp::Error("PreviewTooLarge", "PreviewTooLarge");
        rgba.resize(size_t(w) * h * 4); for (size_t n = 0; n < size_t(w) * h; ++n) { const auto& p = source->pcData[n]; rgba[n * 4] = p.r; rgba[n * 4 + 1] = p.g; rgba[n * 4 + 2] = p.b; rgba[n * 4 + 3] = p.a; }
    }
    D3D11_TEXTURE2D_DESC desc{}; desc.Width = w; desc.Height = h; desc.MipLevels = desc.ArraySize = 1; desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{rgba.data(), w * 4, 0}; ComPtr<ID3D11Texture2D> image;
    checked(gpu.device->CreateTexture2D(&desc, &data, &image), "ModelTextureUnavailable"); ComPtr<ID3D11ShaderResourceView> view; checked(gpu.device->CreateShaderResourceView(image.Get(), nullptr, &view), "ModelTextureUnavailable"); return view;
}
struct Vertex { XMFLOAT3 position, normal; XMFLOAT2 uv; XMFLOAT4 color; };
struct Constants { XMFLOAT4X4 view_projection; XMFLOAT4 eye, material, light; };
constexpr const char* shader = R"(
cbuffer Scene : register(b0) { float4x4 vp; float4 eye; float4 material; float4 lighting; };
struct V { float3 p:POSITION; float3 n:NORMAL; float2 uv:TEXCOORD; float4 c:COLOR; };
struct P { float4 p:SV_POSITION; float3 world:POSITION; float3 n:NORMAL; float2 uv:TEXCOORD; float4 c:COLOR; };
P vertex(V v) { P p; p.p=mul(float4(v.p,1),vp); p.world=v.p; p.n=v.n; p.uv=v.uv; p.c=v.c; return p; }
Texture2D diffuse:register(t0); SamplerState sampler0:register(s0);
float4 pixel(P p):SV_TARGET {
  float4 base=p.c; if(material.x>0.5) base*=diffuse.Sample(sampler0,p.uv); if(base.a<0.01) discard;
  float3 n=normalize(p.n); float3 l=normalize(float3(.5,.8,.7)); float3 v=normalize(eye.xyz-p.world);
  float lambert=abs(dot(n,l)); float spec=pow(saturate(dot(n,normalize(l+v))),lerp(96,6,material.y));
  float3 color=base.rgb*(lighting.x+lighting.y*lambert)+lighting.z*spec*lerp(float3(.12,.12,.12),base.rgb,material.z);
  if(lighting.w>0.5) color*=float3(1.08,1.01,.91);
  return float4(pow(saturate(color),1.0/2.2),base.a);
})";
}
struct MeshPreview::Impl {
    struct Mesh { ComPtr<ID3D11Buffer> vertices, indices; ComPtr<ID3D11ShaderResourceView> texture; UINT count = 0; float roughness = .65f, metallic = 0; };
    PreviewDevice& gpu;
    std::vector<Mesh> meshes;
    uint64_t triangle_count = 0;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11BlendState> blend;
    explicit Impl(PreviewDevice& device, const PreviewSource& source, const std::atomic_bool& stop) : gpu(device) {
        auto ext = source.name.substr(source.name.find_last_of('.') + 1); std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == "glb") validate_glb(*source.bytes);
        Assimp::Importer importer; importer.SetIOHandler(new MemoryFiles(*source.bytes, "attachment." + ext)); importer.SetProgressHandler(new Progress(stop));
        const auto* scene = importer.ReadFile("attachment." + ext, aiProcess_Triangulate | aiProcess_JoinIdenticalVertices | aiProcess_GenSmoothNormals | aiProcess_PreTransformVertices | aiProcess_FlipUVs | aiProcess_ValidateDataStructure);
        if (stop) throw cymcp::Error("Cancelled", "Cancelled");
        if (!scene || !scene->HasMeshes()) throw cymcp::Error("InvalidModel", "InvalidModel");
        aiVector3D minimum(1e30f, 1e30f, 1e30f), maximum(-1e30f, -1e30f, -1e30f); size_t total_vertices = 0;
        for (unsigned m = 0; m < scene->mNumMeshes; ++m) {
            const auto& mesh = *scene->mMeshes[m]; total_vertices += mesh.mNumVertices;
            if (total_vertices > max_vertices || triangle_count + mesh.mNumFaces > max_triangles) throw cymcp::Error("ModelTooComplex", "ModelTooComplex"); triangle_count += mesh.mNumFaces;
            for (unsigned n = 0; n < mesh.mNumVertices; ++n) { const auto p = mesh.mVertices[n]; if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) throw cymcp::Error("InvalidModel", "InvalidModel"); minimum.x = std::min(minimum.x, p.x); minimum.y = std::min(minimum.y, p.y); minimum.z = std::min(minimum.z, p.z); maximum.x = std::max(maximum.x, p.x); maximum.y = std::max(maximum.y, p.y); maximum.z = std::max(maximum.z, p.z); }
        }
        const auto center = (minimum + maximum) * .5f; const float radius = std::max(1e-10f, (maximum - minimum).Length() * .5f);
        for (unsigned m = 0; m < scene->mNumMeshes; ++m) {
            if (stop) throw cymcp::Error("Cancelled", "Cancelled");
            const auto& input = *scene->mMeshes[m]; if (!input.mNumVertices || !input.mNumFaces) continue;
            Mesh mesh; aiColor4D color(.65f, .74f, .83f, 1); auto* mat = scene->mMaterials[input.mMaterialIndex];
            if (aiGetMaterialColor(mat, AI_MATKEY_BASE_COLOR, &color) != AI_SUCCESS) aiGetMaterialColor(mat, AI_MATKEY_COLOR_DIFFUSE, &color);
            mat->Get(AI_MATKEY_ROUGHNESS_FACTOR, mesh.roughness); mat->Get(AI_MATKEY_METALLIC_FACTOR, mesh.metallic);
            aiString texture_name; if (mat->GetTexture(aiTextureType_BASE_COLOR, 0, &texture_name) == AI_SUCCESS || mat->GetTexture(aiTextureType_DIFFUSE, 0, &texture_name) == AI_SUCCESS) mesh.texture = texture(gpu, scene->GetEmbeddedTexture(texture_name.C_Str()));
            std::vector<Vertex> vertices; vertices.reserve(input.mNumVertices);
            for (unsigned n = 0; n < input.mNumVertices; ++n) {
                const auto p = (input.mVertices[n] - center) / radius; const auto normal = input.HasNormals() ? input.mNormals[n] : aiVector3D(0, 1, 0); const auto uv = input.HasTextureCoords(0) ? input.mTextureCoords[0][n] : aiVector3D();
                const auto c = input.HasVertexColors(0) ? input.mColors[0][n] : aiColor4D(1, 1, 1, 1);
                vertices.push_back({{p.x, p.y, p.z}, {normal.x, normal.y, normal.z}, {uv.x, uv.y}, {c.r * color.r, c.g * color.g, c.b * color.b, c.a * color.a}});
            }
            std::vector<uint32_t> indices;
            for (unsigned n = 0; n < input.mNumFaces; ++n) if (input.mFaces[n].mNumIndices == 3) for (unsigned k = 0; k < 3; ++k) indices.push_back(input.mFaces[n].mIndices[k]);
            if (indices.empty()) continue; mesh.count = static_cast<UINT>(indices.size());
            D3D11_BUFFER_DESC desc{}; desc.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(Vertex)); desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA data{vertices.data(), 0, 0}; checked(gpu.device->CreateBuffer(&desc, &data, &mesh.vertices), "PreviewDeviceUnavailable");
            desc.ByteWidth = static_cast<UINT>(indices.size() * 4); desc.BindFlags = D3D11_BIND_INDEX_BUFFER; data.pSysMem = indices.data(); checked(gpu.device->CreateBuffer(&desc, &data, &mesh.indices), "PreviewDeviceUnavailable"); meshes.push_back(std::move(mesh));
        }
        if (meshes.empty()) throw cymcp::Error("InvalidModel", "InvalidModel");
        ComPtr<ID3DBlob> vs, ps, errors;
        checked(D3DCompile(shader, std::strlen(shader), nullptr, nullptr, nullptr, "vertex", "vs_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &vs, &errors), "PreviewShaderUnavailable");
        checked(D3DCompile(shader, std::strlen(shader), nullptr, nullptr, nullptr, "pixel", "ps_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &ps, &errors), "PreviewShaderUnavailable");
        checked(gpu.device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertex), "PreviewDeviceUnavailable"); checked(gpu.device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixel), "PreviewDeviceUnavailable");
        const D3D11_INPUT_ELEMENT_DESC elements[]{{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        checked(gpu.device->CreateInputLayout(elements, 4, vs->GetBufferPointer(), vs->GetBufferSize(), &layout), "PreviewDeviceUnavailable");
        D3D11_BUFFER_DESC desc{}; desc.ByteWidth = sizeof(Constants); desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER; checked(gpu.device->CreateBuffer(&desc, nullptr, &constants), "PreviewDeviceUnavailable");
        D3D11_SAMPLER_DESC sampling{}; sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; sampling.MaxLOD = D3D11_FLOAT32_MAX; checked(gpu.device->CreateSamplerState(&sampling, &sampler), "PreviewDeviceUnavailable");
        D3D11_RASTERIZER_DESC raster_desc{}; raster_desc.FillMode = D3D11_FILL_SOLID; raster_desc.CullMode = D3D11_CULL_NONE; raster_desc.DepthClipEnable = TRUE; checked(gpu.device->CreateRasterizerState(&raster_desc, &raster), "PreviewDeviceUnavailable");
        D3D11_BLEND_DESC blend_desc{}; auto& target = blend_desc.RenderTarget[0]; target.BlendEnable = TRUE; target.SrcBlend = D3D11_BLEND_SRC_ALPHA; target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; target.BlendOp = D3D11_BLEND_OP_ADD; target.SrcBlendAlpha = D3D11_BLEND_ONE; target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; target.BlendOpAlpha = D3D11_BLEND_OP_ADD; target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL; checked(gpu.device->CreateBlendState(&blend_desc, &blend), "PreviewDeviceUnavailable");
    }
    std::shared_ptr<PreviewPixels> render(const PreviewCamera& camera, uint64_t revision) {
        gpu.resize(std::clamp(camera.width, 64, 1280), std::clamp(camera.height, 64, 1024));
        ComPtr<ID3D11RenderTargetView> target; checked(gpu.device->CreateRenderTargetView(gpu.target.Get(), nullptr, &target), "PreviewDeviceUnavailable");
        D3D11_TEXTURE2D_DESC depth_desc{}; depth_desc.Width = gpu.width; depth_desc.Height = gpu.height; depth_desc.MipLevels = depth_desc.ArraySize = 1; depth_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; depth_desc.SampleDesc.Count = 1; depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> depth; ComPtr<ID3D11DepthStencilView> depth_view; checked(gpu.device->CreateTexture2D(&depth_desc, nullptr, &depth), "PreviewDeviceUnavailable"); checked(gpu.device->CreateDepthStencilView(depth.Get(), nullptr, &depth_view), "PreviewDeviceUnavailable");
        const float clear[]{float(camera.background & 255) / 255, float((camera.background >> 8) & 255) / 255, float((camera.background >> 16) & 255) / 255, 1};
        gpu.context->ClearRenderTargetView(target.Get(), clear); gpu.context->ClearDepthStencilView(depth_view.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
        gpu.context->OMSetRenderTargets(1, target.GetAddressOf(), depth_view.Get()); gpu.context->OMSetBlendState(blend.Get(), nullptr, 0xffffffff);
        D3D11_VIEWPORT viewport{0, 0, float(gpu.width), float(gpu.height), 0, 1}; gpu.context->RSSetViewports(1, &viewport); gpu.context->RSSetState(raster.Get());
        auto orbit = camera.orbit; orbit.distance = std::clamp(orbit.distance, .05, 1000000.); auto eye = cyui::cameraPosition(orbit);
        auto view = XMMatrixLookAtRH(XMVectorSet(float(eye.x), float(eye.y), float(eye.z), 1), XMVectorSet(float(orbit.target.x), float(orbit.target.y), float(orbit.target.z), 1), XMVectorSet(0, 1, 0, 0));
        auto projection = XMMatrixPerspectiveFovRH(XM_PIDIV4, float(gpu.width) / gpu.height, float(std::max(.0001, orbit.distance * .001)), float(orbit.distance + 100000));
        Constants data{}; XMStoreFloat4x4(&data.view_projection, XMMatrixTranspose(view * projection)); data.eye = {float(eye.x), float(eye.y), float(eye.z), 1};
        data.light = camera.light == 1 ? XMFLOAT4(.18f, 1.2f, .15f, 1) : camera.light == 2 ? XMFLOAT4(.8f, 0, 0, 0) : XMFLOAT4(.35f, .7f, .25f, 0);
        gpu.context->IASetInputLayout(layout.Get()); gpu.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); gpu.context->VSSetShader(vertex.Get(), nullptr, 0); gpu.context->PSSetShader(pixel.Get(), nullptr, 0); gpu.context->VSSetConstantBuffers(0, 1, constants.GetAddressOf()); gpu.context->PSSetConstantBuffers(0, 1, constants.GetAddressOf()); gpu.context->PSSetSamplers(0, 1, sampler.GetAddressOf());
        for (auto& mesh : meshes) {
            data.material = {mesh.texture ? 1.f : 0.f, mesh.roughness, mesh.metallic, 0}; gpu.context->UpdateSubresource(constants.Get(), 0, nullptr, &data, 0, 0);
            const UINT stride = sizeof(Vertex), offset = 0; gpu.context->IASetVertexBuffers(0, 1, mesh.vertices.GetAddressOf(), &stride, &offset); gpu.context->IASetIndexBuffer(mesh.indices.Get(), DXGI_FORMAT_R32_UINT, 0); gpu.context->PSSetShaderResources(0, 1, mesh.texture.GetAddressOf()); gpu.context->DrawIndexed(mesh.count, 0, 0);
        }
        gpu.context->OMSetRenderTargets(0, nullptr, nullptr); return gpu.pixels(revision);
    }
};
MeshPreview::MeshPreview(PreviewDevice& gpu, const PreviewSource& source, const std::atomic_bool& stop) : impl_(std::make_unique<Impl>(gpu, source, stop)) {}
MeshPreview::~MeshPreview() = default;
uint64_t MeshPreview::triangles() const { return impl_->triangle_count; }
std::shared_ptr<PreviewPixels> MeshPreview::render(const PreviewCamera& camera, uint64_t revision) { return impl_->render(camera, revision); }
} // namespace cyue
