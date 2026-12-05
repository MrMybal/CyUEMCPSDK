# Reflection and extended editing validation

> Historical validation record. For the current CyMCPSDK 0.8.0 integration, see [SDK080Validation.md](SDK080Validation.md).

Windows x64 development, 2026-12-05. The integration keeps CyMCPSDK 0.7.5 and the existing
native SDK/CyUI binaries and interface. No upstream checkout was edited and no external Python
runtime or Python script payload was added to the plugins.

This change is confined to the Unreal Editor bridge, host fixtures, build-file copying and
documentation. The native SDK CTest suite was not rerun; the engine, external MCP and rendered
chat checks below use the existing pinned native binaries.

## Compiler matrix

The reference Editor bridge and the two generated single Editor modules (`AlphaAIEditor` and
`BetaAIEditor`) compiled successfully against all eight locally installed engines, reusing the existing
`Builds/UE5.3` project. Missing optional engine plugins are disabled only for that validation
target; the project's original descriptor is restored afterward. Generated sources are compared
against their manifests before refresh, and previous fixture sources/manifests are backed up.

The final compiler results are in `Reports/Reflection-Matrix.json`, with a separate
`Reports/Reflection-Build-VERSION.log` per engine. The compatibility fixes use the UE4 property
import API, avoid newer-only C++/graph helpers, dispatch Niagara source notifications through
the exported base virtual contract, and avoid the removed bool `TArray::Pop` overload on UE5.8.

| Installed engine | Reference bridge | AlphaAIEditor | BetaAIEditor |
| --- | --- | --- | --- |
| 4.27.2 | Passed | Passed | Passed |
| 5.2.1 | Passed | Passed | Passed |
| 5.3.2 | Passed | Passed | Passed |
| 5.4.4 | Passed | Passed | Passed |
| 5.5.4 | Passed | Passed | Passed |
| 5.6.1 | Passed | Passed | Passed |
| 5.7.4 | Passed | Passed | Passed |
| 5.8.3 | Passed | Passed | Passed |

UE 5.0 and 5.1 are not installed and remain uncompiled. Unreal Linux Editor compilation/runtime
and non-Windows desktop interaction remain untested. Existing Linux native SDK validation does
not establish validation of these Unreal Editor extensions on Linux.

## Native engine and MCP tests

Final UE5.3.2 execution results:

| Suite | Passed | Warnings | Failed | Local report |
| --- | --- | --- | --- | --- |
| Editor/MCP/Python regression | 18 | 0 | 0 | `Reports/Reflection-UE53-Regression/index.json` |
| Native coverage with Python disabled | 5 | 0 | 0 | `Reports/Reflection-UE53-NoPython/index.json` |
| Rendered native Chat Lab round trip | 1 | 0 | 0 | `Reports/Reflection-UE53-Chat/index.json` |

`CyUEMCP.Coverage` contains five meaningful tests:

- **Reflection:** live type discovery, full parameter/return/out descriptions, standalone delegate
  descriptions, native function invocation, explicit write permission, structured properties,
  arrays/sets/maps/enums, lossless int64 values, invalid-input atomicity, read-only refusal,
  nested array paths, Undo/Redo and the same descriptors through Unreal embedded Python.
- **BlueprintMembers:** array-of-struct member types, rename/removal, typed function and macro
  signatures, replacing an existing signature, class-default editing across compilation, native
  node creation, actual Kismet compilation and Undo.
- **MCPReflection:** a separate native CLI/MCP process requests the live function signature
  from the running editor; the test does not substitute an in-process handler call.
- **MaterialFunctions:** native expression creation and connections in a MaterialFunction,
  typed property editing on its expression object, function-call assignment in a Material and
  inspection of the resulting native graph.
- **NiagaraObjectsAndGraphs:** renderer insertion/state/removal, real simulation-stage script
  initialization/removal, existing Custom HLSL graph editing and Undo. This checks graph/data
  changes, not GPU rendering or the compilation of every possible stage configuration.

The existing animation regression additionally creates a real state-machine node and a state
with its nested pose graph. Existing Blueprint, material, actor/map, Niagara stack/compilation,
optional graph, support-preference, Python, embedded-module and authenticated MCP round trips
run alongside the new cases. Reports are kept under `Reports/Reflection-UE53-Regression`.

The no-Python coverage run uses `-DisablePython`; only the embedded-Python part is skipped.
It verifies that discovery, typed invocation, property/graph editing and external MCP remain
native operations. Its report is `Reports/Reflection-UE53-NoPython`.

## Native chat

`Reports/Reflection-UE53-Chat/index.json` records the SDK Chat Lab tool round trip with real
Windows rendering. A deterministic localhost provider supplied streaming responses and tool
requests; no paid AI generation was used. The scenario covers tool discovery/description,
effective permission behavior, an actual temporary actor edit, streamed output and cancellation.
Provider profiles were restored byte-for-byte after the fixture process exited.

An initial broad `UnrealEditor-Cmd -NullRHI` run also selected graphical workspace tests and hit
the existing Slate null-window/rendering constraints. That diagnostic is retained under
`Reports/Reflection-UE53-All`; it is not counted as a passing suite. Editor operation tests use
NullRHI separately from the rendered chat regression.

## Boundaries

The maximum reference catalogue is **78 external MCP tools**: 74 registered Unreal operations
and four native task/file tools. Eighteen operation names are new; function discovery also
returns richer descriptors without changing its existing identifiers. Availability depends on
the compiled adapters, active engine plugins and support preferences; a running editor can
advertise fewer tools.

The UE5.3 external-MCP regression advertised **75 tools**; Motion Design's three operations are
unavailable in that engine configuration.

Type/function/property coverage is dynamic and not measured by the tool count. It covers
reflected engine/project/plugin data rather than every internal C++ method. Latent/RPC/delegate
calls, unrestricted console entry points, owned instanced-object construction, full material-layer
stack authoring and creation of every scratch-module signature are not claimed. Existing graph
editing, static layer/blend switch overrides and typed reflected calls retain the documented
limits in [ReflectionTools.md](ReflectionTools.md). No task cleanup removes integrated project assets.

Validation outputs are local development evidence; no release archive, product migration,
commit or publication is implied by these checks.
