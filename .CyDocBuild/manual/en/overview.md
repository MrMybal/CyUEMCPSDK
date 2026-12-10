---
id: overview
title: CyUEMCPSDK in Unreal Editor
description: Use native chat, editor captures and registered Unreal tools from your plugin or an MCP client.
section: Start here
order: 0
revision: 23
previous:
next: quickstart
---

## Choose your workflow {#workflows}

CyUEMCPSDK adds the official native CyUI Chat Lab and the CyMCPSDK service to Unreal Editor. Choose a provider, attach editor captures and call the tools registered by the owning plugin. Developers can embed the integration in one uniquely named Editor module.

| Your goal | Start here |
| --- | --- |
| Install a matching plugin package | [Installation](doc:installation) |
| Send a first message without an account | [Quickstart](doc:quickstart#demo) |
| Configure a real provider | [Providers](doc:providers) |
| Show the active Unreal editor to a model | [Capture tutorial](doc:capture) |
| Inspect or edit project content | [Editor tools](doc:editor-tools) |
| Connect an external MCP client | [External access](doc:chat-lab#external) |
| Embed the assistant in an existing plugin | [Unreal integration](doc:unreal-integration) |
| Diagnose a failure | [Troubleshooting](doc:troubleshooting) |

## How the pieces fit {#modules}

```diagram
{"type":"flow","title":"One Unreal operation registry","description":"Chat and external clients reach the same operations. Unreal executes editor handlers on its game thread.","nodes":[{"id":"chat","label":"Native Chat Lab","x":0,"y":0},{"id":"mcp","label":"External MCP client","x":0,"y":150},{"id":"sdk","label":"CyMCPSDK service and permissions","x":300,"y":70},{"id":"unreal","label":"Owning plugin's Unreal tools","x":640,"y":70}],"edges":[{"from":"chat","to":"sdk"},{"from":"mcp","to":"sdk"},{"from":"sdk","to":"unreal"}]}
```

The integration release is **0.7.4**; its native SDK is **0.8.0**. CyUI renders through Slate. Unreal supplies the active editor capture and mutation permission. Each embedded plugin owns its service, registry, settings and task storage. These instances operate on the same project assets.

## Scope and requirements {#scope}

The assistant belongs to Windows x64 and Linux x86_64 **Editor** modules. Windows compilation covers UE 4.27 and 5.2–5.8. UE 5.0/5.1 and the actual Linux Unreal Editor remain unvalidated locally. The current Linux library needs glibc 2.38+ and OpenSSL 3. [Compatibility](doc:compatibility)

No model, provider account, external Python or browser runtime is bundled with the assistant. Unreal's embedded Python is optional for trusted editor scripts and always requires Unreal write permission. The owning product's ordinary features remain available without AI setup. Separate provider, model and Unreal terms apply. [Licenses](doc:licenses)

## Read this manual {#navigation}

Use the topic tree or **Ctrl+K** search. Switch between the complete English and French editions while keeping the page and anchor. The arrows below each page follow the suggested learning path. Diagrams enlarge inside the reader and have a text alternative; **Escape** closes enlargement. **My space** stores personal bookmarks and notes when local storage is permitted.

Open `Documentation.html` from the complete `Documentation/` directory. Reading needs no server or Node.js. In the assistant, **F1** opens Help; **Open full manual** opens this installed guide at [Chat Lab](doc:chat-lab).
