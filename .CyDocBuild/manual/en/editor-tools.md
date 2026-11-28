---
id: editor-tools
title: Inspect and edit Unreal content
description: Find available tools, inspect exact identifiers and separate edits, compilation and saving.
section: Editor tools
parent: overview
order: 4
revision: 1
previous: permissions
next: blueprint-tutorial
---

## Choose a tool family {#families}

| Task | Guide |
| --- | --- |
| Search assets, inspect a Blueprint and edit ordinary K2 graphs | [Blueprint tutorial](doc:blueprint-tutorial) |
| Inspect maps, loaded actors, components and Niagara stacks | [World and Niagara](doc:world-niagara) |
| Inspect Material graphs or change instance overrides | [Materials](doc:materials) |
| Work with PCG, animation, audio or Control Rig | [Specialized domains](doc:specialized) |

Query `ue_supports_list` first when a family is missing. Unavailable operations are omitted from the catalogue. Compatible chat transports discover schemas on demand above 32 tools; external clients can enumerate the selected integration's complete available catalogue. Read the actual tool schema rather than guessing arguments.

## Follow the edit cycle {#workflow}

```diagram
{"type":"flow","title":"Inspect, edit, verify, save","description":"Compilation and saving are separate operations. Refresh object identifiers after structural changes.","nodes":[{"id":"inspect","label":"Inspect identifiers and capabilities","x":0,"y":0},{"id":"edit","label":"Apply one intended edit","x":260,"y":0},{"id":"verify","label":"Inspect and compile if needed","x":520,"y":0},{"id":"save","label":"Save explicitly in Unreal","x":780,"y":0}],"edges":[{"from":"inspect","to":"edit"},{"from":"edit","to":"verify"},{"from":"verify","to":"save"}]}
```

Use full object paths such as `/Game/Actors/BP_Door.BP_Door`, not generated class paths ending in `_C`. Use node, pin, emitter and stack identifiers returned by inspection. Refresh after structural edits, compilation or Undo, because Unreal may reconstruct them.

Read-only inspection may load an asset. Transactional edits support normal Unreal Undo where declared and mark the package dirty. Compilation, changing worlds and saving have separate effects and may not be undoable. Never infer successful compilation from an empty diagnostics array or a completed request alone. Save only after inspecting the actual result.

## Task ownership {#ownership}

Task workspaces contain temporary files; project assets belong to the Unreal project. `ue_task_export` preserves a generated task file before task completion. Ending a task removes its private workspace, never integrated assets, saved exports or unrelated user files. Separate embedded instances isolate services and permissions, not the shared project state.
