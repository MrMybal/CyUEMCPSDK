# C++ reflection and extended editor coverage

The Editor bridge exposes the same native operations to MCP and to the owning Python helper
(`unreal.CyUEEditorTools.call_tool` in the reference plugin). No additional interpreter or runtime
is installed. Generated Editor modules rename every C++ namespace and helper as before.

## Discover before editing

| Tool | Purpose |
| --- | --- |
| `ue_reflection_search` | Find loaded classes, script structs and enums by name, module/package, kind and base class. |
| `ue_reflection_describe` | Describe a class, struct, enum or exact `UFunction` path. Includes C++ tooltips, useful metadata, inheritance, property schemas and complete parameter lists. |
| `ue_reflection_properties` | Discover inherited properties on a type, object, asset or Blueprint default, with structured values and editability information. |
| `ue_reflection_get` | Read a property or a nested struct/array path. |
| `ue_reflection_set` | Validate a temporary value, then transactionally update a supported editor property. |
| `ue_reflection_call` | Invoke a reflected function with named typed arguments and collect its return and output parameters, directly from C++. |

`ue_blueprint_functions` also returns the complete function descriptor, preserving its original
`function`, `name`, `pure` and `static` fields. Function descriptors include parameter direction,
reference/const flags, C++ types, input/output JSON schemas and `CPP_Default_` values when available.
Descriptions come from the installed engine/project/plugin, rather than a fixed documentation copy.
Metadata can be absent, and deeper schemas are marked as depth-limited. Describe the referenced
type separately for its members. Enum entries, properties and functions have pagination.

Type search reports **loaded types**, not every type in every disabled/unloaded plugin. Use the
existing `ue_assets_search` for unloaded Blueprint/struct/enum assets; explicitly describing a
compiled Blueprint asset loads its generated class. No operation silently enables engine plugins.
Only reflected fields/functions are discoverable; ordinary unreflected C++ methods require an adapter.

Example MCP arguments:

```json
{"filter":"MathLibrary","kind":"class","module":"Engine"}
```

Then describe a discovered function:

```json
{"path":"/Script/Engine.KismetStringLibrary:Conv_IntToString"}
```

Call it with `ue_reflection_call` after enabling the explicit Unreal modification permission:

```json
{"function":"/Script/Engine.KismetStringLibrary:Conv_IntToString","arguments":{"InInt":42}}
```

## Structured properties

Property paths accept exact reflected names, nested struct members and array indexes, for example
`Settings.Items[0].Position.X`. Paths never implicitly traverse an object reference: resolve its
returned object path and make another call. `classDefault:true` resolves a Blueprint/class to its CDO.

- Structs use JSON objects keyed by reflected member names; writes can update selected fields.
- Arrays and sets use JSON arrays. Duplicate set entries are refused.
- Maps use arrays of `{ "key": ..., "value": ... }` entries, including nonstring keys. Duplicate keys are refused.
- Enums use reflected entry names. Object, class and interface references use compatible object paths or null.
- Soft references use soft object paths. Text, names, bools and finite numbers retain their typed conversion.
- Integers beyond JSON's exact range use decimal strings, avoiding int64 precision loss.
- Values have depth/collection/size limits; oversized/unsupported values return a reason rather than fabricated values.

`ue_reflection_set` accepts project/plugin assets, owned asset subobjects, Blueprint defaults and
actors/components in the unlocked editor world. It refuses read-only, cooked/engine defaults,
instanced ownership changes and unsupported types. Validation happens on a copy before opening
the transaction. Native change notifications run after assignment. Custom callbacks own their
additional side effects. Changes mark packages dirty and never save automatically.

## Blueprint extensions

