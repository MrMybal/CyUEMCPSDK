# CyMCPSDK 0.8.0 integration

The Editor host uses the official 0.8.0 runtime and unchanged Chat Lab sources. Its external MCP and supported provider conversations expose five on-demand tools, or six with embedded Code Mode. Every enabled business operation remains accessible. The legacy direct catalogue is an explicit compatibility option.

## Configure the owning instance

To override the enabled defaults, create `sdk_options.json` before starting the Editor service in its native storage directory: `Saved/CyUEMCPSDK/Native` for the reference plugin. Generated embeddings use their own prefix and storage. Restart the owning service after changing this file. It contains host configuration, never credentials or business arguments.

```json
{
  "app_commands": {
    "deferred_tools": true,
    "code_mode": true,
    "page_size": 20,
    "inline_bytes": 16384,
    "documentation": {"enabled": true},
    "storage": {
      "chunk_bytes": 32768,
      "memory_bytes": 67108864,
      "results": 128,
      "ttl_ms": 300000
    },
    "code_mode_limits": {
      "memory_bytes": 67108864,
      "stack_bytes": 262144,
      "cpu_ms": 5000,
      "source_bytes": 1048576,
      "json_bytes": 16777216,
      "pending_calls": 64
    }
  }
}
```

Since integration 0.7.3, the Unreal Editor preset enables discovery, embedded Code Mode and the documentation index by default. Document bodies remain lazy, and retained results stay in memory. Explicit `sdk_options.json` choices override the preset. A binary compiled without Code Mode defaults to the five-tool gateway with documentation; an explicit request to enable Code Mode still fails with `Unsupported`. Custom C ABI hosts opt into this preset with `editor_defaults:true` and supply `documentation_root`; standalone Core adapters retain their optional settings. Handlers remain sequential per execution for Unreal's game-thread/task contract; separate requests remain independently cancellable. JavaScript waiting time is excluded from the active CPU budget. Native cancellation stays cooperative; a running synchronous Unreal edit is awaited before releasing its task.

To restore the legacy full catalogue, set `deferred_tools:false`, `code_mode:false` and disable documentation. The complete input/output schemas are then advertised. Modern discovery does not remove any handler.

## Discovery and categories

```json
{"name":"cy_tools_search","arguments":{"view":"categories"}}
{"name":"cy_tools_search","arguments":{"category":"ue_reflection","query":"signature"}}
{"name":"cy_tools_describe","arguments":{"name":"ue_reflection.describe"}}
{"name":"cy_tools_call","arguments":{"name":"ue_reflection.describe","arguments":{"path":"/Script/Engine.KismetStringLibrary:Conv_IntToString"}}}
```

Category names are prefixes before the first dot. The adapter exposes existing Unreal families under stable dotted names without duplicating functions in the counts: `ue_reflection_describe` becomes `ue_reflection.describe`, `ue_actor_edit` becomes `ue_actors.edit`, and `ue_task_begin` becomes `ue_task.begin`. Descriptions retain the complete original operation ID and effect/Undo/save metadata. Existing product names with dot prefixes are preserved; other product identifiers remain unchanged. The original Registry still validates every call and invokes the original handler exactly once.

Search returns summaries. Describe loads one schema. Follow search cursors with the same view/category/query; registry updates invalidate them and recompute counts. Counts describe registered functions, not permission to execute them. Direct legacy HTTP MCP calls and CLI descriptions retain their original IDs. New stdio clients use the advertised gateway; older stdio clients can select the explicit legacy configuration above.

## Native result grep

```json
{"name":"cy_tools_call","arguments":{"name":"ue_blueprint.compile","arguments":{"asset":"/Game/Example.Example"},"grep":{"text":"error","ignore_case":true,"limit":20,"context_lines":1}}}
```

The command executes once; the SDK retains its full result as a private temporary resource and returns matching lines plus bounded context. Continue using `cy_resources_grep` with the returned `resource.uri`, `cursor:nextCursor`, and the same text/case/limit/context options. A retained result can also be read with `cy_resources_read`; follow its manifest/chunk links. No command is replayed to paginate. Invalid filters are refused before invocation. `ResultFilterFailed` after execution does not authorize a retry.

