#include "chatlab_adapter.hpp"
#ifdef _WIN32
#include <windows.h>
#include <d3d10_1.h>
#include <d3d11.h>
#include <wrl/client.h>
#endif
#include <cyui/modules/DocumentViews.h>
#include <imgui_internal.h>
// Parse SDK headers before substituting the two application-domain adapters.
#include "commands.hpp"
#include "demo_provider.hpp"
#include "exercise.hpp"
#include "help.hpp"
#include "journal.hpp"
#ifndef _WIN32
#include "linux_host.hpp"
// Keep the SDK's attachment decoding/cache/viewer unchanged. Record software
// texture pixels for Slate and defer SDL destruction to the editor thread.
#define SDL_CreateTextureFromSurface cyue::linux_host::create_texture
#define SDL_DestroyTexture cyue::linux_host::destroy_texture
#endif
#include "attachments.hpp"
#ifndef _WIN32
#undef SDL_CreateTextureFromSurface
#undef SDL_DestroyTexture
#endif
#include "clipboard.hpp"
#define draw_local_mcp draw_sdk_local_mcp
#include "workspace_ui.hpp"
#undef draw_local_mcp
namespace chat_example {
template<class App> void draw_local_mcp(App& app) {
    draw_sdk_local_mcp(app);
    if (!cyui::beginSection(cyui::trLabel("Unreal mutation permission").c_str(), false)) return;
    bool writes = app.commands.changes_allowed();
    if (cyui::toggleSwitch(cyui::trLabel("Allow controlled Unreal edits and trusted Python").c_str(), &writes))
        app.commands.allow_changes(writes);
    cyui::endSection();
}
}
#ifdef _WIN32
DWORD WINAPI CyUEWorkspaceModuleName(HMODULE module, LPWSTR path, DWORD size) {
    if (!module) GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&CyUEWorkspaceModuleName), &module);
    return GetModuleFileNameW(module, path, size);
}
// Slate owns file drops and native window user data. In particular, SDK retirement
// runs off-thread and must not synchronously manipulate an Unreal/UI-thread HWND.
void WINAPI CyUEWorkspaceAcceptDrops(HWND, BOOL) {}
LONG_PTR WINAPI CyUEWorkspaceWindowData(HWND, int, LONG_PTR) { return 0; }
#endif
// Compile the installed Chat Lab App/UI verbatim, without copying or patching it.
// Its standalone window/entry point is never started; Slate owns our host window.
#define ChatController cyue::UnrealChatController
#define Commands UnrealCommands
#ifdef _WIN32
#define GetModuleFileNameW CyUEWorkspaceModuleName
#define DragAcceptFiles CyUEWorkspaceAcceptDrops
#define SetWindowLongPtrW CyUEWorkspaceWindowData
#define wWinMain CyUEUnusedSDKStandaloneMain
#include CYUE_CHAT_LAB_SOURCE
#undef wWinMain
#undef SetWindowLongPtrW
#undef DragAcceptFiles
#undef GetModuleFileNameW
#else
#include CYUE_CHAT_LAB_SOURCE
#endif
#undef Commands
#undef ChatController

