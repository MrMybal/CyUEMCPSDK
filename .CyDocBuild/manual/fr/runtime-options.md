---
id: runtime-options
title: Optimisations d'exécution optionnelles
description: Configurer les gros volumes sur disque, les mesures, les notifications et le contexte API.
section: Développeurs de plugins / Référence SDK
parent: optimization
order: 0
sourceRevision: 24
previous: optimization
next: local-engines
---

Ces fonctions SDK sont facultatives pour les développeurs hôtes. Dans cette intégration Unreal, stockage temporaire disque, recherche générique de fichiers, instrumentation JSONL et projection du contexte API restent désactivés par défaut. Les changements du registre sont transmis aux clients MCP compatibles. Les exemples autonomes de compteur/configuration ci-dessous ne sont pas des réglages Unreal et ne promettent pas leur présence dans son interface.


## Options indépendantes {#options}

Les quatre fonctions sont facultatives. Core fournit ressources, stockage temporaire, journal de
changements et mesures sans dépendance graphique ni IA. ContextWindow appartient à AI. Aucune
dépendance externe supplémentaire ni modèle de résumé n'est installé. Sans configuration, les
apps gardent l'historique API complet, les résultats conservés en RAM et les caches par TTL.

## Produire les gros volumes progressivement {#disk}

```cpp
#include <cymcp/resources.hpp>

cymcp::ResourceOptions storage;
storage.disk_directory = host_selected_cache_folder;
storage.max_stored_bytes = 8 * 1024 * 1024;
storage.spool_threshold = 1024 * 1024;
storage.max_disk_bytes = 1024ULL * 1024 * 1024;
auto resources = std::make_shared<cymcp::ResourceRegistry>(host_resource_policy, storage);
auto handle = resources->store_stream(
    [snapshot_blocks](std::ostream& output, const cymcp::CallContext& context) {
        for (const auto& block : snapshot_blocks) {
            context.cancellation.check();
            output.write(block.data(), block.size());
        }
    }, "text/plain", caller_context);
```

L'hôte choisit le dossier parent. Le SDK crée un sous-dossier aléatoire réservé au propriétaire et
des fichiers privés ; les droits du parent restent inchangés. Au-delà du seuil, la production passe
sur disque. Garder ce cache privé hors des dossiers exposés par d'autres outils de fichiers.
Le quota inclut fichiers conservés, producteurs actifs et lecteurs qui gardent un
instantané. Les anciens résultats peuvent être évincés ; un quota occupé par des opérations
actives produit une erreur explicite. Quotas RAM/disque distincts, producteur appelé une seule fois,
publication de la référence seulement après réussite complète.

Lire la référence par les manifestes/morceaux existants. Pour le binaire, passer true en quatrième
argument de store_stream : les contenus utilisent base64. Le texte respecte les frontières UTF-8.
Échec, annulation, expiration et destruction normale libèrent les fichiers possédés. Le nettoyage
disque vérifie les expirations environ chaque seconde ; une lecture active peut conserver son
fichier immuable. Un arrêt brutal peut laisser un dossier privé orphelin à nettoyer par l'hôte.
Aucun parcours/suppression des dossiers étrangers ni reprise implicite d'un producteur interrompu.

storage_stats() indique les octets RAM/disque conservés et le nombre de résultats, sans chemin.
ToolGateway sérialise ses gros résultats JSON directement dans le flux via store_json, sans créer
une deuxième copie sérialisée complète. L'objet JSON du handler reste alloué : pour de plus gros
volumes, produire directement une ressource progressive. Si tous les budgets sont dépassés, la
passerelle garde son repli historique vers le résultat complet en ligne ; l'API de flux directe renvoie
ResourceTooLarge sans tronquer. TTL/LRU sont temporaires et ne remplacent pas des archives.

## Mesurer sans enregistrer les contenus {#performance}

```cpp
#include <cymcp/performance.hpp>

cymcp::PerformanceOptions options;
options.jsonl_file = host_selected_private_log_file; // Facultatif : mémoire seule sinon.
auto performance = std::make_shared<cymcp::PerformanceMonitor>(options);
commands->set_performance_monitor(performance);
auto totals = performance->snapshot();
auto recent_records = performance->drain();
```

