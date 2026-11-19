# Compatibility and release packages

**CPPMCP / 0.2.3:** use [native Editor module embedding](NativeEditorModule.md), [Unreal Python](UnrealPython.md), and the [SDK workspace integration guide](SDKWorkspace.md) and
[current validation record](SDKWorkspaceValidation.md). The complete SDK chat UI runs inside Unreal;
the Python/CEF installation and packaging instructions below describe the historical 0.1.9 release.

CyUEMCPSDK 0.1.9 targets **Unreal Engine 4.27** and **5.0 through 5.8** on Windows x64 Editor.
Each compiled Unreal version has its own download; versions are never grouped in one ZIP.
A DLL is never reused between different engine versions.

| Target | Native binaries | Validation |
|---|---|---|
| UE 4.27.2 | UE4.27 ZIP | See the release validation manifest |
| UE 5.0 / 5.1 | Source only | Engines not installed; not compiled or runtime validated |
| UE 5.2.1 | Version-specific ZIP | See the release validation manifest |
| UE 5.3.2, 5.4.4, 5.5.4 | Version-specific ZIP | See the release validation manifest |
| UE 5.6.1, 5.7.4, 5.8.3 | Version-specific ZIP | See the release validation manifest |

Do not interpret a source target as a verified binary. Other engine patch/build IDs
may require rebuilding from the included source. Linux/macOS packages are not supplied.

## Install a release

Close Unreal and extract the matching archive:

Choose the ZIP matching your Unreal version (UE4.27, UE5.2, UE5.3, UE5.4, UE5.5,
UE5.6, UE5.7 or UE5.8), then copy its `CyUEMCPSDK/` and `CyUEMCP/` folders directly
into your project's `Plugins/` folder.

Enable **CyUEMCP** in Unreal's Plugins window and restart. No installer or command is
needed to copy the plugins. Keep a backup before replacing an existing integration.
Each engine folder contains complete plugins, including that engine's DLLs, sources,
resources and root LICENCES. Resources/Release.json records its validation and hashes.
The optional assistant still uses its internal offline-runtime setup when requested;
its implementation resources are retained. Companion 0.1.8 and Core 0.10.1 are unchanged.

MCP starts its authenticated loopback bridge with the editor. To connect an external client,
explicitly install the offline runtime using `SetupRuntime.ps1 -Action Install` as described
in AssistantRuntime.md, then run `Scripts/WriteMCPConfig.ps1` with this editor's connection file.
A token is never embedded in the release or generated MCP configuration.

The reference plugins provide a registry and example operations. Other plugins must register
actual project-specific operations. For commercial embedded integrations, follow
UpdateExistingPlugin.md and preserve root LICENCES; a separate SDK plugin is not required.
The optional assistant has no global Window menu entry by default.

## Engine adapters

The shared native sources adapt ticker handles, asset references, PNG screenshot encoding,
process pipes, HTTP route delegates and editor styles. UE4 uses its native editor brushes
and square conversation tabs where UE5 provides rounded brushes. Browser JavaScript is
built for Chromium 59 with small DOM compatibility helpers. Local inference and provider
accounts remain optional; no model or provider CLI is installed by enabling the plugin.

## Rebuild

```powershell
./Scripts/Build.ps1 -EngineRoot C:/UnrealEngines -Versions 4.27,5.2,5.3,5.4,5.5,5.6,5.7,5.8
python Scripts/PackageRelease.py --versions 4.27 5.2 5.3 5.4 5.5 5.6 5.7 5.8
```

Select only engines present on the build machine. Build scripts map source paths in compiler
diagnostics to a portable prefix. The release packager requires matching source, descriptors
and module inventories and omits PDBs, intermediates, host projects, settings and test artifacts.
