# CPPMCP validation — 2026-11-18

This is the historical 0.2.1 record. Current interface/capture validation is in
[SDKWorkspaceValidation.md](SDKWorkspaceValidation.md). Its earlier live test does not validate
the ordinary desktop launch: Codex Desktop and the npm CLI were different executable versions.

Branch: `CPPMCP`. SDK/plugin: 0.2.1. Official CyMCPSDK: 0.5.6; CyUI: 1.2.0; Assimp: 6.0.2.
Initial backup: `8d10f1a`; native-migration backup before media work: `2375cef`.
Changes remain local; nothing was pushed or published.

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

All **11 CTest groups passed**: native previews, host integration plus upstream Core, CUDA-runtime fixtures,
MCP transport, integration, providers, discovery, extensions, conversations and ChatUI.
These are test groups, not a count of individual assertions.

The host test covers real authenticated MCP HTTP, schema rejection, default-denied/enabled mutations,
explicit legacy file-annotation migration, private imports/exports and cleanup preserving originals/results,
anonymous-task cleanup, capture cleanup after worker exit, invalid credential-field rejection before saving,
two independent ImGui/CyUI contexts with dynamic font geometry, and independent streamed conversations
over an actual HTTP fixture. Upstream provider fixtures do not establish live account compatibility.

The new preview group uses actual D3D11 rendering for OBJ, STL and a self-contained textured GLB,
checks different pixels after camera/lighting changes, and rejects malformed GLB, external resource
URIs and a renamed remote playlist. It generates and decodes a real H.264 MP4, checks the paused
first frame, advancing texture/clock, pause and seek. Generated WAV playback checks duration,
muting, volume and pause/seek. The host test also passes real GLB/video textures and controls
through two independent CyUI C ABI views and checks preview-close isolation. No test downloads
sample assets or invokes Python, a browser, FFmpeg or a provider account for media validation.

## Unreal execution

`CyUEMCP.Assistant.NativeCyUI` passed on UE 5.3, including a final run with the delivered runtime.
Two native Slate/CyUI views produced geometry, preserved independent drafts and survived closing the other view.
Native screenshots were generated and visually inspected; the tab strip was corrected after the first inspection.

`CyUEMCP.Assistant.MediaPreviews` also passed on UE 5.3 with the final 0.2.1 runtime, followed by
the offline NativeCyUI regression test: 2 succeeded, 0 warnings, 0 failures. It checks WAV playback
and volume, textured GLB geometry/camera/light changes, MP4 first frame and advancing Slate
texture/clock, paused seeking, the existing image preview and independent host lifetimes.
Audio, video and 3D screenshots were visually inspected. Texture sampling was corrected to sRGB
so Slate does not apply output gamma twice to decoded frames. These tests use muted playback;
physical speaker output and lip sync with an audio/video source were not evaluated.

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

Eight plugin-folder ZIPs were generated under `dist/CPPMCP-0.2.1-20261118`, one per compiled engine.
Packages contain the native DLL, stdio relay, official provider catalogue, Unreal sources/binaries,
complete root SDK/CyMCPSDK/CyUI/Assimp/third-party licenses and a SHA-256 inventory.
Source/runtime hashes are checked against the built payload before packaging.
Old Python/CEF resources, runtime ZIPs, debug symbols, user settings, accounts, histories and weights are excluded.
Rebuilding the native runtime uses this repository's Native directory and the official upstream checkouts;
the installed plugin itself uses its bundled binaries, without requiring those checkout paths.

Local evidence: Reports/native-build.log, Reports/ue-build-final.log, Reports/UE53-Delivery/index.json,
Reports/UE53-Live/index.json and Reports/editor-mcp-delivery-5.3.json. Reports and generated builds/ZIPs
are private local artifacts, not committed source or published releases.
Media evidence: Reports/native-media-build.log, Reports/ue-media53-build.log,
Reports/ue-media-all-build.log and Reports/UE53-Media-Final/index.json. The visually reviewed
captures are under Builds/UE5.3/Saved/CyUI-{Audio,Video,3D,3D-Orbit}.png.

## Remaining limits

Only Codex received a live account test. Other providers, Claude filesystem-policy changes, real local
model inference/GPU use and full attachment codec coverage were not live-tested in this migration.
Native image/text preview, attachment export, audio/video playback and static GLB/OBJ/STL viewing
are implemented. Only generated PCM WAV and H.264 MP4 were exercised as media codecs; other
containers/codecs and Windows N without Media Foundation remain untested. No Linux/macOS,
animation playback or full glTF PBR coverage is claimed. A preview does not imply model perception;
SDK-unsupported picked/dropped formats remain explicitly local previews. See NativePreviews.md.
Embedded Unreal tool calls are enabled only for transports wired to a host Registry; no live agent-driven
Unreal edit is claimed merely because external MCP and provider fixtures passed.
Existing external clients must migrate from the previous job/session API to the native SDK/MCP/task contract.
