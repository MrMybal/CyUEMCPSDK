# Native asset and Blueprint tools validation

Local Windows x64 validation on branch CPPMCP, 2026-11-19, after fd4846e.
The SDK/CyUI checkouts remain unchanged. No new AI account generation or paid provider test was run.

## UE 5.3.2 runtime

Reports/UE53-Graph-Release/index.json records four passed tests, zero warnings/failures:

- CyUEMCP.Blueprint.NativeTools searches the actual Engine asset registry, inspects Cube.Cube,
  discovers reflected functions, and modifies an actual in-memory Actor Blueprint under /Temp.
  It creates a member/function/getter/setter/call nodes, connects and disconnects pins, changes an
  input default, moves/deletes nodes and compiles. Unreal Undo/Redo restores position, replaced
  reciprocal connections and deleted nodes. Permission refusal, invalid IDs, incompatible pin types,
  pagination and explicit link replacement are checked. A deliberately broken executed call produces
  real compiler diagnostics; removing it restores a successful compile. Python calls the same native
  graph tool and its new variable is verified directly on the UBlueprint.
  A real AnimationGraphSchema derived from K2 is refused before node lookup/mutation.
- CyUEMCP.Python.Bridge retains the existing real embedded interpreter, errors/output and actor
  mutation checks; expected traceback logs are explicitly matched.
- CyUEMCP.Python.EmbeddedCopies loads AlphaAIEditor and BetaAIEditor simultaneously, with both
  reflected APIs included in one translation unit. Each copy exposes the new native tools. Alpha's
  C++ helper edits a real transient Blueprint; Beta's Python alias edits it through its own C++ tool.
  Their independent registries/endpoints/DLLs, write gates and Python names are verified.
- CyUEMCP.Python.MCPRoundTrip launches a separate native client against the authenticated live
  service. It inspects real assets, creates a variable/function/getter/call in a transient Blueprint,
  connects pins, reads the resulting graph and compiles. The edited Blueprint remains available
  after task cleanup. Embedded Python, the native stdio relay and owned task exports are also checked.

Nonsecret MCP evidence: Builds/GraphFinal/UE5.3/Saved/CyPythonMCP.json. It records
assetInspectionOverMcp, blueprintEditingOverMcp, blueprintSurvivesTaskCleanup,
embeddedPythonOverMcp and nativeStdioRelay. It contains no connection token.

Tests run in the actual UE 5.3 editor process with NullRHI. They exercise graph objects, transactions,
the compiler and transports; they are not a visual Blueprint editor or chat UI interaction test.
All modified Blueprint fixtures are transient /Temp objects, never saved into project Content.
Cleanup releases those fixtures and owned test files; it never deletes a project asset or resets the
user's transaction history. No existing product plugin was migrated by these tests.

## Native runtime and build boundaries

Scripts/BuildNative.ps1 passed all 11 CTest groups after the native MCP check executable was updated.
Log: Reports/native-graph-tools-build.log. The C ABI and upstream Chat Lab interface are unchanged.
The reference Runtime module acquires no Editor or Python dependency.

The reproducible fixture is generated with Scripts/BuildEmbeddedDemo.ps1 into Builds/GraphFinal.
It includes the reference SDK plus two separate owning plugins, each containing one renamed Editor
module with its own native runtime resources. Its native tools are included by Scripts/EmbedEditor.ps1;
development automation code is omitted from those production module copies.

Run Builds/GraphFinal/UE5.3/Lancer-Demo.cmd to open the current manual example. Earlier build roots
are preserved and are not silently upgraded while an editor may still be using them.

Reports/UE53-Graph-Release-NoPython/index.json records three passed tests, zero warnings/failures
with DisablePython: native asset/graph tools, bridge unavailability reporting and both embedded
copies. This verifies a disabled interpreter, not an engine installation with Python physically removed.

The final sources compile on all eight installed supported engines: 4.27.2, 5.2.1, 5.3.2, 5.4.4,
5.5.4, 5.6.1, 5.7.4 and 5.8.3. Each build includes the reference SDK plus AlphaAIEditor/BetaAIEditor.
UE 5.8 shared JSON keys required explicit conversion to FString. The final schema guard and key
conversion were recompiled on every version. Initial logs are Reports/graph-final-VERSION.log;
final incremental logs are Reports/graph-schema-VERSION.log (5.8's initial log is already final).
The builds retain existing PNG compression deprecation/toolchain warnings; those are not runtime
automation test failures. UE 5.0/5.1 are unavailable and remain uncompiled/unverified.

Reports/BlueprintBuildVerification.json records the actual engine patches and binary/source SHA-256
values. Every generated module file was checked against its embedding manifest (16 copies), and
each reference's new implementation matches the current source. The final fixture refresh touched
only manifest-verified generated test sources, never user plugins or integrated assets. Earlier logs
are preserved for diagnosis. Runtime checks of the new tools are limited to UE 5.3.2; other versions
were compiled. These changes are local and have not been committed, pushed or repackaged as releases.

Gitleaks 8.30.1 found zero leaks in the complete current tracked/nonignored source snapshot and in
both generated UE 5.3 Editor module source trees. Reports are under
Reports/Gitleaks-Blueprint-ab263cc56b954e40a7cb5ec94f102b88. User settings, connection credentials,
task state and other ignored editor data were excluded from the source snapshot.
