# Linux Editor host with CyMCPSDK 0.7.5

The integration pins CyMCPSDK `6159f5bc5375f275f5f924871035f8c725532128` and CyUI
`14e1c6f02e4ac779c9cb12e9e83e4cc9c134cade`. Windows and Linux compile the same official
Chat Lab `application.hpp`, including Providers, Local MCP, Logs, Help and attachment viewers.
The upstream worktrees are not patched. Unreal owns the Slate window, input and GPU rendering.

On Windows the bridge loads `Win64/CyUEModel.dll`. On Linux x86_64 it loads
`Linux/libCyUEModel.so` through Unreal's platform loader. The public boundary is the same C ABI v1;
STL, ImGui, exceptions and memory allocation never cross it. Linux exports only `cyue_*`, statically
links SDL3 and the C++ runtime, and hides dependency symbols so renamed copies cannot interpose on
each other or on Unreal's SDL. SDK image textures are software textures copied to Slate; no second
application window or OpenGL/Vulkan renderer is created. Native clipboard, dialogs, raster decoding,
provider sign-in, XDG storage and file opening retain the SDK's Linux behavior.
The ELF uses `NODELETE`: asynchronous native-dialog callbacks and C++ TLS stay mapped until editor
exit even after a plugin releases its handle. Restart the Editor to replace the native binary.

## Build and install

Use a C++20 compiler, CMake 3.24+, Ninja, Git, jq, static PIC curl and static PIC SDL3 3.4+.
Build dependencies belong to the developer machine; plugin buyers do not run this script.
For SDL3 set `SDL_SHARED=OFF`, `SDL_STATIC=ON`, `CMAKE_POSITION_INDEPENDENT_CODE=ON`.
Use clean upstream checkouts at the recorded revisions.

```bash
SDL3_SOURCE_DIR=/path/to/SDL \
  bash Scripts/BuildNativeLinux.sh /path/to/CyMCPSDK /path/to/CyUI \
    -DCURL_ROOT=/path/to/static-curl -DSDL3_DIR=/path/to/static-sdl/lib/cmake/SDL3
```

The script tests before staging the `.so`, manual, notices and `Versions_Linux.json` into the reference
plugin. `GCC_RUNTIME_NOTICE` can identify the complete runtime notice on a non-Debian build system.
Copy the plugin into an existing Unreal project, or generate its prefixed Editor embedding on the
packaging machine with `EmbedEditor.ps1`. Build that project's Editor normally on Linux, for example:

```bash
/path/to/UnrealEngine/Engine/Build/BatchFiles/Linux/Build.sh \
  MyProjectEditor Linux Development /path/to/MyProject.uproject -WaitMutex -NoHotReloadFromIDE
```

The generated embedding includes Linux only when the staged ELF hash, integration version and both
upstream revisions match the reference manifest. A missing/mismatched library fails explicitly.
The Linux build distributed by this validation was produced on Ubuntu 24.04 x86_64 with GCC 13,
curl 8.23.0 and SDL3 3.4.16. It requires **glibc 2.38+ and system OpenSSL 3**; it is not a binary
for older distributions. Build on the oldest supported distribution to produce another baseline,
then ship its actual manifest and component notices. A graphical desktop and a native file dialog
backend are needed for interactive use; provider CLI sign-in also needs an installed terminal emulator.

## Editor and Runtime separation

One renamed Editor module embeds both host libraries in the owning plugin. Runtime modules must never
depend on it. The owning plugin's existing platform declarations and business sources remain intact.
New SDK engine plugin references are Editor-only; Android Game/Server builds carry no SDK library.
Fab validates each bundled library/hash and checks actual Runtime build manifests for both names.
See [the isolation contract](EditorRuntimeIsolation.md).

## Validation limits

All 16 Windows and 17 Linux native CTests passed, including two independent conversations, MCP,
task ownership/cleanup, official settings pages, image thumbnails and the host capture event.
The Linux-only test loads two renamed copies with `RTLD_GLOBAL`, creates both services/views and
verifies separate entry points and independent mutation permissions. Only the ten C ABI symbols export.
Linux tests use SDL's dummy video driver; they do not prove clipboard/dialog integration in an Unreal
Linux graphical session. The six Unreal 5.3.2 Windows automation tests passed, including local chat
streaming/cancellation, actual Unreal tools, editor capture and isolated embedded copies.
No Linux Unreal Editor is installed in the validation VM: compiling/running its Editor modules and
manually checking native desktop dialogs/clipboard remain unvalidated. Linux/Android Runtime builds
are separate cross-compilation/package checks, not execution of a game on those systems.
