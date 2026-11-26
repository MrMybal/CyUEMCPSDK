#pragma once
// Linux host services for the unmodified SDK application. SDL supplies dialogs,
// clipboard and software attachment textures; Slate owns the window and GPU.
#include "Platform.h"
#include "dialogs_sdl.hpp"
#include <cymcp/process.hpp>
#include <cymcp/performance.hpp>
#include <dlfcn.h>
#include <spawn.h>
#include <sys/wait.h>
#include <deque>
#include <cstring>
#include <cerrno>

extern char** environ;
namespace cyue::linux_host {
inline std::mutex retirement_mutex;
inline std::deque<std::function<void()>> retirements;
inline void retire(std::function<void()> callback) {
    std::lock_guard lock(retirement_mutex); retirements.push_back(std::move(callback));
}
inline void drain() {
    std::deque<std::function<void()>> pending;
    { std::lock_guard lock(retirement_mutex); pending.swap(retirements); }
    for (auto& callback : pending) callback();
}
struct Pixels { int width, height; std::vector<unsigned char> rgba; };
inline std::map<SDL_Texture*, std::shared_ptr<Pixels>> images;
inline SDL_Texture* create_texture(SDL_Renderer* renderer, SDL_Surface* surface) {
    auto* texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (!texture) return nullptr;
    auto* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    if (!rgba) { SDL_DestroyTexture(texture); return nullptr; }
    auto pixels = std::make_shared<Pixels>(); pixels->width = rgba->w; pixels->height = rgba->h;
    pixels->rgba.resize(size_t(rgba->w) * rgba->h * 4);
    for (int y = 0; y < rgba->h; ++y)
        std::memcpy(pixels->rgba.data() + size_t(y) * rgba->w * 4,
            static_cast<unsigned char*>(rgba->pixels) + y * rgba->pitch, size_t(rgba->w) * 4);
    SDL_DestroySurface(rgba); images.emplace(texture, std::move(pixels)); return texture;
}
inline void destroy_texture(SDL_Texture* texture) {
    // App retirement joins provider work off-thread. SDL resources must instead
    // be released on the editor thread, before their owning software renderer.
    retire([texture] { images.erase(texture); SDL_DestroyTexture(texture); });
}
inline void ensure_device() {
    struct Video {
        Video() { if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) throw cymcp::Error("GraphicsUnavailable", SDL_GetError()); }
        ~Video() { drain(); SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    };
    static Video video;
    drain(); SDL_PumpEvents();
}
struct Owner {
    chat_example::FileDialogs dialogs;
    SDL_Surface* surface = nullptr;
    SDL_Renderer* renderer = nullptr;
    Owner() {
        surface = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
        if (surface) renderer = SDL_CreateSoftwareRenderer(surface);
        if (!renderer) { SDL_DestroySurface(surface); throw cymcp::Error("GraphicsUnavailable", SDL_GetError()); }
    }
    ~Owner() { auto* r = renderer; auto* s = surface; retire([r, s] { SDL_DestroyRenderer(r); SDL_DestroySurface(s); }); }
};
inline thread_local Owner* active = nullptr;
struct Scope {
    Owner* previous;
    explicit Scope(Owner* owner) : previous(active) { active = owner; }
    ~Scope() { active = previous; }
};
}

namespace {
using namespace cymcp;
using NativeWindow = SDL_Window*;
using NativeRenderer = SDL_Renderer*;
template<class Callback> void request_files(SDL_Window*, Callback&& callback, bool executable = false) {
    cyue::linux_host::active->dialogs.choose(nullptr, false, !executable, {}, std::forward<Callback>(callback));
}
template<class Callback> void request_save_file(SDL_Window*, const std::string& name, Callback&& callback) {
    cyue::linux_host::active->dialogs.choose(nullptr, true, false, name, std::forward<Callback>(callback));
}
std::filesystem::path application_data_folder() {
    if (const auto* data = std::getenv("XDG_DATA_HOME"); data && *data) return std::filesystem::u8path(data);
    if (const auto* home = std::getenv("HOME"); home && *home) return std::filesystem::u8path(home) / ".local/share";
    return std::filesystem::temp_directory_path();
}
std::filesystem::path current_executable() {
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void*>(&current_executable), &info) || !info.dli_fname)
        throw Error("FileError", "Cannot locate the native SDK library");
    return std::filesystem::absolute(info.dli_fname);
}
void open_native(const std::string& target) {
    if (!SDL_OpenURL(target.c_str())) throw Error("FileError", "Cannot open file or link");
}
void open_native(const std::filesystem::path& target) { open_native(chat_example::file_url(target)); }
void open_console(const ProcessOptions& process) {
    auto terminal = find_executable("x-terminal-emulator");
    if (terminal.empty()) terminal = find_executable("xterm");
    if (terminal.empty()) throw Error("ProcessError", "Install a terminal emulator to open provider sign-in");
    std::vector<std::string> arguments{path_utf8(terminal), "-e", path_utf8(process.executable)};
    arguments.insert(arguments.end(), process.arguments.begin(), process.arguments.end());
    std::map<std::string, std::string> environment;
    for (auto at = environ; at && *at; ++at) {
        const std::string entry(*at); const auto equal = entry.find('=');
        if (equal != entry.npos) environment[entry.substr(0, equal)] = entry.substr(equal + 1);
    }
    for (const auto& [key, value] : process.environment) environment[key] = value;
    std::vector<std::string> entries;
    for (const auto& [key, value] : environment) entries.push_back(key + "=" + value);
    std::vector<char*> argv, env;
    for (auto& argument : arguments) argv.push_back(argument.data()); argv.push_back(nullptr);
    for (auto& entry : entries) env.push_back(entry.data()); env.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) throw Error("ProcessError", "Cannot prepare provider sign-in");
    struct Cleanup { posix_spawn_file_actions_t* actions; ~Cleanup() { posix_spawn_file_actions_destroy(actions); } } cleanup{&actions};
    if (!process.cwd.empty() && posix_spawn_file_actions_addchdir_np(&actions, process.cwd.c_str()) != 0)
        throw Error("ProcessError", "Cannot select provider working directory");
    pid_t child = -1;
    if (posix_spawn(&child, terminal.c_str(), &actions, nullptr, argv.data(), env.data()) != 0)
        throw Error("ProcessError", "Cannot open the provider sign-in console");
    std::thread([child] { while (waitpid(child, nullptr, 0) < 0 && errno == EINTR) {} }).detach();
}
}
