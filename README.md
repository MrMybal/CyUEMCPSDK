<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual</a><br>
      <a href="https://github.com/MrMybal/CyUEMCPSDK">GitHub</a><br>
      <a href="https://github.com/MrMybal/CyUEMCPSDK/issues">Issues</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <a href="assets/branding/cyuemcpsdk-logo-orange-v2.svg"><img src="assets/branding/cyuemcpsdk-logo-orange-v2.png" alt="CyUEMCPSDK" width="128" height="128"></a><br>
      <sub>Unreal Editor · UE 4.27 · 5.2–5.8</sub><br>
      <a href="#installation">Installation</a> · <a href="#source">Build from source</a>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>SDK license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="Docs/Implementation074.md"><strong>0.7.4</strong></a><br><strong>RELEASE</strong></p>
      <p><a href="https://github.com/MrMybal/CyUEMCPSDK/releases/tag/v0.7.4"><strong>Download 0.7.4</strong></a><br><sub>Windows x64</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyUEMCPSDK</h1>
<p align="center">By <a href="https://github.com/MrMybal">Cyberalien</a></p>

CyUEMCPSDK lets Unreal plugin developers expose their C++ tools to a chat panel inside the editor and to external clients through the **Model Context Protocol (MCP)**. Both use the same operations and permissions. You can also use MCP on its own.