Autres points d'intégration : CallContext.performance, McpServerOptions.performance,
McpClientOptions.performance et ChatConnection.performance. Les lignes contiennent horodatage,
stage/name, statut, elapsed_ms, input_bytes, output_bytes et cache_hit. Aucun argument, réponse,
explication d'erreur, identité, secret ou ID de requête. Les étapes distinguent operation, mcp.server,
mcp.client et conversation. La sortie d'une conversation compte le texte UTF-8 final ; les autres
tailles comptent le JSON sérialisé. Ce ne sont pas des nombres de tokens. Le calcul parcourt le
JSON sans en allouer une copie sérialisée et ne s'effectue que si le moniteur est activé.

Les statistiques conservent appels/erreurs/cache, volumes, moyenne/maximum et p50_upper_ms,
p95_upper_ms : bornes de classes d'histogramme, pas percentiles exacts. Catégories et lignes sont
bornées ; les catégories excédentaires vont dans other. La file d'écriture est bornée ;
dropped_file_records et file_errors signalent les échecs. drain() ne supprime pas les agrégats.
Le chemin fourni est ouvert comme nouveau fichier privé ; rotation/rétention relèvent de l'hôte.
Les mesures ne changent ni les droits, ni les appels, ni les règles de cache.

## Recevoir les changements {#notifications}

```cpp
#include <cymcp/changes.hpp>
#include <cymcp/mcp.hpp>

auto changes = std::make_shared<cymcp::ChangeFeed>();
commands->set_change_feed(changes);
resources->set_change_feed(changes);
cymcp::McpServerOptions options;
options.resources = resources;
options.changes = changes;
cymcp::McpServer server(*commands, "My app", options);
// Côté client, après connect() :
client.start_notifications({{"toolsListChanged", true},
    {"resourcesListChanged", true},
    {"resourceSubscriptions", cymcp::Json::array({"app://state"})}});
```

add/replace/remove du registre publie les changements d'outils. Les ressources enregistrées
publient changements de catalogue et d'URI. Pour une modification externe, remplacer l'instantané
ou publier resource avec son URI dans le même journal. Aucun contenu n'est transmis. Les URI
sont autorisés à l'abonnement ; leur suppression/révocation invalide aussi les abonnements déjà
accordés. Les lectures appliquent toujours les droits actuels. Les résultats privés générés restent
absents des catalogues publics. Un journal débordé signale les événements manqués pour invalider
largement plutôt que garder silencieusement des données périmées.

Le serveur implémente subscriptions/listen MCP 2026 : accusé initial, ID d'abonnement, filtres
explicites et annulation. HTTP utilise un POST SSE ; LocalHttpServer fournit le canal. Un transport
personnalisé doit fournir CallContext.notifications (null représente un battement de maintien).
Stdio utilise un pool d'abonnements séparé, sans monopoliser le worker des commandes. Par défaut :
deux flux actifs et 64 URI par flux, réglables par max_subscriptions/max_resource_subscriptions dans
McpServerOptions. Chaque flux HTTP occupe un worker : en prévoir davantage que
de flux (quatre par défaut). La fermeture du serveur annule les abonnements.

Le client crée un lecteur uniquement avec start_notifications. Les événements invalident ses
caches avant le prochain accès, y compris lorsqu'ils arrivent pendant une requête précédente.
drain_notifications sert à l'intégration hôte/UI ; notification_status fournit filtre accepté, état
et code d'erreur terminal. Aucun callback hôte n'est exécuté sur le thread lecteur.
stop_notifications annule et joint ce thread sans réessayer de commande. Un échec invalide le
cache et reste visible ; reconnexion explicite. Les pairs MCP 2025 conservent TTL/clear_cache et
renvoient Unsupported pour cette API. Un serveur non configuré n'annonce pas les abonnements.

## Borner le contexte API et garder l'historique complet {#context}

```cpp
cymcp::ContextOptions context;
context.max_bytes = 128 * 1024; // Octets JSON, pas taille de fenêtre en tokens.
context.recent_turns = 8;
conversation.configure_context(context);
```

Configurer une Conversation inactive, avant utilisation ou restauration. max_bytes=0 désactive la
projection. La vue envoyée garde au plus recent_turns tours complets dans le budget. Instructions
système et tour utilisateur actif restent présents. Les appels/résultats d'outils ne sont jamais
séparés de leur tour. Un message de référence signale l'historique omis. Historique, transcription
et sauvegardes complets restent inchangés ; l'hôte peut exposer des commandes de lecture bornée
de l'historique si l'IA a besoin des détails anciens. Cela borne la vue envoyée, pas la RAM de toute
la transcription conservée par l'hôte.

