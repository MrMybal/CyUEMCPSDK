---
id: permissions
title: Unreal and provider permissions
description: Distinguish transport credentials, editor edits, trusted Python and provider filesystem access.
section: Chat and connections
parent: chat-lab
order: 3
revision: 20
previous: providers
next: editor-tools
---

## Choose the Unreal access profile {#policy}

In **Local MCP**, select the profile for this integration:

| Profile | External connection | Registered Unreal edits |
| --- | --- | --- |
| Free (default) | URL | Allowed |
| Local controlled | URL | Require Unreal mutation permission |
| Token only | URL and token | Allowed |
| Protected | URL and token | Require Unreal mutation permission |

**Unreal mutation permission → Allow controlled Unreal edits and trusted Python** starts disabled per service. It gates edits in controlled profiles and **all trusted Python**, including in Free and Token only. It applies to the owning plugin, not every embedded copy.

Domain validation still applies. Inspect operation capabilities for undo/save behavior. Ordinary graph/actor edits use transactions and mark content dirty. Compilation, map changes and saving may have no guaranteed undo. [Editor workflow](doc:editor-tools#workflow)

## AI attachment and provider permissions {#agents}

Enable **AI may use Unreal tools** in the selected provider and start a new chat. This does not replace registry checks. **Allow project file editing** requests broader provider filesystem actions; the provider and OS apply their own rules. An agent's unrestricted mode is separate from Unreal's gate.

Support activation affects the registry immediately. A new conversation refreshes attached tools. Cancelling can stop queued work, but does not undo an executed operation.

## Authenticate the selected instance {#network}

Loopback HTTP rejects browser Origin requests. Token profiles add session authentication; URL-only profiles let local programs call permitted operations. Select the intended editor PID. Identity never belongs in business arguments.

```powershell
$Connection = "$env:LOCALAPPDATA/CyUEMCPSDK/editor-<pid>.connection.json"
$env:CYUEMCP_MCP_TOKEN = (Get-Content -LiteralPath $Connection -Raw | ConvertFrom-Json).token
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

Replace `<pid>` with the real PID. Restart the listener after changing token requirements, then use its current descriptor. Keep descriptors, tokens, saved chats and API keys private. [External access](doc:chat-lab#external)
