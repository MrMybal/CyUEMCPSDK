---
id: compatibility
title: Platforms and supported editors
description: Choose an engine and distinguish compiled targets from validated editor behavior.
section: Help
parent: overview
order: 8
revision: 2
---

## Platform scope {#platforms}

CyUEMCPSDK 0.7.2 embeds CyMCPSDK 0.8.0. Source targets are UE 4.27 and 5.0–5.8. Rebuild Unreal modules for each engine/platform/build ID.

| Target | Available evidence and limits |
| --- | --- |
| Windows x64, UE 4.27.2 and 5.2.1–5.8.3 | Compiled on the eight installed engines; current SDK editor interaction checks are on UE 5.3.2 |
| UE 5.0/5.1 | Source targets; engines unavailable locally, uncompiled |
| Linux x86_64 native library | Native tests passed; glibc 2.38+ and OpenSSL 3 required |
| Linux Unreal Editor | Actual modules, desktop clipboard/dialogs and host behavior still need validation |
| Product Runtime Win64/Linux/Android | The product keeps its own platforms. Assistant libraries are Editor-only; game/server builds exclude them |

Compilation is not proof of rendered material appearance, audio output or every provider/model. A local fixture response is not an account entitlement check.

## Detect tool availability {#supports}

`ue_supports_list` reports each domain's implementation, compiled adapter, requested activation, engine eligibility and installed/enabled plugin state. Read its `available` value and reason. `ue_support_set_enabled` changes one integration's preference and requires its registered mutation permission. Restart/rebuild after engine plugin configuration changes; create a new chat after catalogue changes.

PCG requires UE 5.2+, Motion Design UE 5.4+, and optional families require their engine plugins. A support preference is not a sandbox: generic asset inspection or trusted engine Python has its own capabilities. [Editor tools](doc:editor-tools) · [Specialized domains](doc:specialized)
