---
id: providers
title: Choisir et connecter un fournisseur
description: Utiliser un agent installé, une API distante ou un service local avec son véritable compte et modèle.
section: Chat et connexions
parent: chat-lab
order: 1
sourceRevision: 20
previous: chat-lab
next: permissions
---

## Profils fournisseurs {#profiles}

| Type | Identifiants du registre |
| --- | --- |
| Agents natifs | `codex`, `codex-exec`, `claude-code`, `antigravity`, `command-code`, `codebuddy` |
| Agents ACP v1 | `opencode`, `gemini`, `qwen-code`, `kimi`, `goose`, `devin`, `command-code-acp`, `codebuddy-acp`, `acp` |
| OpenCode 1.x historique | `opencode-cli` |
| API natives | `openai`, `anthropic`, `openrouter`, `ollama` |
| Services HTTP compatibles | `openai-compatible`, `llama.cpp`, `lmstudio` |

Ces profils décrivent des transports, pas des services livrés avec le plugin. `codex` utilise des sessions App Server persistantes et les outils hôtes ; `codex-exec` utilise la CLI à chaque tour. OpenCode actuel emploie `opencode` avec ACP. Version installée, compte et modèle déterminent les capacités et les coûts. [Moteurs locaux](doc:local-engines)

## Configurer une connexion {#configure}

Dans **Providers**, commencez avec **Automatic connection**. **Detect again** recherche CLI installées, emplacements npm pris en charge et services locaux. Les agents réutilisent leur compte et leur environnement. Si une authentification est demandée, **Sign in** ouvre la connexion propre au fournisseur ; terminez-la puis reconnectez-vous. La détection ne réalise ni authentification ni génération.

Dépliez **Installation and connection** pour un chemin de CLI particulier, le répertoire de travail ou l’URL. **Advanced launch settings** accepte un tableau JSON d’arguments et les réglages du fournisseur. Employez le véritable exécutable, ou `node` avec les arguments du script ; les enveloppes shell ne sont pas lancées. Définissez les variables d’environnement avant Unreal pour qu’elles soient héritées.

La détection reconnaît `OPENAI_API_KEY`, `ANTHROPIC_API_KEY`, `OPENROUTER_API_KEY` et `OLLAMA_HOST`. Un champ mémoire masqué peut aussi fournir les clés. Ne conservez pas de vraies clés dans des fichiers partagés. Cette configuration SDK sans secret illustre les champs ; réglez l’interface Unreal dans Providers :

```json
{
  "provider": "openai",
  "model": "",
  "api_key_env": "OPENAI_API_KEY"
}
```

Les API distantes présentent leur catalogue et attendent votre choix. Les services locaux peuvent sélectionner un modèle de texte disponible. **Refresh model catalogue** interroge le service réel. Reconnectez-vous après un changement de modèle. Pour `ollama`, utilisez la base d’API native ; pour les autres services, leur base compatible.

## Vérifier l’accès au modèle {#models}

Une détection, une authentification ou une connexion réussie ne prouve pas l’accès à la génération. Envoyez une courte demande lorsque vous êtes prêt et lisez le refus d’origine dans **Logs**. Le SDK ne remplace pas silencieusement le modèle et ne rejoue pas une génération échouée.

L’utilitaire sans interface du SDK amont offre ces diagnostics séparément ; ce n’est pas une commande du plugin Unreal :

```sh
cymcp_chat providers
cymcp_chat discover
cymcp_chat models examples/chat-ollama.json
```

## Étendre le catalogue {#extension}

Les développeurs peuvent implémenter l’interface publique `Provider` de CyMCPSDK et enregistrer un descripteur et une fabrique avec `ProviderRegistry::add`. Les capacités annoncées doivent refléter l’implémentation. Réutilisez l’écran Providers officiel et gardez les transports hors des modules Runtime du produit. [Référence SDK](doc:integration#providers) · [Intégration Unreal](doc:unreal-integration)
