# Editor assistant and portable product Runtime

The SDK native libraries are dependencies of the **Windows/Linux Editor** integration. A product may keep its
Runtime support for Win64, Linux, Android or other implemented platforms without carrying the
assistant into its game or server. Both Editor hosts use the official Chat Lab; macOS/Android have no
assistant integration. [Linux prerequisites and current validation limits](LinuxEditor.md)

With SDK 0.7.5 the Fab fixture passed again on UE 5.5.4 with both Editor libraries bundled.
The six Runtime Development/Shipping manifests still exclude the SDK for Win64, Linux and Android;
the source ZIP retains both native libraries, their hashes and all notices. Source/platform/dependency
preservation and unsafe module/platform rejection checks passed. Current record:
`Reports/SDK075-Validation.json`; the Windows-only records below describe the preceding integration.

## Integration contract

- Keep the owning plugin's `SupportedTargetPlatforms` and its existing module filters.
- Generate one prefixed `Editor` module with `PlatformAllowList`/`WhitelistPlatforms` set to Win64
  and, when its matching native library is bundled, Linux. Its build rules reject a non-Editor or
  unsupported host dependency before registering the native library or
  SDK resource dependencies. Reflected names, storage and connections remain isolated per plugin.
- Keep Runtime business code independent of the assistant. Register business wrappers and open the
  assistant from Editor code. Dependencies point from the Editor adapter to the product Runtime.
  Portable product Editor code must condition its optional SDK dependency, includes and calls.
  See [the host example](NativeEditorModule.md#editor-assistant-and-portable-runtime-modules).
- Scope new SDK-only engine plugin references to the bundled Editor platforms with compatible platform keys and one
  `WhitelistTargets` field accepted by UE4/UE5. UE5.8 rejects duplicate legacy/modern enum filters;
  Fab staging selects one target-key spelling for its engine and rejects conflicting filters.
  Preserve existing product references, including their enablement and Runtime platforms.
- Reference SDK Editor modules use Win64/Linux module filters and only register the selected native
  library for an Editor target. The portable registry has no native library dependency.

For an existing embedding, adapt its build rules and descriptor in place after reviewing its
`Embedding.json` and backing up the owning product. Do not replace its business modules, narrow the
whole plugin to Win64, or blindly scope dependencies also used by its Runtime. The generator continues
to refuse overwriting an existing embedding. Existing false Niagara references are respected when
deciding whether to compile the SDK Niagara adapter.

## Fab validation

`PackageFabPlugin.ps1` preserves the owning plugin platform declarations in the source ZIP and accepts
an explicit `-TargetPlatforms` list. By default it uses the declared product platforms, or finite module
allow lists when no global list exists. A validation subset never rewrites the advertised platforms.

```powershell
./Scripts/PackageFabPlugin.ps1 -PluginPath D:/MyProject/Plugins/MyPlugin `
  -EngineRoot G:/UnrealEngine/UE_5.5 -TargetPlatforms Win64,Linux,Android -ValidateOnly
```

The source ZIP includes the DLL under `Source/ThirdParty/<Prefix>SDK/Win64` for Windows authoring
and the matching ELF under `Source/ThirdParty/<Prefix>SDK/Linux` for Linux authoring.
Game/server staging is a separate operation. The validator requires the SDK module to be Editor/Win64,
runs the real Unreal `BuildPlugin`, checks game manifests and available target receipts for SDK artifacts,
and rejects a requested Runtime build silently omitted by AutomationTool. Missing engine platform
components or toolchains are validation failures; use an explicit supported subset when appropriate.
It preserves the existing copyright, native provenance, licence, naming, executable and archive checks.

## Reproducible regression fixture

`Examples/RuntimeIsolation` contains an independent Runtime API with no SDK dependency and an existing
disabled Niagara reference. The test copies it to a private build directory, embeds the SDK, verifies
that Runtime sources/platforms/dependencies are unchanged, rejects unsafe SDK Runtime and unsupported Editor
declarations, then validates an actual Fab source ZIP and Development/Shipping Runtime builds.

```powershell
./Scripts/TestEditorIsolation.ps1 -EngineRoot G:/UnrealEngine/UE_5.5
# A subset check retains the three declared product platforms:
./Scripts/TestEditorIsolation.ps1 -EngineRoot G:/UnrealEngine/UE_5.3 -TargetPlatforms Win64
```

The previous Windows-only integration validation on 2026-11-25: UE 5.5.4 compiled the Windows Editor adapter and the Runtime module for
Win64, Linux x86_64, and Android arm64/x86_64, in Development and Shipping. The six Runtime manifests
exclude SDK artifacts. The source ZIP retains the product's Win64/Linux/Android declaration and the
Editor DLL/notices. Linux used the installed v23/Clang 18 toolchain; Android used the installed NDK r25b.
Report: `Reports/EditorIsolation-UE5.5.0.json`, with the adjacent Fab validation report and build log.
These are plugin compilation/package checks, not execution of a cooked Linux game or Android app.

The final validator also passed with inferred targets (no `-TargetPlatforms` override) on UE 5.5.
On UE 5.3.2, the Win64 subset passed while retaining all three declared product platforms. A separate
full request on that engine was correctly rejected after AutomationTool silently skipped Linux/Android:
their compiler installations exist, but that engine lacks the corresponding precompiled platform
components. Evidence: `Reports/EditorIsolation-Skipped-Platform.json` and the final Fab logs.

The Windows Editor demo was rebuilt and all six automation tests passed on UE 5.3.2: native chat,
the official SDK workspace/capture, local HTTP tool streaming/cancellation, embedded copies, Python MCP
and actors. The only test warning is the existing duplicate Blueprint `[R]` shortcut. Chat and Local MCP
screens were retained; the chat capture was visually inspected. No paid generation was used, and the
project profiles were restored. Report: `Reports/EditorIsolation-UE53-Runtime/index.json`.

The reference Windows Editor sources compiled on UE **4.27.2, 5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1,
5.7.4 and 5.8.3**. UE 5.8 initially rejected simultaneous `TargetAllowList`/`WhitelistTargets` fields;
the single source target key and engine-specific staged normalization fixed this. The final UE 5.8
Fab fixture passed its Editor build and Win64 Runtime Development/Shipping builds. UE 4.27 was rebuilt
with the compatible source descriptor, and the reused demo was left compiled for UE 5.3.2.
UE 5.0/5.1 remain unavailable. The consolidated record is `Reports/EditorRuntimeIsolation-Validation.json`.