This grep runs in CyMCPSDK Core, with no executable dependency. It uses literal UTF-8 matching, ASCII case folding, 1–100 matches and 0–5 context lines. Result handles belong to their authenticated principal and owning instance; per-conversation registries isolate retained chat results. TTLs and quotas apply. Generic filesystem search/ripgrep is not enabled by this integration.

## Embedded Code Mode

Build with `CYMCP_BUILD_CODE_MODE=ON` (the native build script's default), the Unreal preset already selects `code_mode:true`; set it to `false` to disable execution. QuickJS-NG is linked statically; no Node.js, JavaScript DLL, shell or helper process is shipped. `Examples/SDK080.CodeMode.js` chains live Unreal discovery and descriptions and returns only selected fields.

```javascript
const first = await tools.call('ue_reflection.search', {filter:'KismetStringLibrary',kind:'class'});
const path = first.types[0].path;
const description = await tools.call('ue_reflection.describe', {path,filter:'Conv_IntToString'});
return {type:path, functions:description.functions.map(f => ({name:f.name,path:f.path}))};
```

Code Mode preserves the call principal, request, transport scope, notifications and cancellation. Schemas and mutation gates apply to every native invocation, including caught failures. Native calls are not automatically transactional, retried or rolled back by JavaScript. No latent/RPC/delegate reflection bridge is implied.

Codex app-server and compatible API transports receive the dynamic gateway. Codex exec, Claude Code and ACP/native CLI adapters use their actual native MCP configuration with the owning service's `/mcp` endpoint (or the developer stdio relay). Disable direct tool attachment for these CLI transports. Unsupported attachment fails explicitly; no transport is substituted automatically.

## Optional documentation

`documentation.enabled:true` with no entries selects the shipped English agent guide, a readable Markdown reference, and English/French CyDoc manual links. Nothing opens document bodies during startup, search or category discovery. Only explicitly registered text resources are readable; CyDoc links open the complete local reader in a capable client.

Custom `documentation.entries` accept `id`, `title`, `uri`, `kind` (`ai`/`app`), `format`, `mime_type`, `description`, `language` and `version`. Formats are preserved: `cydoc`, `markdown`, `html`, `pdf`, `openapi` and custom labels. The SDK does not download links or interpret their formats.

For an offline readable document, add `resource_path` relative to the owning library's `Documentation` directory and an application URI such as `app://unreal/docs/custom`. Absolute paths and escapes/symlink escapes outside that root are refused. Text files are limited to 8 MiB; only metadata is inspected during registration. The first explicit read snapshots the body, and later pages use that immutable snapshot. The index reports `readable:true` only when the resource is registered and authorized. External links remain `readable:false`.

```json
{"name":"cy_tools_search","arguments":{"view":"documentation","kind":"ai"}}
{"name":"cy_resources_read","arguments":{"uri":"app://unreal/docs/ai"}}
```

## Build options and CyInsight

`Scripts/BuildNative.ps1` accepts `-CodeMode:$false`, `-Insight`, `-QuickJSRoot`, `-CyInsightSource` and `-TestParallel`. CMake uses `CYMCP_BUILD_CODE_MODE` and `CYMCP_ENABLE_INSIGHT`; offline source overrides are supported. Build from clean pinned SDK/CyUI checkouts. QuickJS-NG's MIT notice and, for instrumented builds, the common CyInsightLib runtime and notice are staged with the library. All copies in one process must deploy the same shared CyInsightLib build.

The SDK uses published CyInsightLib 0.1.1. Host scopes have static names. Libraries never start or stop a session: the application creates one before its producers and stops it after all views, services and workers are destroyed. Reuse an existing application session. Native validation owns a real session in the test executable and verifies scopes emitted by the host DLL and SDK, plus absence of arguments, scripts, documentation links and results. Disabled builds require no CyInsight headers/runtime. No sensitive payload is passed to the tracing macros.

The complete host remains Windows/Linux Editor only. `CYUE_BUILD_EDITOR_HOST=OFF` builds the same Core/CodeMode adapter without UI, HTTP, SDL or process modules for portable tests, including Android ARM64. Product Android Runtime modules retain their own platform support and never acquire Editor/native assistant dependencies.

See the local validation record in `Docs/SDK080Validation.md` for exact engines, test configurations and remaining limits.