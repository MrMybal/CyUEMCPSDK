---
id: world-niagara
title: Mondes, acteurs et Niagara
description: Inspecter les objets chargés, modifier les propriétés prises en charge et suivre la compilation Niagara réelle.
section: Outils de l’éditeur
parent: editor-tools
order: 1
sourceRevision: 1
previous: blueprint-tutorial
next: materials
---

## Mondes et acteurs {#world}

Commencez par `ue_levels_inspect`, puis `ue_actors_list` et `ue_actor_inspect`. Ces outils concernent les objets chargés du monde Editor, pas les descripteurs World Partition non chargés. `ue_object_properties` renvoie les métadonnées modifiables et indique les valeurs acceptées par son outil d’écriture.

`ue_actor_spawn`, `ue_actor_edit` et `ue_object_property_edit` couvrent placement, transformations, libellés, dossiers, attachement, duplication/suppression d’un acteur et propriétés scalaires ou références d’assets prises en charge. Employez les chemins inspectés. Les tableaux sont position `[x,y,z]`, rotation `[pitch,yaw,roll]` en degrés et échelle `[x,y,z]`. Les modifications refusent PIE/simulation, niveaux verrouillés et mondes étrangers.

Les modifications d’acteurs/propriétés sont transactionnelles sans sauvegarde automatique. Ouverture de carte, contexte/visibilité/sous-niveaux et `ue_level_save` peuvent ne pas être annulables. Ouvrir une carte vérifie les paquets modifiés pertinents sans option d’abandon des changements. Sauvegardez explicitement auparavant. L’édition World Partition/Data Layers, les acteurs non chargés et la duplication par lots sont hors de ce premier adaptateur.

## Paramètres et piles Niagara {#niagara}

1. Vérifiez `ue_niagara_status` ou `ue_supports_list` ; le plugin Niagara du moteur doit être disponible.
2. Utilisez `ue_niagara_inspect` et `ue_niagara_stack_inspect` pour les identifiants de System, émetteur, pile, module et entrée.
3. Employez `ue_niagara_parameter_edit` pour les paramètres `User.` pris en charge ou leurs valeurs d’instance. `ue_niagara_stack_edit` gère insertion/suppression de modules compatibles, activation, valeurs littérales et liens User.
4. Appelez `ue_niagara_compile_request`, puis interrogez `ue_niagara_compile_status` aux tours suivants. Distinguez attente, résultat du compilateur, diagnostics et disponibilité du rendu.

Les types littéraux acceptés sont float, int, bool, vec2/3/4 et color. Objets, interfaces de données et énumérations demandent des API moteur typées. Les modifications structurelles et l’annulation peuvent changer les identifiants. Les transactions marquent les paquets modifiés ; la sauvegarde reste explicite. `pending=false` ne prouve pas à lui seul la réussite, ni la compilation réussie la disponibilité du rendu.

L’adaptateur ne modifie pas les graphes HLSL/scratch arbitraires, le rendu, l’héritage, les versions de modules ou les étapes de simulation. [Permissions](doc:permissions) · [Détection des domaines](doc:compatibility#supports)
