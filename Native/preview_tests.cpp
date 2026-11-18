#include "preview.hpp"
#include "preview_fixtures.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include <fstream>
using namespace cyue;
using namespace cymcp;
void require(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
PreviewSource source(std::string name, std::string mime, const std::string& text) { return {std::move(name), std::move(mime), std::make_shared<const std::vector<unsigned char>>(text.begin(), text.end())}; }
PreviewSnapshot ready(PreviewSession& preview, bool pixels) {
    for (int n = 0; n < 1000; ++n) { auto state = preview.snapshot(); if (!state.error.empty()) throw std::runtime_error(state.error); if (state.ready && (!pixels || state.frame)) return state; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    throw std::runtime_error("Preview did not become ready");
}
uint64_t hash(const PreviewSnapshot& snapshot) { uint64_t h = 1469598103934665603ull; for (auto v : snapshot.frame->rgba) h = (h ^ v) * 1099511628211ull; return h; }
PreviewSource file_source(const std::filesystem::path& path, std::string mime) {
    std::ifstream input(path, std::ios::binary); std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)), {});
    return {path.filename().string(), std::move(mime), std::make_shared<const std::vector<unsigned char>>(std::move(bytes))};
}
int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--export") { write_preview_fixtures(std::filesystem::u8path(argv[2])); return 0; }
        const auto directory = std::filesystem::temp_directory_path() / ("cyue-preview-tests-" + random_token(16));
        struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ignored; std::filesystem::remove_all(path, ignored); } } cleanup{directory};
        write_preview_fixtures(directory);
        const auto obj = source("triangle.obj", "application/octet-stream", "mtllib should-never-be-read.mtl\nv -1 -1 0\nv 1 -1 0\nv 0 1 0\nf 1 2 3\n");
        PreviewSession mesh(obj); auto initial = ready(mesh, true); require(initial.triangles == 1, "OBJ triangle import");
        const auto first = hash(initial);
        PreviewCamera camera; camera.orbit.distance = 3; camera.orbit.yaw = 1.; camera.light = 1; mesh.camera(camera);
        PreviewSnapshot changed;
        for (int n = 0; n < 200; ++n) { changed = ready(mesh, true); if (changed.frame->revision > initial.frame->revision) break; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
        require(hash(changed) != first, "Orbit and light changes render different pixels");
        camera.light = 2; camera.orbit.target.x = .2; camera.orbit.distance = 2; mesh.camera(camera);
        const auto stl = source("triangle.stl", "application/octet-stream", "solid t\nfacet normal 0 0 1\nouter loop\nvertex -1 -1 0\nvertex 1 -1 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid t\n");
        PreviewSession model(stl); require(ready(model, true).triangles == 1, "STL import");
        PreviewSession invalid(source("bad.glb", "application/octet-stream", "bad"));
        for (int n = 0; n < 200 && invalid.snapshot().error.empty(); ++n) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        require(invalid.snapshot().error == "InvalidModel", "Malformed model is rejected");
        PreviewSession glb(file_source(directory / "cube.glb", "model/gltf-binary"));
        require(ready(glb, true).triangles == 12, "Self-contained textured GLB import and rendering");
        PreviewSession external(file_source(directory / "external.glb", "model/gltf-binary"));
        for (int n = 0; n < 200 && external.snapshot().error.empty(); ++n) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        require(external.snapshot().error == "ExternalModelResourceBlocked", "GLB external resource URIs are rejected before import");
        PreviewSession playlist(source("playlist.mp4", "video/mp4", "#EXTM3U\nhttps://example.invalid/never-fetch.mp4\n"));
        for (int n = 0; n < 200 && playlist.snapshot().error.empty(); ++n) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        require(playlist.snapshot().error == "UnsupportedMediaFormat", "Renamed playlists are rejected before the OS resolver");
        auto wav = file_source(directory / "tone.wav", "audio/wav");
        PreviewSession audio(wav); audio.mute(true); audio.volume(0); auto state = ready(audio, false);
        require(state.duration > 1.9 && state.duration < 2.1, "Real native audio duration");
        audio.play(true); std::this_thread::sleep_for(std::chrono::milliseconds(200)); state = audio.snapshot();
        require(state.position > .05 && state.playing && state.muted, "Muted native audio actually advances");
        audio.play(false); audio.seek(1.); std::this_thread::sleep_for(std::chrono::milliseconds(200)); state = audio.snapshot();
        require(!state.playing && std::abs(state.position - 1.) < .15, "Pause and seek are effective");
        PreviewSession video(file_source(directory / "motion.mp4", "video/mp4")); video.mute(true);
        auto still = ready(video, true); require(still.duration > 2.9 && still.duration < 3.1 && still.frame->width == 320 && still.frame->height == 180, "MP4 metadata and paused first frame");
        const auto before = hash(still); video.play(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(450)); state = video.snapshot();
        require(state.playing && state.position > .1 && state.frame->revision > still.frame->revision && hash(state) != before, "Real MP4 decode advances texture and clock");
        const auto before_seek = state;
        video.play(false); video.seek(1.5); std::this_thread::sleep_for(std::chrono::milliseconds(250)); state = video.snapshot();
        require(!state.playing && std::abs(state.position - 1.5) < .15 && state.frame->revision > before_seek.frame->revision && hash(state) != hash(before_seek), "Video paused seek updates the frame");
        video.close(); glb.close(); external.close();
        audio.close(); mesh.close(); model.close();
        std::cout << "Native GLB/OBJ/STL rendering, audio/video playback and isolation passed\n"; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
