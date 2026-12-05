# SDK workspace validation — 0.2.2

> Historical validation record. For the current CyMCPSDK 0.8.0 integration, see [SDK080Validation.md](SDK080Validation.md).

For the current SDK 0.7.5 update, see [Linux Editor](LinuxEditor.md), [Compatibility](Compatibility.md)
and `Reports/SDK075-Validation.json`. Windows/Linux native tests and Windows Unreal validation are
recorded separately; the actual Linux Unreal Editor and its desktop dialogs/clipboard remain untested.
The following notes describe the earlier 0.2.2 validation.

Local validation on Windows x64, 2026-11-19, branch `CPPMCP`. These changes follow backup
commit `88a2ebb`. They have not been published or pushed.

## CyAnnota compact layout correction

The later `image.cyannota.zip` contains two image tabs and four corrections. The entire package was
read with the CyAnnota inspector, including both originals, annotated images and the two cutouts:

- Tab 1 / #1 (`b57e2d8b-fa25-40ff-bd41-3ecfd8bfd87b`): capture moved from the extra footer to the
  SDK status row, immediately left of the Settings gear.
- Tab 1 / #2 (`daae5d27-87ea-4e5d-a864-52a51a7f80c8`): actual Assistant/SDK versions centered in that row.
- Tab 1 / #3 (`f505228a-6c97-4cf7-b975-e6e79b0c3b10`): extra chat footer/bottom strip removed.
- Tab 2 / #1 (`c9608362-c5c7-4e76-8db5-7cbbf2b5057d`): footer removed from Providers as well.

These are Unreal host changes in Native/ui.cpp; no upstream SDK/CyUI checkout was edited. SDK page
height is no longer reduced. Version text uses an explicit panel clip so it remains visible after
the Markdown composer has drawn. The capture surface has only the icon's dimensions; Providers,
Logs and Help show neither host control. The native integration test now clicks the actual button
using mouse input instead of directly posting a capture command.

All 11 native CTest groups passed after the layout changes (`Reports/native-annotated-layout-build.log`).
The compact UE 5.3 fixture uses 920×680 client windows, matching the supplied screenshots.
It runs in `Builds/AnnotatedLayout/UE5.3` to preserve the user's already-open original demo and its data.
The initial test scenario left the SDK's modal image viewer open before a second capture, then depended
on that viewer's texture being present before opening the Blueprint. The scenario was reordered so
both capture clicks precede the modal preview. Earlier timed-out reports are retained separately.
The mouse automation also restores Slate keyboard focus and performs hover, press and release on
separate frames after changing windows. The checked editor run passed both tests: one success,
one success with the engine's duplicate Blueprint `[R]` shortcut warning, zero failures.
Report: `Reports/UE53-AnnotatedLayout-Checked/index.json`. Captures in
`Builds/AnnotatedLayout/UE5.3/Saved` were inspected at the supplied compact size: centered versions
remain visible after Markdown, the icon is before Settings, and Providers has no host footer.
The actual status-row control captured the Level Editor and Blueprint Event Graph; the captured
viewport image was sent to the SDK's local demo and opened in its original image viewer.
No paid AI generation was run for this correction.

The corrected sources were compiled for UE 4.27.2, 5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1, 5.7.4 and 5.8.3.
The UE 5.3 build uses the isolated BuildRoot above; other versions use their existing Builds folders.
Logs: `Reports/ue53-annotated-layout-build.log` and `Reports/ue-annotated-layout-other-builds.log`.
Only UE 5.3 received the runtime UI checks; 5.0/5.1 remain unavailable.

The eight corrected archives are under `dist/CPPMCP-0.2.2-AnnotatedLayout`; the original archives were
preserved. Every actual ZIP payload entry passed its SHA-256 inventory check, including required
licenses, SDK documentation, native runtime and source provenance. They contain 71 payload files plus
validation.json each. Hashes/results: `Reports/AnnotatedLayoutPackages.json`.
Gitleaks 8.30.1 found zero leaks in all 12 commits, the complete current source snapshot and the full
UE 5.3 package stage. Reports: `Reports/Gitleaks-AnnotatedLayout-0185c613907c4051a83eda521dbc5d00`.
Changes and packages remain local, with no new commit, push or publication.

The original workspace validation below documents the earlier 0.2.2 integration; its package paths
are historical and do not include the later CyAnnota layout adjustment.

## Consumed implementation

- CyMCPSDK 0.5.6, revision `0545a80afa7bca5b9a20997d868fbf72c1a19840`.
- CyUI 1.2.0 with DocumentViews/DocumentIO. SDK Chat Lab App and workspace templates are compiled
  directly from that checkout. No upstream SDK files were changed.
- Assistant 0.2.2. `Resources/Native/Versions.json` records the SDK revision and six UI source hashes.
- The old custom provider/settings/media implementation and its Assimp dependency were removed.

## Native runtime

`Scripts/BuildNative.ps1` completed and all **11 CTest groups passed**, including the SDK's actual
workspace tests compiled from `tests/chat_workspace_tests.cpp` and the Unreal C ABI integration test.
The local log is `Reports/native-workspace-build-final.log`.

