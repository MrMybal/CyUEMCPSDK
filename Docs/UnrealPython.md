# Unreal embedded Python — 0.2.3

The current [C++ reflection extensions](ReflectionTools.md) expose live type discovery, full function
signatures, typed structured properties and native reflected calls through the same Python helper
and MCP registry. They complement Unreal's own Python API without installing an external interpreter.

The native [asset/Blueprint tools](BlueprintTools.md) extend this bridge with graph inspection and
transactional editing. Call them through the same prefixed EditorTools.call_tool helper; Python is
not required to use them through MCP.

CyMCPSDK and CyUI remain native C++. The Editor bridge invokes Unreal's PythonScriptPlugin through
IPythonScriptPlugin::ExecPythonCommandEx on the game thread. It starts no Python process, installs
no venv/pip/runtime bundle, and does not modify the upstream SDK/CyUI checkouts. The reference plugin
enables the installed engine plugin as an optional dependency. Native assistant/MCP remain functional
when it is disabled or unavailable. The support policy returns SupportUnavailable with its precise
reason and hides execution from the catalogue; ue_python_status remains callable. See
[EditorSupports.md](EditorSupports.md) for activation and version/plugin detection.

## AI tools

- **ue_python_status {}** reports actual availability, interpreter path and native helper class name.
  It executes no probe script and installs nothing.
- **ue_python_execute** accepts multiline source in code and an optional JSON object in parameters.
  The unreal module contains Python APIs exposed by this engine and its enabled plugins.
- Assign a JSON-serializable result: objects, strings, numbers, bools, arrays or null. The response
  includes the result, captured logs, truncation status and duration. Actual Python exceptions and
  output preceding failures are returned as tool errors.

Enable **AI may use Unreal tools**, create a new chat, and enable **Allow registered Unreal modifications**.
Scripts are always classified as mutations. Provider transport support still applies.

~~~python
import unreal
print(unreal.SystemLibrary.get_engine_version())
result = {"value": parameters["value"] + 1}
~~~

Every call gets fresh script globals and context containing the host-owned task ID/workspace.
The engine interpreter and imported Python modules remain shared. Namespace separation is not a
security sandbox: trusted scripts run with the editor user's privileges, can edit/save assets,
write files or launch processes. There is no automatic save/rollback, guaranteed Undo or hard timeout.
Use unreal.ScopedEditorTransaction and modify() where meaningful. Running game-thread work completes
before the SDK retires its task. Source is limited to 131072 characters, results to 1 MiB and returned
logs to 262144 characters; these limits do not interrupt the engine interpreter.

Task-owned temporary result envelopes are removed after reading. Integrated assets, exports and
intentional files outside the workspace are preserved. No identity or permission is accepted from
Python business arguments.

## Extend Python with C++

The reference exposes **unreal.CyUEEditorTools**. Generated copies expose their own unique class,
such as **unreal.AlphaAIEditorTools**; ue_python_status reports its exact name.

~~~python
import json
tools = json.loads(unreal.CyUEEditorTools.list_tools())
selection = json.loads(unreal.CyUEEditorTools.call_tool("ue_list_selection", "{}"))
output_path = unreal.CyUEEditorTools.resolve_task_path("generated.json")
result = selection
~~~

CallTool uses this integration's registry and current mutation permissions. Task output helpers
require an active bridge call. Recursive Python execution is refused. Register native business
operations in the existing registry, then call RefreshOperations() on the owning bridge runtime.
Open a new provider conversation when its advertised tool catalogue changes.

Native UCLASS/UBlueprintFunctionLibrary types with UFUNCTION(BlueprintCallable) methods in the owning
Editor module are automatically reflected into unreal. Use unique product prefixes. No engine source
change is required. Epic documents this in
[Scripting the Editor using Python](https://dev.epicgames.com/documentation/en-us/unreal-engine/scripting-the-editor-using-python?application_version=4.27).
Available APIs depend on the engine/plugins; this is Editor automation, not a packaged gameplay runtime.

The old prohibition on arbitrary eval endpoints is superseded specifically by the user's request for
trusted Unreal Python automation. No generic Unreal console/shell endpoint or external Python transport
was added. Validation: [PythonEmbeddingValidation.md](PythonEmbeddingValidation.md).
