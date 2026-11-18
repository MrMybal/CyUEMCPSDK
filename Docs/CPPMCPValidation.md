# CPPMCP validation — 2026-11-18

Branch: `CPPMCP`. SDK/plugin: 0.2.0. Official CyMCPSDK: 0.5.6; CyUI: 1.2.0.
Backup commit: `8d10f1a`. Changes remain local; nothing was pushed or published.

## Compilation

Fresh builds and final incremental builds of the changed adapters succeeded using Scripts/Build.ps1.
Every build carries the same final native SDK/CyUI DLL through the versioned C ABI.

| Engine installed | Win64 Editor compilation | Native UI/MCP execution in this migration |
| --- | --- | --- |
| 4.27.2 | Passed | Not run |
| 5.2.1 | Passed | Not run |
| 5.3.2 | Passed | Passed |
| 5.4.4 | Passed | Not run |
| 5.5.4 | Passed | Not run |
| 5.6.1 | Passed | Not run |
| 5.7.4 | Passed | Not run |
| 5.8.3 | Passed | Not run |
| 5.0 / 5.1 | Not installed; uncompiled | Not run |

No Linux/macOS, packaged-game, other engine patch/build ID or clean-machine installation validation is claimed.
The native DLL uses the Microsoft Visual C++ 2015–2022 runtime, including MSVCP140_ATOMIC_WAIT.

## Native tests

All **10 CTest groups passed**: host integration plus upstream Core, CUDA-runtime fixtures,
MCP transport, integration, providers, discovery, extensions, conversations and ChatUI.
These are test groups, not a count of individual assertions.

The host test covers real authenticated MCP HTTP, schema rejection, default-denied/enabled mutations,
explicit legacy file-annotation migration, private imports/exports and cleanup preserving originals/results,
anonymous-task cleanup, capture cleanup after worker exit, invalid credential-field rejection before saving,
two independent ImGui/CyUI contexts with dynamic font geometry, and independent streamed conversations
over an actual HTTP fixture. Upstream provider fixtures do not establish live account compatibility.

## Unreal execution

`CyUEMCP.Assistant.NativeCyUI` passed on UE 5.3, including a final run with the delivered runtime.
Two native Slate/CyUI views produced geometry, preserved independent drafts and survived closing the other view.
Native screenshots were generated and visually inspected; the tab strip was corrected after the first inspection.

After the user's explicit approval, **one live Codex message** was sent through the native composer.
`CyUEMCP.Assistant.LiveConversation` passed: the native transcript rendered `CYUE_CPP_NATIVE_CHAT_OK`
and displayed the resolved model `gpt-6.2-sol`. No additional paid conversation was used for later checks.

The external editor check passed against the final UE 5.3 build, through both direct MCP HTTP and the
bundled C++ stdio relay: editor context, selection, invalid-parameter rejection, mutation refusal,
task-owned selection export, persistent export and temporary-file cleanup.
The actual actor-label handler still uses its original FScopedTransaction and does not save the map;
a successful rename/Undo was not exercised in this migration.

The assistant does not link, install or launch a Python runtime or CEF. Binary dependency inspection
shows Windows/Visual C++ libraries. Stock Unreal's own PythonScriptPlugin still initialized in the
editor despite attempted test-project/command-line disabling; a wholly Python-free editor process
is therefore not claimed. That engine plugin is independent of this assistant's implementation.

## Delivery

Eight plugin-folder ZIPs were generated under `dist/CPPMCP-0.2.0-20261118`, one per compiled engine.
Packages contain the native DLL, stdio relay, official provider catalogue, Unreal sources/binaries,
complete root SDK/CyMCPSDK/CyUI/third-party licenses and a SHA-256 inventory.
Source/runtime hashes are checked against the built payload before packaging.
Old Python/CEF resources, runtime ZIPs, debug symbols, user settings, accounts, histories and weights are excluded.
Rebuilding the native runtime uses this repository's Native directory and the official upstream checkouts;
the installed plugin itself uses its bundled binaries, without requiring those checkout paths.

Local evidence: Reports/native-build.log, Reports/ue-build-final.log, Reports/UE53-Delivery/index.json,
Reports/UE53-Live/index.json and Reports/editor-mcp-delivery-5.3.json. Reports and generated builds/ZIPs
are private local artifacts, not committed source or published releases.

## Remaining limits

Only Codex received a live account test. Other providers, Claude filesystem-policy changes, real local
model inference/GPU use and full attachment codec coverage were not live-tested in this migration.
Native image/text preview and attachment export are implemented; the former browser audio/video
playback and 3D viewer are not ported. A preview does not imply model perception.
Embedded Unreal tool calls are enabled only for transports wired to a host Registry; no live agent-driven
Unreal edit is claimed merely because external MCP and provider fixtures passed.
Existing external clients must migrate from the previous job/session API to the native SDK/MCP/task contract.
