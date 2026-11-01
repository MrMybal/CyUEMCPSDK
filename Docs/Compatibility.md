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

Extract the matching UE4 or UE5 ZIP and run:

```powershell
./Install.ps1 -Project D:/MyProject/MyProject.uproject -Version 4.27
# UE5 archive example:
./Install.ps1 -Project D:/MyProject/MyProject.uproject -Version 5.3
```

The installer verifies the payload and copies both reference plugins, with the selected
binaries, into the project's Plugins folder. It refuses to overwrite an existing integration.
Enable **CyUEMCP** in the Plugins window and restart. `Common/Plugins/` contains the sources
and shared resources; `Binaries/UE<version>/` contains only that version's native binaries.
The optional Python ZIP is stored once in each archive and is reused through the existing
shared installation flow. Companion 0.1.8 and Core 0.10.1 remain unchanged in this native release.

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
