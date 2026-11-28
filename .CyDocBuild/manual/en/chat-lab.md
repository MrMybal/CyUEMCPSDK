---
id: chat-lab
title: Chat Lab in Unreal
description: Connect, send messages, attach editor tools and open external MCP access.
section: Chat and connections
parent: overview
order: 2
revision: 20
previous: capture
next: providers
---

## Connect {#connect}

The gear opens **Providers**, **Local MCP**, **Logs** and **Help**. **Close** returns to the conversation and draft; **F1** opens Help. Each host view owns an independent conversation/session and capture workspace. A provider profile describes settings, not an independent chat tab.

Choose a provider card and **Connect / New chat**, or double-click it. **Automatic connection** detects installed native CLIs, supported npm installations, running local services and configured API environment variables. It prepares a connection without sending. **Detect again** repeats discovery; it does not install or authenticate. Remote APIs present their real model catalogue and await your selection. [Provider setup](doc:providers#configure)

```image
{"id":"provider-settings","src":"assets/providers-en.png","alt":"Standalone SDK provider catalogue and connection fields reused by the Unreal integration","controls":"minimal"}
```

```image
{"id":"automatic-connection","src":"assets/chat-auto-en.png","alt":"Earlier standalone SDK capture illustrating automatic CLI detection; it does not prove generation access for your account","controls":"minimal"}
```

These retained SDK images explain shared controls. Unreal owns the surrounding window and adds capture. Installation, sign-in and model access depend on the chosen provider/account.

## Send and stop {#messages}

**Enter** or **Ctrl+Enter** sends; **Shift+Enter** inserts a line. **Attach files** selects local files; **Ctrl+V** can paste images or copied files. Check names and thumbnails before sending. The image icon before Settings stages an [Unreal capture](doc:capture). Attachments are sent only with explicit message submission.

Text streams into Markdown. **Follow responses** controls scrolling. **Ctrl+F** searches the conversation; **↑** in an empty composer recalls your last message. Hover or right-click a message for **Copy message** or **Reply**. Reply prepares a draft quote. Draft preview is in **…**. Editing or confirmed deletion of an SDK-managed history turn leaves generation idle. Native history stays under provider control.

Images enlarge inside the SDK viewer. Text attachments can be previewed; **Save attachment** writes embedded bytes to your destination. A format without a decoder keeps its file card and Save action. Preview does not fetch arbitrary remote Markdown images. Decoder, transport and model format support are separate.

**Stop** preserves received text. A failed reply keeps the provider's original explanation and codes. **Reconnect** resumes explicitly without resending. [History](doc:conversations)

## Read the journal {#logs}

In **Settings → Logs**, filter text or **Errors only**, toggle **Follow log**, use **Copy log** or **Open log file**. The filename tooltip shows the actual path: the owning integration controls storage. **Clear view** preserves the file. Rows distinguish discovery, protocol, account, model, connection and generation failures; credentials are masked. The view retains 2,000 rows and each file is limited to 8 MiB. A logging notice does not cancel generation.

```image
{"id":"connection-journal","src":"assets/logs-en.png","alt":"Standalone SDK journal with a model refusal reproduced by a simulator; Unreal reuses these diagnostic controls","controls":"minimal"}
```

## Let an AI use Unreal tools {#commands}

In **Providers → Permissions and app tools**, enable **AI may use Unreal tools**, then start a new chat to attach the current catalogue. Direct attachment supports Codex and compatible API transports; other native CLIs need their own MCP configuration. Registered Unreal operations replace the standalone example's counter commands.

**Free** and **Token only** permit registered edits. **Local controlled** and **Protected** require **Unreal mutation permission** for edits. Trusted embedded Python always requires this gate. Provider filesystem permissions are separate. [Permission table](doc:permissions#policy)

## Connect another application {#external}

Enable **Local MCP** and copy its address. It binds to `127.0.0.1`. Stop it before changing token requirements, then restart. Choose the descriptor for the intended editor PID and plugin. The reference Windows path is `%LOCALAPPDATA%/CyUEMCPSDK/editor-<pid>.connection.json`.

```powershell
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

Set `$Connection` to the actual descriptor. Free needs only a URL. Token only/Protected use `CYUEMCP_MCP_TOKEN` for clients accepting `${VAR}` in HTTP headers. Embeddings use a module-specific variable. [Client configuration](doc:unreal-integration#external)

The same port serves `/mcp` and `/v1` for direct SDK JSON. This reads the registered operation descriptions:

```json
{"method":"describe"}
```

The endpoint advertises its name, version and token requirement at `/.well-known/cymcp`, without publishing a token or tools. Stopping MCP closes external access. Chat and external clients share registry permissions. [SDK operation reference](doc:operations)
