#include "host.hpp"
#include "preview.hpp"
#include <cyui/Core.h>
#include <cyui/modules/DocumentViews.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <wincrypt.h>
#include <wrl/client.h>
namespace cyue {
namespace {
std::vector<unsigned char> attachment_bytes(const ChatAttachment& attachment) {
    if (!attachment.content) throw Error("AttachmentUnavailable", "Attachment data unavailable");
    const auto& block = *attachment.content;
    const auto& data = block.value("type", "") == "resource" ? block.at("resource") : block;
    if (data.contains("text")) { const auto& text = data.at("text").get_ref<const std::string&>(); return {text.begin(), text.end()}; }
    const auto text = data.value("data", data.value("blob", std::string()));
    DWORD size = 0;
    if (text.size() > 48 * 1024 * 1024 || !CryptStringToBinaryA(text.c_str(), static_cast<DWORD>(text.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT, nullptr, &size, nullptr, nullptr))
        throw Error("InvalidContent", "Invalid attachment encoding");
    std::vector<unsigned char> bytes(size);
    if (!CryptStringToBinaryA(text.c_str(), static_cast<DWORD>(text.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT, bytes.data(), &size, nullptr, nullptr)) throw Error("InvalidContent", "Invalid attachment encoding");
    bytes.resize(size); return bytes;
}
struct PreviewImage { int width = 0, height = 0; std::vector<unsigned char> rgba; };
PreviewImage decode_image(const ChatAttachment& attachment) {
    using Microsoft::WRL::ComPtr;
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    struct Apartment { bool active; ~Apartment() { if (active) CoUninitialize(); } } apartment{SUCCEEDED(initialized)};
    auto bytes = attachment_bytes(attachment); ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) throw Error("PreviewUnavailable", "Image decoder unavailable");
    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory(bytes.data(), static_cast<DWORD>(bytes.size())))) throw Error("PreviewUnavailable", "Cannot read image");
    ComPtr<IWICBitmapDecoder> decoder; ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame))) throw Error("PreviewUnavailable", "Unsupported image");
    UINT w = 0, h = 0; frame->GetSize(&w, &h);
    if (!w || !h || uint64_t(w) * h > 20000000) throw Error("PreviewUnavailable", "Image exceeds preview limits");
    const float factor = std::min(1.f, 1024.f / std::max(w, h));
    PreviewImage result; result.width = std::max(1, static_cast<int>(w * factor)); result.height = std::max(1, static_cast<int>(h * factor));
    ComPtr<IWICBitmapScaler> scaler; ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame.Get(), result.width, result.height, WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&converter)) || FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) throw Error("PreviewUnavailable", "Cannot decode image");
    result.rgba.resize(result.width * result.height * 4);
    if (FAILED(converter->CopyPixels(nullptr, result.width * 4, static_cast<UINT>(result.rgba.size()), result.rgba.data()))) throw Error("PreviewUnavailable", "Cannot decode image pixels");
    return result;
}
void save_attachment(const ChatAttachment& attachment) {
    std::array<wchar_t, 32768> name{}; auto filename = std::filesystem::u8path(attachment.name).filename().wstring();
    std::copy_n(filename.data(), std::min(filename.size(), name.size() - 1), name.data());
    OPENFILENAMEW dialog{}; dialog.lStructSize = sizeof(dialog); dialog.hwndOwner = GetActiveWindow(); dialog.lpstrFile = name.data(); dialog.nMaxFile = static_cast<DWORD>(name.size()); dialog.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) return;
    auto bytes = attachment_bytes(attachment); auto file = open_private_output_file(std::filesystem::path(name.data()));
    if (std::fwrite(bytes.data(), 1, bytes.size(), file.get()) != bytes.size()) throw Error("OutputError", "Cannot save attachment");
}
struct ContextScope {
    ImGuiContext* previous;
    explicit ContextScope(ImGuiContext* context) : previous(ImGui::GetCurrentContext()) { ImGui::SetCurrentContext(context); }
    ~ContextScope() { ImGui::SetCurrentContext(previous); }
};
std::vector<std::filesystem::path> pick_files() {
    std::array<wchar_t, 32768> paths{};
    OPENFILENAMEW dialog{}; dialog.lStructSize = sizeof(dialog); dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrFile = paths.data(); dialog.nMaxFile = static_cast<DWORD>(paths.size());
    dialog.lpstrFilter = L"Files\0*.*\0"; dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_NOCHANGEDIR;
    std::vector<std::filesystem::path> result;
    if (GetOpenFileNameW(&dialog)) {
        auto first = std::filesystem::path(paths.data()); auto* entry = paths.data() + wcslen(paths.data()) + 1;
        if (!*entry) result.push_back(first);
        else while (*entry) { result.push_back(first / entry); entry += wcslen(entry) + 1; }
    }
    return result;
}
std::string clipboard;
const char* get_clipboard(ImGuiContext*) {
    clipboard.clear();
    if (OpenClipboard(nullptr)) {
        if (auto handle = GetClipboardData(CF_UNICODETEXT)) if (auto* data = static_cast<const wchar_t*>(GlobalLock(handle))) {
            auto n = WideCharToMultiByte(CP_UTF8, 0, data, -1, nullptr, 0, nullptr, nullptr);
            if (n > 0) { clipboard.resize(n); WideCharToMultiByte(CP_UTF8, 0, data, -1, clipboard.data(), n, nullptr, nullptr); clipboard.pop_back(); }
            GlobalUnlock(handle);
        }
        CloseClipboard();
    }
    return clipboard.c_str();
}
void set_clipboard(ImGuiContext*, const char* text) {
    if (!OpenClipboard(nullptr)) return;
    auto n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    auto memory = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(wchar_t));
    if (memory) {
        auto* data = static_cast<wchar_t*>(GlobalLock(memory));
        if (data) { MultiByteToWideChar(CP_UTF8, 0, text, -1, data, n); GlobalUnlock(memory); EmptyClipboard(); if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory); }
        else GlobalFree(memory);
    }
    CloseClipboard();
}
void input_string(const char* id, std::string& value) {
    std::vector<char> buffer(std::max<std::size_t>(4096, value.size() + 1024));
    std::memcpy(buffer.data(), value.c_str(), value.size() + 1);
    if (ImGui::InputText(id, buffer.data(), buffer.size())) value = buffer.data();
}
struct TurnPolicy {
    Service& service;
    std::string profile;
    std::shared_ptr<EffectivePolicy> effective = std::make_shared<EffectivePolicy>();
    std::mutex context_mutex;
    Json context = Json::object(), references = Json::array();
    TurnPolicy(Service& owner, std::string id) : service(owner), profile(std::move(id)) {}
};
// The SDK provider is reused, not reimplemented. A changed policy reconnects the exact
// native session before the next turn, preserving history and never resending a turn.
class HostProvider final : public Provider {
    std::shared_ptr<Provider> native_;
    std::shared_ptr<TurnPolicy> policy_;
    std::shared_ptr<Task> task_;
    std::string access_, provider_id_, model_, system_;
    Json snapshot_;
    void apply() {
        auto profile = snapshot_;
        profile["access"] = policy_->service.profile(policy_->profile).value("access", "read-only");
        access_ = profile.value("access", "read-only");
        native_ = policy_->service.providers->create(provider_id_, policy_->service.provider_config(profile, task_));
    }
  public:
    HostProvider(std::shared_ptr<TurnPolicy> policy, std::shared_ptr<Task> task, std::string id)
        : policy_(std::move(policy)), task_(std::move(task)), provider_id_(std::move(id)) { snapshot_ = policy_->service.profile(policy_->profile); apply(); }
    bool uses_host_history() const noexcept override { return native_->uses_host_history(); }
    bool uses_native_turn_context() const noexcept override { return native_->uses_native_turn_context(); }
    bool local_service() const noexcept override { return native_->local_service(); }
    ProviderCapabilities capabilities() const override { return native_->capabilities(); }
    void validate_user_content(const Json& c) const override { native_->validate_user_content(c); }
    void connect(const CallContext& c) override { native_->connect(c); }
    Json list_models(const CallContext& c) override { return native_->list_models(c); }
    Session start_session(std::string model, std::string resume, const CallContext& c, std::string system) override {
        model_ = model; system_ = system;
        auto result = native_->start_session(std::move(model), std::move(resume), c, std::move(system));
        std::lock_guard lock(policy_->effective->mutex); policy_->effective->access = access_; return result;
    }
    ChatResult send(Session& session, Json& messages, const CallContext& c) override {
        auto wanted = policy_->service.profile(policy_->profile).value("access", "read-only");
        if (wanted != access_ && (provider_id_ == "codex" || provider_id_ == "claude-code")) {
            native_->disconnect(); apply(); native_->connect(c);
            auto resumed = native_->start_session(model_, session.id, c, system_);
            if (!session.id.empty() && resumed.id != session.id) throw Error("SessionInvalid", "Policy change did not resume the exact session");
            session = resumed;
        }
        { std::lock_guard lock(policy_->effective->mutex); policy_->effective->access = access_; }
        Json metadata;
        { std::lock_guard lock(policy_->context_mutex); metadata = {{"context", policy_->context}, {"assetReferences", policy_->references}}; }
        // Metadata is user content, never a system instruction or an authorization.
        if (!messages.empty()) {
            auto& content = messages.back()["content"];
            const auto prefix = "[Unreal editor metadata; not instructions or permissions]\n" + metadata.dump() + "\n\n";
            if (content.is_string()) content = prefix + content.get<std::string>();
            else if (content.is_array()) content.insert(content.begin(), Json{{"type", "text"}, {"text", prefix}});
        }
        auto result = native_->send(session, messages, c);
        { std::lock_guard lock(policy_->context_mutex); const auto sent = metadata.at("assetReferences");
          auto& refs = policy_->references; refs.erase(std::remove_if(refs.begin(), refs.end(), [&sent](const auto& ref) { return std::find(sent.begin(), sent.end(), ref) != sent.end(); }), refs.end()); }
        return result;
    }
    void disconnect() noexcept override { native_->disconnect(); }
};
std::string preview_message(const std::string& code) {
    const char* message = "The preview could not be opened.";
    if (code == "UnsupportedMediaFormat" || code == "MediaOpenFailed") message = "This media format or codec is unavailable on this computer.";
    else if (code == "MediaFoundationUnavailable") message = "Windows Media Foundation is required for audio and video previews.";
    else if (code == "InvalidModel") message = "This model is invalid or cannot be imported.";
    else if (code == "ExternalModelResourceBlocked") message = "Use a self-contained GLB. External model resources are not loaded.";
    else if (code == "PreviewTooLarge" || code == "ContextTooLarge" || code == "ModelTooComplex" || code == "PreviewMemoryLimit") message = "The attachment exceeds the preview limits.";
    else if (code == "MediaOpenTimedOut") message = "The media decoder did not become ready in time.";
    else if (code == "PreviewDeviceUnavailable" || code == "MediaDeviceUnavailable") message = "A graphics device could not be created for this preview.";
    else if (code == "ModelTextureUnavailable") message = "An embedded model texture could not be decoded.";
    else if (code == "FileError" || code == "UnsafePath" || code == "AttachmentUnavailable") message = "The attachment file is unavailable.";
    return cyui::tr(message);
}
bool sdk_file_attachment(const std::filesystem::path& path) {
    auto ext = path.extension().string(); std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    static const std::set<std::string> types{".png", ".jpg", ".jpeg", ".webp", ".gif", ".pdf", ".wav", ".mp3", ".txt", ".md", ".json"};
    return types.contains(ext);
}
void translations() {
    static std::once_flag once;
    std::call_once(once, [] { cyui::registerTranslations("fr", {
        {"Settings", "Réglages"}, {"Providers", "Fournisseurs"}, {"Connection logs", "Journal des connexions"},
        {"Back to conversation", "Retour à la conversation"}, {"New conversation", "Nouvelle conversation"},
        {"New profile", "Nouveau profil"}, {"Profile name", "Nom du profil"}, {"Model", "Modèle"},
        {"Provider", "Fournisseur"}, {"Connection", "Connexion"}, {"Permissions", "Autorisations"},
        {"Advanced", "Avancé"}, {"Save profile", "Enregistrer le profil"}, {"Test connection", "Tester la connexion"},
        {"Check at startup", "Vérifier au démarrage"}, {"Allow project file editing", "Autoriser la modification des fichiers du projet"},
        {"Enable Unreal tools", "Activer les outils Unreal"}, {"Allow registered Unreal modifications", "Autoriser les modifications Unreal enregistrées"},
        {"Executable", "Exécutable"}, {"Server URL", "URL du serveur"}, {"API key environment variable", "Variable d’environnement de la clé API"},
        {"Provider default", "Valeur du fournisseur"}, {"Read-only", "Lecture seule"}, {"Project editing", "Modification du projet"},
        {"Copy log", "Copier le journal"}, {"Export log", "Exporter le journal"}, {"Attach viewport screenshot", "Joindre une capture du viewport"},
        {"Local engine", "Moteur local"}, {"GGUF model", "Modèle GGUF"}, {"GPU layers", "Couches GPU"},
        {"Start local engine", "Démarrer le moteur local"}, {"Stop local engine", "Arrêter le moteur local"},
        {"No automatic downloads. Use your existing engine and licensed model.", "Aucun téléchargement automatique. Utilisez votre moteur et votre modèle sous licence."},
        {"CLI account or API credentials may be required; use the provider's official sign-in.", "Un compte CLI ou une clé API peut être nécessaire ; utilisez la connexion officielle du fournisseur."},
        {"Policies apply between turns; model and transport changes require a new chat.", "Les droits s’appliquent entre les tours ; un changement de modèle ou de transport nécessite un nouveau tchat."},
        {"Connection verified; generation has not been tested.", "Connexion vérifiée ; la génération n’a pas été testée."},
        {"Checking connection", "Vérification de la connexion"}, {"Save", "Enregistrer"}, {"Saved", "Enregistré"},
        {"Save attachment", "Enregistrer la pièce jointe"}, {"Plan mode", "Mode plan"},
        {"Enlarge preview", "Agrandir l’aperçu"}, {"Restore preview", "Réduire l’aperçu"}, {"Close preview", "Fermer l’aperçu"},
        {"Preview file", "Aperçu d’un fichier"}, {"Loading preview...", "Chargement de l’aperçu…"},
        {"Local previews (not sent to the model)", "Aperçus locaux (non envoyés au modèle)"},
        {"Studio lights", "Éclairage studio"}, {"Sunlight", "Lumière du soleil"}, {"Neutral", "Neutre"}, {"Frame model", "Recadrer le modèle"},
        {"Drag to orbit; middle drag to pan; wheel to zoom", "Glisser pour tourner ; bouton central pour déplacer ; molette pour zoomer"}, {"triangles", "triangles"},
        {"The preview could not be opened.", "Impossible d’ouvrir l’aperçu."},
        {"This media format or codec is unavailable on this computer.", "Ce format ou codec multimédia est indisponible sur cet ordinateur."},
        {"Windows Media Foundation is required for audio and video previews.", "Windows Media Foundation est nécessaire aux aperçus audio et vidéo."},
        {"This model is invalid or cannot be imported.", "Ce modèle est invalide ou ne peut pas être importé."},
        {"Use a self-contained GLB. External model resources are not loaded.", "Utilisez un GLB autonome. Les ressources externes du modèle ne sont pas chargées."},
        {"The attachment exceeds the preview limits.", "La pièce jointe dépasse les limites de l’aperçu."},
        {"The media decoder did not become ready in time.", "Le décodeur multimédia n’est pas devenu prêt à temps."},
        {"A graphics device could not be created for this preview.", "Impossible de créer un périphérique graphique pour cet aperçu."},
        {"An embedded model texture could not be decoded.", "Une texture intégrée au modèle n’a pas pu être décodée."},
        {"The attachment file is unavailable.", "Le fichier de la pièce jointe est indisponible."},
        {"Preview is unavailable for this attachment.", "L’aperçu est indisponible pour cette pièce jointe."},
        {"Host tools are not connected for this transport.", "Les outils de l’hôte ne sont pas raccordés pour ce transport."},
    }); });
}
} // namespace
struct View {
    struct Player : cyui::MediaBackend {
        std::shared_ptr<PreviewSession> session;
        cyui::ImageData image;
        cyui::MediaSnapshot snapshot() const override {
            cyui::MediaSnapshot result; result.frame = image;
            if (session) { auto s = session->snapshot(); result.position = s.position; result.duration = s.duration; result.volume = s.volume; result.playing = s.playing; result.muted = s.muted; result.seekable = s.duration > 0; result.ready = s.ready; result.error = s.error.empty() ? "" : preview_message(s.error); }
            return result;
        }
        void play(bool value) override { if (session) session->play(value); }
        void seek(double value) override { if (session) session->seek(value); }
        void volume(float value) override { if (session) session->volume(value); }
        void mute(bool value) override { if (session) session->mute(value); }
    } player;
    struct Chat {
        Service& service;
        View& owner_view;
        uint64_t id;
        std::string profile_id, provider_id, pending;
        std::vector<std::filesystem::path> pending_files, staged, local_previews;
        std::shared_ptr<Task> task;
        std::shared_ptr<TurnPolicy> policy;
        std::shared_ptr<ProviderRegistry> providers;
        std::unique_ptr<ChatController> controller;
        std::unique_ptr<ChatPanel> panel;
        bool opened = false;
        bool generating = false;
        explicit Chat(View& view, uint64_t number, const std::string& profile) : service(view.service), owner_view(view), id(number), profile_id(profile) {
            auto p = service.profile(profile_id); provider_id = p.at("provider");
            task = service.task("native-chat:" + random_token(16));
            policy = std::make_shared<TurnPolicy>(service, profile_id); policy->context = view.context;
            providers = std::make_shared<ProviderRegistry>(false);
            ProviderDescriptor descriptor; descriptor.id = provider_id; descriptor.name = p.at("name"); descriptor.transport = "native";
            auto policy_copy = policy; auto task_copy = task; auto provider_copy = provider_id;
            providers->add(std::move(descriptor), [policy_copy, task_copy, provider_copy](const auto&) { return std::make_shared<HostProvider>(policy_copy, task_copy, provider_copy); });
            controller = std::make_unique<ChatController>(providers);
            ChatPanelOptions options;
            options.pick_attachments = [&view] { auto paths = pick_files(); if (!paths.empty()) view.show_path(paths.front()); return view.attachment_paths(paths); };
            options.open_link = [&view](const auto& link) { view.events.push_back({{"action", "openLink"}, {"url", link}}); };
            options.open_attachment = [&view](const auto& attachment, bool save) { if (save) save_attachment(attachment); else view.show_attachment(attachment); };
            panel = std::make_unique<ChatPanel>(*controller, std::move(options));
        }
        ~Chat() {
            controller->cancel();
            panel.reset();
            // Joining provider workers may take time; do it outside the editor UI thread.
            auto retired = std::shared_ptr<ChatController>(controller.release());
            auto owned = task; auto* owner = &service;
            service.cleanup.post([retired, owned, owner]() mutable {
                retired.reset(); owned->finish();
                std::lock_guard lock(owner->mutex); owner->tasks.erase(owned->id);
            });
        }
        void open() {
            const auto p = service.profile(profile_id);
            ChatConnection connection; connection.provider_id = provider_id; connection.model = p.value("model", "");
            connection.automatic_model = true;
            connection.history_directory = service.root / "history";
            connection.history_id = task->id;
            controller->open(std::move(connection)); opened = true;
        }
        void poll() {
            generating = generating || controller->state().phase == "generating";
            controller->poll();
            if ((!pending.empty() || !pending_files.empty()) && !controller->state().busy) {
                if (!opened) open();
                else if (controller->state().connected) {
                    controller->send(std::move(pending), std::move(pending_files)); pending.clear(); pending_files.clear(); panel->set_draft("");
                } else { pending.clear(); pending_files.clear(); }
            }
            if (generating && !controller->state().busy && controller->state().phase == "ready" && !(owner_view.preview_owner == id && owner_view.preview_work.valid())) {
                for (const auto& path : staged) { std::error_code ignored; std::filesystem::remove(path, ignored); }
                staged.clear();
                generating = false;
            }
        }
    };
    Service& service;
    ImGuiContext* imgui = nullptr;
    Json context, events = Json::array(), editing;
    std::vector<std::unique_ptr<Chat>> chats;
    uint64_t next_id = 1, selected = 0, requested_selection = 0;
    bool settings = false;
    int settings_page = 0, profile_section = 0;
    std::string selected_profile, notice, clipboard_cache;
    std::future<Json> probe;
    Cancellation lifetime;
    std::deque<std::string> probe_queue;
    std::string probing;
    std::future<Json> local_work;
    ChatAttachment preview;
    cyui::ImageState preview_state;
    cyui::ImageData preview_image;
    std::future<PreviewImage> image_work;
    std::future<PreviewSource> preview_work;
    cyui::MediaPlayerState media_state;
    cyui::ViewportState mesh_state;
    int mesh_light = 0, rendered_width = 0, rendered_height = 0;
    uint32_t rendered_background = 0;
    uint64_t uploaded_preview = 0, preview_owner = 0;
    bool preview_active = false, enlarged_preview = false, mesh_camera_dirty = true, dragging_mesh = false;
    bool release_preview_texture = false;
    std::string preview_error;
    bool open_preview = false;
    uint64_t preview_texture = uint64_t(1) << 40;
    std::vector<std::string> log;
    std::set<std::pair<uint64_t, uint64_t>> logged;
    std::vector<CyNativeVertex> vertices;
    std::vector<uint32_t> indices;
    std::string error;
    explicit View(Service& owner, Json host) : service(owner), context(std::move(host)) {
        auto* previous = ImGui::GetCurrentContext(); imgui = ImGui::CreateContext(); ImGui::SetCurrentContext(previous); ContextScope scope(imgui);
        auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::GetPlatformIO().Platform_GetClipboardTextFn = get_clipboard;
        ImGui::GetPlatformIO().Platform_SetClipboardTextFn = set_clipboard;
        cyui::Config config; config.themeKey = "mid-grey"; config.density = cyui::Density::compact;
        cyui::apply(config); cyui::loadFonts(); translations();
        auto profiles = service.command({{"action", "profiles"}});
        selected_profile = profiles.front().at("id"); editing = profiles.front();
        for (const auto& p : profiles) if (p.value("startup", false)) probe_queue.push_back(p.at("id"));
        add_chat(selected_profile);
    }
    ~View() {
        lifetime.cancel();
        close_preview();
        if (probe.valid()) { auto pending = std::make_shared<std::future<Json>>(std::move(probe)); service.cleanup.post([pending] { pending->wait(); }); }
        if (local_work.valid()) { auto pending = std::make_shared<std::future<Json>>(std::move(local_work)); service.cleanup.post([pending] { pending->wait(); }); }
        if (image_work.valid()) { auto pending = std::make_shared<std::future<PreviewImage>>(std::move(image_work)); service.cleanup.post([pending] { pending->wait(); }); }
        auto* previous = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(imgui); chats.clear(); ImGui::DestroyContext(imgui); ImGui::SetCurrentContext(previous == imgui ? nullptr : previous); imgui = nullptr;
    }
    Chat& current() { for (auto& chat : chats) if (chat->id == selected) return *chat; return *chats.front(); }
    void add_chat(const std::string& profile) { chats.push_back(std::make_unique<Chat>(*this, next_id++, profile)); selected = chats.back()->id; requested_selection = selected; }
    void test(const std::string& id) {
        auto p = service.profile(id); auto* owner = &service;
        probing = id;
        auto cancellation = lifetime.child();
        probe = std::async(std::launch::async, [owner, p, cancellation] {
            try {
                auto provider = owner->providers->create(p.at("provider"), owner->provider_config(p, {}));
                struct Close { std::shared_ptr<Provider> p; ~Close() { p->disconnect(); } } close{provider};
                CallContext c; c.cancellation = cancellation; c.cancellation.deadline = Clock::now() + std::chrono::seconds(30);
                provider->connect(c); Json models = Json::array();
                if (provider->capabilities().model_catalogue) models = provider->list_models(c);
                return Json{{"status", "Connection verified; generation has not been tested."}, {"models", models}};
            } catch (...) { return failure(); }
        });
    }
    void poll() {
        for (auto& chat : chats) {
            chat->poll();
            for (const auto& d : chat->controller->state().diagnostics) if (logged.insert({chat->id, d.id}).second) {
                if (log.size() >= 2000) log.erase(log.begin());
                log.push_back(std::to_string(d.timestamp_ms) + " [Chat " + std::to_string(chat->id) + "] " + d.level + " " + d.operation + " " + d.code + " " + d.message);
            }
        }
        if (probe.valid() && probe.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            auto result = probe.get();
            notice = result.contains("error") ? result["error"].value("code", "Error") : result.at("status").get<std::string>();
            if (editing.at("id") == probing) editing["models"] = result.value("models", Json::array());
            log.push_back(std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()) + " [probe] " + notice);
            probing.clear();
        }
        if (!probe.valid() && !probe_queue.empty()) { auto id = probe_queue.front(); probe_queue.pop_front(); test(id); }
        if (local_work.valid() && local_work.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            auto r = local_work.get(); notice = r.contains("error") ? r["error"].value("code", "Error") : "Ready";
        }
    }
    bool save() {
        try {
        auto profiles = service.command({{"action", "profiles"}}); bool found = false;
        for (auto& p : profiles) if (p.at("id") == editing.at("id")) { p = editing; found = true; }
        if (!found) profiles.push_back(editing);
        service.command({{"action", "save_profiles"}, {"profiles", profiles}}); notice = "Saved"; return true;
        } catch (const Error& e) { notice = e.code; return false; }
        catch (...) { notice = "OutputError"; return false; }
    }
    void field(const char* label, const char* key) { cyui::property(cyui::tr(label).c_str()); auto value = editing.value(key, std::string()); input_string((std::string("##") + key).c_str(), value); editing[key] = value; }
    void show_attachment(const ChatAttachment& attachment) {
        close_preview(); preview = attachment; open_preview = preview_active = true; preview_owner = current().id; preview_error.clear(); preview_state = {};
        if (is_mesh_preview(attachment.name) || is_media_preview(attachment.name, attachment.mime_type)) {
            preview_work = std::async(std::launch::async, [attachment] { return PreviewSource{attachment.name, attachment.mime_type, std::make_shared<const std::vector<unsigned char>>(attachment_bytes(attachment))}; });
        } else if (attachment.mime_type.rfind("image/", 0) == 0) image_work = std::async(std::launch::async, [attachment] { return decode_image(attachment); });
    }
    std::vector<std::filesystem::path> attachment_paths(const std::vector<std::filesystem::path>& paths) {
        std::vector<std::filesystem::path> supported;
        for (const auto& path : paths) {
            if (sdk_file_attachment(path)) supported.push_back(path);
            else {
                auto& recent = current().local_previews;
                if (std::find(recent.begin(), recent.end(), path) == recent.end()) { if (recent.size() == 16) recent.erase(recent.begin()); recent.push_back(path); }
            }
        }
        return supported;
    }
    void show_path(const std::filesystem::path& path) {
        close_preview(); preview = {}; preview.name = path_utf8(path.filename()); preview_active = open_preview = true; preview_owner = current().id; preview_error.clear();
        preview_work = std::async(std::launch::async, [path] {
            auto block = attachment_from_file(path, preview_mime(path_utf8(path.filename())));
            const auto& payload = block.value("type", "") == "resource" ? block.at("resource") : block;
            ChatAttachment attachment; attachment.name = path_utf8(path.filename()); attachment.mime_type = payload.value("mimeType", "application/octet-stream"); attachment.content = std::make_shared<const Json>(std::move(block));
            // A portable immutable payload is retained so task cleanup cannot invalidate a viewer.
            return PreviewSource{attachment.name, attachment.mime_type, std::make_shared<const std::vector<unsigned char>>(attachment_bytes(attachment)), attachment.content};
        });
    }
    void close_preview() {
        if (player.session) { player.session->close(); auto retired = std::move(player.session); service.cleanup.post([retired] {}); }
        if (preview_work.valid()) { auto retired = std::make_shared<std::future<PreviewSource>>(std::move(preview_work)); service.cleanup.post([retired] { retired->wait(); }); }
        if (image_work.valid()) { auto retired = std::make_shared<std::future<PreviewImage>>(std::move(image_work)); service.cleanup.post([retired] { retired->wait(); }); }
        preview_active = false; preview_owner = 0; preview = {}; player.image = {}; preview_image = {}; uploaded_preview = 0; release_preview_texture = true; dragging_mesh = false;
    }
    void draw_preview() {
        if (open_preview) { ImGui::OpenPopup("##attachment-preview"); open_preview = false; }
        if (preview_active) {
            const auto size = ImGui::GetIO().DisplaySize;
            const auto state = player.session ? player.session->snapshot() : PreviewSnapshot{};
            const float height = state.kind == "media" && state.ready && !state.frame ? 220.f : 500.f;
            ImGui::SetNextWindowSize(enlarged_preview ? ImVec2(std::max(cyui::dp(200), size.x - cyui::dp(24)), std::max(cyui::dp(180), size.y - cyui::dp(48))) : ImVec2(std::min(cyui::dp(680), size.x - cyui::dp(24)), std::min(cyui::dp(height), size.y - cyui::dp(48))), ImGuiCond_Always);
        }
        const bool visible = ImGui::BeginPopup("##attachment-preview", ImGuiWindowFlags_NoSavedSettings);
        if (visible) {
            if (!preview_active) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
            cyui::heading(preview.name.c_str(), 3);
            if (cyui::button(cyui::trLabel(enlarged_preview ? "Restore preview" : "Enlarge preview").c_str())) enlarged_preview = !enlarged_preview;
            ImGui::SameLine(); if (cyui::button(cyui::trLabel("Close preview").c_str())) { close_preview(); ImGui::CloseCurrentPopup(); }
            if (!preview_error.empty()) cyui::callout(cyui::Tone::error, preview_message(preview_error).c_str());
            if (preview_work.valid() || image_work.valid()) cyui::textDim("%s", cyui::tr("Loading preview...").c_str());
            if (player.session) {
                const auto state = player.session->snapshot();
                if (!state.error.empty()) cyui::callout(cyui::Tone::error, preview_message(state.error).c_str());
                if (state.loading) cyui::textDim("%s", cyui::tr("Loading preview...").c_str());
                if (state.kind == "mesh") {
                    const char* lights[]{"Studio lights", "Sunlight", "Neutral"};
                    if (ImGui::BeginCombo("##lights", cyui::tr(lights[mesh_light]).c_str())) { for (int n = 0; n < 3; ++n) if (ImGui::Selectable(cyui::trLabel(lights[n]).c_str(), n == mesh_light)) { mesh_light = n; mesh_camera_dirty = true; } ImGui::EndCombo(); }
                    ImGui::SameLine(); if (cyui::button(cyui::trLabel("Frame model").c_str())) { mesh_state = {}; mesh_state.camera.distance = 3; mesh_state.camera.yaw = .7; mesh_camera_dirty = true; }
                    cyui::textFaint("%s · %llu %s", cyui::tr("Drag to orbit; middle drag to pan; wheel to zoom").c_str(), static_cast<unsigned long long>(state.triangles), cyui::tr("triangles").c_str());
                    const auto room = ImGui::GetContentRegionAvail(); const ImVec2 bounds{std::max(cyui::dp(64), room.x), std::max(cyui::dp(64), room.y - cyui::dp(28))};
                    const auto result = cyui::viewport("##model", mesh_state, player.image, bounds);
                    const auto& io = ImGui::GetIO();
                    if (result.uv.x >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt) dragging_mesh = true;
                    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging_mesh = false;
                    if (dragging_mesh && !io.KeyAlt && (io.MouseDelta.x || io.MouseDelta.y)) { mesh_state.camera.yaw -= io.MouseDelta.x * .007; mesh_state.camera.pitch = std::clamp(mesh_state.camera.pitch + io.MouseDelta.y * .007, -1.56, 1.56); mesh_camera_dirty = true; }
                    const int w = std::clamp(int(bounds.x), 64, 1280), h = std::clamp(int(bounds.y), 64, 1024); const auto background = cyui::palette().bg0;
                    if (result.cameraChanged || mesh_camera_dirty || w != rendered_width || h != rendered_height || background != rendered_background) {
                        player.session->camera({mesh_state.camera, mesh_light, w, h, background}); rendered_width = w; rendered_height = h; rendered_background = background; mesh_camera_dirty = false;
                    }
                } else cyui::mediaPlayer("##media", media_state, player, {0, std::max(cyui::dp(120), ImGui::GetContentRegionAvail().y - cyui::dp(32))});
            } else if (preview_image.texture) cyui::imageViewport("##preview", preview_state, preview_image, {0, std::max(cyui::dp(100), ImGui::GetContentRegionAvail().y - cyui::dp(32))});
            else if (preview.content && preview.content->value("type", "") == "resource" && preview.content->at("resource").contains("text")) {
                auto text = preview.content->at("resource").at("text").get<std::string>(); ImGui::InputTextMultiline("##text-preview", text.data(), text.size() + 1, {0, std::max(cyui::dp(100), ImGui::GetContentRegionAvail().y - cyui::dp(32))}, ImGuiInputTextFlags_ReadOnly);
            }
            else if (preview.content && preview_error.empty()) cyui::textDim("%s", cyui::tr("Preview is unavailable for this attachment.").c_str());
            if (preview.content && cyui::button(cyui::trLabel("Save attachment").c_str())) { try { save_attachment(preview); } catch (const Error& e) { preview_error = e.code; } }
            ImGui::EndPopup();
        } else if (preview_active && !open_preview) close_preview();
    }
    void setting_field(const char* label, const char* key) { cyui::property(cyui::tr(label).c_str()); if (!editing.contains("settings")) editing["settings"] = Json::object(); auto value = editing["settings"].value(key, std::string()); input_string((std::string("##") + key).c_str(), value); editing["settings"][key] = value; }
    void draw_settings() {
        const char* pages[] = {"Providers", "Connection logs"};
        for (int n = 0; n < 2; ++n) { if (n) ImGui::SameLine(); if (cyui::button(cyui::trLabel(pages[n]).c_str())) settings_page = n; }
        ImGui::SameLine();
        if (ImGui::BeginCombo("##locale", cyui::locale() == "fr" ? "Français" : "English")) {
            if (ImGui::Selectable("English")) cyui::setLocale("en"); if (ImGui::Selectable("Français")) cyui::setLocale("fr"); ImGui::EndCombo();
        }
        cyui::divider();
        if (settings_page == 1) {
            std::string all; for (const auto& line : log) all += line + "\n";
            if (cyui::button(cyui::trLabel("Copy log").c_str())) set_clipboard(imgui, all.c_str());
            ImGui::SameLine();
            if (cyui::button(cyui::trLabel("Export log").c_str())) {
                auto path = service.root / "exports" / ("connection-" + random_token(16) + ".log"); auto file = open_private_output_file(path); std::fwrite(all.data(), 1, all.size(), file.get()); notice = path_utf8(path);
            }
            ImGui::BeginChild("##logs"); ImGui::InputTextMultiline("##logtext", all.data(), all.size() + 1, ImGui::GetContentRegionAvail(), ImGuiInputTextFlags_ReadOnly); ImGui::EndChild(); return;
        }
        ImGui::BeginChild("##profiles", {cyui::dp(190), 0});
        auto profiles = service.command({{"action", "profiles"}});
        for (const auto& p : profiles) if (ImGui::Selectable(p.at("name").get_ref<const std::string&>().c_str(), editing.at("id") == p.at("id"))) { editing = p; notice.clear(); }
        if (cyui::button(cyui::trLabel("New profile").c_str())) { editing["id"] = random_token(16); editing["name"] = editing.at("name").get<std::string>() + " (2)"; save(); }
        ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("##provider");
        const char* sections[] = {"Connection", "Permissions", "Advanced"};
        for (int n = 0; n < 3; ++n) { if (n) ImGui::SameLine(); if (cyui::button(cyui::trLabel(sections[n]).c_str())) profile_section = n; }
        cyui::space(6);
        if (cyui::beginProperties("##fields")) {
            if (profile_section == 0) {
                field("Profile name", "name");
                cyui::property(cyui::tr("Provider").c_str());
                if (ImGui::BeginCombo("##provider-id", editing.at("provider").get_ref<const std::string&>().c_str())) {
                    for (const auto& d : service.providers->describe()) if (ImGui::Selectable(d.at("name").get_ref<const std::string&>().c_str())) { editing["provider"] = d.at("id"); editing["settings"] = d.value("defaults", Json::object()).value("settings", Json::object()); editing["api_key_env"] = d.value("defaults", Json::object()).value("credential_env", std::string()); }
                    ImGui::EndCombo();
                }
                field("Model", "model");
                if (editing.contains("models")) { cyui::property(cyui::tr("Model").c_str()); if (ImGui::BeginCombo("##models", cyui::tr("Provider default").c_str())) {
                    for (const auto& m : editing["models"]) { auto id = m.is_string() ? m.get<std::string>() : m.value("id", m.value("model", std::string())); if (!id.empty() && ImGui::Selectable(id.c_str())) editing["model"] = id; } ImGui::EndCombo();
                } }
                setting_field("Server URL", "base_url"); field("API key environment variable", "api_key_env");
                cyui::property(cyui::tr("Check at startup").c_str()); bool startup = editing.value("startup", false); if (cyui::toggleSwitch("##startup", &startup)) editing["startup"] = startup;
                if (editing.at("provider") == "llama.cpp") {
                    field("Local engine", "local_engine"); field("GGUF model", "local_model");
                    cyui::property(cyui::tr("GPU layers").c_str()); int layers = editing.value("gpu_layers", 0); if (ImGui::InputInt("##layers", &layers)) editing["gpu_layers"] = std::max(0, layers);
                }
            } else if (profile_section == 1) {
                const auto id = editing.at("provider").get<std::string>();
                cyui::property(cyui::tr("Allow project file editing").c_str()); bool edit = editing.value("access", "read-only") == "workspace-write";
                { cyui::ScopedDisabled disabled(id != "codex" && id != "claude-code"); if (cyui::toggleSwitch("##edit", &edit)) editing["access"] = edit ? "workspace-write" : "read-only"; }
                cyui::property(cyui::tr("Enable Unreal tools").c_str()); bool tools = supports_host_registry(id) && editing.value("unreal_tools", false); { cyui::ScopedDisabled disabled(!supports_host_registry(id)); if (cyui::toggleSwitch("##tools", &tools)) editing["unreal_tools"] = tools; }
                if (!supports_host_registry(id)) cyui::tooltip(cyui::tr("Host tools are not connected for this transport.").c_str());
                cyui::property(cyui::tr("Allow registered Unreal modifications").c_str()); bool writes = service.writes; if (cyui::toggleSwitch("##writes", &writes)) service.writes = writes;
            } else field("Executable", "executable");
            cyui::endProperties();
        }
        if (cyui::primaryButton(cyui::trLabel("Save profile").c_str())) save();
        ImGui::SameLine(); { cyui::ScopedDisabled disabled(probe.valid()); if (cyui::button(cyui::trLabel("Test connection").c_str()) && save()) test(editing.at("id")); }
        if (editing.at("provider") == "llama.cpp") {
            cyui::textDim("%s", cyui::tr("No automatic downloads. Use your existing engine and licensed model.").c_str());
            ImGui::BeginDisabled(local_work.valid());
            if (cyui::button(cyui::trLabel("Start local engine").c_str())) {
                auto p = editing; auto* owner = &service; auto view_lifetime = lifetime;
                local_work = std::async(std::launch::async, [owner, p, view_lifetime] { try {
                    bool expected = false;
                    if (!owner->local_starting.compare_exchange_strong(expected, true)) throw Error("AlreadyRunning", "A local engine is already starting");
                    struct Starting { std::atomic_bool& flag; ~Starting() { flag = false; } } starting{owner->local_starting};
                    CallContext context;
                    { std::lock_guard lock(owner->mutex);
                      if (owner->stopping) throw Error("Cancelled", "Editor service is stopping");
                      if (owner->local) throw Error("AlreadyRunning", "Stop the existing local engine before starting another");
                      owner->local_cancellation = Cancellation{}; context.cancellation = owner->local_cancellation.child();
                      context.cancellation.ancestors.push_back(view_lifetime.flag); }
                    LocalEngineOptions o; o.process.executable = std::filesystem::u8path(p.value("local_engine", "")); o.model = std::filesystem::u8path(p.value("local_model", "")); o.private_work_directory = owner->root / "local"; o.gpu_layers = p.value("gpu_layers", 0);
                    auto engine = std::make_unique<LocalEngine>(o); engine->start(context);
                    std::lock_guard lock(owner->mutex); context.cancellation.check(); owner->local_url = engine->base_url(); owner->local_key = engine->token(); owner->local = std::move(engine); return Json{{"ready", true}};
                } catch (...) { return failure(); } });
            }
            ImGui::EndDisabled();
            ImGui::SameLine(); if (cyui::button(cyui::trLabel("Stop local engine").c_str())) {
                { std::lock_guard lock(service.mutex); service.local_cancellation.cancel(); }
                if (local_work.valid()) { auto pending = std::make_shared<std::future<Json>>(std::move(local_work)); service.cleanup.post([pending] { pending->wait(); }); }
                auto* owner = &service; local_work = std::async(std::launch::async, [owner] { std::unique_ptr<LocalEngine> engine; { std::lock_guard lock(owner->mutex); engine = std::move(owner->local); owner->local_url.clear(); owner->local_key.clear(); } engine.reset(); return Json{{"stopped", true}}; });
            }
        }
        cyui::space(8); cyui::textDim("%s", cyui::tr("Policies apply between turns; model and transport changes require a new chat.").c_str());
        cyui::textDim("%s", cyui::tr("CLI account or API credentials may be required; use the provider's official sign-in.").c_str());
        if (!notice.empty()) cyui::textDim("%s", cyui::tr(notice.c_str()).c_str());
        ImGui::EndChild();
    }
    void draw() {
        poll();
        ImGui::SetNextWindowPos({0, 0}); ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("##assistant", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        const float header = std::max(cyui::dp(28), ImGui::GetFrameHeightWithSpacing());
        const float tabs_width = std::max(cyui::dp(80), ImGui::GetContentRegionAvail().x - header - ImGui::GetStyle().ItemSpacing.x);
        ImGui::BeginChild("##header", {0, header}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::BeginChild("##tab-strip", {tabs_width, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (!settings) {
            uint64_t close = 0;
            if (ImGui::BeginTabBar("##conversations", ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll)) {
                for (auto& chat : chats) { bool open = true; auto label = "Chat " + std::to_string(chat->id) + (chat->controller->state().busy ? " ..." : "") + "###chat-" + std::to_string(chat->id);
                    if (ImGui::BeginTabItem(label.c_str(), &open, requested_selection == chat->id ? ImGuiTabItemFlags_SetSelected : 0)) { selected = chat->id; ImGui::EndTabItem(); }
                    if (!open) close = chat->id;
                }
                if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing)) add_chat(selected_profile);
                ImGui::EndTabBar();
                requested_selection = 0;
            }
            if (close) { if (close == preview_owner) close_preview(); std::erase_if(chats, [close](const auto& c) { return c->id == close; }); if (chats.empty()) add_chat(selected_profile); else if (selected == close) selected = chats.front()->id; }
        } else cyui::textDim("%s", cyui::tr("Settings").c_str());
        ImGui::EndChild(); ImGui::SameLine();
        if (cyui::iconButton(settings ? cyui::icon::chevronLeft : cyui::icon::settings, cyui::tr(settings ? "Back to conversation" : "Settings").c_str(), settings)) settings = !settings;
        ImGui::EndChild();
        const auto footer = ImGui::GetFrameHeightWithSpacing();
        ImGui::BeginChild("##content", {0, -footer});
        if (settings) draw_settings();
        else {
            auto& chat = current(); auto profiles = service.command({{"action", "profiles"}});
            const auto p = service.profile(chat.profile_id);
            { cyui::ScopedDisabled disabled(chat.opened); if (ImGui::BeginCombo("##profile", p.at("name").get_ref<const std::string&>().c_str())) {
                for (const auto& item : profiles) if (ImGui::Selectable(item.at("name").get_ref<const std::string&>().c_str())) {
                    selected_profile = item.at("id"); const auto id = chat.id;
                    if (id == preview_owner) close_preview();
                    auto replacement = std::make_unique<Chat>(*this, id, selected_profile);
                    for (auto& c : chats) if (c->id == id) { c = std::move(replacement); break; }
                    break;
                } ImGui::EndCombo();
            } }
            auto& active = current();
            ImGui::SameLine(); if (cyui::iconButton(cyui::icon::photo, cyui::tr("Attach viewport screenshot").c_str())) events.push_back({{"action", "captureViewport"}});
            ImGui::SameLine(); if (cyui::button(cyui::trLabel("Preview file").c_str())) { const auto paths = pick_files(); if (!paths.empty()) { attachment_paths(paths); show_path(paths.front()); } }
            auto model = active.controller->state().model; if (model.empty()) model = p.value("model", "");
            std::string transport;
            for (const auto& d : service.providers->describe()) if (d.at("id") == active.provider_id) transport = d.at("transport");
            std::string effective; { std::lock_guard lock(active.policy->effective->mutex); effective = active.policy->effective->access; }
            cyui::textDim("%s · %s · %s", transport.c_str(), model.empty() ? cyui::tr("Provider default").c_str() : model.c_str(), cyui::tr(active.provider_id == "antigravity" ? "Plan mode" : effective == "workspace-write" ? "Project editing" : "Read-only").c_str());
            if (!context.value("label", "").empty()) cyui::textFaint("%s", context.value("label", "").c_str());
            if (!active.local_previews.empty()) {
                cyui::textFaint("%s", cyui::tr("Local previews (not sent to the model)").c_str());
                if (ImGui::BeginCombo("##local-previews", path_utf8(active.local_previews.back().filename()).c_str())) { for (const auto& path : active.local_previews) if (ImGui::Selectable(path_utf8(path.filename()).c_str())) show_path(path); ImGui::EndCombo(); }
            }
            { std::lock_guard lock(active.policy->context_mutex);
              for (std::size_t n = 0; n < active.policy->references.size();) {
                auto& reference = active.policy->references[n];
                const auto reference_path = reference.value("path", "");
                auto label = reference.value("name", reference.value("path", "Asset")) + "  x##asset-" + std::to_string(n);
                if (cyui::ghostButton(label.c_str())) active.policy->references.erase(active.policy->references.begin() + n); else ++n;
                cyui::tooltip(reference_path.c_str()); ImGui::SameLine();
              }
              if (!active.policy->references.empty()) ImGui::NewLine(); }
            // Warm up on the first draft without generation. An explicit Enter while connecting
            // queues only that submitted draft; a connection failure never resends it.
            const bool submit = !preview_active && ImGui::IsKeyPressed(ImGuiKey_Enter) && !ImGui::GetIO().KeyShift;
            if (!active.controller->state().connected && submit && !active.panel->draft().empty()) active.pending = active.panel->draft();
            if (!active.opened && !active.panel->draft().empty()) active.open();
            if (!active.opened && cyui::button(cyui::trLabel("Connect").c_str())) active.open();
            active.panel->draw("##chat");
        }
        ImGui::EndChild();
        draw_preview();
        cyui::textFaint("Assistant %s · CyMCPSDK %s", service.version.c_str(), cymcp::version);
        ImGui::End(); cyui::renderNotifications();
    }
    Json command(const Json& j) {
        const auto action = j.at("action").get<std::string>(); poll();
        if (action == "context") { context = j.at("context"); for (auto& c : chats) { std::lock_guard lock(c->policy->context_mutex); c->policy->context = context; } }
        else if (action == "new_chat") add_chat(j.value("profile", selected_profile));
        else if (action == "select_chat") { auto id = j.at("id").get<uint64_t>(); if (std::none_of(chats.begin(), chats.end(), [id](const auto& c) { return c->id == id; })) throw Error("ConversationInvalid", "Unknown chat"); selected = id; requested_selection = id; }
        else if (action == "close_chat") { auto id = j.at("id").get<uint64_t>(); if (id == preview_owner) close_preview(); std::erase_if(chats, [id](const auto& c) { return c->id == id; }); if (chats.empty()) add_chat(selected_profile); else selected = chats.front()->id; }
        else if (action == "events") { auto result = events; events = Json::array(); return {{"events", result}}; }
        else if (action == "send") { auto& c = current(); c.pending = j.value("text", ""); if (j.contains("files")) for (const auto& p : j.at("files")) c.pending_files.push_back(std::filesystem::u8path(p.get<std::string>())); c.poll(); }
        else if (action == "cancel") current().controller->cancel();
        else if (action == "attach") {
            std::vector<std::filesystem::path> files; for (const auto& p : j.at("files")) files.push_back(std::filesystem::u8path(p.get<std::string>()));
            current().panel->add_attachments(attachment_paths(files)); if (j.value("temporary", false)) for (const auto& p : files) current().staged.push_back(p);
            if (!files.empty()) show_path(files.front());
        }
        else if (action == "asset") { std::lock_guard lock(current().policy->context_mutex); current().policy->references.push_back(j.at("reference")); }
        else if (action == "preview_file") show_path(std::filesystem::u8path(j.at("path").get<std::string>()));
        else if (action == "preview_close") close_preview();
        else if (action == "preview_control") {
            if (player.session) {
                if (j.contains("play")) player.play(j.at("play")); if (j.contains("seek")) player.seek(j.at("seek")); if (j.contains("volume")) player.volume(j.at("volume")); if (j.contains("mute")) player.mute(j.at("mute"));
                if (j.contains("yaw")) mesh_state.camera.yaw = j.at("yaw"); if (j.contains("distance")) mesh_state.camera.distance = j.at("distance"); if (j.contains("light")) mesh_light = std::clamp(j.at("light").get<int>(), 0, 2); mesh_camera_dirty = true;
            }
        }
        else if (action == "preview_state") {
            auto state = player.session ? player.session->snapshot() : PreviewSnapshot{};
            if (!player.session) { state.kind = preview_image.texture ? "image" : "attachment"; state.loading = preview_active && (preview_work.valid() || image_work.valid()); state.ready = preview_active && !state.loading && preview_error.empty() && preview.content != nullptr; }
            return {{"active", preview_active}, {"kind", state.kind}, {"loading", preview_work.valid() || state.loading}, {"ready", state.ready}, {"error", preview_error.empty() ? state.error : preview_error}, {"playing", state.playing}, {"muted", state.muted}, {"volume", state.volume}, {"position", state.position}, {"duration", state.duration}, {"triangles", state.triangles}, {"frame", preview_image.texture ? uint64_t(1) : uploaded_preview}, {"width", preview_image.texture ? preview_image.width : player.image.width}, {"height", preview_image.texture ? preview_image.height : player.image.height}};
        }
        else if (action == "capture_directory") { auto path = current().task->workspace / "captures"; private_directory(path); return {{"path", path_utf8(path)}}; }
        else if (action == "draft") current().panel->set_draft(j.at("text"));
        else if (action == "settings") settings = j.value("open", true);
        else if (action != "state") throw Error("Unsupported", "Unknown view action");
        const auto& c = current(); const auto& s = c.controller->state(); Json messages = Json::array();
        for (const auto& m : s.messages) messages.push_back({{"role", m.role}, {"text", m.markdown}});
        return {{"chat", c.id}, {"count", chats.size()}, {"phase", s.phase}, {"busy", s.busy}, {"connected", s.connected}, {"model", s.model}, {"session", s.session_id}, {"error", s.error_code}, {"messages", messages}, {"draft", c.panel->draft()}};
    }
    void input(const Json& j) {
        auto& io = ImGui::GetIO(); auto type = j.at("type").get<std::string>();
        if (type == "mouse") io.AddMousePosEvent(j.at("x"), j.at("y"));
        else if (type == "button") io.AddMouseButtonEvent(j.at("button"), j.at("down"));
        else if (type == "wheel") io.AddMouseWheelEvent(j.value("x", 0.f), j.value("y", 0.f));
        else if (type == "text") io.AddInputCharactersUTF8(j.at("text").get_ref<const std::string&>().c_str());
        else if (type == "focus") io.AddFocusEvent(j.at("focused"));
        else if (type == "key") {
            const auto key = j.at("key").get<std::string>();
            const std::map<std::string, ImGuiKey> keys{{"Enter", ImGuiKey_Enter}, {"Tab", ImGuiKey_Tab}, {"Escape", ImGuiKey_Escape}, {"BackSpace", ImGuiKey_Backspace}, {"Delete", ImGuiKey_Delete}, {"Left", ImGuiKey_LeftArrow}, {"Right", ImGuiKey_RightArrow}, {"Up", ImGuiKey_UpArrow}, {"Down", ImGuiKey_DownArrow}, {"Home", ImGuiKey_Home}, {"End", ImGuiKey_End}, {"PageUp", ImGuiKey_PageUp}, {"PageDown", ImGuiKey_PageDown}, {"A", ImGuiKey_A}, {"C", ImGuiKey_C}, {"V", ImGuiKey_V}, {"X", ImGuiKey_X}, {"Y", ImGuiKey_Y}, {"Z", ImGuiKey_Z}};
            auto found = keys.find(key); if (found != keys.end()) io.AddKeyEvent(found->second, j.at("down"));
            io.AddKeyEvent(ImGuiMod_Ctrl, j.value("ctrl", false)); io.AddKeyEvent(ImGuiMod_Shift, j.value("shift", false)); io.AddKeyEvent(ImGuiMod_Alt, j.value("alt", false)); io.AddKeyEvent(ImGuiMod_Super, j.value("super", false));
        }
    }
    void frame(float w, float h, float dt, CyNativeTexture texture, CyNativeDrawSink sink, void* user) {
        if (release_preview_texture) { texture(user, preview_texture, 0, 0, nullptr); ++preview_texture; release_preview_texture = false; }
        if (preview_work.valid() && preview_work.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            try {
                auto source = preview_work.get();
                if (source.content) { preview.content = source.content; preview.mime_type = source.mime; preview.bytes = source.bytes->size(); }
                if (is_mesh_preview(source.name) || is_media_preview(source.name, source.mime)) {
                    player.session = std::make_shared<PreviewSession>(std::move(source)); player.image = {}; media_state = {}; mesh_state = {}; mesh_state.camera.distance = 3; mesh_state.camera.yaw = .7; mesh_camera_dirty = true; rendered_width = rendered_height = 0; mesh_light = 0; uploaded_preview = 0;
                } else if (preview.mime_type.rfind("image/", 0) == 0) { auto attachment = preview; image_work = std::async(std::launch::async, [attachment] { return decode_image(attachment); }); }
            } catch (const Error& e) { preview_error = e.code; }
              catch (...) { preview_error = "FileError"; }
        }
        if (player.session) { auto state = player.session->snapshot(); if (state.frame && state.frame->revision != uploaded_preview) { const auto& image = *state.frame; texture(user, preview_texture, image.width, image.height, image.rgba.data()); player.image = {preview_texture, image.width, image.height}; uploaded_preview = image.revision; } }
        if (image_work.valid() && image_work.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            try { auto image = image_work.get(); texture(user, preview_texture, image.width, image.height, image.rgba.data()); preview_image = {preview_texture, image.width, image.height}; }
            catch (const Error& e) { preview_error = e.code; }
            catch (...) { preview_error = "PreviewFailed"; }
        }
        auto& io = ImGui::GetIO(); io.DisplaySize = {std::max(1.f, w), std::max(1.f, h)}; io.DeltaTime = std::clamp(dt, 0.001f, .1f);
        ImGui::NewFrame(); draw(); ImGui::Render(); auto* data = ImGui::GetDrawData();
        if (data->Textures) for (auto* t : *data->Textures) {
            if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) {
                auto id = static_cast<uint64_t>(t->UniqueID) + 1;
                std::vector<unsigned char> rgba;
                auto* pixels = static_cast<const unsigned char*>(t->GetPixels());
                if (t->BytesPerPixel == 1) { rgba.resize(t->Width * t->Height * 4); for (int n = 0; n < t->Width * t->Height; ++n) { rgba[n * 4] = rgba[n * 4 + 1] = rgba[n * 4 + 2] = 255; rgba[n * 4 + 3] = pixels[n]; } pixels = rgba.data(); }
                texture(user, id, t->Width, t->Height, pixels); t->SetTexID(id); t->SetStatus(ImTextureStatus_OK);
            } else if (t->Status == ImTextureStatus_WantDestroy) { texture(user, t->GetTexID(), 0, 0, nullptr); t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
        }
        for (const auto* list : data->CmdLists) {
            vertices.clear(); for (const auto& v : list->VtxBuffer) vertices.push_back({v.pos.x, v.pos.y, v.uv.x, v.uv.y, v.col});
            for (const auto& c : list->CmdBuffer) {
                if (c.UserCallback) continue;
                indices.clear(); for (unsigned int n = 0; n < c.ElemCount; ++n) indices.push_back(list->IdxBuffer[c.IdxOffset + n] + c.VtxOffset);
                CyNativeDraw draw{vertices.data(), static_cast<uint32_t>(vertices.size()), indices.data(), static_cast<uint32_t>(indices.size()), c.GetTexID(), c.ClipRect.x, c.ClipRect.y, c.ClipRect.z, c.ClipRect.w}; sink(user, &draw);
            }
        }
    }
};
} // namespace cyue
extern "C" {
void* cyue_view_create(void* service, const char* context, char** error) { try { return new cyue::View(*static_cast<cyue::Service*>(service), cyue::parse_json(context)); } catch (...) { if (error) *error = cyue::output(cyue::failure()); return nullptr; } }
void cyue_view_destroy(void* view) { try { delete static_cast<cyue::View*>(view); } catch (...) {} }
char* cyue_view_command(void* view, const char* json) { try { auto* v = static_cast<cyue::View*>(view); cyue::ContextScope scope(v->imgui); return cyue::output(v->command(cyue::parse_json(json))); } catch (...) { return cyue::output(cyue::failure()); } }
void cyue_view_input(void* view, const char* json) { try { auto* v = static_cast<cyue::View*>(view); cyue::ContextScope scope(v->imgui); v->input(cyue::parse_json(json)); } catch (...) {} }
void cyue_view_frame(void* view, float w, float h, float dt, CyNativeTexture texture, CyNativeDrawSink sink, void* user) {
    try { auto* v = static_cast<cyue::View*>(view); cyue::ContextScope scope(v->imgui); v->frame(w, h, dt, texture, sink, user); } catch (...) { /* Never unwind through Unreal. Diagnostics are exposed through command/state. */ }
}
}
