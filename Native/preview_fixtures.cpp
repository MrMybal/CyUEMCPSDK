#include "preview_fixtures.hpp"
#include "preview_internal.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wincodec.h>
#include <array>
#include <cmath>
#include <fstream>
namespace {
using namespace cyue;
void append(std::vector<unsigned char>& out, uint32_t value, unsigned bytes = 4) { for (unsigned n = 0; n < bytes; ++n) out.push_back(static_cast<unsigned char>(value >> (8 * n))); }
void save(const std::filesystem::path& path, const std::vector<unsigned char>& data) {
    std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<const char*>(data.data()), data.size()); if (!file) throw std::runtime_error("Fixture write failed");
}
std::vector<unsigned char> wave() {
    std::vector<unsigned char> bytes;
    auto text = [&](const char* t) { bytes.insert(bytes.end(), t, t + 4); };
    const uint32_t rate = 48000, samples = rate * 2;
    text("RIFF"); append(bytes, 36 + samples * 2); text("WAVE"); text("fmt "); append(bytes, 16); append(bytes, 1, 2); append(bytes, 1, 2); append(bytes, rate); append(bytes, rate * 2); append(bytes, 2, 2); append(bytes, 16, 2); text("data"); append(bytes, samples * 2);
    for (uint32_t n = 0; n < samples; ++n) append(bytes, static_cast<uint16_t>(std::sin(n * 440. * 6.283185307179586 / rate) * 1200), 2);
    return bytes;
}
std::vector<unsigned char> png() {
    ComPtr<IWICImagingFactory> factory; checked(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)), "FixtureWIC");
    ComPtr<IStream> stream; checked(CreateStreamOnHGlobal(nullptr, TRUE, &stream), "FixtureStream");
    ComPtr<IWICBitmapEncoder> encoder; checked(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "FixturePNG"); checked(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "FixturePNG");
    ComPtr<IWICBitmapFrameEncode> frame; ComPtr<IPropertyBag2> properties; checked(encoder->CreateNewFrame(&frame, &properties), "FixturePNG"); checked(frame->Initialize(properties.Get()), "FixturePNG"); checked(frame->SetSize(2, 2), "FixturePNG");
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA; checked(frame->SetPixelFormat(&format), "FixturePNG");
    std::array<BYTE, 16> pixels{40,180,240,255, 210,80,35,255, 210,80,35,255, 40,180,240,255};
    checked(frame->WritePixels(2, 8, pixels.size(), pixels.data()), "FixturePNG"); checked(frame->Commit(), "FixturePNG"); checked(encoder->Commit(), "FixturePNG");
    STATSTG stat{}; checked(stream->Stat(&stat, STATFLAG_NONAME), "FixturePNG"); LARGE_INTEGER start{}; checked(stream->Seek(start, STREAM_SEEK_SET, nullptr), "FixturePNG");
    std::vector<unsigned char> bytes(stat.cbSize.LowPart); ULONG read = 0; checked(stream->Read(bytes.data(), static_cast<ULONG>(bytes.size()), &read), "FixturePNG"); if (read != bytes.size()) throw std::runtime_error("Short PNG fixture"); return bytes;
}
std::vector<unsigned char> glb(const std::vector<unsigned char>& image, bool external) {
    using cymcp::Json;
    std::vector<unsigned char> binary;
    const float positions[]{-1,-1,1, 1,-1,1, 1,1,1, -1,1,1, 1,-1,-1, -1,-1,-1, -1,1,-1, 1,1,-1};
    const float uv[]{0,0,1,0,1,1,0,1, 0,0,1,0,1,1,0,1};
    const uint16_t indices[]{0,1,2,0,2,3,4,5,6,4,6,7,5,0,3,5,3,6,1,4,7,1,7,2,3,2,7,3,7,6,5,4,1,5,1,0};
    auto add = [&](const void* data, size_t count) { const auto* p = static_cast<const unsigned char*>(data); binary.insert(binary.end(), p, p + count); };
    add(positions, sizeof(positions)); const auto uv_offset = binary.size(); add(uv, sizeof(uv)); const auto indices_offset = binary.size(); add(indices, sizeof(indices)); const auto image_offset = binary.size(); add(image.data(), image.size());
    Json doc = {{"asset", {{"version", "2.0"}}}, {"scene", 0}, {"scenes", Json::array({{{"nodes", {0}}}})}, {"nodes", Json::array({{{"mesh", 0}}})},
      {"buffers", Json::array({{{"byteLength", binary.size()}}})},
      {"bufferViews", Json::array({{{"buffer", 0}, {"byteOffset", 0}, {"byteLength", sizeof(positions)}}, {{"buffer", 0}, {"byteOffset", uv_offset}, {"byteLength", sizeof(uv)}}, {{"buffer", 0}, {"byteOffset", indices_offset}, {"byteLength", sizeof(indices)}}, {{"buffer", 0}, {"byteOffset", image_offset}, {"byteLength", image.size()}}})},
      {"accessors", Json::array({{{"bufferView", 0}, {"componentType", 5126}, {"count", 8}, {"type", "VEC3"}, {"min", {-1,-1,-1}}, {"max", {1,1,1}}}, {{"bufferView", 1}, {"componentType", 5126}, {"count", 8}, {"type", "VEC2"}}, {{"bufferView", 2}, {"componentType", 5123}, {"count", 36}, {"type", "SCALAR"}}})},
      {"images", Json::array({{{"bufferView", 3}, {"mimeType", "image/png"}}})}, {"textures", Json::array({{{"source", 0}}})},
      {"materials", Json::array({{{"pbrMetallicRoughness", {{"baseColorTexture", {{"index", 0}}}, {"metallicFactor", .15}, {"roughnessFactor", .55}}}}})},
      {"meshes", Json::array({{{"primitives", Json::array({{{"attributes", {{"POSITION", 0}, {"TEXCOORD_0", 1}}}, {"indices", 2}, {"material", 0}}})}}})}};
    if (external) doc["images"][0] = {{"uri", "https://example.invalid/never-fetch.png"}};
    auto json = doc.dump(); while (json.size() % 4) json += ' '; while (binary.size() % 4) binary.push_back(0);
    std::vector<unsigned char> bytes; append(bytes, 0x46546c67); append(bytes, 2); append(bytes, static_cast<uint32_t>(28 + json.size() + binary.size())); append(bytes, static_cast<uint32_t>(json.size())); append(bytes, 0x4e4f534a); bytes.insert(bytes.end(), json.begin(), json.end()); append(bytes, static_cast<uint32_t>(binary.size())); append(bytes, 0x004e4942); bytes.insert(bytes.end(), binary.begin(), binary.end()); return bytes;
}
void movie(const std::filesystem::path& path) {
    ComPtr<IMFSinkWriter> writer; checked(MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr, &writer), "FixtureMP4");
    constexpr UINT32 w = 320, h = 180, fps = 30; constexpr LONGLONG duration = 10000000 / fps;
    ComPtr<IMFMediaType> output; checked(MFCreateMediaType(&output), "FixtureMP4");
    checked(output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "FixtureMP4"); checked(output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264), "FixtureMP4"); checked(output->SetUINT32(MF_MT_AVG_BITRATE, 600000), "FixtureMP4"); checked(output->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive), "FixtureMP4");
    checked(MFSetAttributeSize(output.Get(), MF_MT_FRAME_SIZE, w, h), "FixtureMP4"); checked(MFSetAttributeRatio(output.Get(), MF_MT_FRAME_RATE, fps, 1), "FixtureMP4"); checked(MFSetAttributeRatio(output.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1), "FixtureMP4");
    DWORD index = 0; checked(writer->AddStream(output.Get(), &index), "FixtureMP4");
    ComPtr<IMFMediaType> input; checked(MFCreateMediaType(&input), "FixtureMP4"); checked(output->CopyAllItems(input.Get()), "FixtureMP4"); checked(input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32), "FixtureMP4"); checked(writer->SetInputMediaType(index, input.Get(), nullptr), "FixtureMP4"); checked(writer->BeginWriting(), "FixtureMP4");
    for (UINT32 frame = 0; frame < fps * 3; ++frame) {
        ComPtr<IMFMediaBuffer> buffer; checked(MFCreateMemoryBuffer(w * h * 4, &buffer), "FixtureMP4"); BYTE* data = nullptr; checked(buffer->Lock(&data, nullptr, nullptr), "FixtureMP4");
        for (UINT32 y = 0; y < h; ++y) for (UINT32 x = 0; x < w; ++x) { auto p = data + (y * w + x) * 4; const bool stripe = (x + frame * 5) % 100 < 25; p[0] = stripe ? 220 : 40; p[1] = static_cast<BYTE>(40 + y); p[2] = stripe ? 35 : static_cast<BYTE>(50 + frame * 2); p[3] = 255; }
        checked(buffer->Unlock(), "FixtureMP4"); checked(buffer->SetCurrentLength(w * h * 4), "FixtureMP4");
        ComPtr<IMFSample> sample; checked(MFCreateSample(&sample), "FixtureMP4"); checked(sample->AddBuffer(buffer.Get()), "FixtureMP4"); checked(sample->SetSampleTime(frame * duration), "FixtureMP4"); checked(sample->SetSampleDuration(duration), "FixtureMP4"); checked(writer->WriteSample(index, sample.Get()), "FixtureMP4");
    }
    checked(writer->Finalize(), "FixtureMP4");
}
}
void write_preview_fixtures(const std::filesystem::path& directory) {
    checked(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "FixtureCOM");
    struct Apartment { ~Apartment() { CoUninitialize(); } } apartment;
    checked(MFStartup(MF_VERSION), "FixtureMF"); struct Media { ~Media() { MFShutdown(); } } media;
    std::filesystem::create_directories(directory);
    save(directory / "tone.wav", wave()); auto image = png(); save(directory / "checker.png", image); save(directory / "cube.glb", glb(image, false)); save(directory / "external.glb", glb(image, true)); movie(directory / "motion.mp4");
    { std::ofstream f(directory / "triangle.obj"); f << "mtllib missing.mtl\nv -1 -1 0\nv 1 -1 0\nv 0 1 0\nf 1 2 3\n"; }
    { std::ofstream f(directory / "triangle.stl"); f << "solid t\nfacet normal 0 0 1\nouter loop\nvertex -1 -1 0\nvertex 1 -1 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid t\n"; }
}
