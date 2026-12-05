// Copyright (c) 2026 Cyberalien. MIT; see LICENCES/CyUEMCPSDK-MIT.txt.
#include "tool_surface.hpp"
#include <fstream>
#include <future>
#include <iostream>
#if CYMCP_INSIGHT_ENABLED
#include <CyInsightLib/Trace.hpp>
#endif
using namespace cymcp;
namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class F> void rejected(F&& action) {
    bool failed = false; try { action(); } catch (const Error&) { failed = true; }
    check(failed, "Expected a rejected operation");
}
void write(const std::filesystem::path& path, const std::string& value) {
    std::ofstream file(path, std::ios::binary); file << value; check(bool(file), "Write fixture");
}
#if CYMCP_INSIGHT_ENABLED
struct TraceCheck : cyi::TraceVisitor {
    bool host = false, core = false;
    void Site(const cyi::SiteInfo& site) override {
        host |= site.name == "CyUE/Tools/Configure";
        core |= site.name.starts_with("CyMCP.");
        check(site.name.find("PRIVATE") == std::string::npos, "No dynamic trace labels");
    }
    void Event(const cyi::TraceEvent& event) override {
        check(event.payload.empty() && event.text.find("PRIVATE") == std::string::npos, "No trace arguments/scripts/links/results");
    }
};
#endif
}
int main(int argc, char** argv) {
    std::set_terminate([] { try { if (auto e=std::current_exception()) std::rethrow_exception(e); } catch(const std::exception& e) { std::cerr << "terminate: " << e.what() << std::endl; } std::_Exit(3); });
    const auto root = (argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::temp_directory_path()) /
        ("cyue-surface-" + random_token(16));
    try {
        private_directory(root);
#if CYMCP_INSIGHT_ENABLED
        cyi::Session session; // Application ownership, shared by host and SDK; never started in the DLL.
        cyi::Config capture; capture.file = path_utf8(root / "host.cytrace"); capture.events_per_thread = 8192;
        std::string error; check(session.Start(capture, error), error.c_str());
#endif
        {
            std::atomic_int reads{0}, edits{0}; std::atomic_bool writes{false}, waiting{false};
            auto source = std::make_shared<Registry>(Policy([&](const auto&, const std::string& name, const auto&) {
                return name == "ue_blueprint_compile" && !writes ? Decision::deny : Decision::allow;
            }));
            Operation describe;
            describe.name = "ue_reflection_describe"; describe.description = "Inspect C++ function parameters and return types"; describe.read_only = true;
            describe.input_schema = {{"type", "object"}, {"properties", {{"path", {{"type", "string"}}}}}, {"required", {"path"}}, {"additionalProperties", false}};
            describe.handler = [&](const Json& p, const CallContext& c) {
                if (p.at("path") == "wait") { waiting = true; while (true) { c.cancellation.check(); std::this_thread::sleep_for(std::chrono::milliseconds(2)); } }
                return Json{{"name", p.at("path")}, {"request", c.request_id}, {"scope", c.transport_scope}};
            };
            source->add(describe);
            Operation compile;
            compile.name = "ue_blueprint_compile"; compile.description = "Compile Blueprint without saving";
            compile.handler = [&](const Json&, const CallContext&) { ++edits; return Json{{"success", true}}; }; source->add(compile);
            Operation lines;
            lines.name = "ue_fixture_lines"; lines.description = "Read multiline diagnostics"; lines.read_only = true;
            lines.handler = [&](const auto&, const auto&) { ++reads; return Json("header\nERROR one\ncontext\nerror two\nother\nERROR three\nend\n"); }; source->add(lines);
            write(root / "guide.md", "lazy original\n");
            Json docs{{"enabled", true}, {"entries", Json::array({
                {{"id", "ai"}, {"title", "Agent guide"}, {"uri", "app://PRIVATE-documentation"}, {"kind", "ai"}, {"format", "markdown"}, {"resource_path", "guide.md"}},
                {{"id", "manual"}, {"title", "CyDoc manual"}, {"uri", "https://docs.example/manual.html#/en/overview"}, {"format", "cydoc"}},
                {{"id", "pdf"}, {"title", "PDF reference"}, {"uri", "https://docs.example/reference.pdf"}, {"format", "pdf"}}})}};
            Json options{{"page_size", 1}, {"documentation", docs}};
            cyue::ToolSurface surface(source, options, root);
            auto tools = surface.tools();
            check(tools->size() == 5 && tools->describe().dump().find("PRIVATE-documentation") == std::string::npos,
                  "Bootstrap contains only five gateway schemas and no document links");
            auto categories = tools->invoke("cy_tools_search", {{"view", "categories"}});
            check(categories.at("total_functions") == 3 && categories.at("total_categories") == 3 && categories.contains("nextCursor"), "Category counts and pagination");
            auto selected = tools->invoke("cy_tools_search", {{"category", "ue_reflection"}, {"query", "parameters"}});
            check(selected.at("tools").size() == 1 && selected.at("tools")[0].at("name") == "ue_reflection.describe", "Exact category search uses full descriptions");
            auto schema = tools->invoke("cy_tools_describe", {{"name", "ue_reflection.describe"}});
            check(schema.at("inputSchema") == describe.input_schema, "Original schema survives category adapter");
            // Listing links after a file disappears proves metadata lookup never opens the body.
            std::filesystem::remove(root / "guide.md");
            auto links = tools->invoke("cy_tools_search", {{"view", "documentation"}, {"kind", "ai"}});
            check(links.at("documentation")[0].at("readable") == true, "Explicitly registered document is readable");
            write(root / "guide.md", "lazy changed!\n");
            check(tools->invoke("cy_resources_read", {{"uri", "app://PRIVATE-documentation"}}).dump().find("lazy changed!") != std::string::npos,
                  "Document body is first loaded on explicit resource read");
            auto manual = tools->invoke("cy_tools_search", {{"view", "documentation"}, {"query", "cydoc"}});
            check(manual.at("documentation")[0].at("readable") == false, "CyDoc link does not grant filesystem or network access");
            auto docpage = tools->invoke("cy_tools_search", {{"view", "documentation"}});
            check(docpage.contains("nextCursor") && docpage.at("total_documents") == 3, "Documentation has independent pagination");
            docpage = tools->invoke("cy_tools_search", {{"view", "documentation"}, {"cursor", docpage.at("nextCursor")}});
            check(docpage.at("documentation")[0].at("format") == "cydoc", "Document formats remain intact");
            CallContext context; context.request_id = "host-request"; context.transport_scope = "host-transport";
            auto value = tools->invoke("cy_tools_call", {{"name", "ue_reflection.describe"}, {"arguments", {{"path", "PRIVATE-argument"}}}}, context);
            check(value.at("request") == context.request_id && value.at("scope") == context.transport_scope, "CallContext identity and transport survive the gateway");
            rejected([&] { tools->invoke("cy_tools_call", {{"name", "ue_reflection.describe"}, {"arguments", {{"wrong", true}}}}); });
            rejected([&] { tools->invoke("cy_tools_call", {{"name", "ue_blueprint.compile"}}); });
            check(edits == 0, "Policy refusal does not execute the handler");
            writes = true;
            tools->invoke("cy_tools_call", {{"name", "ue_blueprint.compile"}});
            check(edits == 1, "A permitted mutation executes once");
            Json grep{{"text", "error"}, {"ignore_case", true}, {"limit", 1}, {"context_lines", 1}};
            auto page = tools->invoke("cy_tools_call", {{"name", "ue_editor.fixture_lines"}, {"grep", grep}}, context);
            const auto uri = page.at("resource").at("uri");
            check(page.at("matches")[0].at("before").size() == 1 && page.at("matches")[0].at("after").size() == 1, "Native grep returns context");
            std::size_t matches = page.at("matches").size();
            while (!page.at("complete").get<bool>()) {
                auto next = grep; next["uri"] = uri; next["cursor"] = page.at("nextCursor");
                page = tools->invoke("cy_resources_grep", next, context); matches += page.at("matches").size();
            }
            check(matches == 3 && reads == 1, "Paged grep retains one execution, including the final empty page");
            auto invalid = grep; invalid["context_lines"] = 6;
            rejected([&] { tools->invoke("cy_tools_call", {{"name", "ue_editor.fixture_lines"}, {"grep", invalid}}); });
            check(reads == 1, "Invalid grep is refused before executing the command");
            CallContext other; other.principal = "authenticated-local";
            rejected([&] { tools->invoke("cy_resources_read", {{"uri", uri}}, other); });
            auto old = categories.at("nextCursor");
            auto more = describe; more.name = "ue_reflection_more"; source->add(more); surface.sync();
            rejected([&] { tools->invoke("cy_tools_search", {{"view", "categories"}, {"cursor", old}}); });
            check(tools->invoke("cy_tools_search", {{"view", "categories"}, {"category", "ue_reflection"}}).at("total_functions") == 2,
                  "Live updates invalidate cursors and recalculate counts");
            source->remove(more.name); surface.sync();
            rejected([&] { tools->invoke("cy_tools_call", {{"name", "ue_reflection.more"}, {"arguments", {{"path", "gone"}}}}); });
            cyue::ToolSurface direct(source, {{"deferred_tools", false}});
            check(direct.tools() == source, "Explicit legacy mode preserves original names and schemas");
            if (cyue::ToolSurface::code_mode_compiled()) {
                options["code_mode"] = true;
                cyue::ToolSurface code(source, options, root); auto execute = code.tools();
                check(execute->size() == 6, "Code Mode adds exactly one bootstrap schema");
                auto simple = execute->invoke("cy_tools_execute", {{"code", "return (await tools.call('ue_reflection.describe', {path:input.name})).name;"}, {"input", {{"name", "PRIVATE-result"}}}}, context);
                check(simple.at("result") == "PRIVATE-result" && simple.at("calls") == 1, "Embedded single API call");
                auto chain = execute->invoke("cy_tools_execute", {{"code", "/* PRIVATE-script */ const d=await tools.call('ue_reflection.describe',{path:'Blueprint'}); const c=await tools.call('ue_blueprint.compile',{}); return {name:d.name,ok:c.success};"}}, context);
                check(chain.at("calls") == 2 && chain.at("result").at("ok") == true && chain.dump().find("PRIVATE-script") == std::string::npos, "Chained API calls return only the useful final result");
                auto filtered = execute->invoke("cy_tools_execute", {{"code", "const p=await tools.call('ue_editor.fixture_lines',{}, {grep:{text:'error',ignore_case:true,limit:1,context_lines:1}}); return p.matches.length;"}}, context);
                check(filtered.at("result") == 1, "Native grep filters before transfer into the VM");
                writes = false;
                rejected([&] { execute->invoke("cy_tools_execute", {{"code", "await tools.call('ue_blueprint.compile',{}); return true;"}}); });
                writes = true; const int before = edits;
                rejected([&] { execute->invoke("cy_tools_execute", {{"code", "await tools.call('ue_blueprint.compile',{}); throw new Error('stop');"}}); });
                check(edits == before + 1, "JavaScript failure never retries or rolls back a completed mutation");
                std::vector<std::future<Json>> concurrent;
                for (int i = 0; i < 8; ++i) concurrent.push_back(std::async(std::launch::async, [&, i] {
                    return execute->invoke("cy_tools_execute", {{"code", "return (await tools.call('ue_reflection.describe',{path:input})).name;"}, {"input", std::to_string(i)}});
                }));
                for (int i = 0; i < 8; ++i) check(concurrent[i].get().at("result") == std::to_string(i), "Concurrent VMs retain independent inputs/results");
                CallContext cancelling;
                auto pending = std::async(std::launch::async, [&] { return execute->invoke("cy_tools_execute", {{"code", "return await tools.call('ue_reflection.describe',{path:'wait'});"}}, cancelling); });
                const auto deadline = Clock::now() + std::chrono::seconds(3);
                while (!waiting && Clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(2));
                cancelling.cancellation.cancel(); rejected([&] { pending.get(); });
                check(waiting, "Cancellation reaches an active native handler");
            } else rejected([&] { cyue::ToolSurface unavailable(source, {{"code_mode", true}}); });
        }
#if CYMCP_INSIGHT_ENABLED
        session.Stop(); TraceCheck visitor; cyi::TraceSummary summary; std::string read_error;
        check(cyi::ReadTrace(path_utf8(root / "host.cytrace"), visitor, summary, read_error, false), read_error.c_str());
        check(summary.complete && !summary.scope_errors && visitor.host && visitor.core, "Application and SDK share one valid trace session");
#endif
        std::filesystem::remove_all(root);
        std::cout << "Discovery, categories, schemas/policies, native paged grep, lazy documentation, Code Mode selection, concurrency and ownership passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; std::filesystem::remove_all(root); return 1; }
}