| Tool | Purpose |
| --- | --- |
| `ue_blueprint_create` | Create an unsaved ordinary Blueprint, function library, interface or macro library in a new `/Game` package. |
| `ue_blueprint_members_edit` | Add/rename/remove variables, set type/default text, create or replace typed function/macro signatures, rename/remove function/macro graphs, implement/remove interfaces. |
| `ue_blueprint_node_add` | Add branch, sequence, reroute, custom event, make/break struct, cast and macro nodes; also state machine/state/conduit nodes when the animation adapter is available. |
| `ue_blueprint_graph_edit` | Wire editable Blueprint-owned graphs through their actual schema, including K2, animation pose, state machine and transition graphs. Move/remove nodes and set input defaults. |

Member types are builtin names (`bool`, `int`, `int64`, `byte`, `float`, `double` on UE5, `string`,
`name`, `text`, `vector`, `rotator`, `transform`, `color`) or a type object:

```json
{"category":"object","object":"/Script/Engine.Actor","container":"array"}
```

Other categories include `struct`, `enum`, `class`, `interface`, `soft_object` and `soft_class`.
For maps, the key is the outer category and `valueType` describes the value. Nested containers
need a user struct. Function/macro `inputs` and `outputs` are arrays of `{name,type,default?}`.
`set_signature` requires both arrays and replaces user-defined pins on the selected function/macro
graph; existing pin links may be removed. Inspect and compile after a signature change.
Existing inherited variables cannot be renamed/removed through the member tool. Type/default
and signature edits can invalidate existing graph references; compile and inspect diagnostics.
The older bounded `ue_blueprint_edit` remains available with its original behavior.

## Materials and Niagara

`ue_material_graph_inspect` and `ue_material_graph_edit` cover top-level Material **and MaterialFunction**
expressions. Add any concrete native expression class discovered by reflection, connect inputs,
assign function-call expressions, move/remove nodes, layout and explicitly update/recompile.
Inspect returned expression object paths and use reflection for their editable properties.
`ue_material_asset_create` creates new unsaved Materials/functions. `ue_material_static_switch_set`
addresses global/layer/blend static-switch overrides by exact association/index, including override reset.
These APIs do not promise arbitrary nested/composite graph or complete material-layer stack authoring.

`ue_niagara_emitter_objects` discovers renderer/simulation-stage objects on the selected emitter version.
`ue_niagara_emitter_object_edit` adds/removes/enables them and reorders them on UE5. New simulation stages
receive a native script and an initial parameter-map graph. Shared dependencies are preserved when
removing a stage's graph. Use reflection for typed renderer/stage properties. Stage compatibility and
simulation requirements are decided by Unreal; always compile and inspect the real result afterward.

`ue_niagara_graph_inspect` / `ue_niagara_graph_edit` inspect and edit **existing** source/module/scratch
graphs, including pins, node positions and existing Custom HLSL source. They synchronize the native
graph after changes. They do not create an entire scratch module/signature automatically.

Close the owning Material/Niagara asset editor before these graph edits, to avoid competing preview
graphs. Compile requests, static permutations and GPU/shader jobs have no guaranteed Undo, completion
time, rendered appearance or audio result. No adapter implicitly saves an asset.

## Permissions and Python

Normal registered edits keep the integration's existing write policy. **`ue_reflection_call` always
requires the explicit Unreal modification permission**, including Free and Token-only profiles and
direct registry/Python calls. Functions run with editor privileges and may have function-controlled
file/project/process effects; there is no automatic transaction, save, rollback or hard timeout.
Latent, delegate and RPC functions require dedicated asynchronous adapters and are refused here.
Console/exec entry points are refused, and trusted Python execution keeps its existing task-owned
`ue_python_execute` route rather than being re-exposed through reflected interpreter functions.
Unreal's existing Python `call_method`, property accessors and containers remain available.

```python
import json
import unreal

reply = json.loads(unreal.CyUEEditorTools.call_tool(
    "ue_reflection_describe",
    json.dumps({"path": "/Script/Engine.KismetStringLibrary:Conv_IntToString"})
))
result = reply["result"]
```

The owning host supplies task identity and permissions. Created/edited project assets are not SDK
temporary files and survive task cleanup. Compile and save explicitly when intended.

Validation and exact engine results: [ReflectionValidation.md](ReflectionValidation.md).