ContextOptions.summarize est un callback facultatif recevant previous_summary, les nouveaux
messages omis et max_bytes. Il ne s'exécute que si nécessaire, ne lance aucune IA implicitement et
doit renvoyer un texte UTF-8 borné. Le résumé est une référence assistant, jamais une nouvelle
instruction système. Édition, suppression et restauration réinitialisent le résumé incrémental.
Options et callbacks restent une configuration de l'hôte, absente des sauvegardes.

Un système ou message courant trop gros produit ContextTooLarge avant génération. Si un tour
d'outils actif dépasse le budget, ses appels déjà exécutés et leurs résultats restent conservés,
sans rejeu. Un nouveau tour utilisateur peut reprendre avec une projection adaptée. Les API
vérifient le budget entre les tours d'outils. Schémas d'outils et enveloppes fournisseur ajoutent du
volume hors de ce budget de messages. Les CLI gardent leur comportement natif ; les configurer
explicitement via cette API renvoie Unsupported. ChatController applique ChatConnection.context
uniquement aux API dont l'historique est géré par l'hôte.

## Configuration Chat Lab {#chat-lab}

```json
{
  "context": {"max_bytes": 131072, "recent_turns": 8},
  "performance": {"enabled": true},
  "app_commands": {
    "notifications": true,
    "storage": {"directory": "./private-cache", "disk_bytes": 1073741824}
  }
}
```

Fusionner uniquement les options souhaitées dans une configuration fournisseur privée existante.
Les mesures apparaissent dans Logs ; performance.file choisit un fichier JSONL privé séparé.
Le mode notification expose aussi app://chat-lab/counter, mis à jour par les écritures SDK et MCP.
Les anciennes configurations et les deux commandes d'origine restent utilisables.

## Configuration de la passerelle Unreal {#unreal-gateway}

L'hôte natif embarque CyMCPSDK 0.8.0. Son point d'accès MCP et les transports de chat compatibles exposent six outils de découverte, d'appel, de ressources et de Code Mode par défaut (cinq si Code Mode est désactivé). Toutes les fonctions Unreal enregistrées restent accessibles. Placez les options hôtes dans `sdk_options.json`, sous le stockage natif de l'instance propriétaire (`Saved/CyUEMCPSDK/Native` pour le plugin de référence), puis redémarrez ce service :

```json
{"app_commands":{"deferred_tools":true,"code_mode":true,"documentation":{"enabled":true}}}
```

Depuis l’intégration 0.7.4, la découverte, Code Mode et l’index documentaire sont activés par défaut dans Unreal Editor. Les documents restent chargés uniquement à la demande. Les options hôtes permettent de les désactiver ; un binaire sans Code Mode utilise cinq outils et conserve la documentation. Un binaire compilé sans Code Mode refuse explicitement `code_mode:true`. Pour retrouver le catalogue complet d'origine, désactivez les trois options. Le contrôle d'attachement des outils au fournisseur, le profil d'accès MCP et l'autorisation de modification Unreal restent indépendants.

## Trouver les catégories et les schémas {#categories}

Appelez `cy_tools_search` avec `view:"categories"` pour obtenir les groupes, leurs nombres de fonctions et les totaux. Suivez `nextCursor` avec les mêmes filtres. Recherchez un groupe avec `category:"ue_reflection"` et éventuellement `query`, puis chargez uniquement le schéma nécessaire avec `cy_tools_describe`.

Les noms utilisent des préfixes de familles cohérents : `ue_reflection.describe`, `ue_blueprint.members_edit`, `ue_actors.edit`, `ue_material.graph_edit`, `ue_niagara.graph_inspect` et `ue_task.begin`. Les descriptions conservent les anciens identifiants, comme `ue_reflection_describe`, toujours utilisables par la route HTTP directe de compatibilité. Les comptes couvrent les fonctions disponibles, sans doublons d'alias. Les préfixes existants des produits séparés par un point sont préservés. Un adaptateur moteur absent reste indisponible ; la découverte n'active aucun plugin.

## Filtrer nativement le résultat d'une commande {#result-grep}

```json
{"name":"cy_tools_call","arguments":{"name":"ue_blueprint.compile","arguments":{"asset":"/Game/Example.Example"},"grep":{"text":"error","ignore_case":true,"limit":20,"context_lines":1}}}
```

La commande s'exécute une fois et sa sortie complète est conservée comme ressource privée. Continuez avec `cy_resources_grep`, en recopiant le `resource.uri` reçu, `cursor:nextCursor` et toutes les options de recherche. Ne réexécutez pas une modification pour paginer ou retrouver un résultat expiré. Le filtre utilise la recherche littérale native du SDK, sans shell ni ripgrep. Il accepte 1 à 100 correspondances et 0 à 5 lignes de contexte. Le repli de casse est ASCII ; extraits et contexte sont bornés. Propriété, quotas et durée de rétention restent appliqués.

