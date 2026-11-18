#pragma once
#include <cymcp/core.hpp>
#include <cyui/modules/Media.h>
#include <cyui/modules/Viewport.h>
namespace cyue {
struct PreviewSource {
    std::string name, mime;
    std::shared_ptr<const std::vector<unsigned char>> bytes;
    std::shared_ptr<const cymcp::Json> content;
};
struct PreviewPixels { int width = 0, height = 0; std::vector<unsigned char> rgba; uint64_t revision = 0; };
struct PreviewSnapshot {
    std::string kind, error;
    bool loading = true, ready = false, playing = false, muted = false;
    double position = 0, duration = 0;
    float volume = 1;
    uint64_t triangles = 0;
    std::shared_ptr<const PreviewPixels> frame;
};
struct PreviewCamera {
    cyui::OrbitCamera orbit;
    int light = 0, width = 640, height = 360;
    uint32_t background = 0xff202020;
};
// Host adapter only. CyUI supplies the actual player and viewport controls.
// All decoding, file parsing, COM and rendering stay on an owned worker.
class PreviewSession {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit PreviewSession(PreviewSource);
    ~PreviewSession();
    PreviewSession(const PreviewSession&) = delete;
    PreviewSession& operator=(const PreviewSession&) = delete;
    PreviewSnapshot snapshot() const;
    void play(bool);
    void seek(double);
    void volume(float);
    void mute(bool);
    void camera(PreviewCamera);
    void close() noexcept;
};
bool is_media_preview(const std::string& name, const std::string& mime);
bool is_mesh_preview(const std::string& name);
std::string preview_mime(const std::string& name);
} // namespace cyue
