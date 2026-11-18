#include <cymcp/mcp.hpp>
#include <fstream>
#include <iostream>
int main(int argc, char** argv) {
    using namespace cymcp;
    try {
        if (argc != 3 || std::string(argv[1]) != "--editor") throw Error("Usage", "CyUEMCPRelay --editor <connection.json>");
        std::ifstream file(std::filesystem::u8path(argv[2]), std::ios::binary);
        if (!file) throw Error("FileNotFound", "Editor connection file is unavailable");
        auto info = parse_json(std::string(std::istreambuf_iterator<char>(file), {}));
        auto remote = std::make_shared<McpClient>(info.at("url"), info.at("token")); remote->connect();
        Registry registry(Policy::allow_all());
        auto tools = remote->list_tools();
        if (tools.is_object()) tools = tools.at("tools");
        for (const auto& tool : tools) {
            Operation operation; operation.name = tool.at("name"); operation.description = tool.value("description", "Unreal operation");
            operation.input_schema = tool.at("inputSchema"); operation.output_schema = tool.value("outputSchema", Json::object());
            operation.read_only = tool.value("annotations", Json::object()).value("readOnlyHint", false);
            const auto name = operation.name;
            operation.handler = [remote, name](const Json& arguments, const CallContext& context) {
                auto result = remote->call_tool(name, arguments, context.cancellation);
                if (result.value("isError", false)) throw Error("RemoteOperationFailed", result.value("content", Json::array()).dump());
                return result.value("structuredContent", Json{{"content", result.value("content", Json::array())}});
            };
            registry.add(std::move(operation));
        }
        McpServer server(registry, "Cy Unreal MCP"); server.serve_stdio(std::cin, std::cout); return 0;
    } catch (const Error& e) { std::cerr << e.code << ": " << e.what() << '\n'; return 1; }
    catch (...) { std::cerr << "Native MCP relay failed\n"; return 1; }
}