> **New in 0.7.4** · Start or stop MCP for each plugin in Project Settings. Check which editor is handling your requests, and keep chatting while the MCP server is stopped. [Release notes](https://github.com/MrMybal/CyUEMCPSDK/releases/tag/v0.7.4) · [Known limitations](Docs/Compatibility.md)

[![The standalone Chat Lab showing the offline Markdown demo, a C++ snippet and a table](Documentation/DocData/assets/chat-lab-en.png)](Documentation/DocData/assets/chat-lab-en.png)

*The standalone Chat Lab shows the conversation panel shared with Unreal. In the editor, an extra button lets you attach the active window.*

## Work with the editor

Select a few actors in a level and ask a connected assistant to **list their labels and classes**. The reference plugin reads the current selection. If you then ask it to rename one of those actors, the change appears in Unreal’s Undo history and the map stays unsaved.

For a visual question, activate a Blueprint or Material editor, return to the chat and click the image icon beside Settings. Review the **whole editor window** in the attachment strip before sending it to a model that accepts images. [Capture walkthrough](Documentation/Documentation.html#/en/capture)

- [Blueprints](Docs/BlueprintTools.md) — inspect graphs, add a variable and read compiler diagnostics. [Step-by-step example](Documentation/Documentation.html#/en/blueprint-tutorial)
- [Levels and Niagara](Docs/WorldNiagaraTools.md) · [Materials](Docs/MaterialTools.md) — edit actors, components, Niagara parameters and material instance overrides.
- [C++ reflection](Docs/ReflectionTools.md) · [Specialized editors](Docs/SpecializedEditorTools.md) — inspect signatures and discover the tools available for [enabled Unreal plugins](Docs/EditorSupports.md).
- [Code Mode and documentation](Docs/SDK080.md) — chain tool calls in JavaScript, search retained results and open individual manual pages on demand.

---

## Installation

### Install the reference plugins on Windows

1. [Download the 0.7.4 ZIP](https://github.com/MrMybal/CyUEMCPSDK/releases/tag/v0.7.4) for your version of Unreal Engine. The Windows x64 packages cover **UE 4.27 and 5.2 through 5.8**. Check your archive against [SHA256SUMS.txt](https://github.com/MrMybal/CyUEMCPSDK/releases/download/v0.7.4/SHA256SUMS.txt).
2. Close Unreal, back up any existing plugin folders and extract **both** `CyUEMCPSDK/` and `CyUEMCP/` into your project’s `Plugins/` directory. Keep your project’s `Content/`, `Config/` and `Saved/` folders.
3. Enable **Cy Unreal MCP** (`CyUEMCP`) in the Plugins window and restart the editor. The reference plugin starts the local MCP server. For chat, use your plugin’s entry point or [build the demo](#source).

**Linux x86_64** ships as a native library requiring glibc 2.38+ and OpenSSL 3. Build the Unreal modules locally. Linux Editor integration, clipboard and file dialogs still need validation. UE 5.0 and 5.1 have no prebuilt packages. [Compatibility](Docs/Compatibility.md)

### Try Chat Lab

In the source demo, open **Window → CyUI Assistant Demo**. Choose **Providers → Demo / Markdown (no AI) → Connect / New chat** and send `Hello`. The demo returns a fixed response offline, without an account.

To work with a model, select a provider, configure its API or installed CLI and choose the model. Under **Permissions and app tools**, enable **AI may use Unreal tools**, then start a new chat. [Provider setup](Documentation/Documentation.html#/en/providers) · [Troubleshooting](Documentation/Documentation.html#/en/troubleshooting)

[![Chat Lab provider settings with the connection, model selection and app permissions controls](Documentation/DocData/assets/providers-en.png)](Documentation/DocData/assets/providers-en.png)

### Connect an MCP client

In **0.7.4**, open **Project Settings → Plugins → Cy Unreal MCP SDK — MCP** to check the project, editor process ID (PID) and local URL. Start and stop take effect immediately. The automatic startup setting applies the next time the service starts. Stopping MCP leaves Chat Lab available.

**Free**, the default profile, allows local clients with the URL to run registered edits. Choose **Protected** in **Local MCP** to require both a session token for connections and explicit permission for edits. Trusted scripts always require **Unreal mutation permission** and use [Unreal’s own Python](Docs/UnrealPython.md). [All four access profiles](Documentation/Documentation.html#/en/permissions)

<details>
<summary><strong>Generate a Windows client configuration and check the editor identity</strong></summary>

With the reference server running, use PowerShell in the source checkout. Enter the PID of your Unreal Editor process.

```powershell
$EditorPid = Read-Host 'Unreal Editor PID'
$Connection = "$env:LOCALAPPDATA/CyUEMCPSDK/editor-$EditorPid.connection.json"
$env:CYUEMCP_MCP_TOKEN = (Get-Content -Raw -LiteralPath $Connection | ConvertFrom-Json).token
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

Use `mcp.local.json` with your client. For token profiles, start a client that supports environment variables in HTTP headers from the same shell. Keep connection files and tokens private. In **0.7.4**, check the target with this read-only MCP `tools/call` parameters object.

```json
{"name":"cy_tools_call","arguments":{"name":"ue_editor.instance_info","arguments":{}}}
```

Check `project_name`, `engine_version` and `pid` before running an edit. [CLI and stdio relay](Docs/SDK070.md#cli-et-mcp)

</details>

## Source

The **0.7.4** build uses **CyMCPSDK 0.8.0** and **CyUI 1.3.0**. Both build scripts require clean checkouts at the [recorded revisions](Plugins/CyUEMCPSDK/Resources/Native/Versions.json). Start in an empty parent directory with Git and CMake 3.24+ installed.

```sh
git clone https://github.com/MrMybal/CyUEMCPSDK.git
git clone https://github.com/MrMybal/CyMCPSDK.git
git clone https://github.com/MrMybal/CyUI.git
git -C CyMCPSDK checkout --detach ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5
git -C CyUI checkout --detach 03efee03aaae4fc21321db2ef2808c2301107070
cd CyUEMCPSDK
```

<details>
<summary><strong>Build and launch the UE 5.3 demo on Windows</strong></summary>

Install the Visual Studio 2022 C++ tools, Windows SDK and a static x64 libcurl CMake package. Adjust the curl path and the directory containing `UE_5.3/`.

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyUI -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

The native script runs CTest. The Unreal build reuses one demo project. [Package each engine version](Docs/Compatibility.md#build-and-package) before building the next.

</details>

<details>
<summary><strong>Build the Linux x86_64 native library</strong></summary>

Use a C++20 compiler, Ninja, jq, static position-independent libcurl and SDL3 3.4+ builds. Adjust the paths to the SDL sources and installed packages.

```bash
SDL3_SOURCE_DIR=/opt/src/SDL \
  bash Scripts/BuildNativeLinux.sh ../CyMCPSDK ../CyUI \
    -DCURL_ROOT=/opt/curl -DSDL3_DIR=/opt/sdl/lib/cmake/SDL3
```

The script tests and installs `libCyUEModel.so` into the reference plugin. Then build your project’s Editor target with Unreal’s Linux toolchain. [Linux installation](Documentation/Documentation.html#/en/installation/linux)

</details>

### Embed the SDK in your plugin

After building the native library, choose a unique prefix and point the generator at the folder containing your `.uplugin` file. For a first integration, run the following command with your plugin path.

```powershell
./Scripts/EmbedEditor.ps1 -PluginPath ../MyProject/Plugins/MyPlugin -Prefix MyPluginAI
```

This creates a single `MyPluginAIEditor` module with its own tools, settings and connection. Reuse your plugin’s commands and assistant entry point. The assistant stays out of game builds. For an [existing integration](Docs/Implementation074.md), preserve local changes and update the embedded module in place.

[Editor module](Docs/NativeEditorModule.md) · [Editor and Runtime separation](Docs/EditorRuntimeIsolation.md) · [Fab packaging](Docs/Fab.md)

---

## License

CyUEMCPSDK uses the [MIT license](LICENSE). Copyright © 2026 Cyberalien. When embedding it, keep your plugin’s license, the [SDK copyright and MIT text](Plugins/CyUEMCPSDK/LICENCES/CyUEMCPSDK-MIT.txt) and all applicable [component notices](Plugins/CyUEMCPSDK/LICENCES/) in the distribution.

### Components and notices

This index links to the full terms. Keep the complete `Documentation/` folder with the native library. [Redistribution guide](Docs/Licensing.md)

| Library · source | License · terms | Use / scope |
| --- | --- | --- |
| [CyMCPSDK 0.8.0](https://github.com/MrMybal/CyMCPSDK/tree/ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5) | [MIT](Plugins/CyUEMCPSDK/LICENCES/CyMCPSDK-MIT.txt) | MCP server, providers and Chat Lab. |
| [CyUI 1.3.0](https://github.com/MrMybal/CyUI/tree/03efee03aaae4fc21321db2ef2808c2301107070) | [MIT](Plugins/CyUEMCPSDK/LICENCES/CyUI-MIT.txt) | Native editor interface. |
| [nlohmann/json](https://github.com/nlohmann/json) · [cpp-httplib](https://github.com/yhirose/cpp-httplib) · [PicoSHA2](https://github.com/okdshin/PicoSHA2) | [MIT (JSON)](Plugins/CyUEMCPSDK/LICENCES/nlohmann-json-MIT.txt) · [MIT (HTTP)](Plugins/CyUEMCPSDK/LICENCES/cpp-httplib-MIT.txt) · [MIT (SHA-256)](Plugins/CyUEMCPSDK/LICENCES/PicoSHA2-MIT.txt) | JSON messages, local HTTP and hashing. |
| [libcurl](https://curl.se/libcurl/) | [curl](Plugins/CyUEMCPSDK/LICENCES/curl-COPYING.txt) | Static HTTP client. Windows uses Schannel and Linux uses system OpenSSL 3. |
| [Dear ImGui](https://github.com/ocornut/imgui) · [MD4C](https://github.com/mity/md4c) · [miniz](https://github.com/richgel999/miniz) | [MIT (ImGui)](Plugins/CyUEMCPSDK/LICENCES/DearImGui-MIT.txt) · [MIT (MD4C)](Plugins/CyUEMCPSDK/LICENCES/MD4C-MIT.txt) · [MIT (miniz)](Plugins/CyUEMCPSDK/LICENCES/Miniz.txt) | Widgets, Markdown and compressed documents. |
| [Lexilla, Scintilla, SciTE](https://www.scintilla.org/) | [Lexilla](Plugins/CyUEMCPSDK/LICENCES/Lexilla.txt) · [Scintilla](Plugins/CyUEMCPSDK/LICENCES/Scintilla.txt) · [SciTE](Plugins/CyUEMCPSDK/LICENCES/SciTE-Properties.txt) | Code highlighting and language definitions. |
| [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | [SIL OFL 1.1](Plugins/CyUEMCPSDK/LICENCES/JetBrainsMono-OFL.txt) | Embedded code font. |
| [ProggyClean](https://github.com/bluescan/proggyfonts) · [ProggyForever](https://github.com/ocornut/proggyforever) | [MIT (ProggyClean)](Plugins/CyUEMCPSDK/LICENCES/ProggyClean-MIT.txt) · [MIT (ProggyForever)](Plugins/CyUEMCPSDK/LICENCES/ProggyForever-MIT.txt) | Fonts embedded in Dear ImGui. |
| [QuickJS-NG 0.18.0](https://github.com/quickjs-ng/quickjs) | [MIT](Plugins/CyUEMCPSDK/LICENCES/QuickJS-NG-MIT.txt) | Optional JavaScript engine for Code Mode. |
| [CyInsightLib 0.1.1](https://github.com/MrMybal/CyInsightLib) | [MIT](Plugins/CyUEMCPSDK/LICENCES/CyInsightLib-MIT.txt) | Shared library for instrumented builds only. |
| [SDL 3.4.2](https://github.com/libsdl-org/SDL/tree/release-3.4.2) · [ImGui SDL3](https://github.com/ocornut/imgui/tree/master/backends) | [zlib](Plugins/CyUEMCPSDK/LICENCES/SDL3-zlib.txt) · [MIT](Plugins/CyUEMCPSDK/LICENCES/ImGuiSDL3-MIT.txt) | Linux window, clipboard and dialog support. |
| [stb](https://github.com/nothings/stb) | [MIT or public domain](Plugins/CyUEMCPSDK/LICENCES/stb.txt) | Linux image decoding and PNG output. |
| [libstdc++ / libgcc](https://gcc.gnu.org/) | [GPL with GCC Runtime Library Exception](Plugins/CyUEMCPSDK/LICENCES/GCC-Runtime.txt) | Static Linux runtime. See the notice for component terms. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/9837f815cdaa67e3206f68e15d04f4700f040dbf) | [MIT](Documentation/DocData/CyDoc-MIT.txt) | Offline manual reader. |
| [marked](https://github.com/markedjs/marked) · [PrismJS](https://github.com/PrismJS/prism) · [esbuild](https://github.com/evanw/esbuild) | [MIT (marked)](Documentation/DocData/notices/marked-MIT.txt) · [MIT (PrismJS)](Documentation/DocData/notices/PrismJS-MIT.txt) · [MIT (esbuild)](Documentation/DocData/notices/esbuild-MIT.txt) | Manual generation only. |

## References

- Open the [English manual](Documentation/Documentation.html#/en/overview) from the downloaded `Documentation/` folder or use **F1 → Open full manual** in Chat Lab. GitHub displays the HTML source.
- [First conversation](Documentation/Documentation.html#/en/quickstart) · [Chat Lab](Docs/SDKWorkspace.md) · [Architecture](Docs/Architecture.md) · [Project integration](Docs/ProjectIntegration.md)
- [Repository](https://github.com/MrMybal/CyUEMCPSDK) · [Releases](https://github.com/MrMybal/CyUEMCPSDK/releases) · [Issue tracker](https://github.com/MrMybal/CyUEMCPSDK/issues)

<details>
<summary><strong>AI Usage</strong></summary>

- [Project instructions](AGENTS.md)
- [Build the reference plugins](Docs/Compatibility.md#build-and-package)
- [Integrate the SDK into a plugin](Docs/Implementation074.md) · [Update an existing integration](Docs/UpdatePlugins074.md)
- [Unreal tools and schemas](Docs/SDK080.md#discovery-and-categories) · [Embedded Python API](Docs/UnrealPython.md)

</details>
