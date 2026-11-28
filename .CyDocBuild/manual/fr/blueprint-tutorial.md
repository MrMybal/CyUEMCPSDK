---
id: blueprint-tutorial
title: Inspecter et ajouter une variable Blueprint
description: Rechercher un Blueprint, ajouter un entier, compiler et vérifier avant sauvegarde.
section: Outils de l’éditeur
parent: editor-tools
order: 0
sourceRevision: 1
previous: editor-tools
next: world-niagara
---

## Préparer un petit Blueprint modifiable {#prepare}

Objectif : ajouter un membre entier à un Blueprint K2 ordinaire. Utilisez un asset que vous souhaitez modifier, par exemple `/Game/Actors/BP_Door.BP_Door`. Remplacez cet exemple par votre chemin réel. Connectez un client disposant de la permission correspondante. Ce tutoriel modifie l’asset en mémoire sans sauvegarde automatique.

## Inspecter, modifier et compiler {#steps}

```steps
{"items":[{"title":"Rechercher et inspecter","body":"Appelez `ue_assets_search` avec le dossier et le filtre de classe Blueprint. Inspectez l’objet choisi avec `ue_blueprint_inspect`.","result":"La réponse identifie l’asset, ses variables déclarées et ses graphes. Si le registre analyse encore le projet, les résultats reflètent son état actuel."},{"title":"Ajouter une variable","body":"Appelez `ue_blueprint_edit` avec votre asset, `action: add_variable`, `name: OpenCount` et `type: int`. Choisissez un nom inexistant.","result":"Unreal enregistre une transaction et marque le Blueprint modifié. La réponse demande une compilation ; aucun paquet n’est sauvegardé.","troubleshooting":"Vérifiez profil, autorisation, chemin exact et schéma K2 ordinaire modifiable. Les graphes spécialisés utilisent leurs propres outils."},{"title":"Compiler et inspecter le résultat","body":"Appelez `ue_blueprint_compile` avec l’asset. Lisez `success`, les nombres d’erreurs/avertissements et les diagnostics. Inspectez de nouveau après compilation.","result":"Le résultat réel du compilateur est disponible. Les identifiants peuvent avoir changé. Sauvegardez dans Unreal seulement lorsque le résultat convient.","troubleshooting":"En cas d’échec, lisez les messages puis corrigez ou annulez la modification voulue. La compilation elle-même n’a pas de retour transactionnel garanti."}]}
```

Arguments de modification à envoyer avec votre client :

```json
{"asset":"/Game/Actors/BP_Door.BP_Door","action":"add_variable","name":"OpenCount","type":"int"}
```

## Lire le parcours des opérations {#graph}

Ce graphe interactif explique le parcours ; ce n’est ni un Blueprint exécutable ni un importeur d’asset. Explorez-le ou utilisez sa vue textuelle. Chaque nœud renvoie au guide pertinent. **Tout cadrer** recentre les nœuds après un zoom ou un redimensionnement.

```graph
{"id":"blueprint-workflow","title":"Parcours de modification Blueprint","nodes":[{"id":"inspect","title":"Inspecter l’asset","description":"Employer le chemin réel et les identifiants renvoyés.","x":0,"y":0,"outputs":[{"id":"exec","label":"Suite","type":"exec"}],"link":"doc:blueprint-tutorial#prepare"},{"id":"edit","title":"Modifier une variable","description":"La permission est contrôlée et la transaction marque l’asset modifié.","x":330,"y":0,"inputs":[{"id":"exec","label":"Entrée","type":"exec"}],"outputs":[{"id":"exec","label":"Suite","type":"exec"}],"link":"doc:permissions#policy"},{"id":"compile","title":"Compiler et vérifier","description":"Lire le résultat réel puis sauvegarder explicitement.","x":660,"y":0,"inputs":[{"id":"exec","label":"Entrée","type":"exec"}],"link":"doc:editor-tools#workflow"}],"links":[{"from":["inspect","exec"],"to":["edit","exec"]},{"from":["edit","exec"],"to":["compile","exec"]}]}
```

## Limites de modification des graphes {#limits}

`ue_blueprint_graph` renvoie des pages de GUID de nœuds/broches et leurs connexions ; `ue_blueprint_functions` découvre les fonctions appelables. Les actions couvrent variables, fonctions sans paramètres, nœuds d’appel/lecture/écriture, positions, liens et valeurs de broches prises en charge. Les connexions suivent K2 sans insertion de conversion implicite ; le remplacement de liens est explicite. Bibliothèques de macros, interfaces, scripts de niveau et schémas spécialisés hors K2 sont exclus de cet outil. Actualisez les GUID après reconstruction. Les modifications ordinaires sont transactionnelles ; le nettoyage ne supprime jamais le Blueprint.
