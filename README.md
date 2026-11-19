# CyUEMCPSDK 0.2.3 — CPPMCP

Native asset/Blueprint inspection and transactional K2 graph editing are described in
[Docs/BlueprintTools.md](Docs/BlueprintTools.md). The same C++ tools are accessible through MCP and
Unreal Python, including renamed single Editor module integrations.

Native [world/actor and Niagara tools](Docs/WorldNiagaraTools.md) extend the same registry with map
management, actor/component editing, Niagara parameters and native stack editing.

Support activation, version/plugin detection and the single reusable validation project are described
in [Docs/EditorSupports.md](Docs/EditorSupports.md). [Material and MaterialInstance tools](Docs/MaterialTools.md)
support graph inspection and basic editing, and typed parameter overrides. Dedicated native tools
also cover PCG, AnimGraph, MetaSound, Cascade, SoundCue, Animation, Control Rig and Motion Design.
See [Docs/SpecializedEditorTools.md](Docs/SpecializedEditorTools.md).

This branch embeds the official **CyMCPSDK C++ runtime and complete native Chat Lab interface**.
See [CyMCPSDK 0.7.0 integration](Docs/SDK070.md) for the native CLI, MCP and SDK build pin.
The Python companion/runtime and CEF interface have been replaced.
Optional editor automation uses Unreal's embedded Python through a native C++ bridge.
Read [Unreal Python](Docs/UnrealPython.md) and [the single Editor module generator](Docs/NativeEditorModule.md).
Read [the native migration, build and integration guide](Docs/CPPMCPMigration.md)
for current behavior, client migration, licensing and validation.
Current bridge/module validation: [Python and embedding](Docs/PythonEmbeddingValidation.md).
Earlier native UI results: [SDK workspace validation](Docs/SDKWorkspaceValidation.md).
Providers, Logs, Help, the Markdown composer/transcript and attachment handling come directly from the SDK sources.
The only host control added is **Capture active Unreal editor**. See [the current workspace guide](Docs/SDKWorkspace.md)
for the viewport/Blueprint capture flow, the manual test project, source provenance and validation limits.

The 0.1.9 instructions below are historical and do not describe CPPMCP.

## Previous 0.1.9 release

Unreal SDK modules using **CyToolsCore 0.10.1** contracts and **integrated provider transports**
with no CyAIConnectorLab dependency. Separate minimal host plugin: **CyUEMCP**.

- `CyUEMCPCore`: operation registry and common C++ contract.
- `CyUEMCPBridge`: authenticated loopback bridge to the Core runtime/MCP adapter.
- `CyUEAssistant`: tabbed chat with Markdown, file/image inputs, media/3D previews, connection settings and logs.
  See [Assistant UI](Docs/AssistantUI.md) for setup and exact format support.
- `CyUELocalInference`: optional owned llama.cpp process using existing GGUF weights.
- `CyUEMCP`: editor context, selection, task-owned JSON export and transactional actor label change.

Native source targets are UE **4.27 and 5.0–5.8**, Windows x64 Editor.
Releases provide **one download per compiled Unreal version**, from UE 4.27 and UE 5.2 to 5.8.
UE 5.0/5.1 are source-only, uncompiled targets; see [compatibility](Docs/Compatibility.md).
See [provider setup](Docs/Providers.md) and [validation](Docs/Validation.md) for exact evidence and limits.

## Release installation

