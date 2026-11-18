#include "CyNativeABI.h"
#include "preview_fixtures.hpp"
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
int main() {
    std::set_terminate([] { try { if (auto e = std::current_exception()) std::rethrow_exception(e); } catch (const std::exception& e) { std::cerr << "TERMINATE: " << e.what() << std::endl; } std::_Exit(3); });
    auto storage = std::filesystem::temp_directory_path() / ("cyue-native-test-" + random_token(16));
    void* service = nullptr; void* a = nullptr; void* b = nullptr;
    try {
        httplib::Server provider;
        provider.Get("/v1/models", [](const auto&, auto& reply) { reply.set_content(R"({"data":[{"id":"fixture-model"}]})", "application/json"); });
        provider.Post("/v1/chat/completions", [](const auto& request, auto& reply) {
            const auto json = parse_json(request.body);
            const auto& messages = json.at("messages");
            const auto answer = messages.back().at("content").is_string() ? messages.back().at("content").get<std::string>() : "attachment";
            const auto content = Json{{"choices", Json::array({{{"index", 0}, {"delta", {{"content", "fixture reply: " + answer}}}, {"finish_reason", "stop"}}})}};
            reply.set_content("data: " + content.dump() + "\n\ndata: [DONE]\n\n", "text/event-stream");
        });
        const auto port = provider.bind_to_any_port("127.0.0.1"); require(port > 0, "Bind fixture provider");
        std::jthread provider_thread([&] { provider.listen_after_bind(); });
        struct StopServer { httplib::Server& s; ~StopServer() { s.stop(); } } stop{provider};
        CyNativeHost host{sizeof(CyNativeHost), 1, nullptr, operation}; char* error = nullptr;
        Json config{{"storage", path_utf8(storage)}, {"project", path_utf8(storage)}, {"operations", Json::array({{{"id", "ue_fixture"}, {"description", "Native test"}, {"inputSchema", {{"type", "object"}, {"additionalProperties", false}}}, {"outputSchema", {{"type", "object"}}}}})}};
        config["profiles"] = Json::array({{{"id", "fixture"}, {"name", "Fixture API"}, {"provider", "openai-compatible"}, {"model", "fixture-model"}, {"access", "read-only"}, {"settings", {{"base_url", "http://127.0.0.1:" + std::to_string(port) + "/v1"}}}}});
        config["operations"][0]["outputSchema"]["properties"] = {{"path", {{"type", "string"}, {"x-cy-kind", "File"}}}};
        auto mutation = config["operations"][0]; mutation["id"] = "ue_mutate"; mutation["mutates"] = true; config["operations"].push_back(mutation);
        std::cerr << "create service\n";
        service = cyue_service_create(config.dump().c_str(), &host, &error);
        if (error) { std::cerr << error; cyue_string_free(error); } require(service, "Create native service");
        std::cerr << "service info\n";
        auto info = command(service, {{"action", "info"}});
        auto draft = command(service, {{"action", "profiles"}}); draft[0]["api_key_env"] = "sk-not-a-real-key";
        require(command(service, {{"action", "save_profiles"}, {"profiles", draft}}).contains("error"), "Refuse key values in environment-name field before persistence");
        require(command(service, {{"action", "profiles"}})[0].value("api_key_env", "").empty(), "Invalid profile draft does not replace saved profiles");
        McpClient client(info.at("url"), info.at("token")); client.connect();
        std::cerr << "MCP connected\n";
        auto result = client.call_tool("ue_fixture", Json::object()); require(!result.value("isError", false), "Real SDK MCP operation");
        require(client.call_tool("ue_fixture", {{"unexpected", true}}).value("isError", false), "SDK validates input schemas");
        require(client.call_tool("ue_mutate", Json::object()).value("isError", false), "Unreal mutations denied by default");
        command(service, {{"action", "writes"}, {"enabled", true}});
        require(!client.call_tool("ue_mutate", Json::object()).value("isError", false), "Explicit editor mutation gate");
        command(service, {{"action", "writes"}, {"enabled", false}});
        require(std::filesystem::is_empty(storage / "tasks"), "Read-only and completed non-file calls do not leak anonymous tasks");
        auto begin = client.call_tool("ue_task_begin", Json::object()); auto id = begin.at("structuredContent").at("taskId");
        auto source = storage / "original.txt"; { std::ofstream file(source); file << "original"; }
        auto imported = client.call_tool("ue_task_import", {{"taskId", id}, {"path", path_utf8(source)}}).at("structuredContent").at("path").get<std::string>();
        auto kept = client.call_tool("ue_task_export", {{"taskId", id}, {"path", imported}}).at("structuredContent").at("path").get<std::string>();
        require(std::filesystem::exists(imported) && std::filesystem::exists(kept), "Task import/export");
        auto escaped = client.call_tool("ue_task_export", {{"taskId", id}, {"path", path_utf8(source)}}); require(escaped.value("isError", false), "Refuse exports outside workspace");
        client.call_tool("ue_task_finish", {{"taskId", id}});
        require(!std::filesystem::exists(imported) && std::filesystem::exists(source) && std::filesystem::exists(kept), "Cleanup preserves original and exported files");
        std::cerr << "create CyUI contexts\n";
        a = cyue_view_create(service, "{\"label\":\"A\"}", &error); b = cyue_view_create(service, "{\"label\":\"B\"}", &error); require(a && b, "Independent CyUI contexts");
        view(a, {{"action", "draft"}, {"text", "draft A"}}); view(b, {{"action", "draft"}, {"text", "draft B"}});
        int draws = 0;
        auto texture = [](void*, uint64_t, int, int, const unsigned char*) {};
        auto sink = [](void* p, const CyNativeDraw* d) { if (d->index_count) ++*static_cast<int*>(p); };
        for (int n = 0; n < 3; ++n) { cyue_view_frame(a, 920, 680, .016f, texture, sink, &draws); cyue_view_frame(b, 920, 680, .016f, texture, sink, &draws); }
        require(draws > 0, "Real CyUI draw geometry and dynamic fonts");
        require(view(a, {{"action", "state"}}).at("draft") == "draft A", "View A draft");
        const auto fixtures = storage / "fixtures"; write_preview_fixtures(fixtures);
        auto preview = [&](void* v, const char* name, bool pixels) {
            view(v, {{"action", "preview_file"}, {"path", path_utf8(fixtures / name)}});
            for (int n = 0; n < 1000; ++n) {
                cyue_view_frame(v, 920, 680, .016f, texture, sink, &draws);
                auto s = view(v, {{"action", "preview_state"}}); require(s.value("error", "").empty(), "Preview through native CyUI ABI");
                if (s.value("ready", false) && (!pixels || s.value("frame", uint64_t(0)) > 0)) return s;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            throw std::runtime_error("CyUI preview timed out");
        };
        auto cube = preview(a, "cube.glb", true); require(cube.at("triangles") == 12 && cube.at("width") > 0, "GLB texture reaches CyUI draw adapter");
        auto movie = preview(b, "motion.mp4", true); require(movie.at("duration") > 2.9, "MP4 first frame reaches independent CyUI view");
        view(a, {{"action", "preview_close"}}); cyue_view_frame(a, 920, 680, .016f, texture, sink, &draws);
        require(!view(a, {{"action", "preview_state"}}).value("active", true) && view(b, {{"action", "preview_state"}}).value("ready", false), "Closing mesh leaves independent video ready");
        view(b, {{"action", "preview_control"}, {"mute", true}, {"play", true}});
        std::this_thread::sleep_for(std::chrono::milliseconds(250)); cyue_view_frame(b, 920, 680, .016f, texture, sink, &draws);
        require(view(b, {{"action", "preview_state"}}).at("position") > .05, "Video controls cross the native ABI");
        view(b, {{"action", "preview_close"}});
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
