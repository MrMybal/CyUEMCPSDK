#pragma once
#include <httplib.h>
#include <thread>

// A deterministic local provider for the real Unreal Chat Lab automation.
inline int run_chat_fixture(const std::filesystem::path& ready) {
    using namespace cymcp;
    httplib::Server provider;
    provider.Get("/v1/models", [](const auto&, auto& reply) {
        reply.set_content(R"({"data":[{"id":"fixture-model"}]})", "application/json");
    });
    provider.Post("/v1/chat/completions", [](const httplib::Request& request, httplib::Response& reply) {
        const auto body = parse_json(request.body);
        const auto& message = body.at("messages").back();
        const auto content = message.at("content").get<std::string>();
        const auto send = [](Json delta, Json finish = nullptr) {
            return "data: " + Json{{"choices", Json::array({{{"index", 0}, {"delta", delta},
                      {"finish_reason", finish}}})}}.dump() + "\n\n";
        };
        const auto finish = send(Json::object(), "stop") + "data: [DONE]\n\n";
        if (message.at("role") == "user" && content.find("CYUE_FIXTURE_STREAM") != std::string::npos) {
            const auto first = send({{"content", "CYUE_STREAM_PARTIAL"}});
            const auto last = send({{"content", " CYUE_STREAM_COMPLETE"}}) + finish;
            reply.set_chunked_content_provider("text/event-stream", [first, last](std::size_t offset, httplib::DataSink& sink) {
                if (offset == 0) return sink.write(first.data(), first.size());
                std::this_thread::sleep_for(std::chrono::seconds(3));
                if (!sink.write(last.data(), last.size())) return false;
                sink.done();
                return true;
            });
            return;
        }
        constexpr std::string_view marker = "CYUE_FIXTURE_ACTOR=";
        std::string tool;
        Json args;
        if (message.at("role") == "user" && content.find(marker) != std::string::npos) {
            tool = "cy_tools_search";
            args = {{"query", "ue_actor_edit"}};
            const auto& tools = body.at("tools");
            if (tools.size() != 5 || tools.at(0).at("type") != "function") {
                reply.status = 400;
                reply.set_content(R"({"error":{"message":"Expected five on-demand Unreal tool gateways"}})", "application/json");
                return;
            }
        } else if (message.at("role") == "tool") {
            const auto& messages = body.at("messages");
            const auto last_tool = messages.at(messages.size() - 2).at("tool_calls").at(0).at("function").at("name");
            const auto result = parse_json(content);
            if (last_tool == "cy_tools_search" && result.at("tools").at(0).at("name") == "ue_actors.edit") {
                tool = "cy_tools_describe";
                args = {{"name", "ue_actors.edit"}};
            } else if (last_tool == "cy_tools_describe" && result.at("name") == "ue_actors.edit" && result.contains("inputSchema")) {
                for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
                    if (it->at("role") != "user") continue;
                    const auto text = it->at("content").get<std::string>();
                    const auto offset = text.rfind(marker);
                    if (offset == std::string::npos) break;
                    tool = "cy_tools_call";
                    args = {{"name", "ue_actors.edit"}, {"arguments", {
                        {"actor", text.substr(offset + marker.size())}, {"action", "label"}, {"label", "CYUE_CHAT_MUTATED"}}}};
                    break;
                }
            } else if (last_tool == "cy_tools_call") {
                const auto answer = content.find("AccessDenied") != std::string::npos ? "CYUE_CHAT_TOOL_DENIED" :
                    result.value("label", "") == "CYUE_CHAT_MUTATED" ? "CYUE_CHAT_TOOL_OK" : "CYUE_CHAT_TOOL_UNEXPECTED";
                reply.set_content(send({{"content", answer}}) + finish, "text/event-stream");
                return;
            }
        }
        if (tool.empty()) {
            reply.status = 400;
            reply.set_content(R"({"error":{"message":"Unexpected Unreal chat fixture turn"}})", "application/json");
            return;
        }
        const Json call{{"index", 0}, {"id", tool}, {"type", "function"},
                        {"function", {{"name", tool}, {"arguments", args.dump()}}}};
        reply.set_content(send({{"tool_calls", Json::array({call})}}) +
                          send(Json::object(), "tool_calls") + "data: [DONE]\n\n", "text/event-stream");
    });
    const auto port = provider.bind_to_any_port("127.0.0.1");
    if (port <= 0) return 1;
    {
        std::ofstream out(ready);
        out << "http://127.0.0.1:" << port << "/v1\n";
        if (!out) return 1;
    }
    return provider.listen_after_bind() ? 0 : 1;
}
