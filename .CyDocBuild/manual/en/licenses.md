---
id: licenses
title: Licenses and components
description: Understand the MIT integration license and separate Unreal, provider and component terms.
section: Help
parent: overview
order: 10
revision: 20
---

## CyUEMCPSDK and CyMCPSDK {#sdk}

Copyright © 2026 Cyberalien. CyUEMCPSDK and CyMCPSDK are MIT software. Keep complete copyright and permission texts with redistributed copies. An embedded product retains its own license. Unreal Engine and providers retain their separate terms.

Plugin distributions keep SDK/component texts in root `LICENCES/`. The manual includes `CyUEMCPSDK-MIT.txt`, `CyMCPSDK-MIT.txt` and `CyDoc-MIT.txt` in DocData. [Integration source](https://github.com/MrMybal/CyUEMCPSDK)

## Components and scope {#components}

| Component | Terms | Role |
| --- | --- | --- |
| CyMCPSDK, nlohmann/json, cpp-httplib, PicoSHA2 | MIT | Service, JSON, local transport and verification |
| libcurl and TLS dependencies | curl license and applicable notices | Native HTTP(S) |
| CyUI, Dear ImGui, MD4C, miniz | MIT | Native chat and documents |
| Lexilla, Scintilla, SciTE properties | Bundled permissive notices | Highlighting |
| JetBrains Mono | SIL OFL 1.1 | Native embedded font |
| SDL3, SDL3 ImGui backend, stb | zlib / MIT / MIT option | Linux host rendering/images |
| GCC runtime | GPL with GCC Runtime Library Exception and applicable notices | Static Linux runtime components |
| CyDoc 0.2.0 | MIT | Offline reader |
| marked, PrismJS, esbuild | MIT | Documentation generation; notices accompany the export |

AI services, CUDA packages, local engines and model weights keep their own accounts, licenses and hardware requirements. No model or GPU runtime is bundled by this documentation update. Consult the package's full notices for its actual components.
