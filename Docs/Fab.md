# Fab distribution for an embedded CyUEMCPSDK plugin

This workflow prepares the owning plugin's source submission with an optional Windows x64 or Linux x86_64 Editor assistant and the product's existing Runtime platforms. It preserves the product platform declarations. The audit uses the Fab technical requirements updated September 21, 2026, and the publisher distribution agreement. [Technical requirements](https://www.fab.com/o/technical-requirements) · [Distribution agreement](https://www.fab.com/distribution-agreement)

## Build and prepare the submission

1. Build the pinned Windows native SDK with `Scripts/BuildNative.ps1`. To include the Linux Editor host, also stage the `.so` and `Versions_Linux.json` produced by `Scripts/BuildNativeLinux.sh`. Embed them with `Scripts/EmbedEditor.ps1` using the owning plugin's unique prefix. For an existing embedding, compare its sources and resources against its manifest before updating them. [Embedding and upgrade](NativeEditorModule.md) · [Linux prerequisites](LinuxEditor.md)
2. Run the standalone build check with the installed Unreal version you plan to advertise. Repeat for each submitted engine version. Fab builds code plugins against the selected engines. [Fab publishing](https://dev.epicgames.com/documentation/fab/publishing-assets-for-sale-or-free-download-in-fab)

~~~powershell
./Scripts/PackageFabPlugin.ps1 -PluginPath D:/MyProject/Plugins/MyPlugin `
    -EngineRoot G:/UnrealEngine/UE_5.3 -TargetPlatforms Win64,Linux,Android -ValidateOnly
~~~

3. Once Fab assigns the listing ID in the publisher portal, supply it to create the source ZIP. The script writes the engine version and Fab URL into the staged descriptor and keeps the working descriptor intact.

~~~powershell
./Scripts/PackageFabPlugin.ps1 -PluginPath D:/MyProject/Plugins/MyPlugin `
    -EngineRoot G:/UnrealEngine/UE_5.3 -FabId <publisher-portal-id> `
    -Output ./dist/MyPlugin-UE5.3-Fab.zip
~~~

`-TargetPlatforms` selects the builds to validate, without changing `SupportedTargetPlatforms` or restricting business modules. If omitted, it uses the plugin's declared platforms, or the union of finite module allow lists. Supply the parameter explicitly for unrestricted modules when the plugin has no finite platform declaration. Each requested Runtime build needs its engine platform components and Unreal toolchain installed; missing Runtime builds fail validation rather than being silently skipped. A subset run validates only that subset.

The script rejects executables and installers, checks the SDK manifest and copyright notices and runs `BuildPlugin -Rocket` for the selected targets, plus the host Editor. It requires an Editor-only SDK module restricted to the native platforms in its manifest (Win64, optionally Linux). It checks actual game build manifests and target receipts for an accidental dependency on the SDK module, DLL or ELF, checks that AutomationTool retains every native library and the licence files in the plugin distribution, and inspects the source ZIP. `-ValidateOnly` runs the same checks and discards its ZIP. Reports under `Reports/FabValidation-*.json` distinguish requested platforms and actual Runtime builds. The temporary UAT host and package are removed at the end. [Editor/Runtime isolation](EditorRuntimeIsolation.md)

## Requirements covered by the SDK

| Fab rule | Applying it to the plugin |
|---|---|
| 4.3.6.1.e | The submitted plugin contains zero `.exe` or `.msi` files. The developer build puts the CLI, stdio relay and test runner outside the plugin under `Reports/Tools`. Buyers can use loopback MCP HTTP with a compatible client. |
| 4.3.6.1.a and 4.3.7.3.d | The source ZIP contains the C++ bridge, editor tools, module rules and Unreal UI adapter. Separately compiled native libraries live under `Source/ThirdParty/<Prefix>SDK/Win64` and, when included, `Linux`. They use a C ABI without Epic headers or Unreal library imports. The SDK pins, per-platform library hashes and component licences document provenance and redistribution rights. |
| 4.3.6.a–d and 4.3.6.1.b | Stage the engine branch and listing URL. Declare each module's platforms using the appropriate UE4 or UE5 descriptor keys. The generated SDK module is Editor-only, on Windows x64 and Linux x86_64 when their native libraries are bundled. Other product modules need their own platform declarations and copyright notices. Enabled plugin dependencies must ship with the selected engine. |
| 4.3.6.2 and 4.3.7.3.a–c | Build with the binary editor toolchain and distribute one owning plugin per ZIP. Omit local build folders and keep paths within 170 characters from the plugin root. List any additional distributed folders under `[FilterPlugin]`. The reference two-plugin ZIP is for manual installation. |
| 4.3.7.1.c | Use English letters, digits and underscores in names. The staging script converts hyphens in bundled notice and help filenames to underscores and updates their references. `LICENCES/CyUEMCPSDK_MIT.txt` in the ZIP contains the complete original licence. Product asset and source paths remain the responsibility of the owning plugin. |
| 4.2.5, 1.8.4 and 4.3.8 | Declare the libraries, fonts, providers and external software used. Describe actual prerequisites and provide free English setup and usage instructions. Link to official install pages that let the user initiate downloads. |

See the [official technical requirements](https://www.fab.com/o/technical-requirements) and the [archive and build instructions](https://dev.epicgames.com/documentation/fab/asset-file-format-and-structure-requirements-in-fab#unreal-engine-project-format).

## Runtime and disclosures for each product

- **Use the owning plugin's existing features and entry points.** Keep its advertised base functionality available when the optional assistant, providers and local inference are unconfigured. Confirm the listing's claims against the package installed in the supported editor. [Fab code plugins](https://dev.epicgames.com/documentation/fab/asset-file-format-and-structure-requirements-in-fab#unreal-engine-code-plugins)
- **Declare actual third-party software.** Start from `LICENCES/SOURCES-Native.txt`, `CyMCPSDK-ThirdParty.txt` and the complete upstream notices. The native component uses CyMCPSDK, CyUI, ImGui, MD4C, miniz, nlohmann/json, cpp-httplib, PicoSHA2, Lexilla, Scintilla and the JetBrains Mono font. Included help has its own notices. Add your product's dependencies, provider APIs and locally installed CLIs where used. Preserve the product licence and check retained legacy components for incompatible licences. [Third-party declaration form](https://epicgames.formstack.com/forms/third_party_software_declaration_form) · [Distribution agreement](https://www.fab.com/distribution-agreement)
- **Document data and permissions.** The MCP service listens on loopback. Free is the default and lets local programs call registered operations, including edits. The controlled profiles require explicit permission for edits, the token profiles require a session token, and trusted editor Python always requires explicit permission. When configured, provider detection and connection can query the provider. Sending a turn can transmit its message, selected attachments and editor context to the configured provider. Describe these flows and account or API prerequisites. Keep credentials, private connection files, conversations and logs out of the package. [Permission and transport controls](SDK070.md#autorisations)
- **Keep optional dependencies explicit.** Document any beta or experimental engine plugin used, including Unreal's Python Script Plugin if advertised. Build the exact per-version package. Install external provider CLIs and Python runtimes separately when needed. Optional local inference uses an existing engine and model with their own licences and setup. [Fab technical requirements](https://www.fab.com/o/technical-requirements)
- **Declare the optional CUDA runtime.** The upstream Chat Lab offers an explicit Install NVIDIA CUDA 12 runtime action for compatible local engines. It retrieves a checksum-pinned NVIDIA archive containing the runtime library and its licence on user request. The runtime and its archive are delivered by NVIDIA. Link to the NVIDIA install information and licence in the product documentation. [Fab third-party rules](https://www.fab.com/o/technical-requirements) · [NVIDIA CUDA licence](https://docs.nvidia.com/cuda/eula/)
- **Keep retained product Python scripts in the prescribed directories.** Put first-party scripts in `Content/Python` and bundled third-party Python code in `Content/Python/Lib/site-packages`. Preserve their licences and document setup through Unreal's embedded Python. [Fab Python script requirements](https://dev.epicgames.com/documentation/fab/asset-file-format-and-structure-requirements-in-fab#python-scripts)
- **Apply the listing's AI disclosure and respect asset rights.** The `CreatedWithAI` tag concerns material generative AI use in creating the delivered product. Assess the delivered code, assets and listing media against the agreement. Attach only material the user has permission to send to their provider. Fab's `NoAI` terms prohibit using tagged assets as generative AI inputs. [Distribution agreement](https://www.fab.com/distribution-agreement)
- **Prepare examples separately if supplied.** Fab installs the plugin under the engine's Fab plugins directory. An example project's `.uproject` should reference the owning plugin. Distribute the example without a copy of that plugin and link to it in the listing's technical information. The legacy engines may require a request to Epic beyond Fab's default build coverage. [Fab technical requirements](https://www.fab.com/o/technical-requirements)
- **Review the full submission.** Verify the product's assets, screenshots and claims, and use an unencrypted ZIP with a download link accessible to Fab. Submit product updates to Fab by the time they are available through another channel. The custom component notices document attribution and redistribution rights alongside the Fab customer licence. [Fab file structure](https://dev.epicgames.com/documentation/fab/asset-file-format-and-structure-requirements-in-fab#unreal-engine-project-format) · [Distribution agreement](https://www.fab.com/distribution-agreement) · [Epic Games Content Guidelines](https://legal.epicgames.com/epicgames/content-guidelines?lang=en-US)

The technical check is local. Each product still requires its real listing ID, completed declarations, licence evidence for additional components, and Fab's review.

## Provide evidence of redistribution rights

Fab rule 4.3.7.3.d requires proof of permission for third-party dependencies. Section 3(a) of the distribution agreement requires the publisher to have the rights needed to submit and distribute the product. MIT grants commercial redistribution subject to retaining its copyright and permission notices. [Fab technical requirements](https://www.fab.com/o/technical-requirements) · [Fab Distribution Agreement](https://www.fab.com/distribution-agreement) · [MIT text](https://opensource.org/license/mit)

1. Keep the complete `CyUEMCPSDK_MIT.txt`, `CyMCPSDK_MIT.txt`, `CyUI_MIT.txt` and applicable third-party notices in the Fab ZIP's `LICENCES` directory. Provide links to the licences at the shipped source revisions. The reference licence records identify `Copyright (c) 2026 Cyberalien`. Use the revisions recorded in the submitted release's `Versions.json`. [CyUEMCPSDK](https://github.com/MrMybal/CyUEMCPSDK/blob/c8583093ff60784e047ec83a34e5ebe9beb07233/LICENSE) · [CyMCPSDK 0.7.3](https://github.com/MrMybal/CyMCPSDK/blob/34b423a2bb6f3fa80b0b10309eb452cd80aa181e/LICENSE) · [CyUI 14e1c6f](https://github.com/MrMybal/CyUI/blob/14e1c6f02e4ac779c9cb12e9e83e4cc9c134cade/LICENSE)
2. Complete and sign the [rights holder declaration](FabRedistributionAuthorization.txt) in English. Use the legal name of the holder, the publisher of record and the relevant Fab listing. When the holder and publisher are the same person or entity, the letter confirms ownership and permission. When they are separate legal entities, the holder or its authorized representative signs the authorization to the named publisher.
3. Keep the signed copy and the supporting records with publisher documentation for Fab review. Include the packaged `Versions.json` and `Embedding.json` to tie the evidence to the native build. For third-party code, fonts or assets, give each component's relevant licence or written permission from its holder. For external providers, describe the services or CLIs used and their prerequisites in the third-party declaration. Use the form linked by Fab for code plugins. If its public link is restricted, ask Fab Support how to submit the declaration and supporting files with the listing ID. [Third-party declaration form](https://epicgames.formstack.com/forms/third_party_software_declaration_form) · [Fab Support](https://support.fab.com/)

## Reference validation

The Win64 fixture with CyMCPSDK 0.7.1 passed `BuildPlugin -Rocket` and source ZIP inspection
on UE 4.27 and 5.2 through 5.8. UE 5.0 and 5.1 were unavailable locally. In UE 5.3.2,
the reference plugin used Free and a renamed module used Protected in the same editor.
Free answered MCP without a token and refused browser Origin requests. Protected returned
`401` without a token and answered with its token. [Runtime and build validation](SDK070.md#validation-locale)

### Before access profiles

The single embedded Win64 fixture passed `BuildPlugin -Rocket` on UE 4.27 and 5.2 through 5.8. UE 5.0 and 5.1 were unavailable locally. The UE 5.3 source ZIP was reopened and checked for the single plugin, the native DLL, the full SDK licence and the updated help paths. Separate checks rejected both `.exe` and `.msi` fixtures.

On UE 5.3.2 the existing validation project passed the native chat, active editor capture, two embedded module instances, embedded Python and actor tooling tests. Direct MCP HTTP returned the editor context with its token and `401` for an anonymous request. The chat test used the local deterministic provider. Repeat the checks on the actual owning plugin before submitting it.
