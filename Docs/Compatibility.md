# Compatibility and release packages

CyUEMCPSDK 0.1.9 targets **Unreal Engine 4.27** and **5.0 through 5.8** on Windows x64 Editor.
The UE4 and UE5 downloads are separate; UE5 binaries are selected per engine version.
A DLL is never reused between different engine versions.

| Target | Native binaries | Validation |
|---|---|---|
| UE 4.27.2 | UE4 package | See the release validation manifest |
| UE 5.0 / 5.1 | Source only | Engines not installed; not compiled or runtime validated |
| UE 5.2.1 | UE5 package | See the release validation manifest |
| UE 5.3.2, 5.4.4, 5.5.4 | UE5 package | See the release validation manifest |
| UE 5.6.1, 5.7.4, 5.8.3 | UE5 package | See the release validation manifest |

Do not interpret a source target as a verified binary. Other engine patch/build IDs
may require rebuilding from the included source. Linux/macOS packages are not supplied.

## Install a release

Close Unreal and extract the matching archive:

- **UE4.27 ZIP:** copy `CyUEMCPSDK/` and `CyUEMCP/` into your project's `Plugins/` folder.
- **UE5 ZIP:** open the matching `UE5.2/` through `UE5.8/` folder, then copy its
  `CyUEMCPSDK/` and `CyUEMCP/` folders into your project's `Plugins/` folder.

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
