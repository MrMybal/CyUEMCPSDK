# CyUEMCPSDK 0.7.2

CyUEMCPSDK integrates the **CyMCPSDK C++ runtime and native CyUI Chat Lab** into Unreal Editor on Windows x64. The chat includes the upstream Providers and Logs pages, Markdown and attachments, with an Unreal control to capture the active viewport, Blueprint editor or other editor window.

## Try the UE 5.3 demo

Build with Visual Studio 2022 C++ tools, the Windows SDK, CMake 3.24 or newer and a static Windows x64 libcurl CMake package. Use sibling checkouts of [CyMCPSDK](https://github.com/MrMybal/CyMCPSDK) and [CyUI](https://github.com/MrMybal/CyUI) with the SDK revision and CyUI version listed in the build guide. The current SDK is 0.7.4. Adjust the paths to your checkouts, curl and Unreal installations. [SDK build and provenance guide](Docs/SDK070.md)

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

The build reuses one validation project in `Builds/UE5.3`. The demo opens the chat and provides a **Window → CyUI Assistant Demo** menu entry. Select **Demo / Markdown (no AI)** for an offline check, or select your provider under **Providers** to use its configured model. [Chat Lab workspace and capture](Docs/SDKWorkspace.md)

## Permissions and external access

In **Providers → your provider → Permissions and app tools**, enable **AI may use Unreal tools** and start a new chat to attach the editor tools. In **Local MCP**, choose the **MCP access profile**. Free permits registered edits. The **Unreal mutation permission** in that tab applies to trusted editor Python and edits under the controlled profiles. [Permissions and configuration](Docs/SDK070.md#autorisations)

Use the connection descriptor for the intended editor PID to configure MCP over loopback HTTP. **Free** is the default and needs only the URL. Token only and Protected add a session token environment variable for clients that support `${VAR}` in HTTP headers.

```powershell
$Connection = "$env:LOCALAPPDATA/CyUEMCPSDK/editor-<pid>.connection.json"
$env:CYUEMCP_MCP_TOKEN = (Get-Content -LiteralPath $Connection -Raw | ConvertFrom-Json).token
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

The native build puts the optional CLI and stdio relay in `Reports/Tools`. Plugin packages ship the native DLL and use HTTP by default. Compatible chat providers use on-demand discovery for catalogues above 32 tools. External clients can enumerate every tool in their selected instance. [CLI, MCP and discovery](Docs/SDK070.md#cli-et-mcp)

## Editor tools and plugin embedding

- [Assets and Blueprints](Docs/BlueprintTools.md) includes asset inspection and transactional K2 graph editing.
- [Levels, actors and Niagara](Docs/WorldNiagaraTools.md) covers maps, actors, components, Niagara parameters and stack editing.
- [Materials and material instances](Docs/MaterialTools.md) covers graph inspection, basic graph edits and typed overrides.
- [Specialized tools](Docs/SpecializedEditorTools.md) covers PCG, AnimGraph, MetaSound, Cascade, SoundCue, Animation, Control Rig and Motion Design. [Engine and plugin availability](Docs/EditorSupports.md)

Embed the SDK as a single renamed Editor module in your plugin with `Scripts/EmbedEditor.ps1`. Each embedded instance owns its registry, connection, settings and optional reflected Unreal Python API. For an existing product, reuse its assistant entry points and register its existing operations under the owning plugin. [Editor module embedding](Docs/NativeEditorModule.md) · [Existing project integration](Docs/ProjectIntegration.md) · [Embedded Unreal Python](Docs/UnrealPython.md) · [Architecture](Docs/Architecture.md)

## Compatibility and packages

The assistant DLL is restricted to Windows Editor modules. Embedded products keep their own Runtime
platforms, including Linux/Android where implemented, without linking or staging that DLL in games.
Fab validation preserves product platform declarations and checks the selected Runtime builds.
[Editor/Runtime isolation](Docs/EditorRuntimeIsolation.md)

UE **4.27 and 5.2–5.8** passed local compilation. The chat, CLI and MCP were tested end to end on **UE 5.3.2** with a local fixture provider. UE 5.0 and 5.1 remain source targets pending local compilation. [Validation details](Docs/SDK070.md#validation-locale)

Build and package one engine version at a time. A native ZIP contains both plugin folders and the matching Unreal binaries, plus the SDK version and file hashes in `validation.json`. [Build, package and install](Docs/Compatibility.md)

For Fab, embed the SDK in the owning plugin and run the standalone source package checks for each advertised engine version. [Fab packaging and disclosures](Docs/Fab.md)

## License

Copyright (c) 2026 Cyberalien. CyUEMCPSDK is licensed under [MIT](LICENSE). Embedded distributions include the SDK copyright and license notices and applicable third-party licenses. [Licensing](Docs/Licensing.md)
