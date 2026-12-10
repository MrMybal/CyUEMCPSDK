# One native Editor module inside each plugin

Current MCP lifecycle, shared settings and instance identity: [Implementation074.md](Implementation074.md). Existing plugin migration prompt: [UpdatePlugins074.md](UpdatePlugins074.md).

See the bilingual offline [embedding guide](../Documentation/Documentation.html#/en/unreal-integration) / [guide d’intégration](../Documentation/Documentation.html#/fr/unreal-integration) for the complete workflow. Keep the generated Documentation directory beside each native library; it supplies Help/F1 without a server. The source details below retain their existing addresses.

Unreal module names and reflected C++/Python types must be unique within a project. Renaming only a
folder or Build.cs is insufficient. Scripts/EmbedEditor.ps1 prepares one complete Editor module in
the owning plugin. There is no dependency on separate CyUEMCPSDK/CyUEMCP plugins.

~~~powershell
./Scripts/BuildNative.ps1 -CurlRoot D:/Dependencies/curl
./Scripts/EmbedEditor.ps1 -PluginPath D:/MyProject/Plugins/MyPlugin -Prefix MyPluginAI
~~~

The plugin must already have its own .uplugin. The generated module is **MyPluginAIEditor**; optional
ModuleName overrides it. Prefix/module collisions are checked in sibling plugins. Existing generated
trees are refused rather than overwritten. The original descriptor is backed up under Reports before
mutation; existing product sources/features/LICENSE are preserved.

~~~text
MyPlugin/
  MyPlugin.uplugin
  Source/MyPluginAIEditor/
    MyPluginAIEditor.Build.cs
    Public/
    Private/
  Source/ThirdParty/MyPluginAISDK/
    Win64/MyPluginAIModel.dll
    Win64/Documentation/
    Linux/libMyPluginAIModel.so
    Linux/Documentation/
  Resources/MyPluginAISDK/
    Native/Versions.json
    Native/Versions_Linux.json
    Embedding.json
    WriteMCPConfig.ps1
  LICENCES/
~~~

The module is Editor-only with PostEngineInit loading and exported state accessors. Reflected names,
host classes/namespaces, API macros, files and lifecycle code are prefixed. For example,
unreal.MyPluginAIEditorTools extends Python, while IMyPluginAIAssistantModule::Get() supplies the existing
assistant factory/open API. Linux paths above are included only when a matching Linux library is staged.
Both native libraries are renamed. Their versioned C ABI exports stay stable
and resolve through that copy's library handle. A shared ABI header guard permits multiple public
host headers in one translation unit without duplicate type definitions.

The assistant footer identifies the CyUEMCPSDK integration release and its SDK. `Embedding.json`
records the integration release in `sourceVersion`. The owning plugin retains its own release number.

Each copy has its own native service, ephemeral port, access profile, registry, history/tasks,
connection file and native UI state. Engine Python is shared, with fresh globals for each script.
This is integration isolation, not a Python security boundary.

## Editor assistant and portable Runtime modules

The generated module and its native libraries are restricted to **Editor/Win64** and **Editor/Linux**
when a matching Linux library is staged. The generator preserves
the owning plugin's `SupportedTargetPlatforms`, existing modules, sources and plugin dependencies.
New SDK-only engine plugin references are restricted to the bundled Editor platforms using compatible platform filters
and a single target-filter key. Fab staging selects the target-key spelling for the selected engine.
The generated build rules reject a Runtime dependency or an unsupported Editor platform.

Keep business code in the product's Runtime module. Register wrappers and open the assistant from
Editor code; the Editor adapter may depend on the business Runtime module. Runtime modules must not
include the generated assistant headers or depend on its module, even for a Windows game build.
For an existing portable product Editor module, condition its optional dependency in its Build.cs.
This example assumes both native libraries are bundled; use the embedding's actual platform list:

~~~csharp
bool WithAssistant = Target.Type == TargetType.Editor &&
    (Target.Platform == UnrealTargetPlatform.Win64 || Target.Platform == UnrealTargetPlatform.Linux);
PrivateDefinitions.Add("MYPLUGIN_WITH_ASSISTANT=" + (WithAssistant ? "1" : "0"));
if (WithAssistant) PrivateDependencyModuleNames.Add("MyPluginAIEditor");
~~~

Guard both generated includes and assistant calls with `#if MYPLUGIN_WITH_ASSISTANT`. On other Editor
platforms, retain the product's existing functionality without loading the assistant. The native libraries,
SDK resources and their `RuntimeDependencies` belong only to the Editor module; they must not
be staged in a packaged game or server. The Fab source ZIP contains both libraries for authoring.

Linux/Android game targets build the product Runtime independently. Android has no assistant module.
See [Linux Editor prerequisites](LinuxEditor.md) and [platform isolation and validation](EditorRuntimeIsolation.md).

## Connect the owning plugin

Register actual native operations through FMyPluginAIMCPCoreModule::Get().Registry.Register(...).
Reuse the product's existing services/schemas. After registry changes call
FMyPluginAIBridgeModule::Get().GetRuntime()->RefreshOperations(). Open/embed the assistant from the
plugin's UI with its context; the module registers no global assistant menu.

The generated `WriteMCPConfig.ps1` uses that integration's connection file to configure loopback HTTP.
Free is the default. Token only and Protected reference a token environment variable named after the module. The CLI and stdio
relay are available separately from `Reports/Tools` with `-RelayPath`. Saved and user-settings storage
use the unique prefix. [Client settings](SDK070.md#cli-et-mcp)

For an existing embedded module, compare its generated sources to the manifest and adapt them in place.
Move the native DLL and adjacent Chat Lab documentation from the old resource directory to
`Source/ThirdParty/<Prefix>SDK/Win64/`. Update the bridge load path, build rules and plugin filter.
Remove the old `<Prefix>MCPRelay.exe` from the SDK resources and replace `WriteMCPConfig.ps1` with the
current script. Keep the plugin's existing features and Saved data. [Fab packaging](Fab.md)

The generator does not blindly remove CyToolsCore, product tools, installers or existing assistants.
Each real product migration still requires adapting those features before removing legacy dependencies.
The command prepares the replacement module; it does not migrate unseen business code.

Preserve the product license and root LICENCES in distributions. Actual SDK/CyUI/component notices
and package filters are added without replacing existing rules. Consumer builds need the packaged
native binaries and Unreal, not the developer SDK checkout.

A reproducible fixture builds two owning plugins with single Editor modules AlphaAIEditor/BetaAIEditor:

~~~powershell
./Scripts/BuildEmbeddedDemo.ps1 -EngineRoot G:/UnrealEngine -Version 5.3
~~~

Validation and limits: [PythonEmbeddingValidation.md](PythonEmbeddingValidation.md).

The generated module also includes the native asset inspection and K2 Blueprint graph tools.
They register in the generated copy's own registry and are callable through its prefixed EditorTools
class. See [BlueprintTools.md](BlueprintTools.md) and [BlueprintToolsValidation.md](BlueprintToolsValidation.md).

[World/actor and Niagara tools](WorldNiagaraTools.md) use this same module and reflected helper.
Niagara is an optional engine dependency, guarded at build/runtime; it adds no separate SDK plugin.

[EditorSupports.md](EditorSupports.md) describes per-integration activation, version/plugin detection
and the single reused validation project. Build scripts clean compilation intermediates by default.
