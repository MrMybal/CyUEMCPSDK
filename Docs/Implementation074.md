# Intégrer CyUEMCPSDK 0.7.4 dans un plugin Unreal

Ce guide concerne l’intégration native : CyMCPSDK 0.8.0, CyUI 1.3.0 et Python embarqué d’Unreal optionnel. Le SDK et le Chat Lab restent natifs C++. Les contrôles MCP communs sont inclus dans le module Editor propriétaire ; les produits déjà intégrés doivent mettre à jour ce module et ses bibliothèques pour les obtenir.

## 1. Préparer l’intégration

Lire les AGENTS.md, examiner les différences existantes et créer une sauvegarde vérifiable du plugin. Lire ProjectIntegration.md, UpdateExistingPlugin.md, NativeEditorModule.md, UnrealPython.md, ReflectionTools.md et SDK080.md. Les anciennes sections relatives au compagnon Python/CEF restent historiques.

Identifier les services métier, commandes, interfaces, scripts, permissions et intégrations IA existants. Les réutiliser. Documenter la matrice fonction réelle → service C++ → opération → accès Python/MCP → preuve de test.

Livrer l’intégration dans le plugin cible, avec un préfixe C++/Python unique. Les plugins de référence CyUEMCPSDK/CyUEMCP ne sont pas des dépendances Unreal à imposer au client. Préserver les modules Runtime, les plateformes du produit, les profils, conversations et assets. Les bibliothèques de l’assistant restent Editor/Win64 et Editor/Linux ; elles ne sont pas liées aux jeux/serveurs Android ou desktop.

## 2. Générer ou mettre à jour le module propriétaire

Pour une première intégration, partir d’un SDK construit et vérifié :

```powershell
./Scripts/EmbedEditor.ps1 -PluginPath D:/MonProjet/Plugins/MyPlugin -Prefix MyPluginAI
```

Le module généré est MyPluginAIEditor et la classe Python est unreal.MyPluginAIEditorTools. Les bibliothèques renommées, le manuel complet et les notices sont livrés dans le plugin. Le générateur refuse d’écraser une intégration existante : pour une mise à jour, comparer les fichiers à Embedding.json, préserver les adaptations et les migrer en place. Ne pas supprimer aveuglément le module propriétaire pour le régénérer.

Au chargement PostEngineInit, initialiser le bridge même si le démarrage automatique MCP est désactivé : le runtime décide seul s’il ouvre le listener. Le module généré appelle StartupModule(), puis Start() du bridge ; son arrêt appelle ShutdownModule(). Les opérations métier doivent être enregistrées avant leur utilisation et le runtime actualisé avec RefreshOperations() après changement du catalogue.

## 3. Afficher les mêmes contrôles dans les réglages de chaque plugin

Le module fournit automatiquement une section **Project Settings → Plugins → <plugin> — MCP**, identifiée par `<PluginId>.MCP`. Elle contient :

- la préférence « Start MCP automatically with the Editor », activée par défaut ;
- « Start MCP server » et « Stop MCP server », avec activation selon l’état réel ;
- l’état du listener, son adresse active et une erreur si le démarrage échoue ;
- l’identité du plugin/projet et les informations du moteur.

Pour placer ce bloc dans les réglages existants du produit, réutiliser la factory commune :

```cpp
#include "MyPluginAIBridge.h"
auto& Bridge = FMyPluginAIBridgeModule::Get();
Bridge.SetMcpSettingsPageEnabled(false); // Le produit héberge déjà le bloc dans sa page.
TSharedRef<SWidget> McpSettings = Bridge.CreateMcpSettingsWidget();
// Insérer McpSettings dans le panneau Slate ou la personnalisation Details existante.
```

Ne pas reconstruire séparément les boutons, préférences ou gestionnaires de serveur dans chaque plugin. La factory renvoie un nouveau widget pour chaque parent ; ses contrôles pilotent le même service propriétaire. Les widgets personnalisés doivent être détruits avant le déchargement du module. SetMcpSettingsPageEnabled peut être appelé avant ou après StartupModule.

API C++ commune, après remplacement du préfixe :

| Méthode du bridge | Contrat |
| --- | --- |
| GetMcpServerStatus() | Retourne FCyUEMcpServerStatus, renommé avec le préfixe dans une copie embarquée. Aucun jeton. |
| SetMcpAutoStart(bool) | Enregistre le choix pour la prochaine initialisation du service. |
| StartMcpServer() | Démarre immédiatement le listener ; idempotent. |
| StopMcpServer() | Arrête immédiatement le listener et annule les requêtes MCP actives ; idempotent. |
| CreateMcpSettingsWidget() | Construit les contrôles communs pour les réglages du produit. |

Le choix est enregistré dans `<stockage natif propriétaire>/mcp_lifecycle.json`, sous la forme `{"auto_start":false}`. Chaque plugin/projet a son propre stockage. Modifier cette préférence ne démarre ni n’arrête le serveur courant. Les boutons sont indépendants du choix au prochain lancement.

