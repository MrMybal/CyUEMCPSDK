#include <cymcp/changes.hpp>
#include <cymcp/mcp.hpp>
#include <fstream>
#include <iostream>
#include <thread>

namespace {
using namespace cymcp;
constexpr auto usage =
    "CyUEMCPRelay --editor <connection.json>                          MCP over stdio\n"
    "CyUEMCPRelay --editor <connection.json> status|list\n"
    "CyUEMCPRelay --editor <connection.json> describe <operation>\n"
    "CyUEMCPRelay --editor <connection.json> call <operation> [<json>|--args-file <file>|-]\n"
    "CyUEMCPRelay --help | --version\n"
    "CLI output is JSON. Exit codes: 0 success, 2 usage/input, 3 connection/protocol, 4 operation error.\n";

std::string read(std::istream& input) {
    constexpr auto max_bytes = 8 * 1024 * 1024;
    std::string contents;
    char buffer[4096];
    while (input.read(buffer, sizeof(buffer)) || input.gcount()) {
        if (contents.size() + input.gcount() > max_bytes)
            throw Error("InvalidInput", "JSON input exceeds 8 MiB");
        contents.append(buffer, static_cast<std::size_t>(input.gcount()));
    }
    if (input.bad()) throw Error("InvalidInput", "Cannot read JSON input");
    if (contents.starts_with("\xef\xbb\xbf")) contents.erase(0, 3);
    return contents;
}

Json read_file(const std::string& path, const char* message) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) throw Error("FileNotFound", message);
    return parse_json(read(file));
}

Json tool_error(const Json& reply) {
    for (const auto& item : reply.value("content", Json::array())) {
        if (item.value("type", "") != "text") continue;
        const auto detail = Json::parse(item.value("text", ""), nullptr, false);
        if (detail.is_object() && detail.contains("code") && detail["code"].is_string() &&
            detail.contains("message") && detail["message"].is_string())
            return {{"code", detail["code"]}, {"message", detail["message"]}};
    }
    return {{"code", "RemoteOperationFailed"}, {"message", "The editor reported a tool error"}};
}

Json tool_value(const Json& reply) {
    return reply.value("structuredContent", Json{{"content", reply.value("content", Json::array())}});
}

void print(const Json& result) {
    std::cout << result.dump(-1, ' ', true) << '\n';
}

void sync_tools(Registry& registry, McpClient& remote, Json& previous, const Cancellation& cancel = {}) {
    const auto tools = remote.list_tools(cancel);
    if (tools == previous) return;
    std::map<std::string, Json> old;
    for (const auto& item : previous) old.emplace(item.at("name"), item);
    for (const auto& tool : tools) {
        Operation operation;
        operation.name = tool.at("name");
        const auto name = operation.name;
        const auto found = old.find(name);
        const bool replace = found != old.end();
        if (replace && found->second == tool) {
            old.erase(found);
            continue;
        }
        operation.description = tool.value("description", "Unreal operation");
        operation.input_schema = tool.at("inputSchema");
        operation.output_schema = tool.value("outputSchema", Json::object());
        operation.read_only = tool.value("annotations", Json::object()).value("readOnlyHint", false);
        operation.handler = [&remote, name](const Json& arguments, const CallContext& context) {
            auto result = remote.call_tool(name, arguments, context.cancellation);
            if (result.value("isError", false)) {
                const auto error = tool_error(result);
                throw Error(error.at("code"), error.at("message"));
            }
            return tool_value(result);
        };
        if (replace) {
            registry.replace(std::move(operation));
            old.erase(found);
        } else {
            registry.add(std::move(operation));
        }
    }
    for (const auto& item : old) registry.remove(item.first);
    previous = tools;
}

void serve(McpClient& remote, const std::string& name) {
    Registry registry(Policy::allow_all());
    auto feed = std::make_shared<ChangeFeed>();
    registry.set_change_feed(feed);
    Json tools = Json::array();
    sync_tools(registry, remote, tools);
    // The SDK invalidates discovery on a change event. Legacy editors fall back to its TTL.
    Cancellation cancelled;
    std::jthread refresh([&](std::stop_token stop) {
        std::stop_callback cancel_on_exit(stop, [&] { cancelled.cancel(); });
        try { remote.start_notifications({{"toolsListChanged", true}}, cancelled); }
        catch (const Error&) { /* The legacy transport uses TTL. */ }
        auto next_refresh = Clock::now() + std::chrono::seconds(30);
        auto revision = Json(0);
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            if (stop.stop_requested()) break;
            try {
                remote.drain_notifications();
                const auto current = remote.notification_status().at("revision");
                if (current == revision && Clock::now() < next_refresh) continue;
                sync_tools(registry, remote, tools, cancelled);
                revision = current;
                next_refresh = Clock::now() + std::chrono::seconds(30);
            } catch (const std::exception&) {
                // A catalogue race or unavailable editor can be retried. Tool calls are never replayed.
            }
        }
    });
    McpServerOptions options;
    options.changes = feed;
    options.page_size = 1000; // Retain the single-page catalogue for existing stdio clients.
    options.cache_ttl = std::chrono::milliseconds(0); // Relay refresh owns the TTL for legacy readers.
    McpServer server(registry, name, options);
    server.serve_stdio(std::cin, std::cout);
}

