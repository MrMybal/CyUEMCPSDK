# CyUEMCPSDK agent guide

The owning Unreal plugin supplies identity, permissions and the operation registry. Do not send an authenticated identity in business arguments. The native integration embeds CyMCPSDK 0.8.0. Since integration 0.7.3, Unreal enables Code Mode and the on-demand documentation index by default; host configuration can disable either. No external Python, Node.js or shell is needed to use its gateway.

1. Call `cy_tools_search` with `{"view":"categories"}` to find API groups and function counts. Follow `nextCursor` with identical filters.
2. Search a group, for example `{"category":"ue_reflection","query":"signature"}`. Search matches full descriptions, including legacy operation IDs.
3. Load only the required schemas with `cy_tools_describe({name})`, then invoke `cy_tools_call({name,arguments})`.
4. For large output, add `grep:{text,ignore_case:true,limit:20,context_lines:1}` to the first call. Continue with `cy_resources_grep` using the returned `resource.uri`, `nextCursor` and the identical options. Never repeat a mutation to recover another page or an expired result.
5. Discover documentation using `cy_tools_search({view:"documentation"})` when the host enabled it. Only `readable:true` entries can be read with `cy_resources_read`. CyDoc/HTML/PDF/OpenAPI/custom links do not grant file or network access.

Canonical groups include `ue_assets`, `ue_blueprint`, `ue_reflection`, `ue_actors`, `ue_levels`, `ue_objects`, `ue_material`, `ue_material_instance`, `ue_niagara`, `ue_python`, `ue_task` and the enabled specialized adapters. Examples: `ue_reflection.describe`, `ue_blueprint.members_edit`, `ue_task.begin`. Availability depends on Unreal's version, enabled plugins and host support settings. Discover actual functions rather than assuming an adapter exists.

When enabled by the host, `cy_tools_execute` accepts the body of an async JavaScript function. Use `tools.search`, `tools.describe`, `await tools.call`, `resources.read` and `resources.grep`. Return only useful final values. Native schemas, policies and cooperative cancellation still apply. Execution failure never retries or rolls back completed operations. No `require`, Node.js, shell, environment, filesystem or network API is available implicitly.

Without Code Mode, use the five discovery/call/resource tools directly. Codex app-server and API transports accept dynamic tools. CLI transports without that capability use their native MCP connection; do not silently substitute another provider or transport.

Edits use Unreal transactions where documented. Compile and save explicitly when intended. Reflected function calls and trusted Unreal Python always require the explicit Unreal mutation gate, even under Free and Token-only access profiles. Native calls may have function-controlled effects with no guaranteed Undo, rollback or hard timeout.

Each conversation owns its task and retained resources. A task ID is an ownership handle, not an authenticated principal. Import/export only through the task API. Finishing a task removes its private temporary files and preserves integrated Unreal assets and persistent exports. Close Material/Niagara editors before graph edits when the tool requires it.