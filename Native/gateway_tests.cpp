// Copyright (c) 2026 Cyberalien. MIT; see LICENCES/CyUEMCPSDK-MIT.txt.
#include "CyNativeABI.h"
#include <cymcp/mcp.hpp>
#include <fstream>
#include <iostream>
#if CYMCP_INSIGHT_ENABLED
#include <CyInsightLib/Trace.hpp>
#endif
using namespace cymcp;
namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
Json command(void* service, Json value) {
    auto* text = cyue_service_command(service, value.dump().c_str());
    auto result = parse_json(text); cyue_string_free(text); return result;
}
Json call(McpClient& client, const std::string& name, const Json& args = Json::object()) {
    auto result = client.call_tool(name, args);
    check(!result.value("isError", false), "MCP gateway operation failed"); return result.at("structuredContent");
}
int invoke(void* user, const char* operation, const char* parameters, const char*, const char*, CyNativeCancelled, void*, char* output, uint32_t capacity) {
    ++*static_cast<std::atomic_int*>(user);
    const auto args = parse_json(parameters);
    const auto result = Json{{"result", std::string_view(operation) == "ue_fixture_lines" ? Json{{"lines", "ERROR one"}, {"more", "ERROR two"}}
        : std::string_view(operation) == "ue_reflection_describe" ? Json{{"path", "/Script/Engine:Fixture"}} : Json{{"value", args.value("value", 1)}}}}.dump();
    if (result.size() >= capacity) return -1;
    std::copy(result.begin(), result.end(), output); return static_cast<int>(result.size());
}
}
#if CYMCP_INSIGHT_ENABLED
struct TraceCheck : cyi::TraceVisitor {
    bool dll = false, sdk = false;
    void Site(const cyi::SiteInfo& site) override {
        dll |= site.name == "CyUE/Service/Dispatch"; sdk |= site.name.starts_with("CyMCP.");
        check(site.name.find("PRIVATE") == std::string::npos, "Static trace labels");
    }
    void Event(const cyi::TraceEvent& event) override {
        check(event.payload.empty() && event.text.find("PRIVATE") == std::string::npos, "Trace payload privacy");
    }
};
#endif
int main(int argc, char** argv) {
    const auto root = std::filesystem::temp_directory_path() / ("cyue-mcp-gateway-" + random_token(16));
    void* service = nullptr;
    try {
        check(argc == 2, "Relay path is required"); private_directory(root);
#if CYMCP_INSIGHT_ENABLED
        cyi::Session session; // The executable owns the shared session across the loaded host DLL.
        cyi::Config capture; capture.file = path_utf8(root / "host.cytrace"); capture.events_per_thread = 16384;
        std::string trace_error; check(session.Start(capture, trace_error), trace_error.c_str());
#endif
        for (const char* file : {"AgentGuide.md", "AgentReference.md", "Documentation.html"}) {
            std::ofstream out(root / file); out << "Agent documentation is read on demand.\n";
        }
        bool compiled = false;
        for (int mode = -1; mode != 2; ++mode) {
            std::atomic_int calls{0};
            CyNativeHost host{sizeof(CyNativeHost), 1, &calls, invoke}; char* error = nullptr;
            const auto schema = Json{{"type", "object"}, {"properties", {{"value", {{"type", "integer"}}}}}, {"additionalProperties", false}};
            Json descriptors = Json::array();
            for (const auto* id : {"ue_fixture", "ue_fixture_lines", "ue_blueprint_compile", "ue_reflection_describe"})
                descriptors.push_back({{"id", id}, {"description", "Fixture API, preserved input/output schema"}, {"inputSchema", schema},
                    {"outputSchema", {{"type", "object"}}}, {"mutates", std::string_view(id) == "ue_blueprint_compile"}});
            const auto storage = root / (mode < 0 ? "defaults" : mode ? "code" : "plain");
            private_directory(storage);
            // Same host-owned config file consumed by the real Unreal integration.
            if (mode >= 0) { std::ofstream options(storage / "sdk_options.json"); options << Json{{"app_commands", {{"code_mode", bool(mode)}, {"documentation", {{"enabled", true}}}}}}; }
            Json config{{"storage", path_utf8(storage)}, {"project", path_utf8(root)}, {"documentation_root", path_utf8(root)},
                {"mcp_access_profile", "local_controlled"}, {"operations", descriptors}, {"editor_defaults", mode < 0}};
            service = cyue_service_create(config.dump().c_str(), &host, &error);
            if (mode == 1 && !compiled) {
                check(!service && error, "A binary without Code Mode rejects activation explicitly");
                auto result = parse_json(error); cyue_string_free(error);
                check(result.at("error").at("code") == "Unsupported", "No silent Code Mode fallback"); break;
            }
            if (error) { std::cerr << error << '\n'; cyue_string_free(error); }
            check(service != nullptr, "Create gateway native service");
            const auto info = command(service, {{"action", "info"}}); compiled = info.at("code_mode_compiled");
            const bool enabled = mode < 0 ? compiled : bool(mode);
            check(info.at("code_mode") == enabled, "Editor default and explicit Code Mode override");
            McpClient client(info.at("url")); client.connect();
            check(client.list_tools().size() == (enabled ? 6 : 5), "External MCP bootstraps only gateway schemas");
            auto groups = call(client, "cy_tools_search", {{"view", "categories"}});
            check(groups.at("total_functions") == 8, "Categories include every Editor operation and all four task operations");
            check(call(client, "cy_tools_search", {{"category", "ue_blueprint"}}).at("tools").size() == 1, "MCP exact-category discovery");
            auto links = call(client, "cy_tools_search", {{"view", "documentation"}, {"kind", "ai"}});
            check(links.at("documentation")[0].at("readable") == true, "MCP index links an explicitly readable resource");
            check(call(client, "cy_resources_read", {{"uri", links.at("documentation")[0].at("uri")}}).dump().find("read on demand") != std::string::npos, "MCP can actually read the guide");
            check(call(client, "cy_tools_describe", {{"name", "ue_editor.fixture"}}).at("inputSchema").at("properties").contains("value"), "On-demand native schema");
            check(call(client, "cy_tools_call", {{"name", "ue_editor.fixture"}, {"arguments", {{"value", 7}}}}).at("value") == 7, "Simple MCP API call");
            check(call(client, "ue_fixture", {{"value", 9}}).at("value") == 9, "Legacy direct HTTP operation IDs remain usable");
            check(client.get_tool("ue_fixture").at("inputSchema").at("properties").contains("value"), "Legacy CLI describe remains usable");
            check(client.call_tool("cy_tools_call", {{"name", "ue_blueprint.compile"}}).value("isError", false), "Gateway preserves controlled mutation refusal");
            command(service, {{"action", "writes"}, {"enabled", true}});
            auto filtered = call(client, "cy_tools_call", {{"name", "ue_editor.fixture_lines"}, {"grep", {{"text", "ERROR"}, {"limit", 1}, {"context_lines", 1}}}});
            const auto before = calls.load();
            auto next = call(client, "cy_resources_grep", {{"uri", filtered.at("resource").at("uri")}, {"text", "ERROR"}, {"limit", 1}, {"context_lines", 1}, {"cursor", filtered.at("nextCursor")}});
            check(!next.at("matches").empty() && calls == before, "HTTP grep pagination reuses the retained result");
            if (enabled) {
                auto chain = call(client, "cy_tools_execute", {{"code", "/* PRIVATE-script */ const a=await tools.call('ue_editor.fixture',{value:4}); const b=await tools.call('ue_blueprint.compile',{value:a.value+1}); return b.value;"}});
                check(chain.at("result") == 5 && chain.at("calls") == 2, "MCP executes an embedded multi-API chain");
            }
            const auto type = call(client, "cy_tools_call", {{"name", "ue_reflection.describe"}});
            check(type.at("path") == "/Script/Engine:Fixture" && !type.contains("taskId"), "Object/type paths are never treated as task-owned files");
            check(std::filesystem::is_empty(storage / "tasks"), "Inspection and Code Mode do not leak anonymous tasks");
            const auto connection = root / ("connection-" + std::to_string(mode) + ".json");
            { auto file = open_private_output_file(connection); const auto bytes = info.dump(); std::fwrite(bytes.data(), 1, bytes.size(), file.get()); }
            ProcessOptions process; process.executable = std::filesystem::u8path(argv[1]); process.arguments = {"--editor", path_utf8(connection)};
            { McpClient relay(process); relay.connect(); check(relay.list_tools().size() == (enabled ? 6 : 5), "Native stdio CLI route preserves compact discovery");
              check(call(relay, "cy_tools_call", {{"name", "ue_editor.fixture"}, {"arguments", {{"value", 11}}}}).at("value") == 11, "Native MCP CLI simple call"); }
            cyue_service_destroy(service); service = nullptr;
        }
#if CYMCP_INSIGHT_ENABLED
        session.Stop(); TraceCheck visitor; cyi::TraceSummary summary; std::string trace_read_error;
        check(cyi::ReadTrace(path_utf8(root / "host.cytrace"), visitor, summary, trace_read_error, false), trace_read_error.c_str());
        check(summary.complete && !summary.scope_errors && visitor.dll && visitor.sdk, "The application, host DLL and SDK use one shared capture");
#endif
        std::filesystem::remove_all(root); std::cout << "Real native HTTP/stdio gateways, configuration, docs, policies, grep and Code Mode passed\n"; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; if (service) cyue_service_destroy(service); std::filesystem::remove_all(root); return 1; }
}
