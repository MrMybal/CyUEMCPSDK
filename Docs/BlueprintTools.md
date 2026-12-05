# Asset inspection and native Blueprint graph editing

For complete reflected signatures, structured property access, typed function/macro signatures,
additional K2 nodes and animation state-machine editing, see [ReflectionTools.md](ReflectionTools.md).
The seven operations documented below preserve their original bounded behavior.

The Editor bridge registers seven native tools before the SDK takes its operation catalog snapshot.
They use the existing authenticated service, game-thread dispatch and modification permission.
CyMCPSDK and CyUI remain C++; Unreal Python is optional. No external interpreter or new interface
is added. The tools are available to MCP clients and through the existing reflected EditorTools class.

| Tool | Behavior |
| --- | --- |
| ue_assets_search | AssetRegistry search by folder, recursive flag, asset-name filter and class path/name. Does not load matching assets. |
| ue_asset_inspect | Load one asset; class, package, dirty flag, package dependencies/referencers, paged visible property metadata and scalar values. |
| ue_blueprint_inspect | Parent/generated class, compiler status, declared member variables and graph identifiers. |
| ue_blueprint_graph | Paged nodes, node/pin GUIDs, pin types/defaults and reciprocal connection endpoints. |
| ue_blueprint_functions | Discover callable/pure functions on a reflected class, with function paths for creating call nodes. |
| ue_blueprint_edit | Transactional K2 graph mutations, requiring editor write permission. |
| ue_blueprint_compile | Actual Unreal compilation with SkipSave and structured diagnostics. Requires write permission; compilation is not guaranteed undoable. |

Use full asset object paths, e.g. /Game/Actors/BP_Door.BP_Door, rather than generated class paths
ending in _C. Graphs accept a GUID returned by inspection or an unambiguous graph name. Nodes and
pins use their GUIDs, not screen labels or array indexes. Refresh inspection after structural edits
and compilation; Unreal can reconstruct nodes and pins.

Search/property/node/function pagination uses offset=0 and limit=100 by default, maximum 200.
Search reports registryStillScanning; results represent the registry's current state. Package dependency
and referencer lists return the first 200 entries plus total counts and describe known registry references,
not all live references. Scalar property values are text representations capped at 2048 characters;
bulk containers and structures are omitted. Blueprint summary returns all declared variables/graph summaries.
Loading a specific asset may trigger Unreal's normal loading behavior.

## Graph actions

All edit actions require asset and action. Actions operating inside a graph also require graph.

| action | Additional parameters |
| --- | --- |
| add_variable | name, type: bool/int/float/string/name. Creates a member variable with Unreal's default value. |
| add_function | name. Creates a new parameterless function graph and its standard entry node. |
| add_call | graph, function: reflected path from ue_blueprint_functions; optional x/y. |
| add_get / add_set | graph, name: visible self variable; optional x/y. Set requires a writable variable. |
| move_node | graph, node GUID, x/y. Omitted coordinates default to zero. |
| remove_node | graph, node GUID. Required/nondeletable nodes are refused. |
| connect / disconnect | graph, node/pin GUIDs and targetNode/targetPin GUIDs. |
| set_default | graph, node/pin GUIDs, value as a string (maximum 4096 characters). |

Connections pass through Unreal's K2 schema. No implicit conversion node is inserted. Replacing
existing connections requires replaceLinks=true. Defaults require an unlinked, editable data input;
object/class/localized text defaults require their typed Unreal APIs rather than set_default.
Literal validity is decided by the engine schema. Function placement is checked for the selected graph.
Each successful edit records an Unreal transaction and marks the Blueprint dirty. Undo/Redo use the
editor's normal transaction system. Validation failures occur before opening the transaction.

The initial scope is ordinary Blueprints with the standard editable K2 schema. Specialized schemas
derived from K2 also require their own tools and are refused here. Macro libraries, interfaces, level
scripts and non-K2 schemas such as Material, Animation state machine or Control Rig graphs are outside
this editing API. It does not expose arbitrary node-class construction, macro insertion, function
signature editing, or member deletion. Existing Unreal Python/plugin-specific C++ APIs can extend it.

No tool automatically saves a package. Graph edits return saved=false and requiresCompile=true;
compile explicitly, inspect success and diagnostics, then save through the editor or an explicitly
chosen Unreal save API. Compilation reports compiler failure as success=false with real messages,
error/warning counts and up to 200 diagnostics. It can reconstruct live instances and has no guaranteed
transactional rollback. A failed compile never claims the graph is valid.
SDK task cleanup only removes that task's temporary files. It never deletes an edited Unreal asset.

## Python and C++ access

The same implementation is accessible from Unreal's embedded Python:

~~~python
import json
import unreal

def tool(name, **arguments):
    reply = json.loads(unreal.CyUEEditorTools.call_tool(name, json.dumps(arguments)))
    if "error" in reply:
        raise RuntimeError(reply["error"]["code"] + ": " + reply["error"]["message"])
    return reply["result"]

assets = tool("ue_assets_search", path="/Game", **{"class": "Blueprint"}, limit=20)
bp = "/Game/Actors/BP_Door.BP_Door"
info = tool("ue_blueprint_inspect", asset=bp)
# Enable registered editor modifications in this integration before mutations.
tool("ue_blueprint_edit", asset=bp, action="add_variable", name="OpenCount", type="int")
compiled = tool("ue_blueprint_compile", asset=bp)
if not compiled["success"]:
    raise RuntimeError(str(compiled["diagnostics"]))
# No save is performed by these calls.
~~~

For a generated prefix MyPluginAI, use unreal.MyPluginAIEditorTools. The exporter copies and prefixes
the native implementation into that plugin's single Editor module and includes BlueprintGraph,
KismetCompiler and AssetRegistry dependencies. No reflected helper class or module name is shared
between embedded copies. Each copy checks its own service's write gate.
Unreal assets themselves are shared editor state; naming the modules does not duplicate or isolate
the project's assets.

C++ callers can use UCyUEEditorTools::CallTool (UMyPluginAIEditorTools in a generated module) on the
game thread, or register their own typed handlers in that integration's registry. Keep Editor APIs
in Editor modules. Authenticated task identity continues to come from the host, never tool parameters.

Validation evidence and supported engine boundaries: [BlueprintToolsValidation.md](BlueprintToolsValidation.md).
