# CyUEMCPSDK architecture

CyUEMCPSDK 0.7.2 runs the CyMCPSDK 0.8.0 service and the official CyUI Chat Lab inside Unreal Editor. The native build records the integration version, both upstream revisions and the statically linked curl library in `Resources/Native/Versions.json`. The Editor bridge loads `CyUEModel.dll` on Windows or `libCyUEModel.so` on Linux from the owning plugin and checks the C ABI before startup. [SDK build and provenance](SDK070.md)

## Modules and host integration

| Module | Scope |
|---|---|
| `CyUEMCPCore` | Runtime operation registry, descriptors and task context |
| `CyUEMCPBridge` | Editor operation registration, native SDK loading and game-thread dispatch |
| `CyUEAssistant` | Editor host for Chat Lab, with Slate rendering, input and active editor capture |
| `CyUEMCP` | Example Editor host that starts the service and registers context and selection tools |

The Runtime module holds portable contracts, and the Editor modules own Unreal Editor, Slate, provider and Python integration. Existing products can generate a single renamed Editor module and start it from their own plugin. Every integration has its own local service, storage, connection descriptor and operation registry. [Embedded Editor module](NativeEditorModule.md)

## Call paths and permissions

The chat, native SDK client, CLI and external MCP clients invoke the same registered operations for the selected integration. The bridge serves loopback HTTP with the selected access profile. The developer build supplies `CyUEMCPRelay.exe` on Windows or `CyUEMCPRelay` on Linux separately for CLI and stdio MCP entry points. The local connection descriptor supplies the endpoint, editor identity and any credential required by the profile. Business parameters describe the requested operation. [CLI and MCP](SDK070.md#cli-et-mcp)

Free and Token only permit registered edits. Local controlled and Protected require the explicit Unreal write gate. Trusted editor Python always requires that gate, which starts disabled per service. The chat tool attachment and provider filesystem access are separate controls. Unreal operations declare project effects, undo support and save behavior. Editor handlers run on the game thread and use transactions where applicable. Cancellation can stop a queued call before its handler starts. [Permissions](SDK070.md#autorisations) · [World and actor operations](WorldNiagaraTools.md)

Tool families are selected using engine compatibility, active Unreal plugins and the integration's support settings. Catalogue changes invalidate subscribed MCP client caches. Compatible chat providers can search, describe and call tools on demand. [Editor supports](EditorSupports.md) · [SDK options](SDK070.md#options-du-sdk)

## Chat and storage

Each conversation owns its provider session, transcript and working context. The SDK manages provider discovery and streaming, and Unreal supplies rendering and editor context. The owning plugin supplies the UI entry point. [Chat Lab workspace](SDKWorkspace.md)

The service stores profiles, transcripts and persistent exports under the owning integration's project `Saved` directory. Task files live in private workspaces. Finishing a task removes its workspace and preserves exports and integrated project assets. Use `ue_task_export` to retain a generated file before finishing its task. [Task ownership](CPPMCPMigration.md#external-clients-and-task-ownership)

The optional Python bridge uses Unreal's embedded interpreter and exposes the same registered Editor operations. A generated module uses a distinct reflected class name per plugin. [Unreal Python bridge](UnrealPython.md)

## Editor DLL and product Runtime platforms

The native SDK libraries belong exclusively to Windows/Linux Editor modules. Reference and generated
Editor modules declare Win64/Linux platform filters; the portable Runtime registry does not link or stage them.
The owning product keeps its Runtime modules and platform declarations, including Linux/Android when
implemented by that product. New SDK engine plugin references are scoped to the bundled Editor platforms, while
existing product references are preserved. Fab staging preserves the product platform declarations
and validates selected game builds independently of the Windows host Editor.
See [Editor/Runtime isolation](EditorRuntimeIsolation.md) for dependencies, validation and limits.
