# Validation — 0.1.5

For current native validation with CyMCPSDK 0.7.0, read [SDK070.md](SDK070.md#validation-locale).
The initial migration checks are recorded in [CPPMCPValidation.md](CPPMCPValidation.md).
The 0.1.x evidence below describes the previous implementation.

Run `Runtime/python/Scripts/python -m pytest Tests -q` after setup and installation
of pytest. The 26 automated tests cover bridge contracts, provider fixtures, profiles,
permissions, multiple conversations and task ownership.

Windows Editor builds were checked on Unreal 5.3 through 5.8. Native browser,
conversation, multiple-conversation and unified-settings automation was executed
on 5.3 and 5.8. Reproduce builds with:

```powershell
./Scripts/Build.ps1 -EngineRoot C:/UnrealEngines
```

Real conversation checks covered Codex, Claude, Antigravity and an isolated Ollama
instance. OpenCode was unavailable; Claude API and OpenRouter were tested with
protocol fixtures and missing-configuration checks, not live paid API calls.
Local inference uses existing separately licensed weights. No Linux/macOS Editor
validation is claimed. Embedded Unreal tool wiring remains a separate integration
from external MCP access. Local reports are generated under Reports/ and are not
included in source distributions.

## 0.1.6 preview — UE 5.3

- 28 Python tests pass, including owned policy changes without session replacement
  and contextual asset references passed as metadata rather than file imports.
- Live Codex App Server: one native conversation rejects a write in read-only,
  writes in workspace-write, then rejects again after restoring read-only.
- Web smoke checks include the capture action, native screenshot chip and separate
  reference/file payloads in addition to Markdown/media regressions.
- UE 5.3 compilation and ContextAttachments / UnifiedSettings automation pass.
  Native checks cover separate tasks for two host views, real Content Browser asset
  drag-operation handling, a real viewport PNG, isolated drafts, settings navigation
  and preservation of the other view on closure. The version footer is visible.
- New native features were not compiled or executed on UE 5.4–5.8 yet.

## 0.1.7 — offline assistant runtime, UE 5.3

- 28 existing Python provider/native-contract tests passed. The 10 Windows bootstrap
  tests cover check-without-extraction, exact portable Python/dependencies, reuse from
  another plugin copy, real plugin-local installation, concurrent installation,
  cancellation before/during extraction, checksum/path rejection and repair without
  replacing an existing installation.
- UE 5.3 Win64 Editor compilation passed. Native OfflineRuntimeSetup automation passed
  with no warnings/errors: missing-runtime check, Shared default, explicit install,
  verification/reuse, browser initialization and a real SDK session using the packaged
  companion. Test storage is isolated under the example project's Saved directory;
  no production shared installation was created by this automation.
- Bundle: 35,268,936 compressed bytes; 82,516,219 extracted bytes; 1,948 files inside
  one archive. Python 3.13.16, CyToolsCore 0.10.0 and exact dependencies are recorded
  in bundle.json. Archive/inventory hashes, component licenses and absence of machine
  direct_url metadata / bytecode caches were checked.
- First-use setup supplies progress, Later/cancellation and Settings > Runtime.
  New native screenshots are local Saved artifacts, not repository/package content.
- This change was not built/run on UE 5.4–5.8 or non-Windows platforms. It supplies a
  reference integration; existing user plugins were not migrated by this validation.

## 0.1.8 — MIT distributions and integration notices

Core 0.10.1 and companion 0.1.8 wheels/sdists contain the full MIT text and
License-Expression: MIT metadata. The rebuilt offline archive includes both MIT
notices, exact dependency versions and verified file/archive inventories.
The reference plugins include root LICENCES folders; build/install scripts and
BuildPlugin filters preserve them. Integration guides require the same in target plugins.

Validation: 135 Core tests and 38 companion tests passed, including 10 Windows offline
bootstrap tests. The final archive's install/import/reuse path was checked again.
Core scaffold delivery checks verify the generated Tool paths after adding its MIT notice.
No C++ or UI changes are included; prior engine build/UI evidence above remains applicable,
without claiming new compilations for UE 5.3–5.8 in this licensing update.


## 0.1.9 — UE4 and UE5 release packages

- Fresh Win64 Editor builds and actual MCP round trips passed on UE 4.27.2,
  5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1, 5.7.4 and 5.8.3. Checks covered native
  operation discovery/execution, write refusal and generated-file cleanup on FinishTask.
- Native OfflineRuntimeSetup automation passed on UE 4.27, 5.3 and 5.8: explicit
  isolated installation, shared runtime reuse, browser initialization and a real SDK session.
  No paid provider conversation or local model inference was run for this release.
- 38 companion/bootstrap tests and 5 release-installer tests passed. Installer tests
  cover binary selection, existing-plugin refusal, bad hashes, path traversal,
  unlisted payloads and refusing a source-only engine. The web regression script passed.
- UE4 and UE5 archives share sources/resources within each download and keep separate
  binary sets per engine. DLL diagnostics use mapped source paths; PDBs, host builds
  and project/user settings are not included. The optional companion remains 0.1.8.
- UE5.0/5.1 are source targets only: neither compilation nor runtime checks were possible
  without those engines installed. No binaries or validation are claimed for them.
  Linux/macOS and additional engine patch/build IDs remain untested.

See [Compatibility.md](Compatibility.md). The release ZIPs contain a sanitized
`validation.json` and a file inventory; reproduce packaging with Scripts/PackageRelease.py.


### Plugin-only ZIP layout correction

Release downloads now contain complete plugin folders ready to copy, without an outer
installer, Common/Binaries assembly layout or maintainer scripts. UE4.27 has the two
plugin folders at its ZIP root; UE5 has one folder per compiled minor version containing
both complete plugins. Native binaries and runtime payloads are unchanged. File hashes
are compared with the preceding validated packages before replacing the release downloads.


### Separate downloads per engine version

The grouped UE5 download is replaced by seven independent ZIPs, one for each compiled
version from UE5.2 to UE5.8. Every ZIP has both complete plugin folders at its root.
The UE4.27 download and all native/runtime payloads remain unchanged. Per-file hash
comparisons against the validated grouped archive verify the separated packages.
