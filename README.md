# CyUEMCPSDK 0.7.4

[Français](README.fr.md) · [English manual](Documentation/Documentation.html#/en/overview) · [Manuel français](Documentation/Documentation.html#/fr/overview)

CyUEMCPSDK integrates **CyMCPSDK 0.8.0 and the native CyUI Chat Lab** into Unreal Editor on Windows x64 and Linux x86_64. Both hosts use the official Providers, Local MCP, Logs and Help pages, Markdown and attachments, with an Unreal control to capture the active viewport, Blueprint editor or other editor window. The integration release remains **0.7.4**.
[0.7.4 integration and common MCP settings](Docs/Implementation074.md) · [Existing-plugin update prompt](Docs/UpdatePlugins074.md)


Start with the [offline quickstart](Documentation/Documentation.html#/en/quickstart), follow the [editor capture tutorial](Documentation/Documentation.html#/en/capture), or open the [troubleshooting guide](Documentation/Documentation.html#/en/troubleshooting). Download/copy the complete `Documentation/` directory and open `Documentation.html` directly from disk; GitHub's file view does not run the reader. The manual uses **CyDoc 0.2.0** and has complete English and French editions. In the assistant, **F1 → Open full manual** opens the copy beside the owning native library. Detailed source guides below retain their existing addresses.

Windows Editor is validated on eight Unreal versions. The Linux native library passes its tests; the Linux Unreal Editor modules, desktop clipboard and file dialogs still need validation in Unreal. The current Linux binary requires **glibc 2.38+ and OpenSSL 3**. [Platform support and validation limits](Docs/Compatibility.md)

## Try the UE 5.3 Windows demo

Build with Visual Studio 2022 C++ tools, the Windows SDK, CMake 3.24 or newer and a static Windows x64 libcurl CMake package. Use sibling checkouts of [CyMCPSDK](https://github.com/MrMybal/CyMCPSDK) and [CyUI](https://github.com/MrMybal/CyUI) with the SDK revision and CyUI version listed in the build guide. The current SDK is 0.8.0. Linux builds use [BuildNativeLinux.sh](Scripts/BuildNativeLinux.sh); see [Linux prerequisites and validation](Docs/LinuxEditor.md). Adjust the paths to your checkouts, curl and Unreal installations. [SDK build and provenance guide](Docs/SDK070.md)

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

The build reuses one validation project in `Builds/UE5.3`. The demo opens the chat and provides a **Window → CyUI Assistant Demo** menu entry. Select **Demo / Markdown (no AI)** for an offline check, or select your provider under **Providers** to use its configured model. [Chat Lab workspace and capture](Docs/SDKWorkspace.md)

## Build the Linux Editor library

Use clean SDK/CyUI checkouts at the pinned revisions, a C++20 compiler, CMake 3.24+, Ninja, jq,
static PIC libcurl and static PIC SDL3 3.4+. Run the native build on Linux:

```bash
SDL3_SOURCE_DIR=/path/to/SDL \
  bash Scripts/BuildNativeLinux.sh /path/to/CyMCPSDK /path/to/CyUI \
    -DCURL_ROOT=/path/to/static-curl -DSDL3_DIR=/path/to/static-sdl/lib/cmake/SDL3
```

This tests and stages `Linux/libCyUEModel.so`, its manual, manifest and notices. Build the owning
project's Editor with Unreal's Linux build script. The generated embedding enables Linux only when
its library matches the pinned SDK/CyUI revisions. [Linux build and installation](Docs/LinuxEditor.md)

## Permissions and external access

In **Providers → your provider → Permissions and app tools**, enable **AI may use Unreal tools** and start a new chat to attach the editor tools. In **Local MCP**, choose the **MCP access profile**. Free permits registered edits. The **Unreal mutation permission** in that tab applies to trusted editor Python and edits under the controlled profiles. [Permissions and configuration](Docs/SDK070.md#autorisations)

Use the connection descriptor for the intended editor PID to configure MCP over loopback HTTP. **Free** is the default and needs only the URL. Token only and Protected add a session token environment variable for clients that support `${VAR}` in HTTP headers.

```powershell
$Connection = "$env:LOCALAPPDATA/CyUEMCPSDK/editor-<pid>.connection.json"
$env:CYUEMCP_MCP_TOKEN = (Get-Content -LiteralPath $Connection -Raw | ConvertFrom-Json).token
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

The Windows native build puts the optional CLI and stdio relay in `Reports/Tools`; Linux builds produce them in `Builds/NativeLinux`. Plugin packages ship the host DLL or `.so` and use HTTP by default. External MCP clients and compatible chat providers use on-demand discovery, categories and native result grep. Embedded Code Mode and the on-demand documentation index are enabled by default; host configuration can disable either. [0.8.0 configuration and examples](Docs/SDK080.md) [CLI, MCP and discovery](Docs/SDK070.md#cli-et-mcp)

## Editor tools and plugin embedding

- [C++ reflection and extended editing](Docs/ReflectionTools.md) discovers live types, signatures and structured properties, with native function calls and additional Blueprint, material and Niagara editing.
- [Assets and Blueprints](Docs/BlueprintTools.md) includes asset inspection and transactional K2 graph editing.
- [Levels, actors and Niagara](Docs/WorldNiagaraTools.md) covers maps, actors, components, Niagara parameters and stack editing.
- [Materials and material instances](Docs/MaterialTools.md) covers graph inspection, basic graph edits and typed overrides.
- [Specialized tools](Docs/SpecializedEditorTools.md) covers PCG, AnimGraph, MetaSound, Cascade, SoundCue, Animation, Control Rig and Motion Design. [Engine and plugin availability](Docs/EditorSupports.md)

Embed the SDK as a single renamed Editor module in your plugin with `Scripts/EmbedEditor.ps1`. Each embedded instance owns its registry, connection, settings and optional reflected Unreal Python API. For an existing product, reuse its assistant entry points and register its existing operations under the owning plugin. [Editor module embedding](Docs/NativeEditorModule.md) · [Existing project integration](Docs/ProjectIntegration.md) · [Embedded Unreal Python](Docs/UnrealPython.md) · [Architecture](Docs/Architecture.md)

## Compatibility and packages

The assistant libraries are restricted to Windows and Linux Editor modules. Embedded products keep their own Runtime
platforms, including Linux/Android where implemented, without linking or staging these libraries in games.
Fab validation preserves product platform declarations and checks the selected Runtime builds.
[Editor/Runtime isolation](Docs/EditorRuntimeIsolation.md)

The Windows Editor compiled on UE **4.27 and 5.2–5.8**, with current SDK editor interaction checks on UE 5.3.2. Product Runtime builds keep their own Win64/Linux/Android platforms without assistant dependencies. UE 5.0 and 5.1 remain uncompiled locally, and Linux Unreal Editor validation is pending. [Compatibility and limits](Docs/Compatibility.md)

Build and package one engine version at a time. The reference ZIP contains both plugin folders and the matching Windows Unreal binaries, plus the SDK version and file hashes in `validation.json`. A staged Linux native library is included alongside the Windows library; this does not supply compiled Linux Unreal modules. [Build, package and install](Docs/Compatibility.md)

For Fab, embed the SDK in the owning plugin and run the standalone source package checks for each advertised engine version. [Fab packaging and disclosures](Docs/Fab.md)

## License

Copyright (c) 2026 Cyberalien. CyUEMCPSDK is licensed under [MIT](LICENSE). Embedded distributions include the SDK copyright and license notices and applicable third-party licenses. The offline reader is [CyDoc](https://github.com/MrMybal/CyDoc/tree/9837f815cdaa67e3206f68e15d04f4700f040dbf) (MIT); its full text and documentation tool notices ship in `Documentation/DocData/`. [Licensing](Docs/Licensing.md)
