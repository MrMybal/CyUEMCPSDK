# CyUEMCPSDK
For 0.2.3, the user explicitly authorizes trusted scripts through Unreal's own embedded Python, behind the existing Unreal mutation gate. Keep the SDK/UI native C++, ship no external Python, and isolate generated plugin identities. Scripts/EmbedEditor.ps1 must produce one renamed Editor module inside the owning plugin; never reuse reflected C++/Python names across copies. Preserve business tools during each product migration.
For CPPMCP 0.2.2, read Docs/SDKWorkspace.md and Docs/SDKWorkspaceValidation.md. The latest user request requires the complete official CyMCPSDK Chat Lab interface as supplied, with only the active Unreal editor capture control added. Do not rebuild custom provider/settings or media preview interfaces, or change the upstream SDK/CyUI checkouts.
On branch CPPMCP, the user's explicit migration request replaces the legacy CyToolsCore/Python/CEF dependency instructions below with the official CyMCPSDK C++ runtime and native CyUI ChatPanel. Read Docs/CPPMCPMigration.md for this branch's architecture and client migration. Use Scripts/BuildNative.ps1 / CTest for native tests and Scripts/Build.ps1 for Unreal builds; one native SDK service replaces the companion, and bundled native binaries replace the Python installer. Preserve all authentication, transaction, asset ownership, module separation, licensing, host integration and honest validation requirements below.

Use the installed CyToolsCore Python runtime and schemas; do not copy or fork them.
Read README.md and Docs/Architecture.md. Keep Editor code out of Runtime modules.
No business parameter supplies authenticated identity. No arbitrary eval/console commands.
Mutations use transactions where meaningful; capability metadata must state undo/save behavior.
A task cleanup must never delete assets integrated into the Unreal project.
Compile each supported UE version; record missing or untested versions honestly.
Python tests: python -m pytest Tests. Build: Scripts/Build.ps1.

Provider transports belong to cyue_mcp.providers. No CyAIConnectorLab dependency.

Read Docs/ProjectIntegration.md before integrating an existing project. Reuse its features; do not duplicate assistants, MCP servers or installers. Assistant/local inference are optional. Only selected optional components need setup/download flows with applicable license/account messages. Keep the plugin functional without them and distinguish documented requirements from implemented capabilities.

Read Docs/AssistantUI.md: compact conversation only in CEF; native Settings pages inside a single Assistant window, multiple persistent profiles, real startup probes and retests, first-send auto-open. No user-facing Tools page. Preserve a tested native chat round trip.

Read the 0.1.4 conversation UX contract in Docs/AssistantUI.md. Ship connector JSON presets, keep English as the default, distinguish profiles from independent chat tabs, show the real transport/model, and enforce effective permissions acknowledged by the companion between turns. One companion per editor; a separate SDK task and provider session per conversation. No permanent Copy message buttons.

Read Docs/Providers.md. Local models belong under Providers. Use Chrome-style native tabs and register no global Assistant menu or generic tab spawner by default; the owning plugin/toolkit provides entry points; do not reintroduce separate settings/local/log windows.

Target Fab plugin migrations embed the assistant/MCP/providers in the target existing plugin/modules, not separate CyUEMCPSDK/CyUEMCP dependencies. Read Docs/UpdateExistingPlugin.md section 3; separate reference plugins are development examples only.

Read Docs/AssistantContexts.md for per-host chat instances, contextual metadata, asset reference drops and temporary viewport screenshots. Keep a small actual-version footer. Validate new UI on UE 5.3 before broad migration.

Read Docs/AssistantRuntime.md: optional offline ZIP with Python and runtime dependencies; background check at assistant opening, explicit Install consent, Shared user storage by default and optional plugin-local storage. Share exact immutable bundles only; isolate plugin identities/settings/tasks. Do not ship a developer venv or require a system Python. Validate new native setup on UE 5.3 first.

Read Docs/Licensing.md. Every embedded plugin must distribute root LICENCES/CyUEMCPSDK-MIT.txt with the full SDK MIT/copyright text; add Core and runtime notices when included. Preserve the target plugin license and include LICENCES in final packages.

For an existing product migration, read Docs/UpdateExistingProducts.md first: backup commit, actual MIT packages, root LICENCES with GitHub links, project-specific adaptation and validation of the delivered product.
