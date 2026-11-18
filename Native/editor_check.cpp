#include <cymcp/mcp.hpp>
#include <fstream>
#include <iostream>
using namespace cymcp;
Json checked(McpClient& client, const std::string& name, const Json& params) {
    auto result = client.call_tool(name, params);
    if (result.value("isError", false)) throw Error("CheckFailed", name + " returned an error");
    return result.at("structuredContent");
}
int main(int argc, char** argv) {
    try {
        if (argc != 3 && argc != 4) throw Error("Usage", "CyUEEditorCheck <connection.json> <report.json> [relay.exe]");
        std::ifstream file(std::filesystem::u8path(argv[1]), std::ios::binary);
        auto info = parse_json(std::string(std::istreambuf_iterator<char>(file), {}));
        McpClient client(info.at("url"), info.at("token")); client.connect();
        const auto context = checked(client, "ue_get_context", Json::object());
        checked(client, "ue_list_selection", Json::object());
        if (!client.call_tool("ue_get_context", {{"unexpected", true}}).value("isError", false)) throw Error("CheckFailed", "Schema rejection failed");
        if (!client.call_tool("ue_set_actor_label", {{"actorPath", "/no/actor"}, {"label", "not executed"}}).value("isError", false)) throw Error("CheckFailed", "Mutation gate failed");
        const auto id = checked(client, "ue_task_begin", Json::object()).at("taskId");
        const auto generated = checked(client, "ue_export_selection", {{"taskId", id}}).at("path").get<std::string>();
        const auto exported = checked(client, "ue_task_export", {{"taskId", id}, {"path", generated}}).at("path").get<std::string>();
        checked(client, "ue_task_finish", {{"taskId", id}});
        if (std::filesystem::exists(std::filesystem::u8path(generated)) || !std::filesystem::exists(std::filesystem::u8path(exported))) throw Error("CheckFailed", "Task cleanup/export lifetime failed");
        Json report{{"engine", context.at("engineVersion")}, {"nativeMcp", true}, {"schemaRejection", true}, {"mutationRefusal", true}, {"taskExportAndCleanup", true}};
        if (argc == 4) {
            ProcessOptions process; process.executable = std::filesystem::u8path(argv[3]); process.arguments = {"--editor", argv[1]};
            McpClient relay(process); relay.connect();
            if (checked(relay, "ue_get_context", Json::object()).at("engineVersion") != context.at("engineVersion")) throw Error("CheckFailed", "Native stdio relay returned the wrong editor");
            report["nativeStdioRelay"] = true;
        }
        std::ofstream output(std::filesystem::u8path(argv[2])); output << report.dump(2); std::cout << report.dump() << '\n'; return 0;
    } catch (const Error& e) { std::cerr << e.code << ": " << e.what() << '\n'; return 1; }
    catch (...) { std::cerr << "Editor check failed\n"; return 1; }
}
