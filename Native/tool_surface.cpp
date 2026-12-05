// Copyright (c) 2026 Cyberalien. MIT; see LICENCES/CyUEMCPSDK-MIT.txt.
#include "tool_surface.hpp"
#ifdef CYMCP_HAS_CODE_MODE
#include <cymcp/code_mode.hpp>
#endif
#include <algorithm>
#include <fstream>
#include <optional>
#include <set>

namespace cyue {
using namespace cymcp;
namespace {
Policy local_policy() {
    return Policy([](const CallContext& c, const auto&, const auto&) {
        return c.principal == "local" || c.principal == "authenticated-local" || c.principal == "unauthenticated-local"
            ? Decision::allow : Decision::deny;
    });
}
std::string file_uri(const std::filesystem::path& path) {
    const auto utf8 = std::filesystem::absolute(path).generic_u8string();
    const std::string source(utf8.begin(), utf8.end());
    std::string result = source.starts_with('/') ? "file://" : "file:///";
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : source) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~') result += char(c);
        else { result += '%'; result += hex[c >> 4]; result += hex[c & 15]; }
    }
    return result;
}
// Only explicitly declared documentation files are readable. The first read creates an
// immutable bounded snapshot; neither constructing a gateway nor listing links reads a body.
void document_resource(ResourceRegistry& resources, const Json& entry, const std::filesystem::path& root) {
    if (!entry.contains("resource_path")) return;
    if (root.empty()) throw Error("InvalidOptions", "Documentation resources require a host-selected documentation root");
    const auto base = std::filesystem::canonical(root);
    const auto relative = std::filesystem::u8path(entry.at("resource_path").get<std::string>());
    if (relative.empty() || relative.is_absolute()) throw Error("InvalidOptions", "Documentation resource paths must be relative");
    const auto path = std::filesystem::canonical(base / relative);
    const auto inside = path.lexically_relative(base);
    if (inside.empty() || *inside.begin() == ".." || !std::filesystem::is_regular_file(path))
        throw Error("InvalidOptions", "Documentation resources must stay inside their host-selected root");
    const auto bytes = std::filesystem::file_size(path);
    if (bytes > 8 * 1024 * 1024) throw Error("InvalidOptions", "Documentation text resources are limited to 8 MiB");
    struct Snapshot { std::mutex mutex; std::optional<std::string> bytes; };
    auto snapshot = std::make_shared<Snapshot>();
    Resource resource;
    resource.uri = entry.at("uri"); resource.name = entry.at("title");
    resource.description = entry.value("description", std::string("Application documentation, loaded only when read"));
    resource.mime_type = entry.value("mime_type", std::string("text/markdown")); resource.size = static_cast<std::size_t>(bytes);
    resource.read = [path, bytes, snapshot](std::size_t offset, std::size_t length, const CallContext& c) {
        CYMCP_INSIGHT_SCOPE("CyUE/Documentation/Read");
        c.cancellation.check(); std::lock_guard lock(snapshot->mutex);
        if (!snapshot->bytes) {
            // Recheck symlinks before opening; a later file change cannot mix resource pages.
            if (std::filesystem::canonical(path) != path || std::filesystem::file_size(path) != bytes)
                throw Error("ResourceChanged", "Documentation changed; restart this integration before reading it");
            std::ifstream file(path, std::ios::binary);
            if (!file) throw Error("ResourceUnavailable", "Cannot read the configured documentation resource");
            std::string text(static_cast<std::size_t>(bytes), '\0');
            for (std::size_t n = 0; n < text.size();) {
                c.cancellation.check(); const auto count = std::min<std::size_t>(32768, text.size() - n);
                if (!file.read(text.data() + n, static_cast<std::streamsize>(count)))
                    throw Error("ResourceChanged", "Documentation changed during its first read");
                n += count;
            }
            if (file.peek() != std::char_traits<char>::eof()) throw Error("ResourceChanged", "Documentation size changed");
            snapshot->bytes = std::move(text);
        }
        return offset >= snapshot->bytes->size() ? std::string() : snapshot->bytes->substr(offset, length);
    };
    resources.add(std::move(resource));
}
void documentation(ToolGatewayOptions& gateway, ResourceRegistry& resources, const Json& config,
                   const std::filesystem::path& root) {
    if (!config.value("enabled", false)) return;
    Json entries = config.value("entries", Json::array());
    if (entries.empty()) {
        if (root.empty()) throw Error("InvalidOptions", "Default documentation requires a host-selected documentation root");
        entries = Json::array({
            {{"id", "ai-guide"}, {"title", "CyUEMCPSDK agent guide"}, {"kind", "ai"}, {"format", "markdown"},
             {"mime_type", "text/markdown"}, {"language", "en"}, {"uri", "app://unreal/docs/ai"}, {"resource_path", "AgentGuide.md"}},
            {{"id", "app-reference"}, {"title", "Unreal tools and configuration reference"}, {"format", "markdown"},
             {"mime_type", "text/markdown"}, {"language", "en"}, {"uri", "app://unreal/docs/reference"}, {"resource_path", "AgentReference.md"}},
            {{"id", "manual-en"}, {"title", "CyUEMCPSDK complete manual"}, {"format", "cydoc"}, {"mime_type", "text/html"},
             {"language", "en"}, {"uri", file_uri(root / "Documentation.html") + "#/en/overview"}},
            {{"id", "manual-fr"}, {"title", "Manuel complet CyUEMCPSDK"}, {"format", "cydoc"}, {"mime_type", "text/html"},
             {"language", "fr"}, {"uri", file_uri(root / "Documentation.html") + "#/fr/overview"}}});
    }
    if (!entries.is_array()) throw Error("InvalidOptions", "documentation.entries must be an array");
    for (const auto& entry : entries) {
        DocumentationLink link;
        link.id = entry.at("id"); link.title = entry.at("title"); link.uri = entry.at("uri");
        link.kind = entry.value("kind", "app"); link.format = entry.value("format", "link");
        link.mime_type = entry.value("mime_type", ""); link.description = entry.value("description", "");
        link.language = entry.value("language", ""); link.version = entry.value("version", "");
        gateway.documentation.push_back(std::move(link));
        document_resource(resources, entry, root);
    }
}
} // namespace
bool ToolSurface::code_mode_compiled() {
#ifdef CYMCP_HAS_CODE_MODE
    return true;
#else
    return false;
#endif
}
std::string ToolSurface::categorized_name(const std::string& name) {
    if (name.find('.') != std::string::npos) return name;
    // Longest families first. Legacy names remain searchable in each description.
    for (const char* prefix : {"ue_material_instance_", "ue_motion_design_", "ue_control_rig_", "ue_anim_graph_",
         "ue_reflection_", "ue_blueprint_", "ue_animation_", "ue_niagara_", "ue_material_", "ue_metasound_",
         "ue_sound_cue_", "ue_cascade_", "ue_python_", "ue_task_", "ue_support_", "ue_pcg_"}) {
        const std::string p(prefix);
        if (name.starts_with(p)) return p.substr(0, p.size() - 1) + "." + name.substr(p.size());
    }
    if (name == "ue_assets_search") return "ue_assets.search";
    if (name == "ue_asset_inspect") return "ue_assets.inspect";
    if (name == "ue_supports_list") return "ue_support.list";
    for (const char* prefix : {"ue_actors_", "ue_actor_", "ue_levels_", "ue_level_", "ue_object_"}) {
        const std::string p(prefix);
        if (name.starts_with(p)) {
            const auto group = p.starts_with("ue_actor") ? "ue_actors." : p.starts_with("ue_level") ? "ue_levels." : "ue_objects.";
            return group + name.substr(p.size());
        }
    }
    if (name.starts_with("ue_")) return "ue_editor." + name.substr(3);
    return name; // Existing product dot prefixes and business identifiers are preserved.
}
ToolSurface::ToolSurface(std::shared_ptr<const Registry> source, const Json& options,
                         const std::filesystem::path& documentation_root) : source_(std::move(source)) {
    CYMCP_INSIGHT_SCOPE("CyUE/Tools/Configure");
    categorized_ = std::make_shared<Registry>(local_policy());
    ToolGatewayOptions gateway;
    gateway.page_size = options.value("page_size", gateway.page_size);
    gateway.inline_bytes = options.value("inline_bytes", gateway.inline_bytes);
    const auto storage = options.value("storage", Json::object());
    gateway.resources.chunk_bytes = storage.value("chunk_bytes", gateway.resources.chunk_bytes);
    gateway.resources.max_stored_bytes = storage.value("memory_bytes", gateway.resources.max_stored_bytes);
    gateway.resources.max_stored_results = storage.value("results", gateway.resources.max_stored_results);
    gateway.resources.result_ttl = std::chrono::milliseconds(storage.value("ttl_ms", gateway.resources.result_ttl.count()));
    resources_ = std::make_shared<ResourceRegistry>(local_policy(), gateway.resources);
    documentation(gateway, *resources_, options.value("documentation", Json::object()), documentation_root);
    sync();
    if (options.value("code_mode", false)) {
#ifdef CYMCP_HAS_CODE_MODE
        CodeModeOptions code;
        code.gateway = gateway;
        const auto limits = options.value("code_mode_limits", Json::object());
        code.memory_bytes = limits.value("memory_bytes", code.memory_bytes);
        code.stack_bytes = limits.value("stack_bytes", code.stack_bytes);
        code.cpu_budget = std::chrono::milliseconds(limits.value("cpu_ms", code.cpu_budget.count()));
        code.source_bytes = limits.value("source_bytes", code.source_bytes);
        code.json_bytes = limits.value("json_bytes", code.json_bytes);
        code.pending_calls = limits.value("pending_calls", code.pending_calls);
        // Unreal's game-thread/task handlers remain sequential even if JS uses Promise.all.
        exposed_ = CodeModeGateway(categorized_, code, resources_).tools();
#else
        throw Error("Unsupported", "Build with CYMCP_BUILD_CODE_MODE=ON before enabling embedded Code Mode");
#endif
    } else if (options.value("deferred_tools", true) || !gateway.documentation.empty())
        exposed_ = ToolGateway(categorized_, gateway, resources_).tools();
    else exposed_ = source_;
}
void ToolSurface::sync() {
    CYMCP_INSIGHT_SCOPE("CyUE/Tools/Refresh");
    std::lock_guard lock(mutex_);
    const auto current = source_->describe();
    std::map<std::string, Json> before;
    for (const auto& descriptor : previous_) before.emplace(descriptor.at("name"), descriptor);
    std::set<std::string> names;
    for (const auto& descriptor : current) {
        const std::string original = descriptor.at("name"), name = categorized_name(original);
        if (!names.insert(name).second) throw Error("DuplicateOperation", "Categorized operation names collide; use distinct product prefixes");
        const auto found = before.find(original);
        if (found != before.end() && found->second == descriptor) { before.erase(found); continue; }
        Operation op;
        op.name = name; op.description = descriptor.value("description", original) + " Native operation: " + original + ".";
        op.input_schema = descriptor.at("inputSchema"); op.output_schema = descriptor.value("outputSchema", Json::object());
        op.read_only = descriptor.value("annotations", Json::object()).value("readOnlyHint", false);
        op.handler = [source = source_, original](const Json& p, const CallContext& c) { return source->invoke(original, p, c); };
        if (found == before.end()) categorized_->add(std::move(op));
        else { categorized_->replace(std::move(op)); before.erase(found); }
    }
    for (const auto& [name, descriptor] : before) categorized_->remove(categorized_name(name));
    previous_ = current;
}
} // namespace cyue
