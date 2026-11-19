# Native CyUI previews — 0.2.1

Historical 0.2.1 implementation, retained in Git at `88a2ebb`. Version 0.2.2 follows the user's
request to embed the complete SDK interface unchanged and add only the Unreal capture control.
Its custom preview UI/backends have been retired. See [SDKWorkspace.md](SDKWorkspace.md) for current behavior.

Audio, video and 3D previews run inside the existing assistant's CyUI popup. They use no Python,
CEF, JavaScript, external browser or separate application. Image/text previews and saving attachments
remain available. Opening a preview does not autoplay or generate a provider request.

## Opening and controls

Use **Preview file**, drop files onto the assistant, or activate a transcript attachment card.
The composer's file picker also opens the first selected file. Use **Enlarge preview** to fill the
assistant, **Restore preview** to reduce it, and **Close preview** or Escape to stop and close it.
Only one preview is active in each host view. Another host view has independent playback/camera state.
Closing the owning conversation, replacing its unopened profile, or closing the host stops its player.

The CyUI player provides Play/Pause, position/duration, seeking, volume and Mute/Unmute. Video frames
retain their aspect ratio. Seeking while paused displays the new frame. Audio uses a compact player.
Opening another file stops the previous player. Closing releases the worker, decoder, GPU resources
and attachment payload asynchronously, without joining a decoder on Unreal's UI thread.

The CyUI 3D viewport provides left-drag orbit (Alt-left-drag also works), middle-drag pan and wheel
zoom. **Frame model** resets the camera. **Studio lights**, **Sunlight** and **Neutral** change the
lighting. English remains the default; the host registers French labels and preview errors.

## Formats and limits

| Preview | Implemented support |
| --- | --- |
| Audio/video | Container recognition for WAV, MP3, MP4/M4V/M4A, AAC, AVI, MOV, WMV/WMA, WebM, Ogg/OGA/Opus and FLAC; actual decoding depends on the installed Windows Media Foundation codecs. This is not a claim that every codec in those containers is available. |
| GLB | Static glTF 2 binary scenes, node transforms, vertex colors, base-color material/texture and embedded PNG/JPEG textures; simplified roughness/metallic lighting. |
| OBJ/STL | Static triangulated geometry with generated normals; vertex/material colors when present in the input. External OBJ MTL and texture files are not opened. |
| Existing image/text | WIC image preview with pan/zoom and read-only text resources; original attachment saving. |

The 3D viewer is a static inspector. It does not play skeletal/morph animations, implement the full
glTF PBR extension set, or import models into the Unreal asset database. Use a self-contained GLB
for textured models. External GLB resource URIs are rejected. Assimp receives a read-only in-memory
filesystem containing only the attachment; it cannot read adjacent files. The viewer exposes local
byte inputs rather than URL or playlist opening, and does not launch executables or change project assets. The media adapter checks
container signatures before giving an in-memory byte stream to the OS decoder.

Source attachments are limited to 32 MiB; models to 1,000,000 faces and 2,000,000 vertices.
Embedded image decoding is limited to 20 million pixels, with textures scaled to at most 2048 pixels
per side. The 3D framebuffer is bounded to 1280×1024, and video to 1280 pixels on its longest side.
Invalid, unavailable and over-limit content produces an error rather than silently truncating a model.
Windows Media Foundation is optional for chat/MCP/3D: a missing installation reports a media-preview
error. It is delay-loaded; Windows N without it has not been machine-tested.

## Attachments and model capability

Previewing is local. The official CyMCPSDK 0.5.6 file composer accepts PNG/JPEG/WebP/GIF, PDF,
WAV/MP3, TXT/Markdown/JSON and then applies the selected provider's capability validation.
Other picked/dropped files go into the owning chat's **Local previews (not sent to the model)** list
(up to 16 recent paths), avoiding an unsupported SDK attachment submission. Reopening such a path
requires that its original file still exist. An already open viewer retains immutable bytes, so cleanup
of a temporary input cannot invalidate its active decoder. The independent Preview file button does
not attach supported files to the composer either. Choose the composer's picker/drop to attach them.
Transcript cards can also preview portable resource results. A visible model/video is not evidence
that the provider can perceive it. No preview modifies provider permissions or sends account traffic.

## Build and verification

`Scripts/BuildNative.ps1` builds CyUI's existing Media/Viewport modules and this repository's host
adapter, then runs CTest. `native_previews` exercises actual D3D11 rendering and Media Foundation
audio/video playback. `unreal_native` exercises preview textures and isolation across the stable C ABI.
Fixtures are generated by our C++ test code, including H.264 MP4 encoding with the OS Sink Writer:

```powershell
./Builds/Native/Release/cyue_preview_tests.exe --export ./Reports/MediaFixtures
# Launch the isolated editor host with:
# -CyMediaFixtureDir=<absolute Reports/MediaFixtures path>
# -ExecCmds="Automation RunTests CyUEMCP.Assistant.MediaPreviews"
```

The Unreal automation validates real WAV playback/volume, textured GLB rendering/camera changes,
MP4 frame updates/pause/seek, preserved image preview and independent host lifetimes. Screenshots
are written as `CyUI-Audio.png`, `CyUI-Video.png`, `CyUI-3D.png` and `CyUI-3D-Orbit.png` under the
isolated host's Saved directory. Actual engine coverage and package evidence belong in
[CPPMCPValidation.md](CPPMCPValidation.md).

The host adapter follows Microsoft's Media Engine frame-server interfaces:
[byte-stream source](https://learn.microsoft.com/en-us/windows/win32/api/mfmediaengine/nf-mfmediaengine-imfmediaengineex-setsourcefrombytestream),
[video tick](https://learn.microsoft.com/en-us/windows/win32/api/mfmediaengine/nf-mfmediaengine-imfmediaengine-onvideostreamtick),
[frame transfer](https://learn.microsoft.com/en-us/windows/win32/api/mfmediaengine/nf-mfmediaengine-imfmediaengine-transfervideoframe).
Assimp comes from [its official 6.0.2 release](https://github.com/assimp/assimp/tree/v6.0.2).
The package includes its original license and bundled notices under root LICENCES, alongside the
SDK/CyMCPSDK/CyUI notices. No third-party sample assets or GPL application code are shipped.
