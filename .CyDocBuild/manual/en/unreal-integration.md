---
id: unreal-integration
title: Embed the assistant in your plugin
description: Build pinned native components, generate one isolated Editor module and reuse existing product tools.
section: Plugin developers
order: 5
revision: 3
previous: overview
next: integration
---

## Build pinned native components {#build}

CyUEMCPSDK 0.7.3 pins CyMCPSDK 0.8.0 at `ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5` and CyUI at `03efee03aaae4fc21321db2ef2808c2301107070`. `Resources/Native/Versions.json` records the actual versions, revisions and UI hashes. Use clean upstream checkouts; do not modify or fork their interface for the host.

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
```

Use VS 2022 C++, Windows SDK, CMake 3.24+ and static x64 libcurl. Native CTests run in the first script. The second compiles the Unreal host; compile each advertised engine deliberately. The scripts reuse one validation project, so package a matching engine before rebuilding it for another. [Linux requirements](doc:installation#linux)

## Generate one owning Editor module {#embed}

Back up the existing product in version control and preserve its features and license. For a plugin with an existing `.uplugin`:

```powershell
./Scripts/EmbedEditor.ps1 -PluginPath D:/MyProject/Plugins/MyPlugin -Prefix MyPluginAI
```

This creates `MyPluginAIEditor`, uniquely prefixed C++/reflected Python names, resources, native libraries and notices inside the owning plugin. Existing generated trees and sibling name collisions are refused. An existing integration must be adapted in place rather than duplicated. No separate reference SDK plugin is required by the embedded product.

Keep business functionality in the product's existing modules. Runtime modules must not depend on assistant headers or libraries. Scope optional assistant dependencies to Win64/Linux Editor, while preserving the product's own Runtime platform declarations. Ship root `LICENCES/` with the full SDK/component texts.

## Register tools and open the view {#register}

Register typed wrappers for the product's existing operations in `FMyPluginAIMCPCoreModule::Get().Registry`, then call its runtime's `RefreshOperations()` after catalogue changes. Reuse the product's assistant/menu/toolkit entry point and its services; do not add duplicate assistants or installers. The generated integration registers no generic global assistant menu.

Keep handlers on the game thread when they touch Unreal. Schemas describe business arguments, never authenticated identity. State undo/save behavior, use transactions where meaningful and keep task cleanup away from integrated project assets. The optional `unreal.MyPluginAIEditorTools.call_tool` uses Unreal's embedded interpreter; trusted `ue_python_execute` always needs the Unreal gate.

The generic [SDK C++ reference](doc:integration) explains underlying APIs and standalone examples. For ordinary Unreal use, the owning registry and full official Chat Lab host are already supplied; do not rebuild a reduced provider/settings/media UI.

## Connect external clients and retain data {#external}

Select the owning integration's current connection descriptor. Use [the profile-specific setup](doc:permissions#network) and `WriteMCPConfig.ps1`; it writes a token environment reference when needed, not the secret itself. The optional developer relay/CLI is under `Reports/Tools` on Windows and the native build directory on Linux, outside plugin packages.

```powershell
$Relay = './Reports/Tools/CyUEMCPRelay.exe'
& $Relay --editor $Connection list
& $Relay --editor $Connection describe ue_assets_search
```

Set `$Connection` to the intended descriptor. Each generated plugin owns its service, permissions, profiles and task workspaces. Conversations own provider sessions. Preserve the project's Saved data on update. Export task files before finishing their task. [Ownership](doc:editor-tools#ownership)

## Ship help with the native library {#help}

Ship the complete generated Documentation directory beside each DLL/`.so`. Native builds copy this application's manual; embedding and packaging carry the directory with the library. The unchanged SDK help helper creates an encoded file URL and selects `#/en/chat-lab` or `#/fr/chat-lab`. Keep those addresses and the directory layout stable.
