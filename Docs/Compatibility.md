# Compatibility and release packages

CyUEMCPSDK 0.7.2 targets **Windows x64 Editor** and uses native CyMCPSDK and CyUI components. Build and package the plugins for the target engine build ID.

The Windows restriction applies to the assistant Editor module and its DLL. An embedded product keeps
its own Runtime targets. UE 5.5.4 compiled the isolation fixture Runtime for Win64, Linux and Android in
Development/Shipping, while its assistant compiled only for Windows Editor. The Fab validator preserves
these product declarations. [Editor/Runtime isolation and validation](EditorRuntimeIsolation.md)

CyMCPSDK 0.7.4 and CyUI `14e1c6f` were retested together on UE 5.3.2 and compiled for all eight installed engine versions on 2026-11-25. [Validation for 0.7.4](SDK070.md#cymcpsdk-074)

| Engine targets | Compilation | End-to-end validation for CyMCPSDK 0.7.4 |
|---|---|---|
| UE 4.27, 5.2 and 5.4–5.8 | Passed locally | Compilation only for this SDK revision |
| UE 5.3.2 | Passed locally | Chat streaming and cancellation, editor tools, CLI and MCP in Free and Protected, and two isolated embedded modules |
| UE 5.0 and 5.1 | Source targets, engine installations unavailable for the local build | Pending |

The [SDK validation record](SDK070.md#validation-locale) lists the exact workflows tested. Tool availability also depends on the Unreal plugins enabled in the project. [Editor support and version detection](EditorSupports.md)

## Build and package

Run from the repository root with the selected engine installed under `-EngineRoot`. The output path is explicit so packages can be separated by release.

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Scripts/PackageRelease.ps1 -Versions 5.3 -Output ./dist/Native
```

The scripts reuse `Builds/UE5.3`. Package the selected engine before rebuilding for the next one. `BuildValidation.json` records the current engine and native DLL hash. The packager checks the DLL against that record and writes `validation.json` with the SDK revision and file hashes. The archive contains the editor binaries, sources, resources and licenses for its selected engine. [Build and SDK pin](SDK070.md#compilation-et-distribution)

## Install the reference plugins

Close Unreal and extract the native ZIP matching your engine. Copy `CyUEMCPSDK/` and `CyUEMCP/` into the project's `Plugins/` directory, then enable **CyUEMCP** and restart the editor. For an existing integration, back up the plugin folders and keep the project's `Content`, `Config` and `Saved` directories. For a new installation from a local build, `Scripts/Install.ps1` verifies the engine and native binary hashes before copying the plugins.

The native DLL ships in the plugin resources. The developer build puts the optional CLI and stdio relay in `Reports/Tools`. The optional automation bridge uses Unreal's embedded Python. [Licensing](Licensing.md)

For Fab, embed the SDK in the owning plugin and use `Scripts/PackageFabPlugin.ps1` to build and inspect a single-plugin source submission. The reference ZIP is for manual installation of the two example plugins. [Fab packaging and declarations](Fab.md)

For the editor's local connection and optional token profiles, see [CLI and MCP](SDK070.md#cli-et-mcp). The 0.1.x Python companion packaging record is available in [historical validation](Validation.md).