The host fixture exercises authenticated MCP, task ownership, mutation gating, isolated contexts,
image texture uploads, real SDK Providers/Logs drawing, two streamed HTTP fixture conversations,
capture cleanup, and a real HTTP 400 refusal. It requires the original provider explanation to remain
in both the view state and the failed transcript row. The HTTP service is a local deterministic fixture;
this is not a paid Codex account conversation.

## Unreal 5.3.2 runtime

The actual editor ran `CyUEMCP.Assistant.SDKWorkspace` and `CyUEMCP.Assistant.NativeCyUI` with
the staged native DLL. Both succeeded: **one success, one success with a warning, zero failures**.
The warning is Unreal's duplicate Blueprint default shortcut `[R]`, emitted when the actual Blueprint
editor module registers its commands.

Evidence: `Reports/UE53-SDKWorkspace-Final/index.json` and its adjacent editor log.
The tests exercise real SDK discovery without generation, the Providers/Logs screens, SDK Markdown,
independent drafts, the actual composer Enter input, a captured image sent to the SDK local demo,
the SDK image viewer, the actual visible Level Editor viewport and an actual Blueprint Event Graph.
The Blueprint is a transient in-memory fixture under `/Temp`; no project Content asset is saved or deleted.

The generated project's `Saved` folder contains the inspected captures:

- `CyUI-SDK-Providers.png`: SDK provider cards and installation/model/permission sections.
- `CyUI-SDK-Chat.png`, `CyUI-SDK-Logs.png`: original SDK conversation and diagnostics screens.
- `CyUI-Capture-LevelEditor.png`: actual viewport window, including visible editor panels.
- `CyUI-Capture-Blueprint.png`: actual Blueprint window with Event Graph selected.
- `CyUI-SDK-Capture-Attachment.png`, `CyUI-SDK-Image-Zoom.png`: capture in the SDK transcript/viewer.
- `CyUI-SDK-Blueprint-Draft.png`: Blueprint capture staged in the SDK composer.

## Manual reproduction and limits

Launch `Builds/UE5.3/Lancer-Demo.cmd`. This project's own Editor module opens the assistant and
provides **Window → CyUI Assistant Demo**. The module source is tracked under `Examples/CyUEHostDemo`,
so rebuilding the generated project preserves its entry point. It sends no message automatically.
The final UE 5.3 test launch also used `-CyAssistantDemo`; its editor log confirms that this actual
entry point opened the assistant, and both automation tests passed during that launch.
Select **Demo / Markdown (no AI)** in Providers for an account-free test. Activate an Unreal editor,
return to the chat and use the image icon at the bottom right to stage its screenshot.

No new paid AI generation was run for this update. A local demo, a detected CLI, and a successful
connection do not prove that a real account accepts a particular model. The older successful account
test used a different Codex executable from the user's ordinary launcher. This validation does not
claim that the user's current CLI/account/model combination now generates successfully; SDK errors
are preserved for diagnosis, and no model is silently substituted.

Runtime checks here are for UE 5.3.2. Other Unreal toolkits, provider accounts, operating systems and
media formats beyond the current upstream SDK implementation are not covered by these results.
UE 5.0 and 5.1 are not installed and remain uncompiled/unverified.

## Compilations and local packages

`Scripts/Build.ps1 -SkipNative` completed for all eight installed supported engines, using the same
staged native runtime: **4.27.2, 5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1, 5.7.4 and 5.8.3**.
UE 5.3 was validated before the other versions were built. The log is `Reports/ue-workspace-all-build.log`;
individual UBT/build logs are retained in Reports. Other versions were compiled, not runtime UI tested.
Newer engines emit deprecation warnings for the still-supported PNG compression API.

Eight separate ZIPs were generated by `Scripts/PackageRelease.ps1` under
`dist/CPPMCP-0.2.2-SDKWorkspace-Final`. Each archive has **71 payload files plus validation.json** and is
approximately 4.53–4.56 MB. The bytes of every actual ZIP entry were hashed and compared to its inventory;
all eight passed. The source/compiled-file and native-runtime hashes also passed the packager's checks.
Each contains its version-specific Unreal DLLs, the native runtime, the SDK manual, source provenance,
and full SDK/CyUI/miniz/component notices. No Python, CEF, retired Assimp preview, provider credentials,
profiles, model weights, editor connection file or debug PDB is included. Per-archive SHA-256 values and
verification results are retained in `Reports/SDKWorkspacePackages.json`.

Gitleaks **8.30.1** found **zero leaks** in all 12 Git commits and a snapshot of all current tracked and
non-ignored untracked source files. Ignored project/user state was not put into the source snapshot.
The complete UE 5.3 package staging folder, including the bundled SDK manual, also passed its scan.
Reports: `Reports/Gitleaks-SDKWorkspace-77b8f10669834230a39adcd434e2e45a`.
Archives and changes remain local; no release was uploaded and no Git commit/push was made for this update.
