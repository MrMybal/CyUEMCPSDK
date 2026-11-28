---
id: blueprint-tutorial
title: Inspect and change a Blueprint variable
description: Search a Blueprint, add one integer variable, compile and verify before saving.
section: Editor tools
parent: editor-tools
order: 0
revision: 1
previous: editor-tools
next: world-niagara
---

## Prepare a small editable Blueprint {#prepare}

Goal: add an integer member to an ordinary K2 Blueprint. Use a project asset you intend to edit, for example `/Game/Actors/BP_Door.BP_Door`. Replace that example with your actual path. Connect a client with the relevant registered tool permission. This tutorial changes the asset in memory and does not save automatically.

## Inspect, edit and compile {#steps}

```steps
{"items":[{"title":"Find and inspect","body":"Call `ue_assets_search` with the project folder and Blueprint class filter. Inspect the selected object with `ue_blueprint_inspect`.","result":"The response identifies the asset, declared variables and graphs. If the registry is still scanning, results reflect only its current state."},{"title":"Add a variable","body":"Call `ue_blueprint_edit` with your asset, `action: add_variable`, `name: OpenCount` and `type: int`. Choose a name that does not already exist.","result":"Unreal records a transaction and marks the Blueprint dirty. The response indicates compilation is required; no package is saved.","troubleshooting":"Check the access profile, gate, exact path and ordinary editable K2 schema. Specialized graphs use their own tools."},{"title":"Compile and inspect the result","body":"Call `ue_blueprint_compile` with the asset. Read `success`, error/warning counts and diagnostics. Inspect again after compilation.","result":"The actual compiler outcome is available. IDs may have changed. Save explicitly in Unreal only when the result is acceptable.","troubleshooting":"If compilation fails, read its messages and correct or undo the intended edit. Compilation itself has no guaranteed transactional rollback."}]}
```

The edit arguments, sent through your client, are:

```json
{"asset":"/Game/Actors/BP_Door.BP_Door","action":"add_variable","name":"OpenCount","type":"int"}
```

## Read the operation path {#graph}

This interactive graph explains the workflow; it is not an executable Blueprint or an asset importer. Explore it, or use its text view. Each node links to the relevant guide. **Fit graph** recenters the nodes after zooming or resizing.

```graph
{"id":"blueprint-workflow","title":"Blueprint edit path","nodes":[{"id":"inspect","title":"Inspect the asset","description":"Use the actual object path and returned identifiers.","x":0,"y":0,"outputs":[{"id":"exec","label":"Then","type":"exec"}],"link":"doc:blueprint-tutorial#prepare"},{"id":"edit","title":"Edit one variable","description":"Permission is checked; the transaction marks the asset dirty.","x":330,"y":0,"inputs":[{"id":"exec","label":"In","type":"exec"}],"outputs":[{"id":"exec","label":"Then","type":"exec"}],"link":"doc:permissions#policy"},{"id":"compile","title":"Compile and verify","description":"Inspect the real outcome, then save explicitly.","x":660,"y":0,"inputs":[{"id":"exec","label":"In","type":"exec"}],"link":"doc:editor-tools#workflow"}],"links":[{"from":["inspect","exec"],"to":["edit","exec"]},{"from":["edit","exec"],"to":["compile","exec"]}]}
```

## Graph editing boundaries {#limits}

`ue_blueprint_graph` returns paged node/pin GUIDs and connections; `ue_blueprint_functions` discovers callable functions. Edit actions include variables, parameterless functions, call/get/set nodes, positions, links and supported pin defaults. Connections use the K2 schema without implicit conversion insertion; replacing links is explicit. Macro libraries, interfaces, level scripts and specialized non-K2 schemas are outside this tool's editing scope. Refresh GUIDs after reconstruction. Ordinary edits are transactional; cleanup never deletes the Blueprint.