int run(const std::vector<std::string>& args) {
    if (args.empty() || args == std::vector<std::string>{"--help"} || args == std::vector<std::string>{"-h"}) {
        std::cout << usage;
        return 0;
    }
    if (args == std::vector<std::string>{"--version"}) {
        print({{"integration_version", CYUE_INTEGRATION_VERSION}, {"version", cymcp::version}, {"sdk_commit", CYUE_SDK_COMMIT}});
        return 0;
    }
    const bool cli = args.size() > 2 || args.front() != "--editor";
    int failure = 2;
    try {
        if (args.size() < 2 || args.front() != "--editor")
            throw Error("Usage", "Select an instance with --editor <connection.json>. See --help.");
        const auto action = cli ? args[2] : "";
        Json input = Json::object();
        if (action == "call" && args.size() >= 4 && args.size() <= 6) {
            if (args.size() == 6 && args[4] == "--args-file")
                input = read_file(args[5], "Operation arguments file is unavailable");
            else if (args.size() == 5)
                input = parse_json(args[4] == "-" ? read(std::cin) : args[4]);
            else if (args.size() != 4)
                throw Error("Usage", "Expected --args-file <file>");
        } else if (cli && !((action == "list" || action == "status") && args.size() == 3) &&
                   !(action == "describe" && args.size() == 4)) {
            throw Error("Usage", "Expected status, list, describe or call. See --help.");
        }
        if (!input.is_object()) throw Error("InvalidInput", "Operation arguments must be a JSON object");
        failure = 3;
        const auto info = read_file(args[1], "Editor connection file is unavailable");
        const auto url = info.at("url").get<std::string>();
        const auto endpoint = parse_url(url);
        if (endpoint.scheme != "http" || endpoint.host != "127.0.0.1" || endpoint.target != "/mcp")
            throw Error("InvalidConnection", "Expected a native Unreal loopback endpoint");
        McpClient remote(url, info.value("token", std::string()));
        remote.connect();
        if (!cli) serve(remote, info.value("server_name", std::string("Cy Unreal MCP")));
        else if (action == "status") {
            Json instance = Json::object();
            for (const auto* key : {"pid", "project", "plugin", "library", "version", "sdk_commit", "integration_version", "mcp_access_profile", "require_token", "tool_gateway", "code_mode", "code_mode_compiled", "server_name", "state", "running", "auto_start", "plugin_display_name", "plugin_version", "project_name", "project_file", "project_directory", "engine_version", "engine_root", "engine_directory"})
                if (info.contains(key)) instance[key] = info.at(key);
            print({{"ok", true}, {"instance", instance}});
        } else if (action == "list") {
            print({{"ok", true}, {"tools", remote.list_tools()}});
        } else if (action == "describe") {
            print({{"ok", true}, {"tool", remote.get_tool(args[3])}});
        } else {
            const auto reply = remote.call_tool(args[3], input);
            if (reply.value("isError", false)) {
                print({{"ok", false}, {"error", tool_error(reply)}});
                return 4;
            }
            print({{"ok", true}, {"result", tool_value(reply)}});
        }
        return 0;
    } catch (const Error& e) {
        if (cli) print({{"ok", false}, {"error", {{"code", e.code}, {"message", e.what()}}}});
        else std::cerr << e.code << ": " << e.what() << '\n';
    } catch (const std::exception&) {
        if (cli) print({{"ok", false}, {"error", {{"code", "InvalidJSON"}, {"message", "Invalid editor or operation JSON"}}}});
        else std::cerr << "Native MCP relay failed\n";
    }
    return cli ? failure : 1;
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> args;
    for (int index = 1; index < argc; ++index) args.push_back(cymcp::path_utf8(argv[index]));
    return run(args);
}
#else
int main(int argc, char** argv) {
    return run(std::vector<std::string>(argv + 1, argv + argc));
}
#endif
