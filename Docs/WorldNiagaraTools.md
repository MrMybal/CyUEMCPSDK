# Native world, actor and Niagara tools

The newer [reflection and graph extensions](ReflectionTools.md) add structured properties,
renderer/simulation-stage editing and existing source/scratch/Custom HLSL graph editing. The
limitations below describe the original world and stack adapters.

These operations live in the Editor bridge and use its existing authenticated SDK registry and
game-thread dispatch. C++ implements the operations. MCP and Unreal's optional embedded Python
call the same implementation through the owning integration's EditorTools.call_tool helper.
No external Python, additional assistant interface or upstream SDK/CyUI changes are involved.

## Worlds and actors

| Tool | Behavior |
| --- | --- |
| ue_levels_inspect | Current editor world, loaded/streaming levels, visibility, locks and relevant unsaved packages. |
| ue_actors_list | Paged loaded actors; exact class/level filter, name/label filter and optional selectedOnly. |
| ue_actor_inspect | Transform, parent, folder, tags and up to 200 component paths/classes/relative transforms. |
| ue_object_properties | Paged editable property metadata and bounded text values for an actor/component; editableByTool indicates setter support. |
| ue_actor_spawn | Place a concrete actor class, Blueprint or StaticMesh asset in a loaded unlocked level. |
| ue_actor_edit | Transform, label, folder, attach/detach, single actor duplication or actor deletion. |
| ue_object_property_edit | Set a supported editable scalar or asset-reference property on an actor/component. |
| ue_level_open | Create a blank map or load an existing map package after checking unsaved work. |
| ue_level_edit | Set current loaded level, change visibility or add an existing traditional sublevel. |
| ue_level_save | Explicitly save the current map under /Game; refuses overwriting another existing map. |

Actor/component paths must identify loaded objects of the editor world. PIE, simulation, templates,
locked levels and foreign worlds are refused by mutation tools. Actor listing concerns loaded actors;
it does not enumerate unloaded World Partition actor descriptors. Reference-host selection tools remain
available; these new operations also ship in generated single Editor modules without that sample host.

Transforms use location[x,y,z], rotation[pitch,yaw,roll] in degrees and scale[x,y,z]. Omitted transform
parts are preserved when editing and use identity defaults when spawning. At least one transform part
is required for a transform edit. Attach/detach preserve world transforms; cycles are refused.
Duplicate uses Unreal's editor duplication for one actor, applies an optional offset and restores the
previous selection. It does not implement a multi-actor duplication/reference-remapping batch.

Property editing supports bools, signed-32-bit-range integer input, floating point, FString/FName and
compatible asset references/null. The destination integer's narrower range is checked. Containers,
enums, structures, instanced objects and read-only/per-class-only properties require typed tools.
PreEditChange/PostEditChangeProperty are invoked. Plugin callbacks and Blueprint construction scripts
can have additional effects whose Undo behavior is owned by those implementations.

Actor and scalar-property edits use transactions and never automatically save. Map replacement,
level context/visibility/sublevel operations and persistent saves have no guaranteed Undo; capability
metadata distinguishes them. Explicit map saves write project files. None are SDK task temporary files.

Opening a map checks the active world's loaded level packages and relevant dirty external packages.
Unsaved on-disk actor deletions are included. Deleted, never-saved transient actors retained only by
Undo do not prevent switching maps. The error names the dirty packages. Save explicitly before
replacing the world; the tool has no discard-unsaved-work switch. World replacement uses Unreal's
normal editor lifecycle and can reset its Undo history.

Traditional sublevels are supported for nonpartitioned worlds. World Partition/Data Layer editing,
unloaded actor descriptors, Level Instance editing, terrain and batch transactions are outside this
initial API. Loading/saving a map containing those features still uses Unreal's native map APIs.

## Niagara

| Tool | Behavior |
| --- | --- |
| ue_niagara_status | Report whether this integration compiled/enabled the Niagara editor adapter. |
| ue_niagara_inspect | System emitters, exposed parameter types/defaults and optional component instance values. |
| ue_niagara_stack_inspect | Discover System/emitter stacks, then inspect their ordered modules and input paths/types/modes/values. |
| ue_niagara_parameter_edit | Add/set a System User parameter default, or set an existing component instance override. |
| ue_niagara_stack_edit | Add/remove modules, enable/disable them, set literal inputs or link exposed User parameters. |
| ue_niagara_compile_request | Request asynchronous compilation; force=true bypasses caches. |
| ue_niagara_compile_status | Actual pending state, script diagnostics, compilation outcome and rendering readiness. |