namespace cyue {
namespace {
struct ContextScope {
    ImGuiContext* previous;
    explicit ContextScope(ImGuiContext* value) : previous(ImGui::GetCurrentContext()) { ImGui::SetCurrentContext(value); }
    ~ContextScope() { ImGui::SetCurrentContext(previous); }
};
void ensure_device() {
#ifdef _WIN32
    if (device) return;
    D3D_FEATURE_LEVEL level{};
    for (auto driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
        if (SUCCEEDED(D3D11CreateDevice(nullptr, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
            D3D11_SDK_VERSION, &device, &level, &renderer))) break;
    if (!device) throw Error("GraphicsUnavailable", "Cannot create the SDK attachment texture device");
    Microsoft::WRL::ComPtr<ID3D10Multithread> threads;
    if (SUCCEEDED(renderer.As(&threads))) threads->SetMultithreadProtected(TRUE);
#else
    linux_host::ensure_device();
#endif
}
void host_translations() {
    ::translations(); chat_example::workspace_translations();
    cyui::registerTranslations("en", {{"Counter", "Registered Unreal operations"},
        {"AI may use app commands", "AI may use Unreal tools"}, {"Allow all actions", "Allow project file editing"},
        {"Counter changes are blocked by this profile.", "This profile requires explicit permission for Unreal edits."}});
    cyui::registerTranslations("fr", {{"Counter", "Opérations Unreal enregistrées"},
        {"AI may use app commands", "Autoriser les outils Unreal"}, {"Allow all actions", "Autoriser la modification des fichiers du projet"},
        {"Counter changes are blocked by this profile.", "Ce profil exige une autorisation explicite pour modifier Unreal."},
        {"Unreal mutation permission", "Autorisation de modification Unreal"},
        {"Allow controlled Unreal edits and trusted Python", "Autoriser les modifications contrôlées et le Python de confiance"},
        {"Capture active Unreal editor", "Capturer l’éditeur Unreal actif"}});
}
std::string clipboard_text;
const char* host_get_clipboard(ImGuiContext*) {
    clipboard_text.clear();
#ifdef _WIN32
    if (OpenClipboard(nullptr)) {
        if (auto value = GetClipboardData(CF_UNICODETEXT)) if (auto* data = static_cast<const wchar_t*>(GlobalLock(value))) {
            const auto length = WideCharToMultiByte(CP_UTF8, 0, data, -1, nullptr, 0, nullptr, nullptr);
            if (length > 0) { clipboard_text.resize(length); WideCharToMultiByte(CP_UTF8, 0, data, -1, clipboard_text.data(), length, nullptr, nullptr); clipboard_text.pop_back(); }
            GlobalUnlock(value);
        }
        CloseClipboard();
    }
#else
    if (auto* text = SDL_GetClipboardText()) { clipboard_text = text; SDL_free(text); }
#endif
    return clipboard_text.c_str();
}
void host_set_clipboard(ImGuiContext*, const char* text) {
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) return;
    const auto length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (auto memory = GlobalAlloc(GMEM_MOVEABLE, size_t(length) * sizeof(wchar_t))) {
        if (auto* data = static_cast<wchar_t*>(GlobalLock(memory))) {
            MultiByteToWideChar(CP_UTF8, 0, text, -1, data, length); GlobalUnlock(memory); EmptyClipboard();
            if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
        } else GlobalFree(memory);
    }
    CloseClipboard();
#else
    SDL_SetClipboardText(text);
#endif
}
}
struct View {
    struct Entry {
        std::shared_ptr<WorkspaceBinding> binding;
        std::unique_ptr<::App> app;
#ifdef _WIN32
        HWND owner = nullptr;
#else
        linux_host::Owner owner;
#endif
        std::string pending;
        std::vector<std::filesystem::path> pending_files, staged;
        uint64_t id;
        Entry(Service& service, uint64_t number, const Json& context, std::string profile) : binding(std::make_shared<WorkspaceBinding>(service)), id(number) {
            binding->context = context;
#ifdef _WIN32
            // Own the dialog HWND: the SDK destructor must not clear Unreal's GWLP_USERDATA.
            owner = CreateWindowExW(0, L"STATIC", L"CyUE SDK dialogs", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!owner) throw Error("WindowUnavailable", "Cannot initialize SDK dialogs");
            constructing_workspace = binding;
            try { app = std::make_unique<::App>(owner, device.Get()); } catch (...) { constructing_workspace.reset(); DestroyWindow(owner); throw; }
#else
            linux_host::Scope scope(&owner);
            constructing_workspace = binding;
            try { app = std::make_unique<::App>(nullptr, owner.renderer); } catch (...) { constructing_workspace.reset(); throw; }
#endif
            constructing_workspace.reset();
            assign(app->history_folder, path_utf8(service.root / "history")); assign(app->history_id, binding->captures->id); app->save_history = true;
            assign(app->cwd, path_utf8(service.project));
#ifdef CYMCP_CHAT_HAS_LOCAL
            app->dependency_cache = service.root / "dependencies";
#endif
            app->start_diagnostics(service.root / "logs" / ("chat-" + random_token(16) + ".log"));
            auto profiles = service.command({{"action", "profiles"}});
            const auto p = profile.empty() ? profiles.front() : service.profile(profile);
            const std::string provider = p.at("provider"); app->apply_defaults(provider);
            assign(app->model, p.value("model", std::string())); assign(app->executable, p.value("executable", std::string()));
            assign(app->key_env, p.value("api_key_env", std::string())); assign(app->arguments, p.value("arguments", Json::array()).dump());
            auto settings = p.value("settings", Json::object()); settings.erase("allow_all_actions"); assign(app->settings, settings.dump());
            assign(app->endpoint, settings.value("base_url", std::string())); assign(app->cwd, path_utf8(service.project));
            app->allow_all = p.value("access", "read-only") == "workspace-write"; binding->editing = app->allow_all;
            app->app_tools = p.value("unreal_tools", false); app->automatic = p.value("startup", false);
            if (context.contains("automatic")) app->automatic = context.at("automatic");
            if (app->automatic) app->detect_connections(true);
        }
        ~Entry() {
            app.reset();
#ifdef _WIN32
            if (owner) PostMessageW(owner, WM_CLOSE, 0, 0);
#endif
            binding->retire(binding->captures);
        }
        void poll() {
#ifndef _WIN32
            linux_host::Scope scope(&owner);
            try { owner.dialogs.poll(); } catch (...) { app->action([] { throw; }); }
#endif
            app->chat.poll(); app->poll_discovery(); app->sync_diagnostics(); binding->editing = app->allow_all;
            if (!pending.empty() || !pending_files.empty()) {
                const auto& state = app->chat.state();
                if (!state.busy && state.connected) { app->chat.send(std::move(pending), std::move(pending_files)); pending.clear(); pending_files.clear(); app->panel.set_draft(""); }
                else if (!state.busy && !state.error_code.empty()) { pending.clear(); pending_files.clear(); }
            }
            const auto& state = app->chat.state(); const auto& queued = app->panel.pending_attachments();
            if (!state.busy && (state.phase == "ready" || state.phase == "failed" || state.phase == "interrupted"))
                for (auto it = staged.begin(); it != staged.end();) {
                    if (std::find(queued.begin(), queued.end(), *it) != queued.end()) { ++it; continue; }
                    std::error_code error; std::filesystem::remove(*it, error);
                    if (error) ++it; else it = staged.erase(it);
                }
        }
        void send(const Json& request) {
            pending = request.value("text", ""); if (request.contains("files")) for (const auto& file : request.at("files")) pending_files.push_back(std::filesystem::u8path(file.get<std::string>()));
            if (!app->chat.state().busy && !app->chat.state().connected) app->connect(); poll();
        }
    };
    struct Texture {
#ifdef _WIN32
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> resource;
#else
        std::shared_ptr<linux_host::Pixels> resource;
#endif
        uint64_t used = 0;
    };
    Service& service;
    ImGuiContext* imgui = nullptr;
    Json context, events = Json::array(), last_capture = Json::object(), capture_control = Json::object();
    const bool has_plugin_icon;
    std::vector<std::unique_ptr<Entry>> entries;
    std::map<uint64_t, Texture> textures;
    std::set<uint64_t> font_textures;
    uint64_t selected = 0, next_id = 1, frame_number = 0;
    std::vector<CyNativeVertex> vertices;
    std::vector<uint32_t> indices;
    explicit View(Service& owner, Json host) : service(owner), context(std::move(host)), has_plugin_icon(context.value("plugin_icon", false)) {
        ensure_device(); auto* previous = ImGui::GetCurrentContext(); imgui = ImGui::CreateContext(); ImGui::SetCurrentContext(previous); ContextScope scope(imgui);
        auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures; io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::GetPlatformIO().Platform_GetClipboardTextFn = host_get_clipboard; ImGui::GetPlatformIO().Platform_SetClipboardTextFn = host_set_clipboard;
        cyui::Config config; config.themeKey = "mid-grey"; config.density = cyui::Density::comfortable; cyui::apply(config); cyui::loadFonts(); host_translations();
        add(context.value("profile", std::string()));
    }
    ~View() {
        for (auto& entry : entries) { entry->app->chat.cancel(); entry->app->discovery_cancel.cancel(); auto retired = std::shared_ptr<Entry>(entry.release()); service.cleanup.post([retired] {}); }
        entries.clear(); ContextScope scope(imgui); ImGui::DestroyContext(imgui);
    }
    Entry& current() { for (auto& value : entries) if (value->id == selected) return *value; throw Error("ConversationInvalid", "Unknown conversation"); }
    void add(const std::string& profile) { auto entry = std::make_unique<Entry>(service, next_id++, context, profile); selected = entry->id; entries.push_back(std::move(entry)); }
    void poll() {
#ifndef _WIN32
        linux_host::drain(); SDL_PumpEvents();
#endif
        for (auto& entry : entries) entry->poll();
    }
    Json state() {
        const auto& entry = current(); const auto& app = *entry.app; const auto& s = app.chat.state(); Json messages = Json::array(), files = Json::array();
        for (const auto& m : s.messages) { Json attachments = Json::array(); for (const auto& f : m.attachments) attachments.push_back({{"id", f.id}, {"name", f.name}}); messages.push_back({{"id", m.id}, {"role", m.role}, {"text", m.markdown}, {"error", m.error_code}, {"error_message", m.error_message}, {"attachments", attachments}}); }
        for (const auto& p : app.panel.pending_attachments()) files.push_back(path_utf8(p));
        return {{"chat", entry.id}, {"count", entries.size()}, {"phase", s.phase}, {"busy", s.busy}, {"connected", s.connected}, {"model", s.model}, {"session", s.session_id}, {"error", s.error_code}, {"error_message", s.error_message}, {"messages", messages}, {"draft", app.panel.draft()}, {"page", app.page}, {"provider", app.provider_id}, {"attachments", files}, {"upstream_workspace", true}, {"image_textures", textures.size()}};
    }
    Json command(const Json& j) {
        const auto action = j.at("action").get<std::string>(); poll(); auto& entry = current(); auto& app = *entry.app;
#ifndef _WIN32
        linux_host::Scope scope(&entry.owner);
#endif
        if (action == "context") { context = j.at("context"); for (auto& c : entries) { std::lock_guard lock(c->binding->mutex); c->binding->context = context; } }
        else if (action == "new_chat") add(j.value("profile", std::string()));
        else if (action == "select_chat") { selected = j.at("id"); current(); }
        else if (action == "close_chat") {
            const auto id = j.at("id").get<uint64_t>(); for (auto it = entries.begin(); it != entries.end(); ++it) if ((*it)->id == id) { (*it)->app->chat.cancel(); auto retired = std::shared_ptr<Entry>(it->release()); entries.erase(it); service.cleanup.post([retired] {}); break; }
            if (entries.empty()) add({}); else selected = entries.front()->id;
        }
        else if (action == "events") { auto result = events; events = Json::array(); return {{"events", result}}; }
        else if (action == "send") entry.send(j);
        else if (action == "cancel") app.chat.cancel();
        else if (action == "draft") app.panel.set_draft(j.at("text"));
        else if (action == "attach") {
            std::vector<std::filesystem::path> paths; for (const auto& file : j.at("files")) paths.push_back(std::filesystem::u8path(file.get<std::string>()));
            if (j.value("temporary", false)) {
                const auto owned = std::filesystem::weakly_canonical(entry.binding->captures->workspace / "captures");
                for (const auto& path : paths) if (std::filesystem::weakly_canonical(path.parent_path()) != owned || std::filesystem::is_symlink(path))
                    throw Error("UnsafePath", "Only this conversation's staged captures can be temporary");
                entry.staged.insert(entry.staged.end(), paths.begin(), paths.end());
            }
            app.panel.add_attachments(std::move(paths));
        }
        else if (action == "asset") { std::lock_guard lock(entry.binding->mutex); entry.binding->references.push_back(j.at("reference")); }
        else if (action == "capture_directory") { auto path = entry.binding->captures->workspace / "captures"; private_directory(path); return {{"path", path_utf8(path)}}; }
        else if (action == "capture_info") { last_capture = j; last_capture.erase("action"); }
        else if (action == "capture_state") return last_capture;
        else if (action == "capture_control") return capture_control;
        else if (action == "capture") events.push_back({{"action", "captureEditor"}});
        else if (action == "capture_error") app.journal.add("error", "unreal", "capture", "CaptureUnavailable", j.value("message", "The active Unreal editor could not be captured."));
        else if (action == "settings") app.show_page(j.value("open", true) ? j.value("page", 1) : 0);
        else if (action == "detect") app.detect_connections(false);
        else if (action == "discovery_state") return {{"busy", app.discovery_task.valid()}, {"count", app.detected.size()}};
        else if (action == "provider") { app.select_provider(j.at("id")); app.automatic = false; }
        else if (action == "model") app.set_model(j.at("id"));
        else if (action == "connect") app.connect(j.value("restore", false));
        else if (action == "edit_message") app.chat.edit_message(j.at("id"), j.at("text"));
        else if (action == "delete_turn") app.chat.delete_turn(j.at("id"));
        else if (action == "preview_attachment") { const auto id = j.at("id").get<uint64_t>(); bool found = false; for (const auto& m : app.chat.state().messages) for (const auto& f : m.attachments) if (f.id == id) { app.attachment_host.open(f, false); found = true; } if (!found) throw Error("AttachmentUnavailable", "Unknown attachment"); }
        else if (action != "state") throw Error("Unsupported", "Unknown workspace action");
        return state();
    }
    void input(const Json& j) {
        auto& io = ImGui::GetIO(); const auto type = j.at("type").get<std::string>();
        if (type == "mouse") io.AddMousePosEvent(j.at("x"), j.at("y"));
        else if (type == "button") io.AddMouseButtonEvent(j.at("button"), j.at("down"));
        else if (type == "wheel") io.AddMouseWheelEvent(j.value("x", 0.f), j.value("y", 0.f));
        else if (type == "text") io.AddInputCharactersUTF8(j.at("text").get_ref<const std::string&>().c_str());
        else if (type == "focus") io.AddFocusEvent(j.at("focused"));
        else if (type == "key") {
            const std::map<std::string, ImGuiKey> keys{{"Enter", ImGuiKey_Enter}, {"Tab", ImGuiKey_Tab}, {"Escape", ImGuiKey_Escape}, {"BackSpace", ImGuiKey_Backspace}, {"Delete", ImGuiKey_Delete}, {"Left", ImGuiKey_LeftArrow}, {"Right", ImGuiKey_RightArrow}, {"Up", ImGuiKey_UpArrow}, {"Down", ImGuiKey_DownArrow}, {"Home", ImGuiKey_Home}, {"End", ImGuiKey_End}, {"PageUp", ImGuiKey_PageUp}, {"PageDown", ImGuiKey_PageDown}, {"A", ImGuiKey_A}, {"C", ImGuiKey_C}, {"F", ImGuiKey_F}, {"V", ImGuiKey_V}, {"X", ImGuiKey_X}, {"Y", ImGuiKey_Y}, {"Z", ImGuiKey_Z}, {"F1", ImGuiKey_F1}};
            if (auto found = keys.find(j.at("key")); found != keys.end()) io.AddKeyEvent(found->second, j.at("down"));
            io.AddKeyEvent(ImGuiMod_Ctrl, j.value("ctrl", false)); io.AddKeyEvent(ImGuiMod_Shift, j.value("shift", false)); io.AddKeyEvent(ImGuiMod_Alt, j.value("alt", false)); io.AddKeyEvent(ImGuiMod_Super, j.value("super", false));
        }
    }
    void upload_resource(uint64_t id, CyNativeTexture upload, void* user) {
#ifdef _WIN32
        auto found = textures.find(id); if (found != textures.end()) { found->second.used = frame_number; return; }
        Texture item; item.resource = reinterpret_cast<ID3D11ShaderResourceView*>(id); item.used = frame_number;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource; item.resource->GetResource(&resource);
        Microsoft::WRL::ComPtr<ID3D11Texture2D> source, staging; if (FAILED(resource.As(&source))) return;
        D3D11_TEXTURE2D_DESC desc{}; source->GetDesc(&desc); if (!desc.Width || !desc.Height || desc.Width > 2048 || desc.Height > 2048 || desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM) return;
        desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = desc.MiscFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return;
        renderer->CopyResource(staging.Get(), source.Get()); D3D11_MAPPED_SUBRESOURCE mapped{}; if (FAILED(renderer->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return;
        std::vector<unsigned char> rgba(size_t(desc.Width) * desc.Height * 4);
        for (UINT y = 0; y < desc.Height; ++y) std::memcpy(rgba.data() + size_t(y) * desc.Width * 4, static_cast<const unsigned char*>(mapped.pData) + size_t(y) * mapped.RowPitch, size_t(desc.Width) * 4);
        renderer->Unmap(staging.Get(), 0); upload(user, id, desc.Width, desc.Height, rgba.data()); textures.emplace(id, std::move(item));
#else
        auto image = linux_host::images.find(reinterpret_cast<SDL_Texture*>(id));
        if (image == linux_host::images.end()) return;
        auto found = textures.find(id);
        if (found != textures.end() && found->second.resource == image->second) { found->second.used = frame_number; return; }
        auto pixels = image->second;
        upload(user, id, pixels->width, pixels->height, pixels->rgba.data());
        textures[id] = Texture{std::move(pixels), frame_number};
#endif
    }
    void draw_host_controls(const ::App& app) {
        capture_control = Json::object();
        if (app.page != 0) return;
        auto* root = ImGui::FindWindowByName("CyMCPSDK Chat Lab");
        if (!root) return;
        const auto child_id = ImHashStr("##chat-panel", 0, ImHashStr("Chat", 0, root->ID));
        ImGuiWindow* panel = nullptr;
        for (auto* child : root->DC.ChildWindows) if (child->ChildId == child_id) { panel = child; break; }
        if (!panel) return;
        // Read the real SDK status row, rather than reserving a second footer or
        // relying on pixel offsets. The SDK owns all its existing controls.
        const auto* footer = ImGui::GetCurrentContext()->Tables.GetByKey(panel->GetID("##chat-footer"));
        if (!footer || footer->LastFrameActive != ImGui::GetFrameCount() || footer->ColumnsCount != 2) return;
        const auto& style = ImGui::GetStyle();
        const float size = ImGui::GetFrameHeight(), width = size + cyui::dp(2);
        const ImVec2 position{footer->Columns[1].WorkMinX - style.ItemSpacing.x - width,
                              footer->RowPosY1 + style.CellPadding.y};
        capture_control = {{"x", position.x}, {"y", position.y}, {"width", width}, {"height", size}};
        const auto version = "Assistant " + service.version + " · CyMCPSDK " + cymcp::version;
        const auto text = ImGui::CalcTextSize(version.c_str());
        const auto& state = app.chat.state();
        const auto provider = state.provider_id + (state.model.empty() ? "" : " / " + state.model);
        const float left = footer->Columns[0].WorkMinX + size + ImGui::CalcTextSize(provider.c_str()).x + cyui::dp(120);
        const float right = position.x - style.ItemSpacing.x;
        const float available = right - left;
        const float icon = size - cyui::dp(4);
        const float gap = style.ItemInnerSpacing.x;
        const bool show_version = available >= text.x;
        const bool show_icon = has_plugin_icon && available >= icon + (show_version ? gap + text.x : 0.f);
        if (show_version || show_icon) {
            const float group = (show_version ? text.x : 0.f) + (show_icon ? icon : 0.f) + (show_icon && show_version ? gap : 0.f);
            float x = std::clamp(panel->Pos.x + (panel->Size.x - group) * .5f, left, right - group);
            panel->DrawList->PushClipRect(panel->InnerClipRect.Min, panel->InnerClipRect.Max, false);
            if (show_icon) {
                const float y = position.y + (size - icon) * .5f;
                panel->DrawList->AddImage(CY_NATIVE_PLUGIN_ICON_TEXTURE, {x, y}, {x + icon, y + icon});
                x += icon + gap;
            }
            if (show_version) panel->DrawList->AddText({x, position.y + style.FramePadding.y}, cyui::palette().textFaint, version.c_str());
            panel->DrawList->PopClipRect();
        }
        // A transparent button-sized host surface occupies only the unused space
        // immediately before Settings. It creates no strip below the SDK page.
        ImGui::SetNextWindowPos(position); ImGui::SetNextWindowSize({width, size});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {0, 0});
        ImGui::Begin("##unreal-capture", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNavFocus);
        if (cyui::iconButton(cyui::icon::photo, cyui::tr("Capture active Unreal editor").c_str())) events.push_back({{"action", "captureEditor"}});
        ImGui::End(); ImGui::PopStyleVar(3);
    }
    void frame(float w, float h, float dt, CyNativeTexture texture, CyNativeDrawSink sink, void* user) {
        ++frame_number; poll(); auto& io = ImGui::GetIO(); io.DisplaySize = {std::max(1.f, w), std::max(1.f, h)}; io.DeltaTime = std::clamp(dt, .001f, .1f);
        ImGui::NewFrame(); auto& app = *current().app;
#ifndef _WIN32
        linux_host::Scope scope(&current().owner);
#endif
        app.draw(); draw_host_controls(app);
        ImGui::Render(); auto* data = ImGui::GetDrawData();
        if (data->Textures) for (auto* t : *data->Textures) {
            if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) {
                const auto id = static_cast<uint64_t>(t->UniqueID) + 1; std::vector<unsigned char> rgba; const auto* pixels = static_cast<const unsigned char*>(t->GetPixels());
                if (t->BytesPerPixel == 1) { rgba.resize(size_t(t->Width) * t->Height * 4); for (int n = 0; n < t->Width * t->Height; ++n) { rgba[n * 4] = rgba[n * 4 + 1] = rgba[n * 4 + 2] = 255; rgba[n * 4 + 3] = pixels[n]; } pixels = rgba.data(); }
                texture(user, id, t->Width, t->Height, pixels); font_textures.insert(id); t->SetTexID(id); t->SetStatus(ImTextureStatus_OK);
            } else if (t->Status == ImTextureStatus_WantDestroy) { font_textures.erase(t->GetTexID()); texture(user, t->GetTexID(), 0, 0, nullptr); t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
        }
        for (const auto* list : data->CmdLists) {
            vertices.clear(); for (const auto& v : list->VtxBuffer) vertices.push_back({v.pos.x, v.pos.y, v.uv.x, v.uv.y, v.col});
            for (const auto& c : list->CmdBuffer) {
                if (c.UserCallback) continue;
                const uint64_t id = c.GetTexID();
                if (id && id != CY_NATIVE_PLUGIN_ICON_TEXTURE && !font_textures.contains(id)) upload_resource(id, texture, user);
                indices.clear(); for (unsigned n = 0; n < c.ElemCount; ++n) indices.push_back(list->IdxBuffer[c.IdxOffset + n] + c.VtxOffset);
                CyNativeDraw draw{vertices.data(), static_cast<uint32_t>(vertices.size()), indices.data(), static_cast<uint32_t>(indices.size()), id, c.ClipRect.x, c.ClipRect.y, c.ClipRect.z, c.ClipRect.w}; sink(user, &draw);
            }
        }
        for (auto it = textures.begin(); it != textures.end();) if (it->second.used + 2 < frame_number) { texture(user, it->first, 0, 0, nullptr); it = textures.erase(it); } else ++it;
    }
};
} // namespace cyue
extern "C" {
void* cyue_view_create(void* service, const char* json, char** error) { try { return new cyue::View(*static_cast<cyue::Service*>(service), cyue::parse_json(json)); } catch (...) { if (error) *error = cyue::output(cyue::failure()); return nullptr; } }
void cyue_view_destroy(void* value) { try { delete static_cast<cyue::View*>(value); } catch (...) {} }
char* cyue_view_command(void* value, const char* json) { try { auto& v = *static_cast<cyue::View*>(value); cyue::ContextScope scope(v.imgui); return cyue::output(v.command(cyue::parse_json(json))); } catch (...) { return cyue::output(cyue::failure()); } }
void cyue_view_input(void* value, const char* json) { try { auto& v = *static_cast<cyue::View*>(value); cyue::ContextScope scope(v.imgui); v.input(cyue::parse_json(json)); } catch (...) {} }
void cyue_view_frame(void* value, float w, float h, float dt, CyNativeTexture texture, CyNativeDrawSink sink, void* user) {
    auto& v = *static_cast<cyue::View*>(value); cyue::ContextScope scope(v.imgui);
    try { v.frame(w, h, dt, texture, sink, user); }
    catch (const std::exception& e) { v.current().app->journal.add("error", "unreal", "frame", "RenderError", cymcp::redact_error_message(e.what())); }
    catch (...) { v.current().app->journal.add("error", "unreal", "frame", "RenderError", "Native SDK frame failed"); }
}
}