Le runtime, les conversations et les outils directs restent disponibles lorsque le listener est arrêté. Ouvrir un assistant, un deuxième chat ou les réglages ne redémarre pas implicitement ce listener. L’écran Local MCP du Chat Lab et les réglages du plugin pilotent le même serveur.

## 4. Identifier l’instance pour les agents

Le nom MCP déclaré dans server/discover et initialize suit le modèle :

`Mon Plugin [MonPlugin] - MonProjet (UE <version réelle>) [PID <processus>]`

Le plugin est identifié par son nom affiché et son identifiant stable. Le projet, le moteur et le PID distinguent les éditeurs ouverts. Le relais stdio conserve le nom de l’instance, au lieu de déclarer un nom générique.

L’opération en lecture seule **ue_editor.instance_info** est accessible par découverte à la demande :

```json
{"name":"cy_tools_call","arguments":{"name":"ue_editor.instance_info","arguments":{}}}
```

Elle fournit les métadonnées déclarées par l’application : `server_name`, `plugin`, `plugin_display_name`, `plugin_version`, `project_name`, `project_file`, `project_directory`, `engine_version`, `engine_root`, `engine_directory`, `pid`, versions SDK/intégration et état courant. Le champ historique `project` est conservé. Aucun jeton n’est renvoyé par cette opération ou par l’état du panneau.

Les données proviennent du plugin et du moteur en cours, sans scanner le projet ni copier ses fichiers, configurations ou variables d’environnement. Les chemins sont informatifs et n’accordent aucune permission. Les profils MCP protégés restent authentifiés. Le fichier privé de connexion est publié quand le listener fonctionne et retiré à son arrêt seulement s’il appartient encore à cette instance.

## 5. Exposer les fonctions du plugin à Python, MCP et aux IA

Enregistrer les vrais services métier dans le registre commun avec des noms stables tels que `my_plugin.inspect` et `my_plugin.update`. Décrire les entrées/sorties, contraintes, effets, permissions, Undo, sauvegarde et disponibilité réelle. Réutiliser les mêmes handlers pour l’interface et les appels automatisés.

La classe `unreal.MyPluginAIEditorTools` expose déjà `list_tools()` et `call_tool(name, arguments_json)` pour les opérations du registre Unreal propriétaire. Exemple à adapter aux opérations réellement implémentées :

```python
import json
import unreal
bridge = unreal.MyPluginAIEditorTools
catalogue = json.loads(bridge.list_tools())
reply = json.loads(bridge.call_tool("my_plugin.inspect", json.dumps({})))
if "error" in reply:
    raise RuntimeError(reply["error"])
result = reply["result"]
```

Python est celui de PythonScriptPlugin, dans Unreal. L’agent peut envoyer un script via `ue_python.execute` après découverte/description ; les scripts sont soumis à la permission explicite de modification. Les outils C++ restent utilisables sans Python. Les opérations techniques du runtime MCP, dont instance_info, se découvrent dans son catalogue ; ne pas supposer que tous leurs alias sont présents dans le registre Python Unreal.

Conserver les outils Unreal et leur réflexion réelle : types chargés, fonctions, propriétés, signatures, schémas et métadonnées disponibles. Les méthodes C++ non réfléchies nécessitent un adaptateur. Documenter la correspondance entre identifiants natifs et noms MCP catégorisés.

Code Mode JavaScript et l’index documentaire restent activés par défaut dans le préréglage Unreal, avec désactivation explicite possible. Python et JavaScript sont deux parcours distincts. ToolGateway charge les schémas nécessaires ; le grep paginé relit les résultats conservés. Enregistrer explicitement les ressources documentaires lisibles, sans charger leurs corps au démarrage.

## 6. Vérifier la livraison

Tester le démarrage automatique activé/désactivé après réinitialisation, Start/Stop répétés, l’absence de redémarrage lors de l’ouverture du chat, l’affichage du panneau, les erreurs, les annulations et la coexistence de deux plugins préfixés.

Vérifier l’identité annoncée par HTTP et stdio, puis lire instance_info avec un agent. Tester un outil métier en C++, via Python, par MCP, dans un script Python envoyé par MCP et dans une chaîne Code Mode. Valider les refus de permissions, les configurations sans Python/Code Mode et la préservation des assets après nettoyage des tâches.

Compiler les versions Unreal et plateformes annoncées, noter les environnements absents/non exécutés, vérifier les notices MIT et passer Gitleaks. Les traces CyInsight restent statiques, sans arguments, scripts, liens ni résultats sensibles, avec une session partagée appartenant à l’application.

Le passage à 0.7.4 est local tant qu’une publication n’a pas été explicitement demandée. Les vérifications effectivement exécutées pour cette modification sont consignées dans [Validation074.md](Validation074.md).
