# CPPMCP — native SDK and CyUI migration

Migration from `CPPMCP`, now integrated into `main` for CyUEMCPSDK 0.2.3. The migration began on
2026-11-18 from base commit `1532c9d`, with backup commit `8d10f1a`.
The full upstream Chat Lab App is compiled directly as described in [SDKWorkspace.md](SDKWorkspace.md).
[SDK070.md](SDK070.md) documents the current SDK pin, CLI and MCP compatibility.
The remaining business registry, C ABI and task ownership architecture below still applies.
CyMCPSDK 0.7.5 also enables the Linux x86_64 Editor host; see [LinuxEditor.md](LinuxEditor.md)
for native build instructions, binary prerequisites and the pending Unreal Linux Editor validation.
The user explicitly requested replacing the previous SDK/runtime and interface with the official
CyMCPSDK C++ implementation and its existing native CyUI chat interface. This supersedes the
0.1.x Python/CEF architecture described by the historical guides.

## Build and distribution

Use Visual Studio 2022 C++ tools, Windows SDK and CMake 3.24+:

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Scripts/Install.ps1 -Project D:/MyProject/MyProject.uproject -Version 5.3
```

The default validation workspace is now the single reused Builds/UE5.3 project. Builds clean their
compilation intermediates by default; native builds and packaging also clean temporary stages.
Build/package each engine deliberately before reusing this project for another engine, and leave
UE 5.3 last for the normal demo. See [EditorSupports.md](EditorSupports.md).

The native build consumes the upstream `CyMCP::Core`, `MCP`, `AI`, `Local` and `ChatUI`
targets and `CyUI::DocumentViews` and `DocumentIO` from their local checkouts. Chat Lab supplies
the attachment interface, and Unreal supplies the active editor capture.
The end-user plugin carries `Source/ThirdParty/CyMCPSDK/Win64/CyUEModel.dll` and, when built,
`Source/ThirdParty/CyMCPSDK/Linux/libCyUEModel.so`. The Windows developer build stages the CLI
and stdio relay separately in `Reports/Tools`; Linux keeps them in its native build directory.
The bundled native runtime runs independently of a developer checkout. Optional Python editor tools use
the engine's embedded Python when enabled.
The native ABI version is checked before loading. Source targets cover Windows x64 and Linux x86_64
Editor, UE 4.27 and 5.0–5.8. Windows compilation passed for the eight installed engines; UE 5.0/5.1
and the actual Linux Unreal Editor remain uncompiled locally. Old release binaries do not validate
the new integration. [Current compatibility record](Compatibility.md)

## Architecture

The Unreal host registry and handlers remain the business adapter. CyMCPSDK validates schemas,
applies operation policy, serves native SDK/MCP and owns provider discovery/transports/conversations.
A versioned C interface keeps STL types, allocators, exceptions and ImGui internals inside the C++20 DLL.
The Unreal Runtime module stays free of Editor/UI code. The Editor bridge dispatches synchronous
business handlers to the game thread, preserving transactions, undo and explicit save behavior.
Queued calls cancel before execution; an executing synchronous transaction is not interrupted or retried.

Each Editor integration owns one isolated service in the editor process. Every chat owns its own official `ChatController`, provider/native session,
task, transcript and draft. Every host view owns an ImGui context. `ChatPanel` produces native CyUI
draw data, which the Slate adapter clips and renders through custom vertices and transient textures.
Provider/file I/O runs on workers. Closing a conversation cancels and retires its worker before cleanup.
Only owned processes/files are stopped/removed.

## Interface and profiles

Existing `ICyUEAssistantModule::CreateAssistant(Context, Resolver)` / `OpenAssistant` entry points remain.
The host supplies context; no global menu or generic tab spawner is registered. Settings, providers,
local-engine controls and connection logs stay inside the assistant. No Tools page is added.
English is the default, with a French language selector. The real plugin/SDK versions, provider transport,
model and backend-acknowledged access policy remain visible.

Profiles persist under `Saved/CyUEMCPSDK/Native/profiles.json`. Legacy project user Editor INI profiles
are imported on first initialization, preserving the old INI. Model/provider settings are snapshotted
for a new conversation. Codex/Claude filesystem-policy changes reconnect the exact native session
between turns, preserving history and never resending a turn. Unreal mutations have a separate
session-only gate, disabled by default. Native HTTP represents one authenticated local service boundary,
not multi-account delegation; identity never comes from business parameters.

Native conversation checkpoints are private project data under the same storage root's `history` folder;
the ChatPanel Save action uses that store. Temporary task cleanup does not delete saved history.

The official provider catalogue is generated as `Resources/Connectors/providers.json` during the build.
Discovery, connection/authentication, model availability and successful generation are distinct states.
Probes do not generate messages. API credentials remain in environment/memory; profiles store only
the environment variable's name. No account, CLI, CUDA runtime, inference engine or model is installed
or licensed implicitly. The llama.cpp profile supervises an existing engine/GGUF through `CyMCP::Local`.

The native composer/transcript provides Markdown, code, tables, selection, copy/reply and attachment cards.
Files can be picked/dropped; assets are object references, not copied `.uasset` packages. The camera
stages a viewport PNG for explicit sending. Context and references are labeled metadata, not system
instructions or permission grants. Provider capability validation determines accepted input.
The attachment formats and previews follow the compiled SDK workspace. See [SDKWorkspace.md](SDKWorkspace.md).
Do not infer model perception or tool access from an attachment card or catalogue entry.

## External clients and task ownership

The old job/session wire API is replaced by the official native SDK/MCP contract. Business operation
names and required parameters remain. External operations additionally accept optional `taskId`;
generated-file results also include the owning task ID. Clients must migrate explicitly.

```powershell
./Scripts/WriteMCPConfig.ps1 -EditorConnection "$env:LOCALAPPDATA/CyUEMCPSDK/editor-PID.connection.json" -Output ./mcp.local.json
```

The generated config uses native loopback HTTP. It reads the URL from the connection file and references a
token environment variable when the selected profile requires one. `-Transport Stdio` selects the separately
built developer relay. See [client settings](SDK070.md#cli-et-mcp).

- `ue_task_begin {}` returns a private task ID for this connection.
- `ue_task_import {taskId,path}` copies a regular input file; its original is preserved.
- Registered operations accept `taskId`, which supplies the native handler workspace.
- `ue_task_export {taskId,path}` keeps an owned file in the integration's persistent exports folder.
- `ue_task_finish {taskId}` waits for task calls and removes only the private workspace.

Tasks use fresh owner-private directories. An operation without taskId receives one automatically.
Export wanted generated files before task finish/editor shutdown. Integrated Unreal assets, original
inputs, existing model weights and exported results are never deleted by task cleanup.

## Licensing and embedding

Distribute root `LICENCES` with complete SDK, CyMCPSDK, CyUI and applicable third-party texts.
`BuildNative.ps1` copies the actual upstream notices for Dear ImGui, MD4C, JSON, cpp-httplib, PicoSHA2,
Lexilla/Scintilla/SciTE, Miniz, JetBrains Mono and statically linked libcurl.
Preserve the target plugin's own license. No Cy3DView application code is used.
Upstreams: https://github.com/MrMybal/CyMCPSDK and https://github.com/MrMybal/CyUI.
The SDK remains MIT, Copyright (c) 2026 Cyberalien.

For an existing product, embed adapters into the target's existing modules and namespace settings,
resources and symbols. The reference plugins are development examples, not mandatory product dependencies.
The business plugin must work without AI accounts/weights. Reuse its existing installers and interfaces.

## Validation

`Scripts/BuildNative.ps1` runs the upstream CTest suites plus the host integration test.
The host test uses actual MCP transport, schema rejection, private task import/export/cleanup,
two CyUI contexts, dynamic font geometry and independent streamed conversations over an HTTP fixture.
Fixtures do not prove live account compatibility. Native Unreal automation includes
`CyUEMCP.Assistant.NativeCyUI`, `CyUEMCP.Assistant.MediaPreviews` and `CyUEMCP.Assistant.LiveConversation`; the latter consumes real
provider usage. Screenshots go to the isolated host project's Saved directory.
Actual engine/live results are recorded in [CPPMCPValidation.md](CPPMCPValidation.md); missing engines remain untested.

Existing 0.1.x guides and component notices are retained as historical reference. Their previous runtime
setup/build claims do not describe CPPMCP. No global user runtime, project content or external plugin
is removed by this migration; the backup commit retains the retired implementation.
