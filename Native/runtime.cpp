#include "host.hpp"
#include "commands.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
namespace cyue {
namespace {
std::string_view access_id(LocalAccessSettings access) {
    for (const auto& option : chat_example::mcp_access_options)
        if (local_access_settings(option.profile) == access) return option.id;
    throw Error("InvalidOptions", "Unknown local MCP access profile");
}
Json native_schema(Json schema) {
    // Explicit migration of the old *annotation*, not an unsupported validation rule.
    if (schema.contains("x-cy-kind")) {
        if (schema.at("x-cy-kind") != "File") throw Error("UnsupportedSchema", "Unknown legacy file annotation");
        schema.erase("x-cy-kind");
        schema["description"] = schema.value("description", std::string()) + " Task-owned file path; export before task finish.";
    }
    if (schema.contains("properties")) for (auto& entry : schema["properties"].items()) entry.value() = native_schema(entry.value());
    for (const char* key : {"items", "not", "if", "then", "else", "additionalProperties"})
        if (schema.contains(key) && schema[key].is_object()) schema[key] = native_schema(schema[key]);
    for (const char* key : {"allOf", "anyOf", "oneOf"})
        if (schema.contains(key)) for (auto& child : schema[key]) child = native_schema(child);
    return schema;
}
}
char* output(const Json& value) {
    auto text = value.dump();
    auto result = new char[text.size() + 1];
    std::memcpy(result, text.c_str(), text.size() + 1);
    return result;
}
Json failure() {
    try { throw; }
    catch (const Error& e) { return {{"error", {{"code", e.code}, {"message", e.what()}}}}; }
    catch (const std::exception&) { return {{"error", {{"code", "InvalidRequest"}, {"message", "Invalid native host request"}}}}; }
    catch (...) { return {{"error", {{"code", "InternalError"}, {"message", "Native host failure"}}}}; }
}
std::string text_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw Error("FileNotFound", "Cannot open native configuration");
    return {std::istreambuf_iterator<char>(file), {}};
}
void write_json(const std::filesystem::path& path, const Json& value) {
    auto staging = path; staging += "." + random_token(16) + ".tmp";
    auto file = open_private_output_file(staging);
    auto text = value.dump(2);
    if (std::fwrite(text.data(), 1, text.size(), file.get()) != text.size())
        throw Error("OutputError", "Cannot write native configuration");
    file.reset();
#ifdef _WIN32
    // Atomic replacement, including an existing profile file.
    extern bool replace_file(const std::filesystem::path&, const std::filesystem::path&);
    if (!replace_file(staging, path)) { std::filesystem::remove(staging); throw Error("OutputError", "Cannot publish native configuration"); }
#else
    std::filesystem::rename(staging, path);
#endif
}
Task::Task(std::filesystem::path root, std::string principal) : id(random_token(16)), owner(std::move(principal)), workspace(root / id) { private_directory(workspace); }
Task::~Task() { try { finish(); } catch (...) {} }
void Task::finish() {
    std::lock_guard lock(mutex);
    active = false;
    // Only this adapter's fresh private workspace. Never project files/assets or model weights.
    std::filesystem::remove_all(workspace);
}
Service::Service(Json config, CyNativeHost callbacks) : host(callbacks) {
    root = std::filesystem::u8path(config.at("storage").get<std::string>());
    project = std::filesystem::u8path(config.at("project").get<std::string>());
    version = config.value("version", std::string(CYUE_INTEGRATION_VERSION));
    private_directory(root); private_directory(root / "tasks"); private_directory(root / "exports");
    // Host-owned configuration, never supplied in a business call or downloaded by an agent.
    tool_settings = config.value("app_commands", Json::object());
    if (std::filesystem::exists(root / "sdk_options.json"))
        tool_settings = parse_json(text_file(root / "sdk_options.json")).value("app_commands", tool_settings);
    documentation_root = std::filesystem::u8path(config.value("documentation_root", std::string()));
    if (config.value("editor_defaults", false)) {
        Json defaults{{"deferred_tools", true}, {"code_mode", ToolSurface::code_mode_compiled()},
                      {"documentation", {{"enabled", true}}}};
        defaults.merge_patch(tool_settings); // Explicit host/file choices override the Editor preset.
        tool_settings = std::move(defaults);
    }
    descriptors = config.value("operations", Json::array());
    if (std::filesystem::exists(root / "profiles.json"))
        profiles = parse_json(text_file(root / "profiles.json"));
    else if (config.contains("profiles") && !config["profiles"].empty())
        profiles = config["profiles"];
    if (!profiles.is_array()) throw Error("InvalidProfiles", "Profiles must be an array");
    if (profiles.empty()) {
        for (const auto& d : providers->describe()) {
            const auto id = d.at("id").get<std::string>();
            auto defaults = d.at("defaults"); auto settings = defaults.value("settings", Json::object());
            if (!defaults.value("base_url", std::string()).empty()) settings["base_url"] = defaults.at("base_url");
            profiles.push_back({{"id", id}, {"name", d.at("name")}, {"provider", id}, {"model", ""},
                {"access", "read-only"}, {"startup", id == "codex"}, {"executable", ""},
                {"settings", settings},
                {"api_key_env", d.value("defaults", Json::object()).value("credential_env", std::string())}});
        }
        auto codex = std::find_if(profiles.begin(), profiles.end(), [](const auto& p) { return p.at("provider") == "codex"; });
        if (codex != profiles.end()) std::rotate(profiles.begin(), codex, codex + 1);
    }
    save_profiles();
    connection_file = std::filesystem::u8path(config.value("connection_file", std::string()));
    connection_metadata = config.value("connection_metadata", Json::object());
    const auto plugin_name = connection_metadata.value("plugin_display_name", connection_metadata.value("plugin", std::string("Cy Unreal MCP")));
    const auto plugin_id = connection_metadata.value("plugin", plugin_name);
    const auto project_name = connection_metadata.value("project_name", path_utf8(project.filename()));
    server_name = plugin_name + (plugin_id == plugin_name ? std::string() : " [" + plugin_id + "]") + " - " + project_name;
    if (connection_metadata.contains("engine_version")) server_name += " (UE " + connection_metadata.at("engine_version").get<std::string>() + ")";
    if (connection_metadata.contains("pid")) server_name += " [PID " + connection_metadata.at("pid").dump() + "]";
    for (auto& ch : server_name) if (static_cast<unsigned char>(ch) < 32) ch = ' ';
    if (server_name.size() > 512) throw Error("InvalidOptions", "MCP instance name is too long");
    mcp_auto_start = config.value("mcp_auto_start", true);
    if (std::filesystem::exists(root / "mcp_lifecycle.json"))
        mcp_auto_start = parse_json(text_file(root / "mcp_lifecycle.json")).at("auto_start").get<bool>();
    operations = registry();
    surface = make_surface(operations);
    McpServerOptions options;
    options.changes = changes;
    options.resources = surface->resources();
    mcp = std::make_shared<McpServer>(*surface->tools(), server_name, options);
    // Unadvertised compatibility route: old tools/call IDs retain their schemas and policies.
    // New clients bootstrap only the gateway's five/six definitions.
    if (surface->tools() != operations) legacy_mcp = std::make_shared<McpServer>(*operations, server_name, options);
    const auto saved_access = root / "mcp_access.json";
    const auto profile = std::filesystem::exists(saved_access)
        ? parse_json(text_file(saved_access)) : Json{{"access_profile", config.value("mcp_access_profile", "free")}};
    access = chat_example::mcp_access_from_config(profile);
    if (mcp_auto_start) {
        try { start_mcp(); } catch (...) { /* Keep chat/settings usable; report the listener error. */ }
    }
}
Service::~Service() {
    stopping = true;
    { std::lock_guard lock(mutex); local_cancellation.cancel(); }
    if (mcp) mcp->cancel_all();
    if (legacy_mcp) legacy_mcp->cancel_all();
    stop_mcp();
    local.reset();
}
Json Service::connection_info() {
    std::lock_guard lock(mcp_mutex);
    return describe_mcp(access.load(), url, token);
}
Json Service::describe_mcp(LocalAccessSettings selected, const std::string& endpoint, const std::string& credential) const {
    auto info = connection_metadata;
    info.update({{"url", endpoint}, {"token", credential}, {"version", cymcp::version}, {"sdk_commit", CYUE_SDK_COMMIT},
                 {"integration_version", CYUE_INTEGRATION_VERSION},
                 {"server_name", server_name}, {"state", mcp_state}, {"running", !endpoint.empty()},
                 {"auto_start", mcp_auto_start}, {"last_error", mcp_error},
                 {"native", true}, {"mcp_access_profile", access_id(selected)}, {"require_token", selected.require_token},
                 {"tool_gateway", surface->tools() != operations}, {"code_mode", tool_settings.value("code_mode", false)},
                 {"code_mode_compiled", ToolSurface::code_mode_compiled()}});
    return info;
}
Json Service::mcp_status() {
    std::lock_guard lock(mcp_mutex);
    auto info = describe_mcp(access.load(), url, "");
    info.erase("token");
    return info;
}
void Service::configure_mcp_auto_start(bool enabled) {
    std::lock_guard lock(mcp_mutex);
    write_json(root / "mcp_lifecycle.json", {{"auto_start", enabled}});
    mcp_auto_start = enabled; // Next service initialization; no implicit start or stop.
    if (server && !connection_file.empty()) write_json(connection_file, describe_mcp(access.load(), url, token));
}
void Service::start_mcp() {
    std::lock_guard lifecycle(mcp_lifecycle_mutex);
    LocalAccessSettings selected;
    { std::lock_guard lock(mcp_mutex); if (server) return; mcp_state = "starting"; mcp_error.clear(); selected = access.load(); }
    try {
        const auto dispatch = [this](const Json& request, const CallContext& context) { return call(request, context); };
        auto credential = selected.require_token ? random_token(32) : std::string{};
        auto listener = selected.require_token ? std::make_unique<LocalHttpServer>(credential, dispatch)
            : std::make_unique<LocalHttpServer>(LocalHttpServer::UnauthenticatedLoopback{}, dispatch);
        auto endpoint = "http://127.0.0.1:" + std::to_string(listener->start()) + "/mcp";
        Json descriptor;
        { std::lock_guard lock(mcp_mutex); descriptor = describe_mcp(selected, endpoint, credential); descriptor["state"] = "running"; }
        if (!connection_file.empty()) write_json(connection_file, descriptor);
        std::lock_guard lock(mcp_mutex);
        url = std::move(endpoint); token = std::move(credential); server = std::move(listener);
        mcp_state = "running"; mcp_published_connection = !connection_file.empty();
    } catch (...) {
        std::lock_guard lock(mcp_mutex);
        mcp_state = "error"; mcp_error = "MCP listener could not start or publish its connection file.";
        throw;
    }
}
void Service::stop_mcp() {
    std::lock_guard lifecycle(mcp_lifecycle_mutex);
    std::unique_ptr<LocalHttpServer> listener;
    {
        std::lock_guard lock(mcp_mutex);
        listener = std::move(server); mcp_state = listener ? "stopping" : "stopped";
        if (mcp_published_connection) {
            // Delete only the descriptor this runtime published, never a directory or replacement file.
            std::error_code ignored;
            if (std::filesystem::is_regular_file(connection_file, ignored) && !std::filesystem::is_symlink(connection_file, ignored)) {
                try {
                    if (parse_json(text_file(connection_file)).value("url", std::string()) == url)
                        std::filesystem::remove(connection_file, ignored);
                } catch (...) { /* A replaced/invalid descriptor belongs to its writer. */ }
            }
        }
        mcp_published_connection = false; token.clear(); url.clear();
    }
    // Never hold the status mutex while joining HTTP callbacks: instance info also reads status.
    if (mcp) mcp->cancel_all();
    if (legacy_mcp) legacy_mcp->cancel_all();
    if (listener) listener->stop();
    std::lock_guard lock(mcp_mutex); mcp_state = "stopped"; mcp_error.clear();
}
void Service::configure_mcp_access(LocalAccessSettings selected) {
    std::lock_guard lifecycle(mcp_lifecycle_mutex);
    std::lock_guard lock(mcp_mutex);
    const auto previous = access.load();
    if (server && selected.require_token != previous.require_token)
        throw Error("Busy", "Stop local MCP before changing its token requirement");
    if (selected == previous) return;
    const bool published = server && !connection_file.empty();
    if (published) write_json(connection_file, describe_mcp(selected, url, token));
    try {
        write_json(root / "mcp_access.json", {{"access_profile", access_id(selected)}});
    } catch (...) {
        if (published) write_json(connection_file, describe_mcp(previous, url, token));
        throw;
    }
    access = selected;
}
std::shared_ptr<Task> Service::task(const std::string& owner) {
    auto value = std::make_shared<Task>(root / "tasks", owner);
    std::lock_guard lock(mutex); tasks.emplace(value->id, value); return value;
}
Json Service::profile(const std::string& id) {
    std::lock_guard lock(mutex);
    for (const auto& p : profiles) if (p.at("id") == id) return p;
    throw Error("ProfileUnavailable", "Select an existing connection profile");
}
void Service::save_profiles() { write_json(root / "profiles.json", profiles); }
ProviderConfig Service::provider_config(const Json& p, const std::shared_ptr<Task>& owned) {
    ProviderConfig config;
    config.process.cwd = project;
    config.settings = p.value("settings", Json::object());
    config.settings.erase("api_key"); config.settings.erase("token");
    const auto id = p.at("provider").get<std::string>();
    config.process.executable = std::filesystem::u8path(p.value("executable", std::string()));
    if (p.contains("arguments")) config.process.arguments = p["arguments"].get<std::vector<std::string>>();
    std::string env = p.value("api_key_env", std::string());
    if (env.empty()) {
        if (id == "anthropic") env = "ANTHROPIC_API_KEY";
        if (id == "openrouter") env = "OPENROUTER_API_KEY";
        if (id == "openai") env = "OPENAI_API_KEY";
    }
    if (!env.empty()) {
        if (env.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos)
            throw Error("InvalidOptions", "API key field must name an environment variable");
        if (const auto* key = std::getenv(env.c_str())) config.api_key = key;
    }
    if (id == "llama.cpp") {
        std::lock_guard lock(mutex);
        if (!local_url.empty()) { config.settings["base_url"] = local_url; config.api_key = local_key; }
    }
    // Provider filesystem rights never imply unrestricted shell/network access.
    const bool edit = p.value("access", "read-only") == "workspace-write";
    config.settings["allow_all_actions"] = false;
    if (id == "codex") {
        config.settings["sandbox"] = edit ? "workspace-write" : "read-only";
        config.settings["approval_policy"] = "never";
    }
    if (id == "claude-code") {
        config.settings["setting_sources"] = "";
        config.settings["allowed_tools"] = edit ? Json{"Read", "Glob", "Grep", "Edit", "Write"} : Json{"Read", "Glob", "Grep"};
        if (edit) config.process.arguments.insert(config.process.arguments.end(), {"--allowedTools", "Read,Glob,Grep,Edit(" + path_utf8(project) + "/**),Write(" + path_utf8(project) + "/**)"});
    }
    for (const auto& d : providers->describe()) if (d.at("id") == id) {
        const auto& defaults = d.at("defaults");
        if (!defaults.at("executables").empty() || !config.process.executable.empty()) {
            // Use the official discovery resolver (including npm entry scripts), without a shell.
            ProviderDiscoveryHints recipe;
            recipe.executables = defaults.at("executables").get<std::vector<std::string>>();
            recipe.npm_packages = defaults.at("npm_packages").get<std::vector<std::string>>();
            config.process = resolve_provider_process(recipe, config.process);
        }
        break;
    }
    // Only SDK transports supporting host registries receive them.
    if (owned && p.value("unreal_tools", false) && supports_host_registry(id)) {
        config.tools = registry(owned);
        config.settings["deferred_tools"] = false; // The application constructs its own configured gateway.
    }
    return config;
}
Json Service::invoke(const Json& descriptor, const Json& arguments, const CallContext& context, const std::shared_ptr<Task>& bound) {
    CYMCP_INSIGHT_SCOPE("CyUE/Service/Invoke");
    context.cancellation.check();
    if (stopping) throw Error("Cancelled", "Editor is shutting down");
    const bool mutates = descriptor.value("mutates", false);
    if (mutates && !((descriptor.at("id") == "ue_python_execute" || descriptor.at("id") == "ue_reflection_call") ? writes.load() : registered_writes()))
        throw Error("AccessDenied", "Enable registered Unreal modifications in Permissions");
    std::shared_ptr<Task> owned = bound;
    auto params = arguments;
    if (!owned) {
        const auto id = params.value("taskId", std::string()); params.erase("taskId");
        std::lock_guard lock(mutex);
        if (!id.empty()) {
            auto it = tasks.find(id);
            if (it == tasks.end() || it->second->owner != context.principal) throw Error("TaskInvalid", "Unknown task for this connection");
            owned = it->second;
        }
    }
    const bool automatic = !owned;
    if (!owned) owned = task(context.principal);
    struct AutomaticTask {
        Service& service; std::shared_ptr<Task> task; bool keep;
        ~AutomaticTask() { if (!keep) { std::lock_guard lock(service.mutex); service.tasks.erase(task->id); } }
    } automatic_task{*this, owned, !automatic};
    std::lock_guard task_lock(owned->mutex);
    if (!owned->active) throw Error("TaskInvalid", "Task is closed");
    std::vector<char> buffer(8 * 1024 * 1024);
    auto check = [](void* data) -> int { return static_cast<const Cancellation*>(data)->cancelled() ? 1 : 0; };
    auto serialized = params.dump();
    const auto count = host.invoke(host.user, descriptor.at("id").get_ref<const std::string&>().c_str(), serialized.c_str(),
        path_utf8(owned->workspace).c_str(), owned->id.c_str(), check, const_cast<Cancellation*>(&context.cancellation), buffer.data(), static_cast<uint32_t>(buffer.size()));
    if (count < 1 || static_cast<size_t>(count) >= buffer.size()) throw Error("OutputError", "Native operation returned an invalid response size");
    auto response = parse_json(std::string(buffer.data(), count), buffer.size());
    if (response.contains("error")) throw Error(response["error"].value("code", "OperationFailed"), response["error"].value("message", "Native operation failed"));
    auto result = response.at("result");
    // A reflected type/asset may also have a field named path. Only an actual file
    // inside this task's workspace transfers temporary-file ownership to the caller.
    if (result.contains("path") && result.at("path").is_string()) {
        std::error_code ec;
        const auto candidate = std::filesystem::u8path(result.at("path").get<std::string>());
        if (std::filesystem::is_regular_file(candidate, ec)) {
            const auto file = std::filesystem::weakly_canonical(candidate, ec);
            if (!ec) {
                const auto relative = file.lexically_relative(std::filesystem::weakly_canonical(owned->workspace));
                if (!relative.empty() && !relative.is_absolute() && *relative.begin() != "..") {
                    result["taskId"] = owned->id; automatic_task.keep = true;
                }
            }
        }
    }
    return result;
}
void Service::register_operation(Registry& registry, const Json& descriptor, const std::shared_ptr<Task>& bound, bool replace) {
    Operation op;
    op.name = descriptor.at("id");
    op.description = descriptor.value("description", op.name);
    op.read_only = !descriptor.value("mutates", false);
    op.input_schema = native_schema(descriptor.at("inputSchema"));
    op.output_schema = native_schema(descriptor.at("outputSchema"));
    if (!bound) op.input_schema["properties"]["taskId"] = {{"type", "string"}, {"description", "Optional private SDK task returned by ue_task_begin"}};
    if (op.output_schema.contains("properties") && op.output_schema["properties"].contains("path"))
        op.output_schema["properties"]["taskId"] = {{"type", "string"}};
    if (descriptor.contains("x-cy-unreal")) op.description += " Effects: " + descriptor["x-cy-unreal"].dump();
    op.handler = [this, descriptor, bound](const auto& p, const auto& c) { return invoke(descriptor, p, c, bound); };
    if (replace) registry.replace(std::move(op));
    else registry.add(std::move(op));
}
void Service::refresh_operations(Json descriptions) {
    std::lock_guard lock(mutex);
    std::map<std::string, Json> before, after;
    for (const auto& descriptor : descriptors) before.emplace(descriptor.at("id"), descriptor);
    for (const auto& descriptor : descriptions) after.emplace(descriptor.at("id"), descriptor);
    if (before == after) return;
    const auto update = [&](Registry& target, const std::shared_ptr<Task>& bound) {
        for (const auto& [name, descriptor] : before)
            if (!after.contains(name)) target.remove(name);
        for (const auto& [name, descriptor] : after) {
            const auto previous = before.find(name);
            if (previous == before.end() || previous->second != descriptor)
                register_operation(target, descriptor, bound, previous != before.end());
        }
    };
    update(*operations, {});
    for (auto it = chat_registries.begin(); it != chat_registries.end();) {
        auto target = it->first.lock();
        auto bound = it->second.lock();
        if (target && bound) { update(*target, bound); ++it; }
        else it = chat_registries.erase(it);
    }
    descriptors = std::move(descriptions);
    for (auto it = tool_surfaces.begin(); it != tool_surfaces.end();) {
        if (auto active = it->lock()) { active->sync(); ++it; }
        else it = tool_surfaces.erase(it);
    }
    changes->publish("tools");
}
std::shared_ptr<ToolSurface> Service::make_surface(std::shared_ptr<const Registry> source) {
    auto active = std::make_shared<ToolSurface>(std::move(source), tool_settings, documentation_root);
    std::lock_guard lock(mutex);
    // A catalogue update may have raced construction before this surface was tracked.
    active->sync();
    std::erase_if(tool_surfaces, [](const auto& entry) { return entry.expired(); });
    tool_surfaces.push_back(active);
    return active;
}
std::shared_ptr<Registry> Service::registry(std::shared_ptr<Task> bound) {
    auto result = std::make_shared<Registry>(Policy([](const auto& c, const auto&, const auto&) {
        return c.principal == "authenticated-local" || c.principal == "unauthenticated-local" || c.principal == "local"
            ? Decision::allow : Decision::deny;
    }));
    {
        std::lock_guard lock(mutex);
        for (const auto& descriptor : descriptors) register_operation(*result, descriptor, bound);
        if (bound) {
            std::erase_if(chat_registries, [](const auto& entry) { return entry.first.expired(); });
            chat_registries.emplace_back(result, bound);
        }
    }
    {
        Operation instance; instance.name = "ue_instance_info";
        instance.description = "Identify this Unreal MCP instance: owning plugin, project name/path, engine version and engine paths, PID and server state. Read-only host metadata; no credentials.";
        instance.read_only = true;
        instance.handler = [this](const auto&, const auto&) { return mcp_status(); };
        result->add(std::move(instance));
    }
    if (!bound) {
        Operation begin; begin.name = "ue_task_begin"; begin.description = "Create a private native SDK task for imports and generated files; no project assets are owned by it.";
        begin.handler = [this](const auto&, const auto& c) { auto t = task(c.principal); return Json{{"taskId", t->id}}; }; result->add(std::move(begin));
        Operation finish; finish.name = "ue_task_finish"; finish.description = "Remove only this task's temporary files after its active calls complete. Integrated Unreal assets remain in the project.";
        finish.input_schema = {{"type", "object"}, {"properties", {{"taskId", {{"type", "string"}}}}}, {"required", {"taskId"}}, {"additionalProperties", false}};
        finish.handler = [this](const auto& p, const auto& c) {
            std::shared_ptr<Task> t;
            { std::lock_guard lock(mutex); auto it = tasks.find(p.at("taskId")); if (it == tasks.end() || it->second->owner != c.principal) throw Error("TaskInvalid", "Unknown owned task"); t = it->second; tasks.erase(it); }
            t->finish(); return Json{{"finished", true}};
        }; result->add(std::move(finish));
        for (bool importing : {true, false}) {
            Operation file; file.name = importing ? "ue_task_import" : "ue_task_export";
            file.description = importing ? "Copy an existing regular file into a private task; originals are preserved." : "Keep a task-owned file in this integration's persistent exports folder before finishing the task.";
            file.input_schema = {{"type", "object"}, {"properties", {{"taskId", {{"type", "string"}}}, {"path", {{"type", "string"}}}}}, {"required", {"taskId", "path"}}, {"additionalProperties", false}};
            file.handler = [this, importing](const auto& p, const auto& c) {
                std::shared_ptr<Task> t;
                { std::lock_guard lock(mutex); auto it = tasks.find(p.at("taskId")); if (it == tasks.end() || it->second->owner != c.principal) throw Error("TaskInvalid", "Unknown owned task"); t = it->second; }
                std::lock_guard task_lock(t->mutex); if (!t->active) throw Error("TaskInvalid", "Task is closed");
                auto source = std::filesystem::canonical(std::filesystem::u8path(p.at("path").template get<std::string>()));
                if (!std::filesystem::is_regular_file(source)) throw Error("InvalidInput", "Regular file required");
                if (!importing) { auto relative = source.lexically_relative(std::filesystem::canonical(t->workspace)); if (relative.empty() || *relative.begin() == "..") throw Error("AccessDenied", "Only task-owned files can be exported"); }
                auto dest = (importing ? t->workspace : root / "exports") / (random_token(16) + "-" + path_utf8(source.filename()));
                std::filesystem::copy_file(source, dest); return Json{{"path", path_utf8(dest)}, {"taskId", t->id}};
            }; result->add(std::move(file));
        }
    }
    return result;
}
Json Service::call(const Json& j, const CallContext& c) {
    CYMCP_INSIGHT_SCOPE("CyUE/Service/Dispatch");
    if (j.value("jsonrpc", Json()) == "2.0") {
        if (legacy_mcp) {
            if (j.value("method", "") == "initialize") legacy_mcp->handle(j, c);
            if (j.value("method", "") == "notifications/cancelled") legacy_mcp->handle(j, c);
            if (j.value("method", "") == "tools/call" || j.value("method", "") == "cymcp/tools/get") {
                const auto name = j.value("params", Json::object()).value("name", std::string());
                if (name != "cy_tools_search" && name != "cy_tools_describe" && name != "cy_tools_call" &&
                    name != "cy_resources_read" && name != "cy_resources_grep" && name != "cy_tools_execute")
                    return legacy_mcp->handle(j, c);
            }
        }
        return mcp->handle(j, c);
    }
    return dispatch_app(*operations, j, c);
}
Json Service::command(const Json& j) {
    const auto action = j.at("action").get<std::string>();
    if (action == "info") return connection_info();
    if (action == "mcp_status") return mcp_status();
    if (action == "mcp_auto_start") { configure_mcp_auto_start(j.at("enabled").get<bool>()); return mcp_status(); }
    if (action == "mcp_stop") { stop_mcp(); return connection_info(); }
    if (action == "mcp_start") { start_mcp(); return connection_info(); }
    if (action == "mcp_access") {
        configure_mcp_access(chat_example::mcp_access_from_config({{"access_profile", j.at("profile")}}));
        return connection_info();
    }
    if (action == "permissions") return {{"writes", writes.load()}, {"registered_writes", registered_writes()}};
    if (action == "writes") { writes = j.at("enabled").get<bool>(); return {{"enabled", writes.load()}}; }
    if (action == "profiles") { std::lock_guard lock(mutex); return profiles; }
    if (action == "save_profiles") {
        auto draft = j.at("profiles");
        if (!draft.is_array() || draft.empty()) throw Error("InvalidProfiles", "At least one connection profile is required");
        for (const auto& p : draft) {
            if (!p.is_object() || p.contains("api_key") || p.contains("token")) throw Error("InvalidProfiles", "Credentials must remain in environment or memory");
            const auto env = p.value("api_key_env", std::string());
            if (!env.empty() && (env.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos || (env.front() >= '0' && env.front() <= '9')))
                throw Error("InvalidOptions", "Enter an API key environment variable NAME, not its value");
            const auto settings = p.value("settings", Json::object());
            if (settings.contains("api_key") || settings.contains("token")) throw Error("InvalidProfiles", "Credentials must remain in environment or memory");
            const auto endpoint = settings.value("base_url", std::string());
            if (!endpoint.empty()) { if (endpoint.find('@') != std::string::npos) throw Error("InvalidOptions", "Credentials in endpoint URLs are refused"); parse_url(endpoint); }
        }
        std::lock_guard lock(mutex); write_json(root / "profiles.json", draft); profiles = std::move(draft); return {{"saved", true}};
    }
    if (action == "operations") { refresh_operations(j.at("operations")); return {{"updated", true}}; }
    if (action == "providers") return providers->describe();
    throw Error("Unsupported", "Unknown service action");
}
} // namespace cyue
#ifdef _WIN32
#include <windows.h>
namespace cyue { bool replace_file(const std::filesystem::path& a, const std::filesystem::path& b) { return MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0; } }
#endif
extern "C" {
uint32_t cyue_abi_version() { return 1; }
void* cyue_service_create(const char* json, const CyNativeHost* host, char** error) {
    try { if (!host || host->size != sizeof(CyNativeHost) || host->abi_version != 1 || !host->invoke) throw cyue::Error("ABIMismatch", "Native runtime ABI mismatch"); return new cyue::Service(cyue::parse_json(json), *host); }
    catch (...) { if (error) *error = cyue::output(cyue::failure()); return nullptr; }
}
void cyue_service_destroy(void* service) { try { delete static_cast<cyue::Service*>(service); } catch (...) {} }
char* cyue_service_command(void* service, const char* json) { try { return cyue::output(static_cast<cyue::Service*>(service)->command(cyue::parse_json(json))); } catch (...) { return cyue::output(cyue::failure()); } }
void cyue_string_free(char* text) { delete[] text; }
}
