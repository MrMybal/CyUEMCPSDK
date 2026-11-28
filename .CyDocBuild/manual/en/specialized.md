---
id: specialized
title: Specialized editor domains
description: Understand the bounded PCG, animation, audio, RigVM and Motion Design adapters.
section: Editor tools
parent: editor-tools
order: 3
revision: 1
previous: materials
next: troubleshooting
---

## Select the correct adapter {#domains}

These families have dedicated schemas; do not use ordinary K2 editing for them. Query `ue_supports_list` and inspect each operation's current schema and capabilities before editing.

| Support ID | Scope and requirements |
| --- | --- |
| `pcg` | UE 5.2+, PCG plugin: graph nodes, typed connections and Density Filter settings |
| `anim_graph` | Animation pose graphs, Sequence Players, links and compile diagnostics |
| `metasound` | Metasound plugin: DSP nodes, connections and primitive defaults |
| `cascade` | Emitter LODs, timing, enabled state and Lifetime stacks; Cascade becomes a plugin from UE 5.6 |
| `sound_cue` | Cue graphs, wave players, links and mix |
| `animation` | Animation rate and named timeline notifies |
| `control_rig` | ControlRig plugin: RigVM unit graphs, links, pin defaults and VM compile request |
| `motion_design` | UE 5.4+, Avalanche/MotionDesign plugin: scene sequences, tracks, ranges and transform keys |

## Verify the result in its editor {#verify}

Availability depends on engine version, compiled adapter, enabled plugin and this integration's support preference. A mutation permission does not add missing functionality. Inspect IDs before and after changes, read compiler results where applicable, and save explicitly. Transaction metadata describes undo limits.

A successful structural operation does not prove rendered appearance, particle simulation or audio output. Check the edited content in its actual Unreal editor. Plugin-specific business tools can extend these bounded adapters through the owning registry. [Integration](doc:unreal-integration#register)
