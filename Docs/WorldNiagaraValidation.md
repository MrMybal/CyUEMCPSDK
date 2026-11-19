# World and Niagara native tool validation

Local Windows x64 work on CPPMCP, 2026-11-19, extending the uncommitted Blueprint tools after fd4846e.
CyMCPSDK/CyUI source checkouts were not changed. No paid AI generation was used.

## Implemented and tested boundaries

The existing Editor registry, authenticated service, task ownership and mutation gate are reused.
The reference Runtime core has no new Editor, Niagara or Python dependency. All new host adapters
are copied/prefixed into the owning plugin's one Editor module by Scripts/EmbedEditor.ps1.

World.Actors uses actual editor actors/components and verifies placement, mesh assignment, transforms,
attachments/cycle refusal, property discovery/editing, duplication, deletion, permission/schema
rejection and Undo/Redo. Python calls the same native actor edit. Only owned fixture actors are removed;
the previous selection and world package dirty flags are restored. Duplication uses Unreal's editor
operation with selection restoration, rather than a runtime SpawnActor template copy.

World.MapLifecycle requires -CyWorldLifecycleTest in an isolated test project. It explicitly saves the
initial world, creates/saves two maps, reopens one, adds the other as a sublevel, changes visibility and
saves again. Saved test maps are retained under /Game/CyNativeMapTests/T<GUID> in that generated project.
No integrated asset is deleted by task cleanup. Actor tests verify that replacing an unsaved world is
refused. Dirty external actor packages are checked without treating deleted, never-saved transient
actors in the Undo buffer as unsaved project assets.

UE 5.3 emits a known WorldSettings edit-condition error referring to the WorldPartition operand when
the engine opens/rebuilds a classic map's details. The lifecycle test explicitly matches only this
engine message; map creation/loading/visibility/save assertions must still pass. No engine patch was
made. This is recorded in the automation report's expected-log information.

World.Niagara uses the installed Niagara asset factory and editor emitter-add API. It checks System
parameter values/Undo, component overrides preserving System defaults, instance inspection, actual
stack module insertion/removal, input values, User parameter linking, enable state and Undo/Redo.
Its asynchronous compilation checks real script results and source synchronization. The original
engine Fountain emitter's dirty state is checked. Fixture systems are new in-memory assets under
/Game/CyNativeNiagaraTests/T<GUID>, created only in the isolated test project and not auto-saved.

Early diagnostics identified the required editor compile mode. A processing-only Niagara view model
does not set it automatically. UE 5.2+ now uses the editor compile mode for System/stack writes and
explicit compilation, so rapid-iteration preparation precedes async job IDs. Otherwise System Update
could remain uncompiled. The host reports pending state, actual per-script status, source synchronization
and rendering readiness separately. It never accepts stale cached results as successful compilation.
The raw final compiler result is written to the generated project's Saved/NiagaraCompileResult.json.

Python.MCPRoundTrip uses a separate native client against the authenticated live service and native
stdio relay. It now also places/edits/deletes an actor, checks that task finish preserves the actor,
and edits actual Niagara parameters/modules/inputs. The nonsecret Saved/CyPythonMCP.json records
worldActorEditingOverMcp and niagaraStackEditingOverMcp. Blueprint and embedded Python checks remain.

EmbeddedCopies checks independently named services/registries/permissions and reflected helpers in
AlphaAIEditor/BetaAIEditor. Alpha places an actor, Beta's disabled gate refuses a change, and its own
enabled Python alias edits it. Beta's Python alias also invokes the native Niagara parameter/inspection
tools on its own fixture. Both public module APIs are included in one translation unit.

## Optional features and engine support

Reports/UE53-NoNiagara-EnabledPython/index.json and UE53-NoNiagara-DisabledPython/index.json each
record four successful tests, zero failures. Scripts/Build.ps1 -DisableNiagara produces a project
explicitly disabling Niagara and compiles the adapter without its dependencies. Actor/Blueprint tools
and honest Niagara-unavailable reporting are checked with and without the interpreter. This is not
a test of physically removing the engine plugin's files.

The native build passed all 11 CTest groups: Reports/world-native-final.log. An earlier concurrent run
timed out in the SDK CUDA test; the isolated retry and complete final suite passed. No SDK source or
timeout setting was modified to obtain those results.

Version API differences include UE 4.27 attachment return types/factory exports, UE 5.4+ compile-mode
setters, UE 5.6+ parameter linking and UE 5.8 shared JSON keys. These
are handled in the host adapters/build rules. UE 5.0/5.1 are not installed and remain unverified.
Other installed versions receive compilation checks; new-tool runtime validation is on UE 5.3.2.
No renderer-stack/HLSL editing or GPU-emitter visual quality/performance validation is claimed.

Current manual example: Builds/UE5.3/Lancer-Demo.cmd. The user's disk-space correction required removing
the accumulated generated host projects. All surviving map Content was consolidated into this one
project; its existing Saved/conversations and Config were retained. Small diagnostic reports remain.
No owning product plugin or integrated user asset was deleted.
These local changes have not been committed, pushed or repackaged as a release.

## Support activation and bounded validation workspace