system is a Niagara System asset object path. emitter is an optional emitter handle GUID returned by
inspection; omit it for System stacks. stack is the output-node GUID returned for that emitter/System.
module is the module node GUID. These identify the actual asset graph and must be refreshed after
structural edits or Undo. A module's input field uses its exact inspected path, including nested paths.

add_module requires a Niagara module script asset. It appends by default; afterModule inserts after a
module in the same stack. Niagara checks usage compatibility. remove_module respects inherited-module
restrictions. set_enabled requires an enabled boolean. set_input requires input and value; link_input
requires input and an existing parameter with exactly the same type. Input edit conditions are respected.

Supported literal types are float, int, bool, vec2/vec3/vec4 and color. Vector/color values are numeric
arrays. User defaults/overrides use names beginning User.; add requires a System and type, set requires
an existing exposed parameter. Instance overrides preserve the System default. Object/data-interface,
enum and other unsupported literal values are omitted by inspection and refused by literal setters.
Compatible User parameters can be linked through Niagara's own input API.

Stack edits reuse native Niagara Editor view models and engine clipboard data objects. They do not
alter the OS clipboard, simulate key presses, copy Niagara implementation code or rewire generic K2
nodes into Niagara graphs. The processing view model disables simulation/automatic compilation and
uses its own message GUID. Existing open Niagara editors may react according to their own settings.
Mutation/compilation uses Niagara's edit compilation mode on UE 5.2+, preparing rapid-iteration
parameters before async job IDs are captured. Compile status also checks source synchronization;
cached bytecode from an older graph is never reported as a current successful compilation.
Transactions are recorded; packages are marked dirty, with no automatic save. Call compile_request,
then poll compile_status on later turns rather than blocking the editor waiting for shader/compiler jobs.

This initial stack API does not edit renderer properties, arbitrary HLSL/scratch graphs, emitter
inheritance, module versions, simulation stages or arbitrary module reordering. Its module insertion
position and actual engine warnings are returned. Compilation is an engine task without guaranteed
Undo; pending=false alone is not proof of a successful compile. Rendering readiness additionally
depends on the running editor's rendering environment.

## Python, embedding and optional dependencies

~~~python
import json
import unreal

def tool(name, **arguments):
    reply = json.loads(unreal.CyUEEditorTools.call_tool(name, json.dumps(arguments)))
    if "error" in reply:
        raise RuntimeError(reply["error"]["code"] + ": " + reply["error"]["message"])
    return reply["result"]

actors = tool("ue_actors_list", filter="Light", limit=20)
# Enable registered Unreal modifications in this integration before mutating.
placed = tool("ue_actor_spawn", asset="/Engine/BasicShapes/Cube.Cube", location=[0, 0, 100])
tool("ue_actor_edit", actor=placed["actor"], action="transform", scale=[2, 2, 2])
fx = "/Game/FX/NS_Fountain.NS_Fountain"
inspection = tool("ue_niagara_inspect", system=fx)
stacks = tool("ue_niagara_stack_inspect", system=fx, emitter=inspection["emitters"][0]["emitter"])
# Use the returned stack/module/input identifiers for subsequent edits.
~~~

For generated prefix MyPluginAI, use unreal.MyPluginAIEditorTools and its existing native C++ helper.
The exporter includes these source files/dependencies in the owning plugin's one Editor module;
names, registries, SDK services, permissions and storage remain prefixed. Project assets and engine
Niagara services are shared editor state. No extra reflected globally named tool class is introduced.

Niagara comes from the installed engine; its binaries/content are not copied into this SDK. The
reference and generated descriptors declare the optional engine plugin dependency. Build rules omit
Niagara dependencies when the plugin headers are absent, Target.DisablePlugins disables Niagara, or
the project descriptor explicitly disables it. Changing that configuration requires a rebuild/restart.
The support policy returns SupportUnavailable with its precise reason when the adapter is unavailable;
its dedicated tools are omitted from the catalogue. Status tools remain callable. World/Blueprint/chat
tools stay usable. See [EditorSupports.md](EditorSupports.md) for per-integration enable preferences.
Unreal Python is independently optional. The reference Runtime core has no new Editor/FX dependency.

Validation and exact limits: [WorldNiagaraValidation.md](WorldNiagaraValidation.md).
