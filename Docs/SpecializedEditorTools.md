# Specialized Unreal Editor tools

The following tools are registered by the native Editor integration. Use MCP, the integration's
C++ registry, or the same EditorTools.call_tool helper from Unreal's embedded Python. Mutations
require the existing editor write permission. The support list describes which plugin, engine
version, build and integration preference apply.

| Tool family | Tools and edits |
| --- | --- |
| PCG | ue_pcg_inspect shows graph nodes, pin labels and edges. ue_pcg_edit adds a concrete PCGSettings node, removes or moves nodes, connects or disconnects pins and edits Density Filter bounds. |
| AnimGraph | ue_anim_graph_inspect lists Animation Blueprint graphs and shows pose graph nodes and pins. ue_anim_graph_edit adds, retargets, moves or removes Sequence Players and wires pins through the pose graph schema. ue_anim_graph_compile returns Blueprint compiler diagnostics. |
| MetaSound | ue_metasound_inspect shows a Source or Patch root graph, pin types and links. ue_metasound_edit adds an external DSP node from the native class registry, moves or removes nodes, rewires pins, or sets or clears primitive input literals. |
| Cascade | ue_cascade_inspect shows emitters, LOD timing and module stacks. ue_cascade_edit sets timing and enabled states and adds, removes or edits Lifetime modules. |
| SoundCue | ue_sound_cue_inspect shows node topology, wave assignments and mix. ue_sound_cue_edit adds Wave Player, Mixer, Random and Delay nodes, moves or removes nodes, replaces waves or links and changes volume/pitch. |
| Animation | ue_animation_inspect shows rate, length, skeleton and notify timeline. ue_animation_edit sets rate or inserts, moves or removes a named notify. |
| Control Rig | ue_control_rig_inspect shows RigVM model nodes, pins, defaults and links. ue_control_rig_edit invokes the RigVM controller to add native units, move or remove nodes and change pin defaults and links. ue_control_rig_compile requests a VM compile. |
| Motion Design | ue_motion_design_list finds scenes and sequence paths in loaded levels. ue_motion_design_inspect shows bindings, tracks and sections. ue_motion_design_edit creates sequences, edits ranges and activation, inserts transform sections and sets transform keys on existing bindings. |

The edit schemas describe the allowed action names. Inspect the target asset first and pass the
returned node, pin, section or binding identifiers. Graph and timeline edits mark the project
asset dirty. Save through Unreal when ready. Graph mutations use Unreal transactions or the
RigVM controller's undo actions. Compiler commands report compile diagnostics or acknowledged
requests and have no Undo guarantee.

- PCG edges use pin labels and refuse incompatible, occupied or cyclic connections. Disconnect
  before replacing an occupied edge.
- AnimGraph edits operate on pose graphs. Sequence Players require the Animation Blueprint's
  target skeleton. The graph list includes other schemas for discovery.
- MetaSound uses the root graph and preserves presets. Primitive defaults cover Float, Int32,
  Bool and String. Processing node creation takes the registered namespace, name and variant.
- Cascade stack insertion/removal applies to single-LOD emitters. An edit refuses modules shared
  by another LOD. The Lifetime edits use a constant distribution.
- SoundCue reconstructs the runtime tree from the native graph. Set root=true when connecting
  to the cue output. For a parent node use its name and a zero-based input index.
- Animation notify edits take seconds and act on named events. Existing notify classes and notify
  states remain visible in inspection.
- Control Rig pin edits take the typed default text used by RigVM. Select a graph from inspection
  or omit it for the default model.
- Motion Design range and key editing takes tick frames. Read tickNumerator and tickDenominator
  from the sequence. The transform channels use indexes 0–2 for translation, 3–5 for rotation and
  6–8 for scale when enabled by the section.

When the schema requires the asset editor to be closed, apply pending changes and close its
tab before calling the edit. All asset changes use the current editing environment. Motion
Design sequences embedded in a level require the current unlocked editor world.

The reference and the renamed Editor modules use the same source and guarded dependencies.
UE 4.27 and UE 5.2–5.8 are installed locally. UE 5.0/5.1 remain unverified. MetaSound targets UE
5.0 onward, PCG UE 5.2 onward, and Motion Design UE 5.4 onward. These version thresholds are
separate from each project's optional plugin configuration.

The Windows validation reused Builds/UE5.3 for every engine. The reference plugin and the
AlphaAIEditor and BetaAIEditor copies compiled on all eight installed versions. The recorded
catalogues contain five of these domains on UE 4.27, seven on UE 5.2 and 5.3, and eight on UE
5.4–5.8 with their optional plugins enabled.

The specialized tests change actual engine graphs and assets. They exercise notify insertion,
Sequence Player creation and Undo, Sound Cue links, Cascade Lifetime stacks, PCG settings and
links, MetaSound node insertion, RigVM unit insertion, and Motion Design transform keys where
available. The UE 5.3 suite also runs the existing authenticated MCP and editor regression tests.
The disabled-plugin check verifies that PCG, MetaSound and Control Rig are absent while Cascade
and SoundCue remain usable.

UE 4.27 passes the tests and reports its existing Slate shutdown crash under NullRHI afterward.
These checks do not validate the rendered or audible appearance of the edited assets. See
Reports/SpecializedValidation.json for per-engine results and the final workspace size.
