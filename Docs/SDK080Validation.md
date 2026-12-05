# CyMCPSDK 0.8.0 validation

Windows x64 and Linux x86_64 native hosts, plus Android ARM64 portable Core/CodeMode adapter. The application integration version remains 0.7.2.

## Source provenance

- CyMCPSDK 0.8.0: `ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5`.
- CyUI 1.3.0: `03efee03aaae4fc21321db2ef2808c2301107070`.
- QuickJS-NG 0.18.0: pinned `d7215b0ad3fc2c562e8317fd9bca058fd4863804` sources, compiled statically.
- CyInsightLib 0.1.1: clean shared-runtime sources at `bc844721f2c1be0d037cc506be4f7d0d921329a4`.

Clean local SDK/CyUI clones were used; the original checkouts were left untouched by this migration. No upstream implementation was patched. The owning plugin contains the native libraries, documentation and complete applicable notices. The optional CLI remains a developer tool in `Reports/Tools`.

## Native and portable checks

| Configuration | Passed | Failed | Local evidence |
| --- | --- | --- | --- |
| Windows complete host, Code Mode and CyInsight compiled | 23 | 0 | `Reports/SDK080-Windows-build.log` |
| Windows complete host compiled without Code Mode or CyInsight | 21 | 0 | `Reports/SDK080-Host-Off.xml` |
| Windows portable adapter without Code Mode | 6 | 0 | `Reports/SDK080-Core-Off.xml` |
| Linux complete host, Code Mode and CyInsight compiled | 24 | 0 | `Reports/SDK080-Linux-tests.xml` |
| Android ARM64 portable adapter, Code Mode compiled | 7 | 0 | `Reports/SDK080-Android-tests.json` |

The complete Windows and Linux Code Mode suites passed in parallel with two workers. For the final rebuilt Windows host without Code Mode, a serial run passed 20 of 21 suites; the failed upstream local discovery probe (200 ms budget) then passed on its own. All 21 suites therefore passed across that run and its retry. Earlier four-worker Windows passes also passed, while a later run during simultaneous compilation hit timeouts in upstream discovery/MCP suites. Initial Linux CUDA/integration timing failures were rerun, followed by a successful complete suite. These attempts remain in the local logs and are not counted as successful runs.

Windows builds use MSVC and static libcurl 8.23.0. Linux uses GCC 13, static PIC libcurl 8.23.0, static PIC SDL3 3.4.2 and system OpenSSL 3. The pre-existing SDL archive was not PIC; it was rebuilt from the same version's sources. WSL links and test binaries were moved to a native temporary filesystem to avoid mapped-volume page-fault delays. Final source objects were rebuilt, the same CMake link arguments were used, and the project's native install/staging logic produced the shipped libraries. The installed ELF requires glibc 2.38+; exact hashes and dependencies are recorded in `Versions_Linux.json` and the local ELF reports.

Android was cross-compiled with NDK 27.2 for ARM64/API 26 and executed on the already connected Android device. It validates the portable adapter and SDK, not an Android Unreal Editor or a complete game build. The Windows/Linux Editor host remains excluded from Android Runtime modules.

The added native tests cover five/six bootstrap definitions, complete category counts and exact-category search, schema preservation, live catalogue updates, native grep/context/pagination with a single execution, private result ownership, lazy readable documentation and non-readable CyDoc/PDF links, single and chained API calls, JavaScript failure after a mutation without retry/rollback, concurrent VMs and cooperative cancellation. Real HTTP and stdio clients exercise the native service. A test application owns one capture shared with the host DLL and SDK, checking static trace sites and absence of arguments, scripts, links and results. Object/type paths are also checked not to retain anonymous file tasks.

## Unreal Editor

The reference bridge and the two isolated generated Editor modules are validated in the existing `Builds/UE5.3` project. Their C++/Python identities, settings, connections and task storage remain separate. The original project descriptor is restored after compiler checks, and temporary runtime options/profiles are restored after tests.

UE 5.3.2 runtime checks passed: 19 regression tests, 6 coverage tests with Unreal Python disabled, the embedded Code Mode chain test, and the rendered official Chat Lab round trip (streaming, discovery, permission refusal, actor editing and cancellation). Evidence: `Reports/SDK080-UE53-Regression`, `Reports/SDK080-UE53-NoPython`, `Reports/SDK080-UE53-CodeMode` and `Reports/SDK080-UE53-Chat`.

The native bridge now scopes Windows DLL lookup to the owning library directory so the shared CyInsight runtime can load; developer tools stage that same runtime beside their executables. Earlier attempts exposed those loader omissions and the older stdio test client's direct-call assumption; both are fixed. Unreal's unrelated trace control connection errors were eliminated by disabling its auto-start/trace worker for validation, without suppressing business error logs. A subsequent legacy MCP/Niagara runner wall-time timeout passed on the next idle run. Failed attempts remain in the local logs.

Compiler matrix: `Reports/SDK080-Matrix.json`. All eight installed engines compiled the reference plugin and both isolated generated Editor modules using the same validation project. UE 5.3 is restored last.

| Unreal version | Compiler result |
| --- | --- |
| 4.27.2 | passed |
| 5.2.1 | passed |
| 5.3.2 | passed |
| 5.4.4 | passed |
| 5.5.4 | passed |
| 5.6.1 | passed |
| 5.7.4 | passed |
| 5.8.3 | passed |

Compiler output includes existing deprecation and optional-plugin dependency warnings in the generated test products; no warning-free build is claimed.

UE 5.0 and 5.1 are not installed. Linux Unreal Editor modules, desktop clipboard/dialogs and an Android Unreal game build were not validated by these portable/native checks.

## Documentation and secrets

The CyDoc check rebuilt 44 pages across English and French and preserved all 377 legacy anchors. Nine reader checks passed via `file://`, with 21 local resources and no external requests. The README/help check verified 121 local links. Agent documentation is shipped separately and is explicitly registered only when the index is enabled.

Gitleaks found no secrets in the final source snapshot (279 files), staged diff or Git history. Reports are recorded under `Reports/SDK080-Gitleaks*`. No package scan or release archive is claimed. No user credentials, Saved profiles or connection descriptors are included in source snapshots.

No release archive or publication is implied by these local checks. See [SDK080.md](SDK080.md) for configuration and usage.