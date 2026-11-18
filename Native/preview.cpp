#include "preview_internal.hpp"
#include <mfapi.h>
#include <mferror.h>
#include <mfmediaengine.h>
#include <d3d10.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
namespace cyue {
namespace {
std::string extension(std::string name) {
    auto p = name.find_last_of('.'); name = p == std::string::npos ? "" : name.substr(p + 1);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); }); return name;
}
struct Apartment {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Apartment() { checked(result, "PreviewCOMUnavailable"); }
    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};
struct Notify final : IMFMediaEngineNotify {
    std::atomic<ULONG> refs{1}; std::atomic<DWORD> error{0};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IMFMediaEngineNotify)) { *out = static_cast<IMFMediaEngineNotify*>(this); AddRef(); return S_OK; } return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const auto n = --refs; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE EventNotify(DWORD event, DWORD_PTR first, DWORD) override {
        if (event == MF_MEDIA_ENGINE_EVENT_NOTIFYSTABLESTATE) SetEvent(reinterpret_cast<HANDLE>(first));
        if (event == MF_MEDIA_ENGINE_EVENT_ERROR) error = static_cast<DWORD>(first);
        return S_OK;
    }
};
void validate_container(const PreviewSource& source) {
    const auto& data = *source.bytes;
    const auto ext = extension(source.name);
    auto tag = [&](size_t offset, const char* value, size_t count) { return offset <= data.size() && count <= data.size() - offset && std::memcmp(data.data() + offset, value, count) == 0; };
    const bool riff = tag(0, "RIFF", 4);
    bool valid = false;
    if (ext == "wav") valid = riff && tag(8, "WAVE", 4);
    else if (ext == "avi") valid = riff && tag(8, "AVI ", 4);
    else if (ext == "mp3") valid = tag(0, "ID3", 3) || (data.size() >= 2 && data[0] == 0xff && (data[1] & 0xe6) == 0xe2);
    else if (ext == "aac") valid = data.size() >= 2 && data[0] == 0xff && (data[1] & 0xf6) == 0xf0;
    else if (ext == "mp4" || ext == "m4a" || ext == "m4v" || ext == "mov") valid = tag(4, "ftyp", 4) || tag(4, "moov", 4) || tag(4, "mdat", 4) || tag(4, "wide", 4) || tag(4, "free", 4);
    else if (ext == "ogg" || ext == "oga" || ext == "opus") valid = tag(0, "OggS", 4);
    else if (ext == "flac") valid = tag(0, "fLaC", 4);
    else if (ext == "webm") valid = tag(0, "\x1a\x45\xdf\xa3", 4);
    else if (ext == "wma" || ext == "wmv") valid = tag(0, "\x30\x26\xb2\x75\x8e\x66\xcf\x11\xa6\xd9\x00\xaa\x00\x62\xce\x6c", 16);
    if (!valid) throw cymcp::Error("UnsupportedMediaFormat", "UnsupportedMediaFormat");
}
struct MediaPreview {
    PreviewDevice& gpu;
    HMODULE mf = nullptr;
    bool started = false;
    ComPtr<IMFMediaEngine> engine;
    ComPtr<Notify> notify;
    ComPtr<IMFByteStream> bytes;
    ComPtr<IMFDXGIDeviceManager> manager;
    ComPtr<IStream> stream;
    explicit MediaPreview(PreviewDevice& device, const PreviewSource& source) : gpu(device) {
        validate_container(source);
        // Delay-loaded so Windows N without Media Foundation can still use chat/MCP/3D.
        mf = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!mf) throw cymcp::Error("MediaFoundationUnavailable", "MediaFoundationUnavailable");
        try {
            checked(MFStartup(MF_VERSION), "MediaFoundationUnavailable"); started = true;
            const auto memory = GlobalAlloc(GMEM_MOVEABLE, source.bytes->size());
            if (!memory) throw cymcp::Error("PreviewMemoryLimit", "PreviewMemoryLimit");
            auto* data = GlobalLock(memory); if (!data) { GlobalFree(memory); throw cymcp::Error("PreviewMemoryLimit", "PreviewMemoryLimit"); }
            std::memcpy(data, source.bytes->data(), source.bytes->size()); GlobalUnlock(memory);
            const auto result = CreateStreamOnHGlobal(memory, TRUE, &stream); if (FAILED(result)) GlobalFree(memory);
            checked(result, "MediaOpenFailed"); checked(MFCreateMFByteStreamOnStreamEx(stream.Get(), &bytes), "MediaOpenFailed");
            ComPtr<IMFAttributes> attributes; checked(MFCreateAttributes(&attributes, 4), "MediaOpenFailed");
            notify.Attach(new Notify()); checked(attributes->SetUnknown(MF_MEDIA_ENGINE_CALLBACK, notify.Get()), "MediaOpenFailed");
            UINT token = 0; checked(MFCreateDXGIDeviceManager(&token, &manager), "MediaDeviceUnavailable");
            checked(manager->ResetDevice(gpu.device.Get(), token), "MediaDeviceUnavailable");
            checked(attributes->SetUnknown(MF_MEDIA_ENGINE_DXGI_MANAGER, manager.Get()), "MediaDeviceUnavailable");
            checked(attributes->SetUINT32(MF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT, DXGI_FORMAT_B8G8R8A8_UNORM), "MediaDeviceUnavailable");
            ComPtr<IMFMediaEngineClassFactory> factory;
            checked(CoCreateInstance(CLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)), "MediaFoundationUnavailable");
            checked(factory->CreateInstance(0, attributes.Get(), &engine), "MediaOpenFailed");
            checked(engine->SetAutoPlay(FALSE), "MediaOpenFailed");
            ComPtr<IMFMediaEngineEx> extended; checked(engine.As(&extended), "MediaOpenFailed");
            auto hint = std::wstring(L"memory:/attachment."); auto ext = extension(source.name); hint.append(ext.begin(), ext.end());
            BSTR url = SysAllocString(hint.c_str()); if (!url) throw cymcp::Error("PreviewMemoryLimit", "PreviewMemoryLimit");
            const auto opened = extended->SetSourceFromByteStream(bytes.Get(), url); SysFreeString(url); checked(opened, "UnsupportedMediaFormat");
        } catch (...) { shutdown(); throw; }
    }
    void shutdown() noexcept {
        if (engine) { engine->Pause(); engine->Shutdown(); engine.Reset(); }
        bytes.Reset(); stream.Reset(); manager.Reset(); notify.Reset();
        if (started) { MFShutdown(); started = false; } if (mf) { FreeLibrary(mf); mf = nullptr; }
    }
    ~MediaPreview() { shutdown(); }
    std::shared_ptr<PreviewPixels> poll(PreviewSnapshot& state, uint64_t revision) {
        if (notify->error) throw cymcp::Error("UnsupportedMediaFormat", "UnsupportedMediaFormat");
        state.ready = engine->GetReadyState() >= MF_MEDIA_ENGINE_READY_HAVE_CURRENT_DATA;
        state.loading = !state.ready;
        state.playing = !engine->IsPaused() && !engine->IsEnded();
        state.position = std::isfinite(engine->GetCurrentTime()) ? engine->GetCurrentTime() : 0;
        state.duration = std::isfinite(engine->GetDuration()) ? engine->GetDuration() : 0;
        state.volume = static_cast<float>(engine->GetVolume()); state.muted = engine->GetMuted() != FALSE;
        DWORD w = 0, h = 0;
        if (engine->HasVideo() && SUCCEEDED(engine->GetNativeVideoSize(&w, &h)) && w && h) {
            if (w > 16384 || h > 16384 || uint64_t(w) * h > 64000000) throw cymcp::Error("PreviewTooLarge", "PreviewTooLarge");
            const auto scale = std::min(1.0, 1280.0 / std::max(w, h));
            gpu.resize(std::max(1, int(w * scale)), std::max(1, int(h * scale)));
            LONGLONG pts = 0;
            if (engine->OnVideoStreamTick(&pts) == S_OK || (state.ready && !state.frame)) {
                RECT rect{0, 0, gpu.width, gpu.height}; MFARGB color{0, 0, 0, 255};
                checked(engine->TransferVideoFrame(gpu.target.Get(), nullptr, &rect, &color), "VideoFrameUnavailable");
                return gpu.pixels(revision);
            }
        }
        return {};
    }
};
}
bool is_mesh_preview(const std::string& name) { const auto ext = extension(name); return ext == "glb" || ext == "obj" || ext == "stl"; }
std::string preview_mime(const std::string& name) {
    static const std::map<std::string, std::string> types{{"glb", "model/gltf-binary"}, {"obj", "model/obj"}, {"stl", "model/stl"}, {"mp4", "video/mp4"}, {"m4v", "video/mp4"}, {"mov", "video/quicktime"}, {"avi", "video/x-msvideo"}, {"webm", "video/webm"}, {"wmv", "video/x-ms-wmv"}, {"m4a", "audio/mp4"}, {"aac", "audio/aac"}, {"wma", "audio/x-ms-wma"}, {"ogg", "audio/ogg"}, {"oga", "audio/ogg"}, {"opus", "audio/ogg"}, {"flac", "audio/flac"}};
    const auto found = types.find(extension(name)); return found == types.end() ? "" : found->second;
}
bool is_media_preview(const std::string& name, const std::string& mime) {
    const auto ext = extension(name);
    // Containers only; never hand playlists, URLs or scripts to the OS resolver.
    static const std::set<std::string> containers{"wav", "mp3", "mp4", "m4v", "m4a", "aac", "wma", "wmv", "avi", "mov", "webm", "ogg", "oga", "flac", "opus"};
    return containers.contains(ext) && (mime.rfind("audio/", 0) == 0 || mime.rfind("video/", 0) == 0 || mime == "application/octet-stream");
}
PreviewDevice::PreviewDevice() {
    D3D_FEATURE_LEVEL level{};
    for (auto driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        const auto hr = D3D11CreateDevice(nullptr, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, &device, &level, &context);
        if (SUCCEEDED(hr)) break;
    }
    if (!device) throw cymcp::Error("PreviewDeviceUnavailable", "PreviewDeviceUnavailable");
    ComPtr<ID3D10Multithread> threads; if (SUCCEEDED(context.As(&threads))) threads->SetMultithreadProtected(TRUE);
}
void PreviewDevice::resize(int w, int h) {
    if (width == w && height == h) return;
    if (w < 1 || h < 1 || w > 2048 || h > 2048) throw cymcp::Error("PreviewTooLarge", "PreviewTooLarge");
    D3D11_TEXTURE2D_DESC desc{}; desc.Width = w; desc.Height = h; desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    target.Reset(); staging.Reset(); checked(device->CreateTexture2D(&desc, nullptr, &target), "PreviewDeviceUnavailable");
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    checked(device->CreateTexture2D(&desc, nullptr, &staging), "PreviewDeviceUnavailable"); width = w; height = h;
}
std::shared_ptr<PreviewPixels> PreviewDevice::pixels(uint64_t revision) {
    context->CopyResource(staging.Get(), target.Get()); D3D11_MAPPED_SUBRESOURCE mapped{};
    checked(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "PreviewFrameUnavailable");
    auto frame = std::make_shared<PreviewPixels>(); frame->width = width; frame->height = height; frame->revision = revision;
    try { frame->rgba.resize(size_t(width) * height * 4);
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            const auto* source = static_cast<const unsigned char*>(mapped.pData) + size_t(y) * mapped.RowPitch + x * 4;
            auto* out = frame->rgba.data() + (size_t(y) * width + x) * 4;
            out[0] = source[2]; out[1] = source[1]; out[2] = source[0]; out[3] = source[3];
        }
    } catch (...) { context->Unmap(staging.Get(), 0); throw; }
    context->Unmap(staging.Get(), 0); return frame;
}
struct PreviewSession::Impl {
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::atomic_bool stop{false};
    PreviewSnapshot state;
    PreviewCamera camera;
    bool camera_dirty = true;
    std::optional<bool> play_command, mute_command;
    std::optional<float> volume_command;
    std::optional<double> seek_command;
    std::thread worker;
    explicit Impl(PreviewSource source) {
        if (!source.bytes || source.bytes->empty() || source.bytes->size() > 32 * 1024 * 1024) throw cymcp::Error("PreviewTooLarge", "PreviewTooLarge");
        state.kind = is_mesh_preview(source.name) ? "mesh" : is_media_preview(source.name, source.mime) ? "media" : "unsupported";
        if (state.kind == "unsupported") throw cymcp::Error("UnsupportedPreview", "UnsupportedPreview");
        worker = std::thread([this, source = std::move(source)] {
            try {
                Apartment apartment; PreviewDevice gpu;
                std::unique_ptr<MediaPreview> media; std::unique_ptr<MeshPreview> mesh;
                if (state.kind == "mesh") {
                    mesh = std::make_unique<MeshPreview>(gpu, source, stop);
                    std::lock_guard lock(mutex); state.loading = false; state.ready = true; state.triangles = mesh->triangles();
                } else media = std::make_unique<MediaPreview>(gpu, source);
                uint64_t revision = 0; auto start = cymcp::Clock::now();
                while (!stop) {
                    PreviewSnapshot next; PreviewCamera view; bool render = false;
                    std::optional<bool> play, mute; std::optional<float> volume; std::optional<double> seek;
                    { std::lock_guard lock(mutex); next = state; view = camera; render = camera_dirty; camera_dirty = false;
                      play = std::exchange(play_command, {}); seek = std::exchange(seek_command, {}); volume = std::exchange(volume_command, {}); mute = std::exchange(mute_command, {});
                    }
                    // OS calls never hold the snapshot mutex used by the editor thread.
                    if (media) {
                        if (mute) checked(media->engine->SetMuted(*mute), "MediaVolumeFailed");
                        if (volume) checked(media->engine->SetVolume(*volume), "MediaVolumeFailed");
                        if (play) { if (*play) { if (media->engine->IsEnded()) checked(media->engine->SetCurrentTime(0), "MediaSeekFailed"); checked(media->engine->Play(), "MediaPlaybackFailed"); } else checked(media->engine->Pause(), "MediaPlaybackFailed"); }
                        if (seek) checked(media->engine->SetCurrentTime(*seek), "MediaSeekFailed");
                    }
                    if (mesh && render) next.frame = mesh->render(view, ++revision);
                    if (media) { if (auto frame = media->poll(next, ++revision)) next.frame = std::move(frame); if (next.loading && cymcp::Clock::now() - start > std::chrono::seconds(20)) throw cymcp::Error("MediaOpenTimedOut", "MediaOpenTimedOut"); }
                    { std::unique_lock lock(mutex); state = std::move(next); wake.wait_for(lock, std::chrono::milliseconds(16), [this] { return stop || camera_dirty || play_command.has_value() || seek_command.has_value() || volume_command.has_value() || mute_command.has_value(); }); }
                }
            } catch (const cymcp::Error& e) { std::lock_guard lock(mutex); state.error = e.code; state.loading = state.playing = false; state.ready = false; }
              catch (...) { std::lock_guard lock(mutex); state.error = "PreviewFailed"; state.loading = state.playing = false; state.ready = false; }
        });
    }
    ~Impl() { stop = true; wake.notify_all(); if (worker.joinable()) worker.join(); }
};
PreviewSession::PreviewSession(PreviewSource source) : impl_(std::make_unique<Impl>(std::move(source))) {}
PreviewSession::~PreviewSession() = default;
PreviewSnapshot PreviewSession::snapshot() const { std::lock_guard lock(impl_->mutex); return impl_->state; }
void PreviewSession::play(bool v) { std::lock_guard lock(impl_->mutex); impl_->play_command = v; impl_->wake.notify_all(); }
void PreviewSession::seek(double v) { if (!std::isfinite(v)) return; std::lock_guard lock(impl_->mutex); impl_->seek_command = std::clamp(v, 0., std::max(0., impl_->state.duration)); impl_->wake.notify_all(); }
void PreviewSession::volume(float v) { if (!std::isfinite(v)) return; std::lock_guard lock(impl_->mutex); impl_->volume_command = std::clamp(v, 0.f, 1.f); impl_->wake.notify_all(); }
void PreviewSession::mute(bool v) { std::lock_guard lock(impl_->mutex); impl_->mute_command = v; impl_->wake.notify_all(); }
void PreviewSession::camera(PreviewCamera v) { if (!std::isfinite(v.orbit.distance) || !std::isfinite(v.orbit.yaw) || !std::isfinite(v.orbit.pitch) || !std::isfinite(v.orbit.target.x) || !std::isfinite(v.orbit.target.y) || !std::isfinite(v.orbit.target.z)) return; std::lock_guard lock(impl_->mutex); impl_->camera = v; impl_->camera_dirty = true; impl_->wake.notify_all(); }
void PreviewSession::close() noexcept { impl_->stop = true; impl_->wake.notify_all(); }
} // namespace cyue