Download the Windows ZIP matching your exact Unreal version from [Releases](https://github.com/MrMybal/CyUEMCPSDK/releases),
extract it and copy the `CyUEMCPSDK` and `CyUEMCP` folders into your project’s `Plugins` folder.
Each ZIP contains only that engine version. No installer is needed. See
[Compatibility and packages](Docs/Compatibility.md) for instructions and build evidence.
The native SDK is 0.1.9; the unchanged companion bundle remains 0.1.8 with Core 0.10.1.

## Installation

The optional assistant includes an offline ZIP with Python and its dependencies.
At first opening it checks for a compatible shared installation, then offers to
install if needed. **Shared user storage is the default**; plugin-local storage is
optional. See [Assistant runtime](Docs/AssistantRuntime.md).

For development builds, clone CyToolsCore alongside this repository:

```powershell
./Scripts/Setup.ps1 -CoreRoot ../CyToolsCore
./Scripts/Build.ps1 -EngineRoot C:/UnrealEngines -Versions 4.27,5.2,5.3,5.4,5.5,5.6,5.7,5.8
./Scripts/Install.ps1 -Project D:/MyProject/MyProject.uproject -Version 5.8
```

The installer refuses to overwrite existing plugin folders. Enable **CyUEMCP** in
Unreal's Plugins window and restart. Open the assistant through the host integration
API described in [AssistantContexts](Docs/AssistantContexts.md). Global Window menu
entries are disabled by default; that guide documents an optional developer example menu.

The assistant connects its local bridge automatically after runtime setup. Use
**Settings > Runtime** to install, repair, check or choose Shared/Local storage.
Installation needs your explicit click and works offline without existing Python.
Custom Python/script paths are optional under **Providers > Advanced**.

Default profiles cover **Codex App Server / CLI**, **Claude CLI**, **Antigravity CLI**,
**OpenCode CLI**, **Ollama**, **Claude API**, **OpenRouter API** and **local llama.cpp**.
In **Settings > Providers**, select a connector and use **+ New profile**
for another configuration. Choose a model, **Save profile**, then **Test connection**.
Startup checks discover installation/login without generating messages. **Permissions**
controls project editing; **Advanced** contains executable/transport/bridge overrides.

Select a profile in a new chat and send directly. The actual connector and model stay
visible. Use the conversation tab strip's **+** for independent conversations;
switching or closing one does not cancel another. Model and connector changes apply to new conversations; saved permissions also apply
to existing chats after the current turn.
Errors appear in chat and native status/logs. No permanent Copy message buttons.

**Settings > Connection logs** provides selectable logs, Copy all and export.
**Settings > Providers > Local · llama.cpp** configures an existing llama-server/GGUF, port and GPU
layers (0 = CPU), with Start/Stop. Models are not copied. No engine/model downloads
or license acceptance occur implicitly. Select a `local` profile after loading.

The single **Assistant** window contains Chat and Settings. Conversation tabs have
rounded Chrome-style tops and integrated close controls. Settings are native Slate
pages inside that same window; local engine setup belongs to its provider profile. There is no user-facing Tools tab. Operations remain accessible
to AI clients through SDK/MCP. See [AssistantUI](Docs/AssistantUI.md).

## MCP for external agents

The editor writes its connection file under LocalAppData/CyUEMCPSDK. While Unreal and the companion
are running, generate a configuration without copying any secret into it:

```powershell
./Scripts/WriteMCPConfig.ps1 -EditorConnection "$env:LOCALAPPDATA/CyUEMCPSDK/editor-PID.connection.json" -Output ./mcp.local.json
```

The generated stdio command runs `Bridge/run.py --editor <exact file> --mcp` with
the verified installed runtime Python. The client uses **CyToolsCore's official MCP adapter**, including
job polling, automatic file imports, export and FinishTask. Each editor instance has
its own connection file; use the file for the current editor process ID.

Embedded conversation and external MCP access are distinct capabilities. The current
embedded connector baselines do not automatically grant embedded Codex/Claude tool access.

## Adapt to an existing project

Start with [the integration guide](Docs/Integration.md) and its mandatory
[project adaptation, assistant and installation requirements](Docs/ProjectIntegration.md).
The reusable [agent prompt](Docs/AgentPrompt.md) points to these instructions.
Existing project features must be reused. The assistant and local inference are optional. When included, their activation should
reuse existing components or offer only the needed downloads, with the applicable
license/account messages. The common optional activation/download flow remains to
be completed or connected to an existing installer; MCP-only projects do not need it.

## Develop another plugin

Read [Docs/Integration.md](Docs/Integration.md) and [Docs/Architecture.md](Docs/Architecture.md).
For an existing plugin, follow [UpdateExistingPlugin](Docs/UpdateExistingPlugin.md) and embed the C++ sources in its existing modules; do not add a separate SDK plugin dependency. Register operations under your plugin owner. Do not copy
the Python runtime, provider transports, MCP implementation or schemas.

`Plugins/` contains distributable sources; `Builds/UE*/Plugins/` contains per-engine
binaries; `Bridge/` contains the companion; `Runtime/` is the private Python environment;
`Reports/` contains local test evidence. User tokens and running-editor metadata stay
in the user's LocalAppData, outside project source control.

Contextual instances, asset reference drops and viewport screenshots: [AssistantContexts](Docs/AssistantContexts.md). Version 0.1.6 UI is currently validated on UE 5.3 only.

## License

Copyright (c) 2026 Cyberalien. CyUEMCPSDK is licensed under [MIT](LICENSE).
Commercial embedding is permitted with SDK license/copyright notices retained;
your own plugin code need not use MIT. Third-party components retain their licenses.
See [Licensing](Docs/Licensing.md) for distributions and the offline runtime.

Existing plugins/software: follow [UpdateExistingProducts](Docs/UpdateExistingProducts.md)
for the coordinated Core/Unreal MIT migration and delivery checks.