## Code Mode embarqué optionnel {#code-mode}

Compilez avec `CYMCP_BUILD_CODE_MODE=ON`, le préréglage Unreal active déjà `code_mode:true` ; choisissez `false` pour le désactiver. QuickJS-NG est lié statiquement. L'application exécute `cy_tools_execute` avec le corps d'une fonction JavaScript asynchrone ; aucun Node.js, shell, DLL JavaScript ou processus auxiliaire n'est installé.

```javascript
const types = await tools.call('ue_reflection.search', {filter:'KismetStringLibrary',kind:'class'});
const path = types.types[0].path;
const description = await tools.call('ue_reflection.describe', {path,filter:'Conv_IntToString'});
return {type:path, functions:description.functions.map(f => f.name)};
```

Seuls la valeur finale et le nombre d'appels natifs sont retournés. Le Registry d'origine applique schémas, permissions et annulation à chaque appel. Les effets des fonctions ne sont jamais rejoués ni annulés automatiquement. Les handlers Unreal restent séquentiels par exécution. Les limites par défaut sont 64 Mio pour la VM, 256 Kio de pile, cinq secondes de CPU actif, 1 Mio de source, 16 Mio par transfert JSON et 64 appels natifs en attente ; `code_mode_limits` permet de les configurer. Aucun accès aux fichiers, au réseau ou à l'environnement n'est fourni implicitement.

Codex app-server et les transports API compatibles reçoivent les outils dynamiques. Les transports CLI sans cette capacité utilisent leur configuration MCP native. Un attachement non pris en charge produit une erreur, sans choisir un autre transport.

## Liens documentaires et ressources lisibles {#documentation-index}

Une fois la documentation activée, `cy_tools_search({view:"documentation"})` expose le guide IA fourni, une référence Markdown et les liens CyDoc français et anglais. Aucun document n'est ouvert au démarrage ni à la découverte de l'index. Seules les entrées `readable:true` sont enregistrées pour `cy_resources_read`. Un lien CyDoc, HTML, PDF, OpenAPI ou personnalisé est une métadonnée, sans autorisation implicite de téléchargement ou de lecture d'un fichier dans Code Mode.

Les `documentation.entries` personnalisées acceptent un identifiant, un titre, une URI, un type (`ai`/`app`), un format et, facultativement, le MIME, la description, la langue et la version. Un `resource_path` explicite peut exposer du texte sous le dossier `Documentation` de la bibliothèque propriétaire. Les chemins absolus et les sorties de ce dossier sont refusés. La première lecture crée un instantané immuable limité à 8 Mio. Les résultats retenus utilisent par défaut des morceaux de 32 Kio, 64 Mio de mémoire, 128 résultats et cinq minutes de rétention ; ces valeurs se règlent avec `app_commands.storage`.

## Traces partagées de l'application {#insight}

`CYMCP_ENABLE_INSIGHT` ou `BuildNative.ps1 -Insight` instrumente l'hôte et le SDK avec CyInsightLib 0.1.1 partagé. L'application possède une session unique, arrêtée après la destruction des producteurs et la jonction des workers. Les bibliothèques ne démarrent aucune capture. Les noms de traces sont statiques ; paramètres, scripts, liens documentaires et résultats ne sont pas journalisés. Désactiver l'instrumentation retire sa dépendance aux en-têtes et au runtime. Les notices QuickJS-NG et CyInsightLib accompagnent les composants distribués.
## Réglages communs du serveur MCP {#mcp-lifecycle}

Depuis l’intégration 0.7.4, Project Settings → Plugins → la section MCP du plugin propriétaire fournit le démarrage automatique, Start/Stop, l’état réel, l’adresse et l’identité de l’instance. Le même widget natif peut être intégré aux paramètres existants du plugin. La préférence est enregistrée par plugin/projet dans `mcp_lifecycle.json` ; sa modification s’applique à la prochaine initialisation du service. Start/Stop agissent immédiatement. Ouvrir l’assistant ne redémarre pas un serveur arrêté.

Le nom annoncé contient le plugin, le projet et la version Unreal. `ue_editor.instance_info` fournit en lecture seule le PID, le fichier/dossier du projet, la version du moteur, sa racine d’installation et son dossier Engine. Aucun jeton n’est renvoyé par cette opération ni par l’état des paramètres. Les chemins sont informatifs et n’accordent aucun accès aux fichiers. Les instances protégées conservent leur authentification.
