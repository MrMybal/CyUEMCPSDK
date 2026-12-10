#include "CyNativeABI.h"
#include <cymcp/mcp.hpp>
#include <fstream>
#include <future>
#include <iostream>
using namespace cymcp;
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
Json command(void* service, Json request) { auto* s = cyue_service_command(service, request.dump().c_str()); auto value = parse_json(s); cyue_string_free(s); return value; }
std::atomic_bool waiting{false};
int invoke(void*, const char*, const char*, const char*, const char*, CyNativeCancelled cancelled, void* context, char* output, uint32_t capacity) {
    waiting = true;
    while (!cancelled(context)) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    const std::string message = R"({"error":{"code":"Cancelled","message":"Cooperative cancellation"}})";
    if (message.size() >= capacity) return -1;
    std::copy(message.begin(), message.end(), output); return static_cast<int>(message.size());
}
int main(int argc, char** argv) {
    auto root = std::filesystem::temp_directory_path() / ("cyue-lifecycle-" + random_token(16)); void* service = nullptr;
    try {
        check(argc == 2, "Relay path required"); private_directory(root);
        CyNativeHost host{sizeof(CyNativeHost), 1, nullptr, invoke}; char* error = nullptr;
        Json config{{"storage", path_utf8(root)}, {"project", path_utf8(root)}, {"mcp_auto_start", false},
                    {"connection_file", path_utf8(root / "editor.json")},
                    {"operations", Json::array({{{"id", "ue_wait"}, {"inputSchema", {{"type", "object"}}}, {"outputSchema", {{"type", "object"}}}}})},
                    {"connection_metadata", {{"plugin", "FixturePlugin"}, {"plugin_display_name", "Fixture Plugin"}, {"project_name", "FixtureProject"},
                        {"project_file", "/project/FixtureProject.uproject"}, {"engine_version", "5.3.2"}, {"engine_root", "/engine/UE_5.3"}}}};
        auto create = [&] { service = cyue_service_create(config.dump().c_str(), &host, &error); if (error) { std::cerr << error; cyue_string_free(error); error = nullptr; } check(service, "Create stopped runtime"); };
        create();
        auto status = command(service, {{"action", "mcp_status"}});
        check(status.at("state") == "stopped" && !status.at("running").get<bool>() && !status.contains("token"), "Stopped status is accurate and credential-free");
        check(!std::filesystem::exists(root / "editor.json"), "Stopped server has no stale discovery descriptor");
        check(command(service, {{"action", "providers"}}).is_array(), "Provider runtime remains usable without the listener");
        command(service, {{"action", "mcp_auto_start"}, {"enabled", true}});
        check(!command(service, {{"action", "mcp_status"}}).at("running").get<bool>(), "Changing next-launch preference does not start now");
        cyue_service_destroy(service); service = nullptr; create();
        check(command(service, {{"action", "mcp_status"}}).at("running").get<bool>(), "Saved startup choice overrides host default on next initialization");
        const auto info = command(service, {{"action", "info"}});
        check(info.at("server_name") == "Fixture Plugin [FixturePlugin] - FixtureProject (UE 5.3.2)", "Plugin/project/engine identity");
        auto discovery = probe_local_mcp(info.at("url"));
        check(discovery.name == info.at("server_name").get<std::string>(), "Network discovery announces the instance name");
        {
            McpClient client(info.at("url")); client.connect();
            auto reply = client.call_tool("cy_tools_call", {{"name", "ue_editor.instance_info"}}).at("structuredContent");
            check(reply.at("engine_root") == "/engine/UE_5.3" && reply.at("project_file") == "/project/FixtureProject.uproject" && !reply.contains("token"), "Agent can read bounded host identity without credentials");
            command(service, {{"action", "mcp_auto_start"}, {"enabled", false}});
            check(command(service, {{"action", "mcp_status"}}).at("running").get<bool>(), "Changing auto start does not stop a running server");
            ProcessOptions process; process.executable = std::filesystem::u8path(argv[1]); process.arguments = {"--editor", path_utf8(root / "editor.json")};
            McpClient relay(process); relay.connect();
            auto remote = relay.call_tool("cy_tools_call", {{"name", "ue_editor.instance_info"}}).at("structuredContent");
            check(remote.at("server_name") == info.at("server_name"), "Stdio reaches the same identified instance");
        }
        auto active = std::async(std::launch::async, [&] {
            McpClient client(info.at("url")); client.connect();
            return client.call_tool("cy_tools_call", {{"name", "ue_editor.wait"}});
        });
        const auto limit = Clock::now() + std::chrono::seconds(3);
        while (!waiting && Clock::now() < limit) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        check(waiting, "Active handler started before Stop");
        command(service, {{"action", "mcp_stop"}});
        check(active.wait_for(std::chrono::seconds(3)) == std::future_status::ready, "Stop cancels active MCP calls without holding the status lock");
        try { active.get(); } catch (const Error&) { /* A closed transport may report cancellation as disconnect. */ }
        command(service, {{"action", "mcp_stop"}});
        check(!std::filesystem::exists(root / "editor.json"), "Stopping removes discovery data");
        command(service, {{"action", "mcp_start"}}); command(service, {{"action", "mcp_start"}});
        check(command(service, {{"action", "mcp_status"}}).at("running").get<bool>(), "Start and Stop are idempotent and restartable");
        auto alternate = config; alternate["storage"] = path_utf8(root / "other"); alternate["connection_file"] = path_utf8(root / "other.json");
        alternate["connection_metadata"]["plugin_display_name"] = "Other Plugin";
        void* other = cyue_service_create(alternate.dump().c_str(), &host, &error); check(other, "Other isolated instance");
        check(!command(other, {{"action", "mcp_status"}}).at("auto_start").get<bool>(), "Startup preferences remain isolated per storage");
        cyue_service_destroy(other);
        cyue_service_destroy(service); service = nullptr; create();
        check(!command(service, {{"action", "mcp_status"}}).at("running").get<bool>(), "Saved disabled startup survives runtime recreation");
        cyue_service_destroy(service); service = nullptr;
        // An unwritable descriptor must leave a usable runtime with visible error and a working retry.
        private_directory(root / "blocked"); config["storage"] = path_utf8(root / "failure"); config["mcp_auto_start"] = true; config["connection_file"] = path_utf8(root / "blocked");
        create(); check(command(service, {{"action", "mcp_status"}}).at("state") == "error", "Automatic startup errors do not disable settings/chat");
        cyue_service_destroy(service); service = nullptr;
        check(std::filesystem::is_directory(root / "blocked"), "Failed publication preserves the pre-existing descriptor target");
        std::filesystem::remove_all(root); std::cout << "MCP lifecycle, persistence, real discovery, identity, isolation and failure status passed\n"; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; if (service) cyue_service_destroy(service); std::filesystem::remove_all(root); return 1; }
}
