---
id: materials
title: Materials and instance overrides
description: Inspect top-level expressions and change typed instance parameters without conflicting with preview edits.
section: Editor tools
parent: editor-tools
order: 2
revision: 1
previous: world-niagara
next: specialized
---

## Inspect before editing {#inspect}

Use full object paths. `ue_material_inspect` reports top-level expressions, nodes, ports, connections and root inputs. `ue_material_instance_inspect` lists inherited/effective scalar, RGBA vector and texture values and whether each has a local override. Use pagination/filtering for large results.

Apply or discard pending Material Editor changes and close the corresponding asset editor before tool edits: its preview graph can otherwise conflict with modifications to the actual asset.

## Change an instance parameter {#instance}

Goal: change an existing global scalar parameter. Prerequisites: a Material Instance asset with that inherited parameter, available material support and the intended edit permission.

1. Inspect the instance and copy the exact parameter name/type.
2. Call `ue_material_instance_edit` with `action: set`, `type: scalar`, `parameter` and numeric `value`.
3. Inspect again: a local override should now be reported. Use `action: reset` with the same instance/type/parameter to restore inheritance.
4. Check the result in Unreal and save explicitly. Undo uses the editor transaction where declared.

Vector overrides use RGBA `color`; texture overrides use a compatible `texture` asset. Static switches/layers are outside this adapter.

## Graph editing and compilation {#graph}

`ue_material_edit` supports basic node kinds, values, movement, removal, connections and disconnections using inspected node/port IDs. Use `ue_material_recompile` explicitly. A compile request or empty diagnostics is not proof that shaders finished successfully. Recompilation is outside Undo. Material Functions, nested graphs and custom HLSL have no dedicated editing action here.
