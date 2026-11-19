# One native Editor module inside each plugin

Unreal module names and reflected C++/Python types must be unique within a project. Renaming only a
folder or Build.cs is insufficient. Scripts/EmbedEditor.ps1 prepares one complete Editor module in
the owning plugin. There is no dependency on separate CyUEMCPSDK/CyUEMCP plugins.

~~~powershell
./Scripts/BuildNative.ps1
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
  Resources/MyPluginAISDK/
    Native/Win64/MyPluginAIModel.dll
    Native/Win64/MyPluginAIMCPRelay.exe
    Native/Versions.json
    Embedding.json
    WriteMCPConfig.ps1
  LICENCES/
~~~

The module is Editor-only with PostEngineInit loading and exported state accessors. Reflected names,
host classes/namespaces, API macros, files and lifecycle code are prefixed. For example,
unreal.MyPluginAIEditorTools extends Python, while IMyPluginAIAssistantModule::Get() supplies the existing
assistant factory/open API. The native vendor DLL is renamed. Its versioned C ABI exports stay stable
and resolve through that copy's library handle. A shared ABI header guard permits multiple public
host headers in one translation unit without duplicate type definitions.

Each copy has its own native service, ephemeral port/token, registry, profiles, history/tasks,
connection file and native UI state. Engine Python is shared, with fresh globals for each script.
This is integration isolation, not a Python security boundary.

## Connect the owning plugin

Register actual native operations through FMyPluginAIMCPCoreModule::Get().Registry.Register(...).
Reuse the product's existing services/schemas. After registry changes call
FMyPluginAIBridgeModule::Get().GetRuntime()->RefreshOperations(). Open/embed the assistant from the
plugin's UI with its context; the module registers no global assistant menu.

The generated WriteMCPConfig.ps1 uses the renamed relay and that integration's connection file,
without copying a token into client configuration. Saved/user-settings storage uses the unique prefix.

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
