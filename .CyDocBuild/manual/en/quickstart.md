---
id: quickstart
title: Your first conversation in Unreal
description: Open the demo, send an offline message and then connect a real provider.
section: Start here
parent: overview
order: 1
revision: 20
previous: overview
next: capture
---

## Open the editor host {#build}

Use an [installed package matching your engine](doc:installation), or build the reference demo. A Windows source build needs Visual Studio 2022 C++ tools, Windows SDK, CMake 3.24+ and a static x64 libcurl CMake package. Use the pinned SDK/CyUI checkouts in [Unreal integration](doc:unreal-integration#build).

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

Adapt paths to your installations. The demo opens the assistant and provides **Window → CyUI Assistant Demo**. An embedded product supplies its own entry point; the SDK does not add a global assistant menu to every project. [Linux installation](doc:installation#linux)

## Try without an account {#demo}

Goal: check the composer and Markdown response without an AI service. Prerequisite: the assistant is open in Unreal.

```steps
{"items":[{"title":"Choose the local demonstration","body":"Open Settings with the gear icon. In **Providers**, select **Demo / Markdown (no AI)** and **Connect / New chat**.","result":"Chat reopens with the demonstration connection.","troubleshooting":"Use the owning plugin's entry point or the reference demo menu. See [installation](doc:installation)."},{"title":"Send a short message","body":"Type `Hello` and press **Enter**, or click **Send**. **Shift+Enter** inserts a line.","result":"A fixed local Markdown answer appears. This checks the interface, not a model account."},{"title":"Connect a real provider when ready","body":"In **Providers**, select your installed CLI or running API/service, choose its actual model and use **Connect / New chat**.","result":"The status shows the chosen transport/model. A small prompt tests generation separately.","troubleshooting":"Read the original error in **Logs**. Detection and connection do not prove generation access. [Provider checks](doc:troubleshooting#connection)"}]}
```

```image
{"id":"chat-overview","src":"assets/chat-lab-en.png","alt":"Standalone SDK Chat Lab illustrating the local demonstration controls reused in Unreal; this is not an Unreal capture","controls":"minimal"}
```

This retained SDK screenshot explains shared controls. Unreal also places its capture icon immediately before the Settings gear. [Capture tutorial](doc:capture)

## Language and help {#language}

In **Providers → Appearance**, select **English** or **Français** and a CyUI theme. Reconnect the demonstration to produce new sample text in that language. Changing interface language does not translate existing messages.

Press **F1**, then **Open full manual** for the offline reader. Keep the complete manual beside the native library. [Missing help](doc:troubleshooting#help)
