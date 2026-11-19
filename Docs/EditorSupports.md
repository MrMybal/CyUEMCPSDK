# Editor support activation and engine compatibility

The native Editor integration has one source tree targeting UE 4.27 and UE 5.0–5.8.
Unreal modules must be rebuilt for each engine version/platform/build ID. One DLL cannot cover
all those engines. SDK/CyUI remain C++; Python refers only to Unreal's optional interpreter.

## Domains

| Support ID | Engine range | Required engine plugin/module | Dedicated tools |
| --- | --- | --- | --- |
| assets | 4.27–5.8 | AssetRegistry module | Asset search and inspection |
| blueprint | 4.27–5.8 | BlueprintGraph module | Standard K2 inspection/editing/compile |
| levels | 4.27–5.8 | UnrealEd module | Editor world and classic map lifecycle |
| actors | 4.27–5.8 | UnrealEd module | Loaded actors/components and supported properties |
| python | 4.27–5.8 | PythonScriptPlugin | Trusted embedded Python bridge |
| niagara | 4.27–5.8 | Niagara | Inspection, parameters and supported stack edits |
| pcg | 5.2–5.8 | PCG | Graph nodes, typed links and Density Filter settings |
| anim_graph | 4.27–5.8 | AnimGraph module | Pose graphs, Sequence Players, links and compile diagnostics |
| metasound | 5.0–5.8 | Metasound | DSP graph nodes, connections and primitive defaults |
| cascade | 4.27–5.8 | Cascade module through UE 5.5, Cascade plugin from UE 5.6 | Emitter LODs, timing, enable state and Lifetime stacks |
| sound_cue | 4.27–5.8 | AudioEditor module | Cue graph, wave players, connections and mix |
| material | 4.27–5.8 | MaterialEditor module | Top-level graph inspection, basic edits and native recompile |
| material_instance | 4.27–5.8 | MaterialEditor module | Parameter inspection and global scalar/vector/texture override edits |
| animation | 4.27–5.8 | Persona module | Animation rate and named timeline notifies |
| control_rig | 4.27–5.8 | ControlRig | RigVM unit graphs, wiring, pin defaults and VM compile request |
| motion_design | 5.4–5.8 | Avalanche, with MotionDesign name fallback | Scene sequences, tracks, ranges and transform keys |

These are target ranges. UE 5.0/5.1 are unavailable in the local installation and remain unverified.
Runtime detection checks the actual presence of modules and plugins in the running editor.
Build rules share the same optional module detection in the reference and generated integrations.

## Query and configure

ue_supports_list returns implemented, adapterCompiled, requestedEnabled, versionEligible,
pluginInstalled/pluginEnabled, engineModulePresent, available and a specific reason for each domain.
Reasons distinguish unsupported versions, missing/disabled plugins, unimplemented/uncompiled adapters,
disabled support preferences and an unavailable embedded Python interpreter.

ue_support_set_enabled accepts {"support":"niagara","enabled":false}. It requires the integration's
registered modification permission. It persists a preference and immediately blocks that support's
dedicated operations, including calls from old conversations or the reflected native/Python helper.
Unavailable operations are omitted from the advertised tool catalogue. The SDK catalogue refreshes
after the handler returns; start a new provider conversation to refresh its advertised tools.
ue_supports_list, ue_python_status and ue_niagara_status remain available for diagnostics.

Adapters default to requestedEnabled=true. Project or target settings determine whether an optional
plugin is compiled into the adapter, and a stored preference determines whether the integration
advertises tools for it. Engine plugin/build configuration changes require rebuilding and restarting.
The existing editor write permission still applies.

~~~python
import json
import unreal
supports = json.loads(unreal.CyUEEditorTools.call_tool("ue_supports_list", "{}"))
reply = json.loads(unreal.CyUEEditorTools.call_tool(
    "ue_support_set_enabled", '{"support":"niagara","enabled":false}'))
~~~

C++ calls the same owning registry or UCyUEEditorTools::CallTool. For prefix MyPluginAI, use
unreal.MyPluginAIEditorTools / UMyPluginAIEditorTools and FMyPluginAIMCPCoreModule::Get().Registry.
Preferences live in Saved/CyUEMCPSDK/Supports.json, renamed to Saved/MyPluginAIMCPSDK/Supports.json
by the exporter. Two embedded copies have independent flags, services and permissions.

Feature preferences are not a security sandbox. Generic asset metadata inspection can still inspect
a Material asset when dedicated Material tools are absent. Trusted engine Python and independently
registered plugin tools retain their ordinary engine access. The existing authenticated task context
and mutation gate continue to enforce registered tool permissions.

See [MaterialTools.md](MaterialTools.md) and [SpecializedEditorTools.md](SpecializedEditorTools.md)
for the tool arguments. PCG, MetaSound, Control Rig and Motion Design adapters compile when selected
by the project, target, owning plugin, or engine default. An explicit project or target disable takes
precedence. Niagara retains its optional adapter and status command.
The Runtime registry only receives an Editor-supplied availability callback and remains Editor-free.

## One reusable validation project

The default test project is Builds/UE5.3/CyUEHost.uproject. Build.ps1 defaults to UE 5.3 and reuses
that project, including when Versions explicitly lists multiple engines. The last requested engine
is the launchable one. BuildRoot now means that single project directory, without adding UE folders.
Close the test editor before rebuilding it. The scripts do not launch GUI instances automatically.
Existing project descriptor settings and plugin choices are retained. DisableNiagara/EnableNiagara
are explicit test configuration overrides; a normal build respects the current project choice.

Build.ps1 removes project/plugin Intermediate directories in finally by default. KeepIntermediates
explicitly retains this cache for a deliberate incremental development run. CleanBuild.ps1 performs
the same bounded cleanup without removing binaries, sources, Content, Config or Saved/conversations.
BuildNative.ps1 also removes its CMake build tree by default after staging the native runtime;
KeepBuildFiles explicitly retains it. Its integration-test client is retained at
Reports/Tools/CyUEEditorCheck.exe. Logs and compact automation reports remain under Reports.

BuildValidation.json records the most recent successful engine build. Release packaging refuses a
missing/mismatched engine record. Multiple-version releases must be built/packaged deliberately for
each engine before the project is reused; no multi-engine release was created by this change.
PackageRelease.ps1 defaults to the same single project directory, accepts one engine at a time and
cleans its temporary package stage unless KeepStage is explicitly requested.
Install.ps1 consumes this same successful build, checks the engine record/source hashes and refuses
an existing target integration. No existing product was installed or migrated by these validations.

The embedded-copy test reuses NativeAlpha/NativeBeta inside this same project. Existing fixture
source hashes must match their manifest; generated product modules require reviewed source updates
when the integration changes. Do not create a fresh host project for every iteration.

Validation: [WorldNiagaraValidation.md](WorldNiagaraValidation.md).
