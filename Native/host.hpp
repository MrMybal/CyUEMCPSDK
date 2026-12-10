#pragma once
#include "CyNativeABI.h"
#include <cymcp/changes.hpp>
#include <cymcp/chat_ui.hpp>
#include <cymcp/local.hpp>
#include <cymcp/mcp.hpp>
#include "tool_surface.hpp"
#include <fstream>
#include <set>
namespace cyue {
using namespace cymcp;
struct Task {
    std::string id, owner;
    std::filesystem::path workspace;
    std::atomic_bool active{true};
    std::mutex mutex;
    explicit Task(std::filesystem::path root, std::string principal);
    ~Task();
    void finish();
};
struct Service {
    CyNativeHost host{};
    std::filesystem::path root, project;
    std::string token, url, version, server_name = "Cy Unreal MCP", mcp_state = "stopped", mcp_error;
    bool mcp_auto_start = true, mcp_published_connection = false;
    std::mutex mcp_lifecycle_mutex;
    std::atomic_bool stopping{false}, writes{false};
    std::mutex mutex;
    std::mutex mcp_mutex;
    std::atomic<LocalAccessSettings> access{local_access_settings(LocalAccessProfile::free)};
    std::filesystem::path connection_file;
    Json connection_metadata = Json::object();
    Json descriptors = Json::array(), profiles = Json::array();
    std::shared_ptr<ProviderRegistry> providers = std::make_shared<ProviderRegistry>();
    std::shared_ptr<ChangeFeed> changes = std::make_shared<ChangeFeed>();
    std::shared_ptr<Registry> operations;
    Json tool_settings = Json::object();
    std::filesystem::path documentation_root;
    std::shared_ptr<ToolSurface> surface;
    std::vector<std::weak_ptr<ToolSurface>> tool_surfaces;
    std::vector<std::pair<std::weak_ptr<Registry>, std::weak_ptr<Task>>> chat_registries;
    std::shared_ptr<McpServer> mcp;
    std::shared_ptr<McpServer> legacy_mcp;
    std::unique_ptr<LocalHttpServer> server;
    std::map<std::string, std::shared_ptr<Task>> tasks;
    std::unique_ptr<LocalEngine> local;
    std::atomic_bool local_starting{false};
    Cancellation local_cancellation;
    std::string local_url, local_key;
    Executor cleanup{1, 128};
    explicit Service(Json, CyNativeHost);
    ~Service();
    std::shared_ptr<Task> task(const std::string& owner);
    std::shared_ptr<Registry> registry(std::shared_ptr<Task> = {});
    std::shared_ptr<ToolSurface> make_surface(std::shared_ptr<const Registry>);
    void refresh_operations(Json descriptions);
    void register_operation(Registry&, const Json&, const std::shared_ptr<Task>&, bool replace = false);
    Json call(const Json&, const CallContext&);
    Json command(const Json&);
    Json connection_info();
    Json mcp_status();
    void configure_mcp_auto_start(bool);
    Json describe_mcp(LocalAccessSettings, const std::string& endpoint, const std::string& credential) const;
    void start_mcp();
    void stop_mcp();
    void configure_mcp_access(LocalAccessSettings);
    bool registered_writes() const { return writes.load() || !access.load().control_operations; }
    Json profile(const std::string&);
    void save_profiles();
    ProviderConfig provider_config(const Json&, const std::shared_ptr<Task>&);
    Json invoke(const Json&, const Json&, const CallContext&, const std::shared_ptr<Task>&);
};
struct EffectivePolicy { std::mutex mutex; std::string access = "read-only"; };
struct View;
inline bool supports_host_registry(const std::string& id) {
    return id == "codex" || id == "openai" || id == "anthropic" || id == "openrouter" || id == "ollama" || id == "llama.cpp" || id == "lmstudio" || id == "openai-compatible";
}
char* output(const Json&);
Json failure();
std::string text_file(const std::filesystem::path&);
void write_json(const std::filesystem::path&, const Json&);
} // namespace cyue
