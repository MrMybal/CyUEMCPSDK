# Native Material and MaterialInstance tools

The newer [material graph extensions](ReflectionTools.md#materials-and-niagara) also support
Material Functions, concrete expression classes and indexed static-switch overrides. The five
operations below retain their original scope.

These tools use the existing Editor registry, authentication and mutation permissions. They run on
the game thread and can be called through MCP, C++, or Unreal's existing EditorTools.call_tool Python
helper. Material and MaterialInstance have independent availability preferences in ue_supports_list.
Both require the engine's MaterialEditor module. The renamed Editor module exporter uses the same
conditional dependency and source.

| Tool | What it does |
| --- | --- |
| ue_material_inspect | Page through top-level expressions, their positions, inputs, outputs, links and supported defaults. Also inspect common Material output properties. |
| ue_material_edit | Add, move and remove basic expressions, set a supported default, and wire or disconnect a node input or active Material property. |
| ue_material_recompile | Ask the engine to recompile a base Material. UE 5.8 returns immediate diagnostics from the engine API. Compilation can complete asynchronously. |
| ue_material_instance_inspect | List the parent and effective scalar, RGBA vector and texture parameters, including whether the value has a local override. |
| ue_material_instance_edit | Set or reset a local override for an existing global scalar, RGBA vector or texture parameter. |

Pass a full object path as material or instance, for example /Game/Materials/M_Brick.M_Brick.
Inspection supports offset and limit. Instance inspection also supports a case-insensitive filter
on parameter names. The graph's node identifiers and numbered ports come from inspection.

For ue_material_edit use these actions:

| Action | Fields in addition to material and action |
| --- | --- |
| add_node | kind, optional x and y. constant takes value, scalar_parameter takes parameter and value, vector_parameter takes parameter and color (an array of four numbers). add and multiply use engine defaults. |
| set_value | node and value or color, matching the kind of the node. |
| move_node | node, x and y. |
| remove_node | node of a supported basic kind. Its incoming references from other nodes or the Material are removed. |
| connect | sourceNode and sourceOutput, plus either node and input or an active property from rootInputs. |
| disconnect | Either node and input or property. |

Use ue_material_instance_edit with action set, type scalar/vector/texture and parameter from
inspection. Set value, color or texture according to the selected type. Use action reset with
instance, type and parameter to restore inheritance for that specific property. Choose texture
assets compatible with the inherited texture type and virtual texture mode.

Edit operations use Undo transactions and mark the affected asset dirty. Save through Unreal when
ready. Recompile can mark the asset dirty and is outside Undo. A compile request or an empty
diagnostics array is insufficient to conclude that shader compilation finished successfully.
Apply or discard in-progress changes and close the corresponding asset editor before editing with
these tools. The asset editor can hold a preview graph whose unapplied changes would otherwise
compete with tool edits.

The current graph adapter is for top-level Material expressions. Material Functions, nested graphs,
custom HLSL and static switch/layer overrides have no dedicated editing actions in this batch.

~~~python
import json
import unreal

args = {"instance": "/Game/Materials/MI_Brick.MI_Brick", "filter": "Roughness"}
state = json.loads(unreal.CyUEEditorTools.call_tool("ue_material_instance_inspect", json.dumps(args)))
~~~

Use the owning integration's reflected helper for a renamed module, for example
unreal.MyPluginAIEditorTools. Registered modifications must be enabled for edit calls.

On Windows, the reference plugin and both renamed Editor modules compiled on UE 4.27.2 and
5.2.1 through 5.8.3, using the installed patch versions. UE 5.0 and 5.1 were unavailable.
The UE 5.3.2 suite passed all nine checks, including the two renamed helpers inspecting an
actual Material and the existing authenticated MCP integration. Each other installed version
passed three checks for the Material tools and support registry. UE 4.27 emitted its existing
Slate shutdown error after exporting a successful NullRHI test report. The tests verify actual
graph changes, undo, inherited/overridden parameters and the compile request. They use NullRHI
and do not validate rendered material appearance. See Reports/MaterialValidation.json.

The checks reused one project. Builds/UE5.3/Lancer-Demo.cmd remains the manual demo launcher
and the project's Intermediate directories were cleaned at the end.
