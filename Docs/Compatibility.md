# Compatibility and release packages

The [CyUEMCPSDK 0.7.4 release](https://github.com/MrMybal/CyUEMCPSDK/releases/tag/v0.7.4) includes prebuilt **Windows x64 Unreal Editor modules** and native host libraries for Windows x64 and Linux x86_64. It uses CyMCPSDK 0.8.0 and CyUI 1.3.0. The Unreal host enables Code Mode and the documentation index by default. Documents load on demand. You can disable either feature in the host configuration.

Choose the ZIP matching your engine. The Windows packages were built with UE 4.27.2, 5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1, 5.7.4 and 5.8.4. Each contains the two reference plugins, their C++ sources, the offline manual and a file inventory. See the [earlier 0.7.4 validation](Validation074.md), [integration guide](Implementation074.md) and [0.8.0 integration options](SDK080.md).

Linux Unreal Editor compilation and desktop clipboard/dialog validation remain pending. The ELF requires glibc 2.38+ and OpenSSL 3. UE 5.0 and 5.1 are not installed locally. [Linux build and validation limits](LinuxEditor.md)

The older SDK 0.7.5 validation, including the UE 5.5.4 Fab Runtime fixture, remains recorded in `Reports/SDK075-Validation.json` and the Editor/Runtime isolation guide; it is not a new game-platform validation for this release.

The host restrictions apply to the assistant Editor module and its native libraries. An embedded product
keeps its own Runtime targets. The UE 5.5.4 fixture built the Windows Editor adapter and six Runtime
Development/Shipping targets for Win64, Linux and Android, while retaining both Editor libraries in the
source package. This cross-compilation does not validate the Linux Unreal Editor or execute a cooked
game on Linux/Android. [Editor/Runtime isolation and validation](EditorRuntimeIsolation.md)

| Engine targets | Windows Editor compilation | Validation for CyMCPSDK 0.8.0 |
|---|---|---|
| UE 4.27, 5.2 and 5.4–5.8 | Passed locally | Compilation only for this SDK revision |
| UE 5.3.2 | Passed locally | Chat streaming and cancellation, editor tools, CLI and MCP in Free and Protected, and two isolated embedded modules |
| UE 5.0 and 5.1 | Source targets, engine installations unavailable for the local build | Pending |

The Linux native CTests run with SDL's dummy video driver, including two renamed libraries loaded
simultaneously and separate mutation permissions. Desktop clipboard/dialogs and the Unreal Linux Editor
remain unvalidated. [Linux validation](LinuxEditor.md#validation-limits)

Earlier SDK integrations retain their own records. [Historical validation for 0.7.4](SDK070.md#cymcpsdk-074)

The [SDK validation record](SDK080Validation.md) lists the exact workflows tested. Tool availability also depends on the Unreal plugins enabled in the project. [Editor support and version detection](EditorSupports.md)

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

Native libraries ship under `Source/ThirdParty/CyMCPSDK/Win64` and, when built, `Source/ThirdParty/CyMCPSDK/Linux`. The reference ZIP's compiled Unreal modules are Windows-only; rebuild those modules for a Linux project. The developer build keeps the optional CLI and stdio relay outside plugin packages, in `Reports/Tools` on Windows or the native build directory on Linux. The optional automation bridge uses Unreal's embedded Python. [Linux build](LinuxEditor.md) · [Licensing](Licensing.md)

For Fab, embed the SDK in the owning plugin and use `Scripts/PackageFabPlugin.ps1` to build and inspect a single-plugin source submission. The reference ZIP is for manual installation of the two example plugins. [Fab packaging and declarations](Fab.md)

For the editor's local connection and optional token profiles, see [CLI and MCP](SDK070.md#cli-et-mcp). The 0.1.x Python companion packaging record is available in [historical validation](Validation.md).
