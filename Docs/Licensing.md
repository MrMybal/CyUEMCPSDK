# Licensing and redistribution

The application manual uses CyDoc **0.2.0**, revision `9837f815cdaa67e3206f68e15d04f4700f040dbf` (MIT). Distribute the complete `Documentation/` tree beside each native library, including its three MIT texts and `DocData/notices/`. Root plugin LICENCES also includes `CyDoc-MIT.txt` and `CyUEMCPSDK-Documentation.txt`. Reader content is available in [English](../Documentation/Documentation.html#/en/licenses) and [French](../Documentation/Documentation.html#/fr/licenses). `.CyDocBuild/` holds generation inputs outside the distributed manual.

**0.7.3:** current distribution links the official MIT CyMCPSDK and CyUI native libraries,
including the complete SDK Chat Lab interface and CyUI DocumentIO/miniz. The custom 0.2.1 preview
implementation and Assimp dependency have been retired.
The optional engine-Python bridge consumes the installed Unreal API; no engine Python binaries or
external Python distribution are added to SDK/plugin packages.
See [native distribution notices](CPPMCPMigration.md#licensing-and-embedding). BuildNative.ps1 stages their actual
full license texts and third-party notices in root LICENCES. The older bundle notices below are historical.

CyMCPSDK 0.8.0 uses libcurl for HTTP(S), including Windows. Native builds link curl statically and
include `LICENCES/curl-COPYING.txt`. The validated Windows curl build uses system Schannel TLS;
custom curl builds must also distribute the notices for their additional linked dependencies.

The Linux host also includes static SDL3, the ImGui SDL backend, stb and the GCC C++ runtime.
Its complete notices are `SDL3-zlib.txt`, `ImGuiSDL3-MIT.txt`, `stb.txt` and `GCC-Runtime.txt`;
the last includes the GCC Runtime Library Exception. Preserve these alongside the MIT SDK/CyUI
notices and the target plugin's own licence. The validated ELF uses system OpenSSL 3 rather than
bundling its libraries. [Linux build and prerequisites](LinuxEditor.md)

CyUEMCPSDK 0.1.8 is distributed under MIT in [LICENSE](../LICENSE).
This covers original C++ modules, assistant UI, Python companion, scripts and
documentation, including the CyUEMCP reference host. Incorporated third-party
components keep their own licenses and notices.

You may embed, modify and redistribute this SDK in commercial plugins without
licensing your own plugin code under MIT. Preserve the full MIT text and
Copyright (c) 2026 Cyberalien notice in copies or substantial portions of SDK code.
Include a copy of LICENSE in each embedded plugin distribution. These permissions
do not guarantee marketplace approval or replace Unreal/Fab terms.

The offline bundle contains Core 0.10.1 under MIT and companion/LICENSE.
Keep LICENSE-CyUEMCPSDK.txt, Licenses.txt and component license files inside the ZIP.
Python, dependencies, optional engines, providers and model weights keep their terms.

For existing integrations, see UpdateAssistantRuntime.md. Replace the ZIP and matching
manifest/notices together; verify the installed Core version and metadata.
Keep plugin identities, profiles and conversations isolated. The changed archive hash
selects another immutable runtime; do not relabel or overwrite an active pool.
Earlier copies distributed under GPL retain their granted rights.


## Required LICENCES folder in embedded plugins

Every integration must ship a LICENCES directory directly under the target plugin
root, beside Source, Resources and the .uplugin file:

- LICENCES/CyUEMCPSDK-MIT.txt: complete, unmodified MIT text from the SDK LICENSE,
  including Copyright (c) 2026 Cyberalien. Required even for MCP-only integrations.
- LICENCES/CyToolsCore-MIT.txt: complete Core LICENSE when Core is included.
- LICENCES/AssistantRuntime-Notices.txt: current component index from the bundled
  Licenses.txt when the assistant runtime is included. Preserve the full Python and
  third-party license files inside the archive as well.

Also include LICENCES/SOURCES.txt from the reference plugin: it links to both
GitHub repositories and their integration/creation instructions. Keep these links
when renaming the embedded integration.

These are component notices. Do not replace or relicense the target plugin's own
LICENSE, remove third-party attributions, or require the plugin itself to use MIT.
Include LICENCES in source/binary/Fab packages: adapt existing packaging rules,
RuntimeDependencies as NonUFS where needed, and Config/FilterPlugin.ini for
BuildPlugin. Inspect the actual delivered archive; a source-only folder is insufficient.
Follow the reference Build.ps1/Install.ps1 copies and FilterPlugin.ini rules.
The [Fab staging script](Fab.md) uses underscore filenames in the submission ZIP. The
distributed `LICENCES/CyUEMCPSDK_MIT.txt` has the same bytes as the original SDK notice.
The [Fab rights evidence guide](Fab.md#provide-evidence-of-redistribution-rights)
includes a rights holder declaration for the publisher's submission records.

## Source repositories

- CyToolsCore: https://github.com/MrMybal/CyToolsCore
- CyUEMCPSDK: https://github.com/MrMybal/CyUEMCPSDK

The repositories provide the source code and integration instructions. Preserve the
full license texts delivered with each component; repository links do not replace them.

Existing products must follow [UpdateExistingProducts.md](UpdateExistingProducts.md)
for the SDK/package migration and distribution notices.
