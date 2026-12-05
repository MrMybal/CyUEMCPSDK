// Copyright (c) 2026 Cyberalien. MIT; see LICENCES/CyUEMCPSDK-MIT.txt.
#pragma once
#include <cymcp/resources.hpp>
#include <cymcp/insight.hpp>

namespace cyue {
// Core-only application adapter: also usable without the Editor, HTTP, UI or a process API.
class ToolSurface {
    std::shared_ptr<const cymcp::Registry> source_;
    std::shared_ptr<cymcp::Registry> categorized_;
    std::shared_ptr<const cymcp::Registry> exposed_;
    std::shared_ptr<cymcp::ResourceRegistry> resources_;
    cymcp::Json previous_ = cymcp::Json::array();
    std::mutex mutex_;
public:
    ToolSurface(std::shared_ptr<const cymcp::Registry>, const cymcp::Json& options = cymcp::Json::object(),
                const std::filesystem::path& documentation_root = {});
    void sync();
    std::shared_ptr<const cymcp::Registry> tools() const { return exposed_; }
    std::shared_ptr<cymcp::ResourceRegistry> resources() const { return resources_; }
    static std::string categorized_name(const std::string&);
    static bool code_mode_compiled();
};
} // namespace cyue
