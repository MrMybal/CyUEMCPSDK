---
id: world-niagara
title: Worlds, actors and Niagara
description: Inspect loaded scene objects, edit supported properties and poll actual Niagara compilation.
section: Editor tools
parent: editor-tools
order: 1
revision: 1
previous: blueprint-tutorial
next: materials
---

## Worlds and actors {#world}

Begin with `ue_levels_inspect`, then `ue_actors_list` and `ue_actor_inspect`. These concern loaded editor-world objects, not unloaded World Partition descriptors. `ue_object_properties` returns editable metadata and indicates which values its setter supports.

`ue_actor_spawn`, `ue_actor_edit` and `ue_object_property_edit` cover placement, transforms, labels, folders, attachment, single-actor duplication/deletion and supported scalar/asset-reference properties. Use inspected object paths. Transform arrays are location `[x,y,z]`, rotation `[pitch,yaw,roll]` in degrees and scale `[x,y,z]`. Edits refuse PIE/simulation, locked levels and foreign worlds.

Actor/property edits are transactional and do not save automatically. Map open/context/visibility/sublevel operations and `ue_level_save` may not be undoable. Opening a map checks relevant dirty packages and has no discard-unsaved-work bypass. Save explicitly first. World Partition/Data Layer editing, unloaded actors and batch duplication are outside this initial adapter.

## Niagara parameters and stacks {#niagara}

1. Check `ue_niagara_status` or `ue_supports_list`; the Niagara engine plugin must be available.
2. Use `ue_niagara_inspect` and `ue_niagara_stack_inspect` for System, emitter, stack, module and input identifiers.
3. Use `ue_niagara_parameter_edit` for supported `User.` parameters/defaults or instance overrides. Use `ue_niagara_stack_edit` for compatible module insertion/removal, enable state, literals or User links.
4. Call `ue_niagara_compile_request`, then poll `ue_niagara_compile_status` on later turns. Read pending state, compiler outcome, diagnostics and rendering readiness separately.

Supported literal types are float, int, bool, vec2/3/4 and color. Object/data-interface/enum values need typed engine APIs. Structural edits and Undo can change identifiers. Transactions mark packages dirty; saving remains explicit. `pending=false` alone does not prove success, and successful compilation alone does not prove rendering readiness.

The adapter does not edit arbitrary HLSL/scratch graphs, renderers, inheritance, module versions or simulation stages. [Permissions](doc:permissions) · [Support detection](doc:compatibility#supports)
