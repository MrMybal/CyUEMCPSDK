#include <cymcp/mcp.hpp>
#include <fstream>
#include <iostream>
#include "chat_fixture.hpp"
#include "demo_provider.hpp"
using namespace cymcp;
Json checked(McpClient& client, const std::string& name, const Json& params) {
    auto result = client.call_tool(name, params);
    if (result.value("isError", false)) throw Error("CheckFailed", name + " returned an error");
    return result.at("structuredContent");
}
int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--sdk080-check") {
            std::ifstream file(std::filesystem::u8path(argv[2]));
            const Json info = Json::parse(file);
            McpClient client(info.at("url"), info.value("token", std::string())); client.connect();
            const auto advertised = client.list_tools();
            const bool code = std::any_of(advertised.begin(), advertised.end(), [](const auto& t) { return t.at("name") == "cy_tools_execute"; });
            if (advertised.size() != (code ? 6 : 5)) throw Error("CheckFailed", "Expected a compact native gateway");
            const auto groups = checked(client, "cy_tools_search", {{"view", "categories"}});
            if (groups.at("total_functions").get<int>() < 60) throw Error("CheckFailed", "Unreal business operations disappeared");
            const auto functions = checked(client, "cy_tools_search", {{"category", "ue_reflection"}});
            if (functions.at("tools").size() != 6) throw Error("CheckFailed", "Reflection category is incomplete");
            checked(client, "cy_tools_describe", {{"name", "ue_reflection.describe"}});
            const std::string function = "/Script/CyUEHostDemo.CyUECoverageFixture:Measure";
            const auto result = checked(client, "cy_tools_call", {{"name", "ue_reflection.describe"}, {"arguments", {{"path", function}}}});
            if (result.at("parameters").size() != 4) throw Error("CheckFailed", "Native function schema missing");
            const auto links = checked(client, "cy_tools_search", {{"view", "documentation"}, {"kind", "ai"}});
            const auto guide = links.at("documentation").at(0);
            if (!guide.at("readable").get<bool>()) throw Error("CheckFailed", "Application guide is not readable");
            const auto text = checked(client, "cy_resources_read", {{"uri", guide.at("uri")}});
            if (text.dump().find("CyUEMCPSDK agent guide") == std::string::npos) throw Error("CheckFailed", "Application guide content missing");
            const Json filter{{"text", "parameters"}, {"ignore_case", true}, {"limit", 1}, {"context_lines", 1}};
            auto grep = checked(client, "cy_tools_call", {{"name", "ue_reflection.describe"}, {"arguments", {{"path", function}}}, {"grep", filter}});
            if (grep.at("matches").empty()) throw Error("CheckFailed", "Native result grep failed");
            if (grep.contains("nextCursor")) {
                auto next = filter; next["uri"] = grep.at("resource").at("uri"); next["cursor"] = grep.at("nextCursor");
                checked(client, "cy_resources_grep", next);
            }
            if (code) {
                const auto chain = checked(client, "cy_tools_execute", {{"code", "const t=await tools.call('ue_reflection.search',{filter:'CyUECoverageFixture',kind:'class'}); const d=await tools.call('ue_reflection.describe',{path:input.function}); return {types:t.types.length,parameters:d.parameters.length};"}, {"input", {{"function", function}}}});
                if (chain.at("calls") != 2 || chain.at("result").at("types").get<int>() < 1 || chain.at("result").at("parameters") != 4)
                    throw Error("CheckFailed", "Embedded Unreal API chain failed");
            }
            std::cout << Json{{"sdk080", true}, {"code_mode", code}, {"functions", groups.at("total_functions")}, {"documentation", true}, {"paged_grep", true}}.dump() << '\n';
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--chat-fixture")
            return run_chat_fixture(std::filesystem::u8path(argv[2]));
        if (argc == 3 && std::string_view(argv[1]) == "--verify-demo-history") {
            const auto file = std::filesystem::u8path(argv[2]);
            const ConversationStore store(file.parent_path());
            const auto checkpoint = store.load(path_utf8(file.stem()));
            auto provider = chat_example::providers()->create("demo", {});
            Conversation conversation(provider, "");
            conversation.restore(checkpoint);
            const auto reopened = conversation.checkpoint();
            if (reopened.at("messages") != checkpoint.at("messages") ||
                reopened.at("session") != checkpoint.at("session"))
                throw Error("CheckFailed", "Reopened conversation changed messages or session");
            std::cout << Json{{"reopenedDemoHistory", true}, {"rows", reopened.at("messages").size()}}.dump() << '\n';
            return 0;
        }
        if (argc < 3 || argc > 7) throw Error("Usage", "CyUEEditorCheck <connection.json> <report.json> [relay.exe] [--python] [--blueprint=/Temp/Fixture.Fixture] [--niagara=/Temp/System.System]");
        std::string relay_path, blueprint, niagara; bool python = false;
        for (int n = 3; n < argc; ++n) { const std::string arg = argv[n]; if (arg == "--python") python = true; else if (arg.starts_with("--blueprint=")) blueprint = arg.substr(12); else if (arg.starts_with("--niagara=")) niagara = arg.substr(10); else relay_path = arg; }
        std::ifstream file(std::filesystem::u8path(argv[1]), std::ios::binary);
        auto info = parse_json(std::string(std::istreambuf_iterator<char>(file), {}));
        McpClient client(info.at("url"), info.value("token", std::string())); client.connect();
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
        const auto assets = checked(client, "ue_assets_search", {{"path", "/Engine/BasicShapes"}, {"filter", "Cube"}, {"limit", 2}});
        if (assets.at("assets").empty() || checked(client, "ue_asset_inspect", {{"asset", "/Engine/BasicShapes/Cube.Cube"}}).at("class") != "/Script/Engine.StaticMesh") throw Error("CheckFailed", "Asset inspection over MCP failed");
        if (checked(client, "ue_blueprint_functions", {{"class", "/Script/Engine.KismetStringLibrary"}, {"filter", "Conv_IntToString"}}).at("functions").empty()) throw Error("CheckFailed", "Blueprint callable discovery failed");
        report["assetInspectionOverMcp"] = true;
        checked(client, "ue_levels_inspect", Json::object());
        const auto world_task = checked(client, "ue_task_begin", Json::object()).at("taskId");
        const auto actor = checked(client, "ue_actor_spawn", {{"taskId", world_task}, {"asset", "/Engine/BasicShapes/Cube.Cube"}, {"label", "CYUE_MCP_NATIVE_WORLD_FIXTURE"}}).at("actor");
        checked(client, "ue_actor_edit", {{"taskId", world_task}, {"actor", actor}, {"action", "transform"}, {"location", {125, 250, 375}}});
        checked(client, "ue_task_finish", {{"taskId", world_task}});
        if (checked(client, "ue_actor_inspect", {{"actor", actor}}).at("location") != Json({125, 250, 375})) throw Error("CheckFailed", "Actor edit/task ownership over MCP failed");
        checked(client, "ue_actor_edit", {{"actor", actor}, {"action", "delete"}});
        report["worldActorEditingOverMcp"] = true;
        if (!niagara.empty()) {
            checked(client, "ue_niagara_parameter_edit", {{"system", niagara}, {"name", "User.McpRate"}, {"action", "add"}, {"type", "float"}, {"value", 40}});
            const auto inspected = checked(client, "ue_niagara_inspect", {{"system", niagara}});
            const auto emitter = inspected.at("emitters").at(0).at("emitter");
            const auto stacks = checked(client, "ue_niagara_stack_inspect", {{"system", niagara}, {"emitter", emitter}});
            Json stack; for (const auto& item : stacks.at("stacks")) if (item.at("usageName") == "EmitterUpdateScript") stack = item.at("stack");
            if (stack.is_null()) throw Error("CheckFailed", "Niagara emitter update stack missing");
            auto edit = [&](Json args) { args["system"] = niagara; args["emitter"] = emitter; args["stack"] = stack; return checked(client, "ue_niagara_stack_edit", args); };
            const auto module = edit({{"action", "add_module"}, {"script", "/Niagara/Modules/Emitter/SpawnRate.SpawnRate"}}).at("addedModules").at(0).at("module");
            const auto modules = checked(client, "ue_niagara_stack_inspect", {{"system", niagara}, {"emitter", emitter}, {"stack", stack}, {"inputs", true}});
            Json input; for (const auto& item : modules.at("modules")) if (item.at("module") == module) for (const auto& v : item.at("inputs")) if (v.at("input").get<std::string>().ends_with("SpawnRate")) input = v.at("input");
            if (input.is_null()) throw Error("CheckFailed", "Niagara module input missing");
            edit({{"action", "set_input"}, {"module", module}, {"input", input}, {"value", 80}});
            edit({{"action", "link_input"}, {"module", module}, {"input", input}, {"parameter", "User.McpRate"}});
            edit({{"action", "set_enabled"}, {"module", module}, {"enabled", false}});
            edit({{"action", "remove_module"}, {"module", module}});
            report["niagaraStackEditingOverMcp"] = true;
        }
        if (!blueprint.empty()) {
            const auto task = checked(client, "ue_task_begin", Json::object()).at("taskId");
            auto edit = [&](Json args) { args["asset"] = blueprint; args["taskId"] = task; return checked(client, "ue_blueprint_edit", args); };
            edit({{"action", "add_variable"}, {"name", "McpCounter"}, {"type", "int"}});
            const auto graph = edit({{"action", "add_function"}, {"name", "McpCompute"}}).at("graph");
            const auto getter = edit({{"action", "add_get"}, {"graph", graph}, {"name", "McpCounter"}}).at("node");
            const auto call = edit({{"action", "add_call"}, {"graph", graph}, {"function", "/Script/Engine.KismetStringLibrary:Conv_IntToString"}}).at("node");
            auto pin = [](const Json& node, const std::string& name) { for (const auto& p : node.at("pins")) if (p.at("name") == name) return p.at("pin"); throw Error("CheckFailed", "Expected graph pin missing"); };
            edit({{"action", "connect"}, {"graph", graph}, {"node", getter.at("node")}, {"pin", pin(getter, "McpCounter")}, {"targetNode", call.at("node")}, {"targetPin", pin(call, "InInt")}});
            const auto view = checked(client, "ue_blueprint_graph", {{"asset", blueprint}, {"graph", graph}, {"taskId", task}});
            bool linked = false; for (const auto& n : view.at("nodes")) for (const auto& p : n.at("pins")) linked |= !p.at("links").empty();
            const auto compiled = checked(client, "ue_blueprint_compile", {{"asset", blueprint}, {"taskId", task}});
            if (!linked || !compiled.at("success").get<bool>() || compiled.at("saved").get<bool>()) throw Error("CheckFailed", "Real graph edit/compile over MCP failed");
            checked(client, "ue_task_finish", {{"taskId", task}});
            if (checked(client, "ue_blueprint_inspect", {{"asset", blueprint}}).at("variables").empty()) throw Error("CheckFailed", "Task cleanup removed editor asset changes");
            report["blueprintEditingOverMcp"] = true; report["blueprintSurvivesTaskCleanup"] = true;
        }
        if (python) {
            const auto status = checked(client, "ue_python_status", Json::object());
            if (!status.value("available", false) || status.value("externalRuntime", true)) throw Error("CheckFailed", "Unreal embedded Python unavailable");
            const auto task = checked(client, "ue_task_begin", Json::object()).at("taskId");
            const auto result = checked(client, "ue_python_execute", {{"taskId", task}, {"code", "import json\nprint('CYUE_PYTHON_MCP_OK')\nresult = {'answer': 42, 'engine': unreal.SystemLibrary.get_engine_version(), 'tools': json.loads(unreal.CyUEEditorTools.list_tools())['tools']}" }});
            if (result.at("result").at("answer") != 42 || result.at("result").at("engine") != context.at("engineVersion")) throw Error("CheckFailed", "Python MCP response mismatch");
            checked(client, "ue_task_finish", {{"taskId", task}}); report["embeddedPythonOverMcp"] = true;
        }
        if (!relay_path.empty()) {
            ProcessOptions process; process.executable = std::filesystem::u8path(relay_path); process.arguments = {"--editor", argv[1]};
            McpClient relay(process); relay.connect();
            const auto relayed_tools = relay.list_tools();
            const bool gateway = std::any_of(relayed_tools.begin(), relayed_tools.end(), [](const auto& t) { return t.at("name") == "cy_tools_call"; });
            const auto relayed_context = gateway
                ? checked(relay, "cy_tools_call", {{"name", "ue_editor.get_context"}, {"arguments", Json::object()}})
                : checked(relay, "ue_get_context", Json::object());
            if (relayed_context.at("engineVersion") != context.at("engineVersion")) throw Error("CheckFailed", "Native stdio relay returned the wrong editor");
            report["nativeStdioRelay"] = true;
            const auto cli = [&](std::vector<std::string> args, int expected) {
                auto options = process;
                options.arguments.insert(options.arguments.end(), args.begin(), args.end());
                Process child(options);
                child.close_input();
                ProcessLine line;
                std::string contents;
                while (child.next(line)) if (!line.stderr_stream) contents += line.text + "\n";
                if (child.wait() != expected) throw Error("CheckFailed", "Unexpected CLI exit status for " + args.front());
                return contents;
            };
            if (cli({"--help"}, 2).empty()) throw Error("CheckFailed", "CLI usage error has no JSON");
            const auto instance = parse_json(cli({"status"}, 0)).at("instance");
            const auto tools = parse_json(cli({"list"}, 0)).at("tools");
            const auto description = parse_json(cli({"describe", "ue_get_context"}, 0)).at("tool");
            if (instance.at("pid") != info.at("pid") || instance.at("sdk_commit") != info.at("sdk_commit") ||
                tools != client.list_tools() || description != client.get_tool("ue_get_context") ||
                parse_json(cli({"call", "ue_get_context", "{}"}, 0)).at("result") != context)
                throw Error("CheckFailed", "CLI and external MCP target or catalogue mismatch");
            const auto refused = parse_json(cli({"call", "ue_set_actor_label", R"({"actorPath":"/not-selected","label":"No change"})"}, 4));
            if (refused.at("error").at("code") != "AccessDenied")
                throw Error("CheckFailed", "CLI failed to preserve the Unreal access error");
            if (parse_json(cli({"call", "ue_get_context", "[]"}, 2)).at("ok") != false)
                throw Error("CheckFailed", "CLI accepted non-object arguments");
            report["cli"] = {{"instance", instance}, {"toolCount", tools.size()}, {"describe", "ue_get_context"},
                            {"command", "CyUEMCPRelay --editor <connection.json> call ue_get_context {}"},
                            {"read", context}, {"denied", refused.at("error").at("code")}};
        }
        std::ofstream output(std::filesystem::u8path(argv[2])); output << report.dump(2); std::cout << report.dump() << '\n'; return 0;
    } catch (const Error& e) { std::cerr << e.code << ": " << e.what() << '\n'; return 1; }
    catch (...) { std::cerr << "Editor check failed\n"; return 1; }
}
