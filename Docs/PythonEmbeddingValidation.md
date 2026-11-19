# Python bridge and native Editor embedding — 0.2.3

Local Windows x64 work on branch CPPMCP, 2026-11-19. No upstream CyMCPSDK/CyUI source was changed.
The native SDK/UI revision remains recorded by Resources/Native/Versions.json.

## Implemented boundaries

- The optional Python executor lives entirely in the Editor bridge. The reference Runtime core
  remains free of Editor/Python dependencies; generated integrations combine host code into one
  owning Editor module. No Python executable, venv, pip package or engine Python binary is shipped.
- Real scripts use Unreal's interpreter on its game thread, with the existing mutation gate.
  Python is full trusted editor code, with script-controlled save/Undo and no hard interruption.
- Native UFUNCTION helpers extend unreal and reuse the owning registry. Per-call globals and task
  metadata are separate; engine Python/imported modules remain shared.
- Generated modules have distinct public/reflected C++ and Python names, API exports, native DLL
  filenames/handles, endpoints, credentials, storage, histories/tasks and connection files.
  A neutral assistant-window tag prevents another integration's assistant being treated as an editor
  capture target. No standalone global assistant menu is registered.

## Native tests and UE 5.3 runtime

All 11 CTest groups passed after native 0.2.3 staging; log: Reports/native-python-bridge-build.log.
The real SDK/MCP editor-check executable was rebuilt after adding Python coverage.

Reports/UE53-Python-Verified/index.json records **four passed tests, zero failures**:

- NativeCyUI: actual native geometry and independent drafts.
- Python.Bridge: multiline source, Unicode parameters, structured/scalar results, captured output,
  actual traceback, namespace separation, recursion refusal and mutation refusal. It changes the
  label of an actual transient actor through Unreal Python and restores fixture state afterward.
- Python.EmbeddedCopies: AlphaAIEditor and BetaAIEditor coexist in one project and one translation
  unit includes both public APIs. Separate native images/services, ports/tokens, registries, permissions,
  task context and reflected Python classes are checked. Both assistant factories are constructed.
- Python.MCPRoundTrip: a separate native process calls the authenticated live MCP endpoint, uses the
  existing native stdio relay, executes real embedded Python and checks task export/cleanup.
  Its nonsecret report is Builds/EmbeddedVerified/UE5.3/Saved/CyPythonMCP.json.

Reports/UE53-Python-Disabled/index.json records **three passed tests, zero failures** with the engine
launched using DisablePython: Python status/execution report unavailability honestly while native
registry operations, both embedded modules and CyUI remain available. This verifies the disabled
interpreter path, not an engine build with the Python plugin physically removed.

Development test code is omitted from generated production modules, avoiding duplicate automation
registrations when copies coexist. Expected-error matching in the reference test accounts for the
engine's multi-line Python traceback. Earlier diagnostic reports are preserved; the current tool
supports JSON scalar results through an object envelope.

The final delivery run is Reports/UE53-Module-Release/index.json: **four successes plus one success
with a warning, zero failures**. It includes the SDK workspace workflow: actual image attachments,
viewport/Blueprint capture clicks and the original SDK image viewer. The warning is the engine's
duplicate Blueprint shortcut [R]. Mouse automation positions the Slate cursor before a capture click.
Removing development tests from generated modules eliminates cross-copy automation registrations.

## Compiled artifacts

The reference and both generated single Editor modules were compiled together for all eight installed
targets: UE 4.27.2, 5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1, 5.7.4 and 5.8.3. Build roots are
Builds/EmbeddingRelease/UEVERSION. Reports/build-VERSION.log records the final builds; earlier
Reports/embedded-ubt-VERSION.log also records the fresh two-module fixture builds. UE 4.27 omits the
interpreter path because that older public Python interface does not expose it. Only UE 5.3 received
runtime automation; compiling another version is not a runtime verification.

Eight reference ZIPs are in dist/CPPMCP-0.2.3-PythonEditor and eight embedded example ZIPs in
dist/CPPMCP-0.2.3-EmbeddedEditor. Each embedded ZIP contains two independent owning plugins with exactly
one Editor module each and no CyUEMCPSDK/CyUEMCP plugin dependency. Every actual ZIP payload entry was
hashed and compared against its inventory. The reference packages have 75 payload files, embedded
pairs 122; required notices, renamed native libraries, client config writers and Editor descriptors
were checked in the archives. No Python runtime/script payload, CEF, model weights, credentials,
connection files, profiles or debug PDBs are distributed. Reports/PythonEditorPackages.json records
the sixteen archive hashes/results.

The native imports of the generated UE 5.3 module were inspected: it imports Unreal/system DLLs,
without a Python DLL, another SDK module or another generated module. Python uses the engine module's
public interface dynamically. Reimport/duplicate-prefix rejection was checked to leave the existing
descriptor unchanged. This record documents validation before the source commit; distribution
archives remain local and have not been published.

Gitleaks 8.30.1 found zero leaks across all 12 Git commits, the full prospective source snapshot,
the reference UE 5.3 package stage and the embedded-pair UE 5.3 package stage. Reports:
Reports/Gitleaks-PythonEditor-41a2a697c601435aa8dde365175d5a49. Ignored private project/user state
was not included in the source snapshot or delivery ZIPs.

No paid model conversation was used. These checks prove editor/MCP/Python behavior, not that a
particular external CLI/account/model accepts generation. Actual product-specific CyToolsCore
operations have not been migrated without their source projects.

## Reproduction

~~~powershell
./Scripts/BuildNative.ps1
./Scripts/BuildEmbeddedDemo.ps1 -EngineRoot G:/UnrealEngine -Version 5.3 -BuildRoot ./Builds/EmbeddingFresh
~~~

Run the Editor automation suites with CyUEEditorCheckPath pointing to Builds/Native/Release/CyUEEditorCheck.exe.
Use a fresh BuildRoot for an immutable fixture. EmbedEditor refuses to overwrite existing generated
trees or reuse prefixes/module names in sibling plugins. Existing descriptors are backed up before
generation and target product code/license remain preserved.

Python API coverage depends on the engine/plugins, not every internal C++ engine method. New native
BlueprintCallable functions can extend it without engine-source edits. Only installed Windows targets
are compiled; UE 5.0/5.1 and other operating systems are unverified.