EditorSupports.md documents the 16-domain registry: six implemented adapters and ten future adapters
that explicitly remain unavailable. Owner availability callbacks filter native/MCP descriptions and
refuse stale invocations before effects without adding Editor dependencies to the Runtime core.
Support changes are persisted per prefix and do not grant write permission or create missing tools.

Supports.Registry tests actual descriptor filtering, invocation refusal, write permission and effects.
Supports.Activation tests real actor adapter disabling/re-enabling, persistent file contents, future
PCG remaining unavailable and binary compatibility reporting. It restores prior preferences and the
original configuration file. EmbeddedCopies additionally checks Alpha's actor flag does not disable
Beta's actor tools. CyEditorSupports.json records the actual engine inventory, without credentials.

Reports/UE53-SingleProject-Verified/index.json records eight successful tests, zero warnings/failures:
Blueprint.NativeTools, Python.Bridge, Python.EmbeddedCopies, Python.MCPRoundTrip, both Supports tests,
World.Actors and World.Niagara. Native MCP report flags for Python, assets, Blueprint, actor editing,
Niagara stack editing and stdio are all true. An initial consolidated-project run exposed the test
relay missing beside the retained runner; retaining both executables fixed it. Its failed report is
preserved rather than overwritten. No provider inference was used.

The earlier rendered Reports/UE53-World-Release/index.json records seven successes, zero failures,
including explicit map lifecycle and the Niagara compile/readiness assertions. That rendered run
observed four CPU Fountain scripts synchronized/UpToDate and readyToRun=true. The current saved JSON
comes from a later NullRHI run: it reports renderingAvailable=false and readyToRun=false separately
from successful compilation. Headless runs do not test visual particle appearance.

The original accumulated Builds directory exceeded 110 GiB in the user's screenshot. Consolidation
initially recovered approximately 97 GiB across Builds and discarded exporter/source-scan stages;
automatic Intermediate cleanup reduces the remaining footprint further. Exact final measurements are
in Reports/GeneratedCleanup.json. No second validation project is needed for version/plugin checks.

Build.ps1 defaults to UE 5.3 in one reusable project. Multi-version checks sequentially replace that
project's engine binaries and clear Intermediate caches. BuildValidation.json prevents packaging
another engine's binaries under the requested version. Native build and package stages also clean
temporary output by default; deliberate Keep flags retain caches/stages when explicitly requested.

## Final verification after workspace consolidation

All builds below reused Builds/UE5.3, sequentially replacing engine binaries. The reference SDK/host
and both single Editor modules AlphaAIEditor/BetaAIEditor compiled on every installed engine below.
Per-engine logs: Reports/single-project-build-VERSION.log. Compiler deprecation warnings are retained
in those logs; the zero-warning numbers below refer to automation test results, not compiler output.

| Installed engine | Build | Actual runtime validation |
| --- | --- | --- |
| 4.27.2 | Passed | 2 support registry/activation tests passed |
| 5.2.1 | Passed | 2 support registry/activation tests passed |
| 5.3.2 | Passed | 8 native Blueprint/Python/MCP/world/Niagara/support/embedded-copy tests passed |
| 5.4.4 | Passed | 2 support registry/activation tests passed |
| 5.5.4 | Passed | 2 support registry/activation tests passed |
| 5.6.1 | Passed | 2 support registry/activation tests passed |
| 5.7.4 | Passed | 2 support registry/activation tests passed |
| 5.8.3 | Passed | 2 support registry/activation tests passed |
| 5.0 / 5.1 | Not installed | Uncompiled/unverified |

Reports/UE5.3-SingleProject-Final/index.json has eight successes, zero warnings/failures after the
final return to UE 5.3. Reports/UE53-SingleProject-NoNiagara and -NoNiagara-NoPython each have six
successes and zero failures. These are explicit configurations of the same project, not copies.
The final MCP flags confirm real native transport/stdio, asset inspection, Blueprint editing/compile,
actor editing/task persistence, Niagara stack editing and embedded Python. Earlier rendered map and
Niagara checks are recorded separately above. No full-tool runtime validation on other engines or
real provider generation is claimed for this task.

Reports/WorldSupportBuildVerification.json records the engine matrix, exact reference source hashes
and verification of both generated source manifests. The final project was restored to UE 5.3.2.
One .uproject remains in Builds; no Intermediate directory or validation editor process remains.
Builds now contains about 0.60 GiB versus 110.51 GiB on the user's screenshot. The volume's total free
space also reflects concurrent activity, so its full increase is not attributed to this cleanup.
Content and the retained project's Saved/conversations and Config were preserved.

Gitleaks 8.30.1 scanned all tracked/nonignored source files and both generated module source trees;
reports are Reports/Gitleaks-SingleProject-{source,AlphaAI,BetaAI}.json. Source-scan staging is removed
in finally. Native CTest remains 11/11 passed in world-native-final.log. PowerShell scripts parse,
whitespace checks pass, and mismatched engine installation/packaging requests are refused before
copying a target integration. No package or real product installation was made.

The official CyMCPSDK/CyUI source checkouts remain clean and were not modified. Source changes in
this repository remain uncommitted on CPPMCP; no push or new release archive was created.
