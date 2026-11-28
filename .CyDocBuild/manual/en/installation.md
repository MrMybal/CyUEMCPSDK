---
id: installation
title: Install or build the Editor integration
description: Select a matching Unreal package, preserve project data and keep offline help with its native library.
section: Start here
parent: overview
order: 0
revision: 1
previous: overview
next: quickstart
---

## Install a matching package {#windows}

1. Choose a package for the exact Unreal engine version and build ID. Close Unreal before replacing plugin files.
2. Back up existing plugin folders. Preserve the project's `Content`, `Config` and `Saved` directories.
3. For the reference package, copy both `CyUEMCPSDK/` and `CyUEMCP/` into project `Plugins/`, enable **CyUEMCP** and restart. A product embedding uses its own existing plugin instead.
4. Open the assistant from the owning product. The source demo provides **Window → CyUI Assistant Demo**. Try the [offline conversation](doc:quickstart#demo).

One Unreal DLL does not cover all engine versions. Reference compiled Unreal modules are Windows-only. For a local source build, `Scripts/Install.ps1` verifies engine/native hashes before copying. [Build instructions](doc:unreal-integration#build)

## Linux prerequisites {#linux}

The staged native `libCyUEModel.so` targets Linux x86_64 with glibc 2.38+ and OpenSSL 3. It does not supply compiled Linux Unreal modules. Build the owning project's Editor with Unreal's Linux tools. The actual Linux Editor, clipboard and desktop dialogs are not locally validated.

To build the native library on Linux, use pinned clean SDK/CyUI checkouts, C++20, CMake 3.24+, Ninja, jq, static PIC libcurl and static PIC SDL3 3.4+:

```bash
SDL3_SOURCE_DIR=/path/to/SDL \
  bash Scripts/BuildNativeLinux.sh /path/to/CyMCPSDK /path/to/CyUI \
    -DCURL_ROOT=/path/to/static-curl -DSDL3_DIR=/path/to/static-sdl/lib/cmake/SDL3
```

These are example paths; replace them with your installed packages. [Platform limits](doc:compatibility)

## Keep the offline help {#help}

Keep the complete `Documentation/` directory beside the native library under `Source/ThirdParty/CyMCPSDK/Win64/` or `Linux/`. Embeddings rename the SDK directory and Windows library. Help/F1 uses this adjacent manual; include DocData and DocAI.md with the HTML. No Node.js, Python, browser engine bundle or server is needed to read it.
