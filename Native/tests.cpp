#include "CyNativeABI.h"
#include "workspace_fixtures.hpp"
#include <cymcp/mcp.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <httplib.h>
using namespace cymcp;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
Json command(void* service, const Json& json) { auto* p = cyue_service_command(service, json.dump().c_str()); auto value = parse_json(p); cyue_string_free(p); return value; }
Json view(void* v, const Json& json) { auto* p = cyue_view_command(v, json.dump().c_str()); auto value = parse_json(p); cyue_string_free(p); return value; }
int operation(void*, const char*, const char*, const char*, const char*, CyNativeCancelled, void*, char* output, uint32_t capacity) {
    const std::string result = R"({"result":{"native":true}})"; if (capacity <= result.size()) return -1; std::copy(result.begin(), result.end(), output); return static_cast<int>(result.size());
}
int main(int argc, char** argv) {
    std::set_terminate([] { try { if (auto e = std::current_exception()) std::rethrow_exception(e); } catch (const std::exception& e) { std::cerr << "TERMINATE: " << e.what() << std::endl; } std::_Exit(3); });
    auto storage = std::filesystem::temp_directory_path() / ("cyue-native-test-" + random_token(16));
    void* service = nullptr; void* a = nullptr; void* b = nullptr;
    try {
        httplib::Server provider;
        provider.Get("/v1/models", [](const auto&, auto& reply) { reply.set_content(R"({"data":[{"id":"fixture-model"}]})", "application/json"); });
        provider.Post("/v1/chat/completions", [](const httplib::Request& request, httplib::Response& reply) {
            const auto json = parse_json(request.body);
            const auto& messages = json.at("messages");
            const auto answer = messages.back().at("content").is_string() ? messages.back().at("content").get<std::string>() : "attachment";
            if (answer.find("fixture-reject") != std::string::npos) {
                reply.status = 400; reply.set_content(R"({"error":{"message":"The 'fixture-model' model is not supported when using Codex with this account.","code":"model_not_found"}})", "application/json"); return;
            }
            const auto content = Json{{"choices", Json::array({{{"index", 0}, {"delta", {{"content", "fixture reply: " + answer}}}, {"finish_reason", "stop"}}})}};
            reply.set_content("data: " + content.dump() + "\n\ndata: [DONE]\n\n", "text/event-stream");
        });
        const auto port = provider.bind_to_any_port("127.0.0.1"); require(port > 0, "Bind fixture provider");
        std::jthread provider_thread([&] { provider.listen_after_bind(); });
        struct StopServer { httplib::Server& s; ~StopServer() { s.stop(); } } stop{provider};
        CyNativeHost host{sizeof(CyNativeHost), 1, nullptr, operation}; char* error = nullptr;
        Json config{{"storage", path_utf8(storage)}, {"project", path_utf8(storage)}, {"operations", Json::array({{{"id", "ue_fixture"}, {"description", "Native test"}, {"inputSchema", {{"type", "object"}, {"additionalProperties", false}}}, {"outputSchema", {{"type", "object"}}}}})}};
        const auto descriptor = storage / "editor.json";
        // Keep the legacy catalogue contract covered independently of the 0.8 gateway suite.
        config["app_commands"] = {{"deferred_tools", false}};
        config["connection_file"] = path_utf8(descriptor);
        config["profiles"] = Json::array({{{"id", "fixture"}, {"name", "Fixture API"}, {"provider", "openai-compatible"}, {"model", "fixture-model"}, {"access", "read-only"}, {"settings", {{"base_url", "http://127.0.0.1:" + std::to_string(port) + "/v1"}}}}});
        config["operations"][0]["outputSchema"]["properties"] = {{"path", {{"type", "string"}, {"x-cy-kind", "File"}}}};
        auto mutation = config["operations"][0]; mutation["id"] = "ue_mutate"; mutation["mutates"] = true; config["operations"].push_back(mutation);
        mutation["id"] = "ue_python_execute"; config["operations"].push_back(mutation);
        std::cerr << "create service\n";
        service = cyue_service_create(config.dump().c_str(), &host, &error);
        if (error) { std::cerr << error; cyue_string_free(error); } require(service, "Create native service");
        std::cerr << "service info\n";
        auto info = command(service, {{"action", "info"}});
        require(info.at("mcp_access_profile") == "free" && info.at("token") == "" && !info.at("require_token").get<bool>(),
                "Free is the default and has no token");
        HttpRequest browser;
        browser.url = info.at("url");
        browser.headers["Origin"] = "http://localhost";
        require(HttpClient().perform(browser).status == 403, "Free rejects browser Origin headers");
        auto select_access = [&](std::string_view name) { return command(service, {{"action", "mcp_access"}, {"profile", name}}); };
        require(select_access("protected").contains("error"), "Stop MCP before changing token requirements");
        command(service, {{"action", "mcp_stop"}});
        require(!std::filesystem::exists(descriptor), "Stopping MCP removes the connection descriptor");
        require(select_access("protected").at("mcp_access_profile") == "protected", "Select Protected");
        auto protected_info = command(service, {{"action", "mcp_start"}});
        require(protected_info.at("require_token").get<bool>() && std::filesystem::exists(descriptor), "Protected restarts with a token");
        HttpRequest uncredentialed;
        uncredentialed.url = protected_info.at("url");
        require(HttpClient().perform(uncredentialed).status == 401, "Protected refuses anonymous requests");
        {
            McpClient secured(protected_info.at("url"), protected_info.at("token"));
            secured.connect();
            require(secured.call_tool("ue_mutate", Json::object()).value("isError", false), "Protected controls mutations");
            require(select_access("token_only").at("mcp_access_profile") == "token_only", "Select Token only on the same listener");
            require(!secured.call_tool("ue_mutate", Json::object()).value("isError", false), "Token only permits registered mutations");
            require(secured.call_tool("ue_python_execute", Json::object()).value("isError", false), "Trusted Python still requires explicit approval");
        }
        command(service, {{"action", "mcp_stop"}});
        require(select_access("local_controlled").at("mcp_access_profile") == "local_controlled", "Select Local controlled");
        info = command(service, {{"action", "mcp_start"}});
        auto draft = command(service, {{"action", "profiles"}}); draft[0]["api_key_env"] = "sk-not-a-real-key";
        require(command(service, {{"action", "save_profiles"}, {"profiles", draft}}).contains("error"), "Refuse key values in environment-name field before persistence");
        require(command(service, {{"action", "profiles"}})[0].value("api_key_env", "").empty(), "Invalid profile draft does not replace saved profiles");
        McpClient client(info.at("url")); client.connect();
        std::cerr << "MCP connected\n";
        auto result = client.call_tool("ue_fixture", Json::object()); require(!result.value("isError", false), "Real SDK MCP operation");
        require(client.call_tool("ue_fixture", {{"unexpected", true}}).value("isError", false), "SDK validates input schemas");
        require(client.call_tool("ue_mutate", Json::object()).value("isError", false), "Local controlled denies mutations before permission");
        command(service, {{"action", "writes"}, {"enabled", true}});
        require(!client.call_tool("ue_mutate", Json::object()).value("isError", false), "Explicit editor mutation gate");
        command(service, {{"action", "writes"}, {"enabled", false}});
        require(select_access("free").at("mcp_access_profile") == "free", "Select Free on the same listener");
        require(!client.call_tool("ue_mutate", Json::object()).value("isError", false), "Free permits ordinary registered mutations");
        require(client.call_tool("ue_python_execute", Json::object()).value("isError", false), "Free preserves the trusted Python gate");
        require(argc == 2, "Relay test executable is available");
        {
            const PrivateFile connection("editor.json", info.dump());
            ProcessOptions relay_options;
            relay_options.executable = std::filesystem::u8path(argv[1]);
            relay_options.arguments = {"--editor", path_utf8(connection.path())};
            McpClient relay(relay_options);
            relay.connect();
            client.start_notifications({{"toolsListChanged", true}});
            relay.start_notifications({{"toolsListChanged", true}});
            const auto count = client.list_tools().size();
            require(relay.list_tools().size() == count, "Same starting catalogue through HTTP and stdio");
            auto expanded = config["operations"];
            for (int i = 0; i < 65; ++i) {
                auto extra = expanded.front();
                extra["id"] = "ue_fixture_page_" + std::to_string(i);
                expanded.push_back(extra);
            }
            command(service, {{"action", "operations"}, {"operations", expanded}});
            const auto deadline = Clock::now() + std::chrono::seconds(7);
            while ((client.notification_status().at("revision") == 0 ||
                    relay.notification_status().at("revision") == 0 ||
                    client.list_tools().size() != count + 65 || relay.list_tools().size() != count + 65) &&
                   Clock::now() < deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            require(client.notification_status().at("revision") != 0 &&
                    relay.notification_status().at("revision") != 0, "HTTP and stdio announce tool changes");
            const auto page = client.list_tools_page();
            require(page.contains("nextCursor") && client.list_tools().size() == count + 65,
                    "HTTP cache refresh exposes the full paginated catalogue before its TTL");
            require(relay.list_tools().size() == count + 65, "Stdio still enumerates the full catalogue");
            const auto revision = client.notification_status().at("revision");
            command(service, {{"action", "operations"}, {"operations", config["operations"]}});
            const auto removed_deadline = Clock::now() + std::chrono::seconds(3);
            while (client.notification_status().at("revision") == revision && Clock::now() < removed_deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            require(client.notification_status().at("revision") != revision && client.list_tools().size() == count,
                    "Removal invalidates the catalogue before TTL");
            bool stale_cursor = false;
            try { client.list_tools_page(page.at("nextCursor").get<std::string>()); }
            catch (const Error&) { stale_cursor = true; }
            require(stale_cursor, "An expired catalogue cursor cannot be used after tool removal");
            bool removed_tool = false;
            try { removed_tool = client.call_tool("ue_fixture_page_64", Json::object()).value("isError", false); }
            catch (const Error&) { removed_tool = true; }
            require(removed_tool, "Stale discovery cannot call a removed operation");
            relay.stop_notifications();
            client.stop_notifications();
        }
        require(std::filesystem::is_empty(storage / "tasks"), "Read-only and completed non-file calls do not leak anonymous tasks");
        auto begin = client.call_tool("ue_task_begin", Json::object()); auto id = begin.at("structuredContent").at("taskId");
        auto source = storage / "original.txt"; { std::ofstream file(source); file << "original"; }
        auto imported = client.call_tool("ue_task_import", {{"taskId", id}, {"path", path_utf8(source)}}).at("structuredContent").at("path").get<std::string>();
        auto kept = client.call_tool("ue_task_export", {{"taskId", id}, {"path", imported}}).at("structuredContent").at("path").get<std::string>();
        require(std::filesystem::exists(imported) && std::filesystem::exists(kept), "Task import/export");
        auto escaped = client.call_tool("ue_task_export", {{"taskId", id}, {"path", path_utf8(source)}}); require(escaped.value("isError", false), "Refuse exports outside workspace");
        client.call_tool("ue_task_finish", {{"taskId", id}});
        require(!std::filesystem::exists(imported) && std::filesystem::exists(source) && std::filesystem::exists(kept), "Cleanup preserves original and exported files");
        command(service, {{"action", "mcp_stop"}});
        require(!command(service, {{"action", "mcp_status"}}).at("running").get<bool>(), "Listener stopped before opening chat");
        std::cerr << "create CyUI contexts\n";
        a = cyue_view_create(service, "{\"label\":\"A\"}", &error); b = cyue_view_create(service, "{\"label\":\"B\"}", &error); require(a && b, "Independent CyUI contexts");
        require(!command(service, {{"action", "mcp_status"}}).at("running").get<bool>(), "Opening two chats does not restart a stopped listener");
        view(a, {{"action", "draft"}, {"text", "draft A"}}); view(b, {{"action", "draft"}, {"text", "draft B"}});
        int draws = 0;
        auto texture = [](void*, uint64_t, int, int, const unsigned char*) {};
        auto sink = [](void* p, const CyNativeDraw* d) { if (d->index_count) ++*static_cast<int*>(p); };
        for (int n = 0; n < 3; ++n) { cyue_view_frame(a, 920, 680, .016f, texture, sink, &draws); cyue_view_frame(b, 920, 680, .016f, texture, sink, &draws); }
        require(draws > 0, "Real CyUI draw geometry and dynamic fonts");
        require(view(a, {{"action", "state"}}).at("draft") == "draft A", "View A draft");
        const auto fixtures = storage / "fixtures"; write_workspace_fixtures(fixtures);
        require(view(a, {{"action", "state"}}).value("upstream_workspace", false), "Use the actual installed SDK App");
        view(a, {{"action", "settings"}, {"page", 1}});
        for (int n = 0; n < 3; ++n) cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws);
        require(view(a, {{"action", "state"}}).at("page") == 1, "Actual SDK provider workspace renders");
        view(a, {{"action", "settings"}, {"page", 4}});
        for (int n = 0; n < 3; ++n) cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws);
        require(view(a, {{"action", "state"}}).at("page") == 4, "Actual SDK Local MCP settings render");
        view(a, {{"action", "settings"}, {"page", 2}}); cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws);
        view(a, {{"action", "settings"}, {"open", false}});
        view(a, {{"action", "attach"}, {"files", Json::array({path_utf8(fixtures / "checker.png")})}});
        for (int n = 0; n < 300 && view(a, {{"action", "state"}}).at("image_textures") == 0; ++n) { cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
        require(view(a, {{"action", "state"}}).at("image_textures") > 0, "SDK draft image thumbnail reaches Slate texture bridge");
        const auto capture = view(a, {{"action", "capture_control"}});
        require(!capture.empty(), "Capture button anchored in the SDK status row");
        cyue_view_input(a, Json{{"type", "mouse"}, {"x", capture.at("x").get<float>() + capture.at("width").get<float>() / 2}, {"y", capture.at("y").get<float>() + capture.at("height").get<float>() / 2}}.dump().c_str());
        cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws);
        cyue_view_input(a, R"({"type":"button","button":0,"down":true})"); cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws);
        cyue_view_input(a, R"({"type":"button","button":0,"down":false})"); cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws);
        require(view(a, {{"action", "events"}}).at("events").at(0).at("action") == "captureEditor", "Actual status-row capture button sends the host event");
        view(a, {{"action", "asset"}, {"reference", {{"path", "/Game/Fixture.Fixture"}, {"name", "Fixture"}, {"class", "Material"}}}});
        view(a, {{"action", "send"}, {"text", "first turn"}});
        view(b, {{"action", "send"}, {"text", "independent turn"}});
        auto wait = [](void* v) {
            for (int n = 0; n < 500; ++n) { auto s = view(v, {{"action", "state"}}); if (!s.value("busy", false) && s["messages"].size() == 2) { require(s.value("error", "").empty(), "Native provider turn error"); return s; } std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
            throw std::runtime_error("Native provider turn timed out");
        };
        auto first = wait(a); auto second = wait(b);
        require(first["messages"][1]["text"].get<std::string>().find("/Game/Fixture.Fixture") != std::string::npos, "Asset references reach real provider as metadata");
        require(second["messages"][1]["text"].get<std::string>().find("independent turn") != std::string::npos, "Independent provider conversation");
        view(a, {{"action", "send"}, {"text", "fixture-reject"}});
        Json rejected;
        for (int n = 0; n < 500; ++n) { rejected = view(a, {{"action", "state"}}); if (!rejected.value("busy", false) && !rejected.value("error", "").empty()) break; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
        require(rejected.value("error_message", "").find("model is not supported") != std::string::npos, "Actual provider explanation reaches Unreal state");
        require(rejected.at("messages").back().value("error_message", "").find("model is not supported") != std::string::npos, "Failed SDK transcript row retains the provider explanation");
        cyue_view_frame(a, 1120, 760, .016f, texture, sink, &draws);
        view(b, {{"action", "draft"}, {"text", "draft B"}});
        auto capture_directory = view(a, {{"action", "capture_directory"}}).at("path").get<std::string>();
        { std::ofstream capture(std::filesystem::u8path(capture_directory) / "fixture.png"); capture << "fixture"; }
        cyue_view_destroy(a); a = nullptr;
        for (int n = 0; n < 200 && std::filesystem::exists(std::filesystem::u8path(capture_directory)); ++n) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        require(!std::filesystem::exists(std::filesystem::u8path(capture_directory)), "Closing chat cleans its staged captures after worker exit");
        require(view(b, {{"action", "state"}}).at("draft") == "draft B", "Closing A preserves B");
        cyue_view_destroy(b); b = nullptr; cyue_service_destroy(service); service = nullptr;
        std::filesystem::remove_all(storage); std::cout << "Native SDK/MCP, task ownership and CyUI context tests passed\n"; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; if (a) cyue_view_destroy(a); if (b) cyue_view_destroy(b); if (service) cyue_service_destroy(service); std::filesystem::remove_all(storage); return 1; }
}
