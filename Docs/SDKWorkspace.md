# Native Chat Lab workspace in Unreal

User guide: [Chat Lab](../Documentation/Documentation.html#/en/chat-lab) · [Capture tutorial](../Documentation/Documentation.html#/en/capture) · [Guide français](../Documentation/Documentation.html#/fr/chat-lab).
Open the complete local Documentation directory. Help/F1 uses the same generated CyDoc 0.2.0 manual beside the owning native library; this Markdown page describes the host implementation.

CyUEMCPSDK uses the official CyMCPSDK Chat Lab interface with the Unreal capture and mutation
permission controls. The workspace was introduced on `CPPMCP`.

## Reused interface

The build compiles the official `examples/chat_app/application.hpp` through the Win32 host on Windows
and directly through the SDL3/Slate host on Linux. Its `App::draw`,
Providers/Local MCP/Logs/Help templates, `ChatPanel`, attachment image viewer, thumbnail cache, rich clipboard
adapter, model selection, message actions and history workflows are used as supplied. The build does
not patch or copy those implementations into this repository. No SDK/CyUI checkout files are modified.

The current SDK revision is `6159f5bc5375f275f5f924871035f8c725532128` (version 0.7.5).
`Resources/Native/Versions.json` records both upstream revisions and SHA-256 hashes of the actual UI sources.
See [SDK integration](SDK070.md) for provider discovery, CLI and MCP behavior,
and [the Linux Editor host](LinuxEditor.md) for its build and validation limits.
The source include deliberately makes compilation fail if an incompatible SDK application API changes;
it does not fall back to the retired simplified interface. A reusable public SDK workspace API could
replace this application-source bridge later without redesigning its screens.

The host owns the ImGui context, input, Slate rendering and texture lifetime. Two compile-time adapters
bind the SDK controller to the existing Unreal registry and bind its example command
domain to real Unreal operations. The example counter is not instantiated. Its field labels identify
the registered Unreal operations, project editing and registered mutation permissions. The SDK MCP
toggle stops or starts the listener. Stop it before switching the token requirement, then start it again.

The standalone SDK entry points are never invoked. Slate supplies the actual window; Windows SDK dialogs
use an owned message-only HWND. SDK drag/drop and window-user-data operations are delegated to the
Unreal host, so retiring a chat never changes Unreal's native window data. The image adapter uses the
SDK's original decoder/cache and translates its D3D11 texture into the existing C ABI texture callback.
On Linux, the unchanged SDK image adapter uses a static SDL3 software renderer; the host records its
RGBA pixels for the same Slate texture callback. SDL resources retired by provider workers are released
on the editor thread. Clipboard, native file dialogs and raster decoding reuse the official host helpers.
The host does not invent a second image interface or a permanent Preview file button.

The CyAnnota layout corrections place the host versions in the center of the SDK chat status row
and the capture button immediately before its Settings gear. There is no extra footer or reserved
bottom strip. Providers, Logs and Help use the full available page and show neither host control.
The bridge reads the actual current SDK footer table geometry through ImGui to position these two
additions; the original SDK controls and source files remain unchanged. Version text is omitted when
the row has insufficient free space, preserving the provider/status and action controls.

CyUI is built with DocumentViews and DocumentIO. No CEF, external Python, Assimp, Media Foundation, separate
media viewer, AI weights or engine download is part of this integration. Attachment formats and
interactions follow the actual SDK implementation, rather than the former custom 0.2.1 viewer.
Version 0.2.3 adds an optional native bridge to Unreal's embedded Python; see [UnrealPython.md](UnrealPython.md).

## Unreal capture

Activate the Level Editor viewport, Blueprint graph, Material Editor or another Unreal editor window,
then return to the assistant and click the image icon next to the Settings gear in the status row. A focus listener remembers
the last normal Unreal window while excluding standalone assistant windows. Opening a menu or moving
focus to the chat does not change the remembered editor. Embedded assistant panes use their owning
editor window. The screenshot is of the whole rendered editor window, including its visible panels,
using Slate's screenshot API; it does not capture another desktop application.

The image enters the SDK's existing pending attachment strip. It is sent only by an explicit message
submission. Its normal thumbnail, Markdown/image viewer, zoom and Save action are supplied by the SDK.
Captures are stored in a fresh private task directory. After the SDK has snapshotted a submitted file,
unused staged captures are removed; pending files remain until submission/removal or closing the host.
Only paths inside that conversation's capture directory can be marked temporary. Original user files,
saved history, exported files and integrated Unreal assets are preserved.

Each host view owns an independent SDK App/controller/session and capture workspace. Provider sessions
receive separate task workspaces. Closing a view cancels and retires workers off the editor thread.
The existing project profile supplies initial provider settings; further per-provider fields behave as
in the SDK application. Model selection is based on the actual CLI/account/service used. A successful
connection or a local demo does not establish that a configured model accepts real generation.

## Manual project

```powershell
./Scripts/BuildNative.ps1 -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

The generated project contains a small Editor-only example module from `Examples/CyUEHostDemo`.
It owns **Window → CyUI Assistant Demo** and opens the assistant with `-CyAssistantDemo`. Normal SDK
integrations still register no global Assistant menu or generic tab spawner. No sending is automated.

In the chat, use the gear icon to open the SDK Providers/Logs/Help screens. To test without an AI
account, select **Demo / Markdown (no AI)** in Providers and **Connect / New chat**. The demo reply is
deterministic SDK sample text. Use a real provider separately when an actual model response is wanted.

Use the single reusable demo at `Builds/UE5.3/Lancer-Demo.cmd`. Build.ps1 defaults to UE 5.3,
reuses that project and cleans compilation intermediates. Its BuildRoot names a single project
directory. Earlier isolated validation projects were removed to recover disk space; their small
reports remain. See [EditorSupports.md](EditorSupports.md) for the current build/cleanup workflow.

## Validation boundaries

`BuildNative.ps1` runs the upstream SDK suites, the SDK workspace UI tests and the Unreal C ABI test.
The host test checks actual SDK Providers/Logs rendering, native image thumbnails, independent contexts,
authenticated MCP, ownership/cleanup, streamed fixture conversations and a provider refusal whose
original message must reach both the view state and the failed transcript row.

UE 5.3 automation `CyUEMCP.Assistant.SDKWorkspace` opens the actual SDK screens, uses real discovery
without generation, sends a captured editor image through the SDK composer to the local demo,
opens the SDK image viewer, and captures an actual transient Blueprint editor. The Blueprint is only
an in-memory test fixture; it is not saved to project Content. NativeCyUI is the independent-context
regression test. Screenshots go to the isolated project's Saved directory.

No new paid conversation is part of these UI/capture tests. Other providers and other editor toolkits
require their own runtime checks. Compilation on another Unreal version is not a runtime UI test.
The older live-account test used Codex Desktop 0.169 alpha, while the user's failing launch used the
npm CLI 0.155.0; its earlier success must not be generalized to the ordinary desktop launch environment.
The SDK now preserves the original refusal message. No retry or silent model substitution is added.

Actual build, automation and delivery results are recorded in [SDKWorkspaceValidation.md](SDKWorkspaceValidation.md).
