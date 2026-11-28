---
id: editor-tools
title: Inspecter et modifier le contenu Unreal
description: Trouver les outils disponibles, inspecter les identifiants et séparer modification, compilation et sauvegarde.
section: Outils de l’éditeur
parent: overview
order: 4
sourceRevision: 1
previous: permissions
next: blueprint-tutorial
---

## Choisir une famille d’outils {#families}

| Tâche | Guide |
| --- | --- |
| Rechercher des assets, inspecter un Blueprint et modifier un graphe K2 ordinaire | [Tutoriel Blueprint](doc:blueprint-tutorial) |
| Inspecter cartes, acteurs chargés, composants et piles Niagara | [Monde et Niagara](doc:world-niagara) |
| Inspecter un Material ou modifier les paramètres d’une instance | [Matériaux](doc:materials) |
| Travailler avec PCG, animation, audio ou Control Rig | [Domaines spécialisés](doc:specialized) |

Interrogez d’abord `ue_supports_list` si une famille manque. Les opérations indisponibles sont absentes du catalogue. Les transports de chat compatibles découvrent les schémas à la demande au-delà de 32 outils ; les clients externes peuvent énumérer le catalogue disponible complet de l’intégration choisie. Lisez le schéma réel plutôt que de deviner les arguments.

## Suivre le cycle de modification {#workflow}

```diagram
{"type":"flow","title":"Inspecter, modifier, vérifier, sauvegarder","description":"Compilation et sauvegarde sont distinctes. Actualisez les identifiants après un changement structurel.","nodes":[{"id":"inspect","label":"Inspecter identifiants et capacités","x":0,"y":0},{"id":"edit","label":"Appliquer la modification voulue","x":260,"y":0},{"id":"verify","label":"Inspecter et compiler si nécessaire","x":520,"y":0},{"id":"save","label":"Sauvegarder explicitement dans Unreal","x":780,"y":0}],"edges":[{"from":"inspect","to":"edit"},{"from":"edit","to":"verify"},{"from":"verify","to":"save"}]}
```

Utilisez les chemins d’objet complets comme `/Game/Actors/BP_Door.BP_Door`, pas les classes générées finissant par `_C`. Employez les identifiants de nœuds, broches, émetteurs et piles renvoyés par inspection. Actualisez-les après modification structurelle, compilation ou annulation : Unreal peut les reconstruire.

Une inspection en lecture seule peut charger un asset. Les modifications transactionnelles utilisent l’annulation Unreal lorsqu’elle est déclarée et marquent le paquet modifié. Compilation, changement de monde et sauvegarde ont leurs effets propres et peuvent ne pas être annulables. Une liste de diagnostics vide ou une demande terminée ne prouve pas la réussite de compilation. Sauvegardez après lecture du résultat réel.

## Propriété des fichiers de tâche {#ownership}

Les espaces de tâche contiennent des fichiers temporaires ; les assets appartiennent au projet Unreal. `ue_task_export` conserve un fichier généré avant la fin de tâche. Terminer une tâche supprime son espace privé, jamais les assets intégrés, exports sauvegardés ou fichiers utilisateur étrangers. Les instances isolent services et permissions, pas l’état partagé du projet.
