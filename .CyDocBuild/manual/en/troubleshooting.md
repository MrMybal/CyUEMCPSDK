---
id: troubleshooting
title: Troubleshoot the assistant
description: Diagnose connections, interruptions, unavailable tools, captures and local help.
section: Help
parent: overview
order: 9
revision: 20
previous: specialized
next:
---

## Connection and generation failures {#connection}

| Symptom | Check | Remedy and success signal |
| --- | --- | --- |
| Provider not detected | Executable and Unreal's inherited environment | Configure the real executable or restart Unreal after changing PATH. Detect again should find it. |
| Sign-in required | Selected provider account | Complete Sign in and reconnect. Test generation separately after connection. |
| Model refused | Original explanation in Logs/failed reply | Choose a model available to that account and reconnect. A short prompt should produce an actual answer. |
| Local service has no models | Address, running state and catalogue | Configure/start the service separately. Refresh model catalogue should return actual model IDs. |
| Unreal tools missing | Tool attachment, support availability, current chat | Enable AI may use Unreal tools, query `ue_supports_list`, create a new chat. Available operations should appear. |
| Edit denied | Profile and Unreal mutation permission | Enable the intended integration's gate when required. Python needs it in every profile. Inspect effects before retrying. |
| MCP client disconnected | PID, live listener, current URL/token | Use the current descriptor and restart after token changes. Enumerate the intended instance's tools. |
| Wrong editor captured | Last active normal Unreal window | Activate the intended viewport/asset window, return to chat and capture again. Inspect the image before sending. |

Use **Copy log** or **Open log file** to retain the exact diagnostic. A local demo or detected CLI does not prove live account generation. [Providers](doc:providers) · [Permissions](doc:permissions)

## Interrupted conversations {#interrupted}

`Cancelled` means interrupted; `UnexpectedEOF` means an unexpected end of stream. Keep partial text, reconnect explicitly and decide what to send next. The SDK does not replay prompts or executed operations automatically. Undo an editor edit separately if its capability permits it.

`SessionInvalid` means that exact native session could not resume; preserve its history. `ContextTooLarge` can indicate the model's context limit or the SDK's per-message memory guard; reduce attachments or start a new chat. Storage failure is separate from generation success. [History](doc:conversations)

## Missing or incomplete help {#help}

F1 opens Help; **Open full manual** looks for `Documentation/Documentation.html` beside the owning native library (`CyUEModel.dll`, a renamed DLL, or `libCyUEModel.so`). Restore the **entire** Documentation directory from the matching package, including DocData. Open the HTML directly: tree, search, languages and images should work without a server or Node.js.

If styles or images are missing, check that packaging kept DocData in place. Personal notes depend on the browser's file-origin storage policy. Linux Editor clipboard, dialogs and browser opening still need target desktop validation. [Installation](doc:installation) · [Compatibility](doc:compatibility)
