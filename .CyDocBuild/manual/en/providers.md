---
id: providers
title: Choose and connect a provider
description: Use an installed agent, a remote API or a local service with its actual account and model.
section: Chat and connections
parent: chat-lab
order: 1
revision: 20
previous: chat-lab
next: permissions
---

## Provider profiles {#profiles}

| Type | Registry IDs |
| --- | --- |
| Native agents | `codex`, `codex-exec`, `claude-code`, `antigravity`, `command-code`, `codebuddy` |
| ACP v1 agents | `opencode`, `gemini`, `qwen-code`, `kimi`, `goose`, `devin`, `command-code-acp`, `codebuddy-acp`, `acp` |
| Historical OpenCode 1.x | `opencode-cli` |
| Native APIs | `openai`, `anthropic`, `openrouter`, `ollama` |
| Compatible HTTP services | `openai-compatible`, `llama.cpp`, `lmstudio` |

These profiles describe transports, not bundled services. `codex` uses persistent App Server sessions and host tools; `codex-exec` uses a per-turn CLI transport. Current OpenCode uses `opencode` with ACP. The installed version, account and model determine capabilities and costs. [Local engines](doc:local-engines)

## Configure a connection {#configure}

In **Providers**, start with **Automatic connection**. **Detect again** probes installed CLIs, supported npm locations and local endpoints. Agents reuse their account/environment. If authentication is required, **Sign in** opens the provider's own login; complete it and reconnect. Detection does not authenticate or generate.

Expand **Installation and connection** for a custom CLI path, working directory or endpoint. **Advanced launch settings** accepts a JSON argument array and provider settings. Use the actual executable, or `node` with script arguments; shell wrappers are not launched. Define environment variables before starting Unreal so its child process inherits them.

Discovery recognizes `OPENAI_API_KEY`, `ANTHROPIC_API_KEY`, `OPENROUTER_API_KEY` and `OLLAMA_HOST`. A masked memory field can also supply API keys. Do not store real keys in shared files. This non-secret SDK configuration illustrates fields; configure the Unreal interface in Providers:

```json
{
  "provider": "openai",
  "model": "",
  "api_key_env": "OPENAI_API_KEY"
}
```

Remote APIs return their catalogue and await your model choice. Local services can select an available text model. **Refresh model catalogue** queries the actual service. Reconnect after changing the model. Use Ollama's native API base for `ollama` and the service's compatible base for other endpoints.

## Check model access {#models}

A successful discovery, login or connection does not establish generation access. Send a small prompt when ready and read the original refusal in **Logs**. The SDK does not silently change the model or replay failed generations.

The upstream SDK's separate headless utility offers these diagnostics; it is not an Unreal plugin command:

```sh
cymcp_chat providers
cymcp_chat discover
cymcp_chat models examples/chat-ollama.json
```

## Extend the catalogue {#extension}

Developers can implement CyMCPSDK's public `Provider` interface and register a descriptor/factory with `ProviderRegistry::add`. Advertised capabilities must match implementation. Reuse the official Providers screen and keep transport work outside product Runtime modules. [SDK reference](doc:integration#providers) · [Unreal embedding](doc:unreal-integration)
